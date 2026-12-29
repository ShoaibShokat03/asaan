// A separate database for each company: app.companyDatabases(). A part of store.h.
//
// The accounts and the companies stay in `db`. Every other table with a `company` field is in the database of that company:
// companies/5.db next to app.db, or shop_5 next to the database shop. It is made when the company is used for the first time.
#ifndef AN_COMPANY_H
#define AN_COMPANY_H

#define AN_COMPANY_PLACES 1024
static struct {
  const an_db_table *const *tables;
  int count;
  bool is_test;
  an_database *all[AN_COMPANY_PLACES]; // by id
  int open;                            // companies with a connection
} an_companies;

static void an_company_start(const an_db_table *const *tables, int count, bool is_test) {
  an_companies.tables = tables, an_companies.count = count, an_companies.is_test = is_test;
#ifdef AN_TASK_H
  an_pool_most = AN_WORKERS;
#endif
}

// The address: COMPANY_DATABASE with the id in place of *, or one next to `db`.
static an_str *an_company_address(int64_t id, an_db_error *e) {
  if (an_companies.is_test || !an_db_main.url) return an_from_c("sqlite::memory:");
  char number[24];
  int digits = snprintf(number, sizeof number, "%lld", (long long)id);
  an_db_buf b = {0};
  an_str *pattern = an_web_setting("COMPANY_DATABASE");
  if (pattern) {
    int stars = 0;
    for (int64_t i = 0; i < pattern->len; i++) if (pattern->data[i] == '*') stars++, an_db_put(&b, number, digits); else an_db_put(&b, pattern->data + i, 1);
    an_db_wipe(pattern->data, (size_t)pattern->len), an_release(pattern);
    if (!stars) return free(b.data), an_db_fail(e, AN_DB_BAD_USE, "The setting COMPANY_DATABASE needs a * for the number of the company, like sqlite:companies/*.db"), NULL;
  } else if (an_db_main.kind == AN_DB_SQLITE) {
    const char *path = an_db_main.place, *name = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') name = p + 1;
    an_db_puts(&b, "sqlite:"), an_db_put(&b, path, name - path), an_db_puts(&b, "companies/"), an_db_put(&b, number, digits), an_db_puts(&b, ".db");
  } else { // mysql://name:password@host/shop?ca=... The name of the database ends at ?
    const an_str *u = an_db_main.url;
    int64_t at = 0, end;
    while (at + 2 < u->len && memcmp(u->data + at, "://", 3)) at++;
    for (at += 3; at < u->len && u->data[at] != '/'; at++) {}
    for (end = at; end < u->len && u->data[end] != '?'; end++) {}
    if (end <= at + 1) return free(b.data), an_db_fail(e, AN_DB_BAD_USE, "The address of the database needs a name at its end, so that the databases of the companies can have one too"), NULL;
    an_db_put(&b, u->data, end), an_db_puts(&b, "_"), an_db_put(&b, number, digits), an_db_put(&b, u->data + end, u->len - end);
  }
  an_str *url = an_db_copy(b.data, b.len);
  an_db_wipe(b.data, (size_t)b.len), free(b.data);
  return url;
}

typedef struct { an_database *base; an_db *db; an_db_error error; bool done; } an_company_job;

// On another thread, because it can take long. The memory of the task is not used in here.
static void an_company_connect(void *data) {
  an_company_job *j = data;
  an_database *b = j->base;
  if (b->kind == AN_DB_SQLITE) { // the folders before the name
    char path[1024];
    snprintf(path, sizeof path, "%s", b->place);
    for (char *p = path + 1; *p; p++) {
      if (*p != '/' && *p != '\\') continue;
      char c = *p;
      *p = 0;
#ifdef _WIN32
      wchar_t wide[1024];
      if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024)) CreateDirectoryW(wide, NULL);
#else
      mkdir(path, 0700);
#endif
      *p = c;
    }
  }
  j->db = an_db_open(b->url, b->password, &j->error);
  if (j->db || b->kind == AN_DB_SQLITE || !an_db_main.url) return;
  // Perhaps it is not there yet. Then it is made with the account of `db`.
  an_db_error why = {0};
  an_db *main = an_db_open(an_db_main.url, an_db_main.password, &why);
  if (main) {
    an_db_buf sql = {0};
    an_db_puts(&sql, "create database "), an_db_put_name(&sql, b->kind, b->place);
    an_str *text = an_db_own(sql.data, sql.len);
    free(sql.data);
    an_query q = {1, (an_str *[]){text}, NULL, 0};
    bool made = an_db_run(main, &q, NULL, &why);
    an_db_disown(text);
    an_db_close(main);
    an_db_error_free(&j->error);
    j->error = (an_db_error){0};
    j->db = an_db_open(b->url, b->password, &j->error); // also when another server made it just now
    if (!j->db && !made) {
      an_db_error_free(&j->error);
      j->error = (an_db_error){0};
      an_db_fail(&j->error, why.kind, "The database `%s` for a company could not be made: %.*s", b->place, why.message ? (int)why.message->len : 0, why.message ? why.message->data : "");
    }
  }
  an_db_error_free(&why);
}

static void an_company_leave(void *data) {
  an_company_job *j = data;
  if (!j->done && j->db) an_db_close(j->db);
  j->base->opening = false;
  an_db_error_free(&j->error);
  free(j);
}

// Too many open connections are closed again: first those that were not used for the longest time.
static void an_company_close_old(const an_database *keep) {
  int most = keep->kind == AN_DB_SQLITE ? 200 : 20, open = 0;
  an_database *oldest = NULL;
  AN_EACH_DATABASE(b) {
    if (!b->company || !b->ready || !b->url) continue;
    bool has = false, busy = b == keep;
    for (int i = 0; i < b->most; i++) has |= b->seats[i].db != NULL, busy |= b->seats[i].busy || b->seats[i].depth;
    open += has;
    if (has && !busy && (!oldest || b->used < oldest->used)) oldest = b;
  }
  if (open <= most || !oldest) return;
  for (int i = 0; i < oldest->most; i++) if (oldest->seats[i].db) an_db_close(oldest->seats[i].db), oldest->seats[i].db = NULL;
}

static bool an_company_open(an_database *b, an_db_error *e) {
  an_company_job *j = calloc(1, sizeof *j);
  if (!j) an_stop(0, "The computer is out of memory");
  j->base = b;
#ifdef AN_TASK_H
  an_end *end = an_task_now ? an_on_end(an_company_leave, j) : NULL;
  b->opening = true;
  if (an_task_now) an_off_thread(an_company_connect, j); else an_company_connect(j);
  an_owner *owner = an_owner_use(NULL);
  an_task *me = an_task_now;
  an_task_now = NULL; // from here on nobody else runs: the tables are made at once, as when the program starts
#else
  an_company_connect(j);
#endif
  bool ok = j->db != NULL;
  if (ok) {
    an_db *old = b->seats[0].db;
    if (old) an_db_close(old);
    b->seats[0] = (an_data_seat){.db = j->db, .base = b};
    j->done = true;
    if (!an_db_main.url || an_companies.is_test) an_db_disown(b->url), b->url = NULL; // in memory
    an_data_at = b;
    ok = an_data_fit_now(b, an_companies.tables, an_companies.count, NULL, 0, &j->error);
    an_data_at = &an_db_main;
    if (ok) b->ready = true;
    else if (b->url) an_db_close(b->seats[0].db), b->seats[0].db = NULL;
  }
  if (!ok) *e = j->error, j->error = (an_db_error){0};
#ifdef AN_TASK_H
  an_task_now = me;
  an_owner_use(owner);
  if (end) an_end_done(end, true); else an_company_leave(j);
#else
  an_company_leave(j);
#endif
  if (ok && (an_trash_used || an_history_used)) an_past_clean_in(b);
  return ok;
}

// The database of a company. After a problem it is NULL, with an_failure.
static an_database *an_company_base(int64_t id, int line) {
  an_db_error e = {0};
  if (id < 1) return an_db_fail(&e, AN_DB_BAD_USE, "This account belongs to no company, so there is no database for it"), an_data_fail(&an_db_main, &e, line), NULL;
  an_database *b = an_companies.all[id % AN_COMPANY_PLACES];
  while (b && b->company != id) b = b->same;
  if (!b) {
    an_str *url = an_company_address(id, &e);
    if (!url) return an_data_fail(&an_db_main, &e, line), NULL;
#ifdef AN_TASK_H
    an_owner *owner = an_owner_use(NULL);
#endif
    b = calloc(1, sizeof *b);
    if (!b) an_stop(0, "The computer is out of memory");
    *b = (an_database){.head = {.count = -1}, .name = "the company", .company = id, .most = 1};
    bool ok = an_data_remember_address(b, url, an_db_main.password, &e);
#ifdef AN_TASK_H
    if (b->kind != AN_DB_SQLITE) b->most = 2;
    else if (an_db_main.url && !an_companies.is_test) b->most = an_db_main.most < 4 ? an_db_main.most : 4;
    an_owner_use(owner);
#endif
    an_db_wipe(url->data, (size_t)url->len), an_release(url);
    if (!ok) return free(b), an_data_fail(&an_db_main, &e, line), NULL;
    b->same = an_companies.all[id % AN_COMPANY_PLACES], an_companies.all[id % AN_COMPANY_PLACES] = b;
    an_database_add(b);
  }
#ifdef AN_TASK_H
  while (b->opening && an_task_now) an_sleep(5);
#endif
  if (!b->ready && !an_company_open(b, &e)) return an_data_fail(b, &e, line), NULL;
  b->used = an_data_ping_us();
  if (b->url && !b->seats[0].db) an_company_close_old(b);
  // Inside db.transaction { } it belongs to it too.
  const an_data_seat *main = an_data_open(&an_db_main);
  for (const an_data_seat *s; main && ((s = an_data_open(b)) == NULL || s->depth < main->depth);)
    if (!an_data_try_begin(b, &e)) return an_data_fail(b, &e, line), NULL;
  return b;
}

// At the end of db.transaction { }, before `db` itself is saved. With an_failure nothing more is saved.
static void an_company_commit(int line) {
  an_data_seat *main = an_data_open(&an_db_main);
  an_db_error e = {0};
  if (!main) return;
  bool some = false;
  AN_EACH_DATABASE(b) { const an_data_seat *s = b->company ? an_data_open(b) : NULL; some |= s && s->depth == main->depth; }
  if (!some) return;
  if (!an_db_ready(main->db, &e)) { an_data_fail(&an_db_main, &e, line); return; }
  AN_EACH_DATABASE(b) {
    const an_data_seat *s = b->company ? an_data_open(b) : NULL;
    if (s && s->depth == main->depth && !an_data_try_commit(b, &e)) { an_data_fail(b, &e, line); return; }
  }
}
static void an_company_undo(void) {
  const an_data_seat *main = an_data_open(&an_db_main);
  AN_EACH_DATABASE(b) { const an_data_seat *s = b->company ? an_data_open(b) : NULL; if (s && main && s->depth == main->depth) an_data_undo(b); }
}

#endif
