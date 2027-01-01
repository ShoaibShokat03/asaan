// phone.backup(), phone.restore() and app.update("https://.../app.json"). Part of window.h and window_android.h.
#ifndef AN_WINDOW_SAVED_H
#define AN_WINDOW_SAVED_H

static void an_saved_says(const char *words) {
  an_str *text = an_from_c(words);
  an_toast(text, NULL, NULL);
  an_release(text);
}

#ifdef AN_DATA_TABLES
// A backup is a copy of the database of the app, in one file, with two tables more: asaan_backup, and asaan_files with the photos
// and sounds. To put it back, only the rows go into the tables of the app, all or nothing. So the backup of an old version of
// the app fits into a new one, and nothing in the file can change what the tables of the app are.
#ifndef _WIN32
#include <dirent.h>
#include <unistd.h>
#endif

#define AN_SAVED_FILE "backup.tmp"

// `sql` has a ? for each value.
static bool an_saved_run(an_db *db, an_db_rows *rows, an_db_error *e, const char *sql, const an_db_value *values, int count) {
  an_str **pieces = an_db_zeroed(count + 1, sizeof *pieces);
  for (int i = 0; i <= count; i++) {
    const char *end = i < count ? strchr(sql, '?') : sql + strlen(sql);
    pieces[i] = an_new_text(end - sql);
    memcpy(pieces[i]->data, sql, (size_t)(end - sql));
    sql = end + 1;
  }
  an_query q = {.count = count, .pieces = (an_str *const *)pieces, .values = values};
  bool ok = rows ? an_db_all(db, &q, rows, e) : an_db_run(db, &q, NULL, e);
  for (int i = 0; i <= count; i++) an_release(pieces[i]);
  free(pieces);
  return ok;
}

static bool an_saved_name_ok(const char *name, size_t len) { // photos/20261228-124512-123.jpg
  size_t start = len > 7 && (!memcmp(name, "photos/", 7) || !memcmp(name, "sounds/", 7)) ? 7 : 0;
  if (!start || len > 100 || name[start] == '.') return false;
  for (size_t i = start; i < len; i++) {
    char c = name[i];
    if (!((c | 32) >= 'a' && (c | 32) <= 'z') && !(c >= '0' && c <= '9') && c != '-' && c != '_' && c != '.') return false;
  }
  return true;
}

static void an_saved_add(an_db *db, const char *folder, const char *file, an_db_error *e) {
  char name[200];
  snprintf(name, sizeof name, "%s/%s", folder, file);
  FILE *f = !e->kind && an_saved_name_ok(name, strlen(name)) ? fopen(name, "rb") : NULL;
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  if (size > 0 && size <= AN_DB_MAX_VALUE) {
    an_str *data = an_new_text(size), *text = an_from_c(name);
    rewind(f);
    if (fread(data->data, 1, (size_t)size, f) == (size_t)size)
      an_saved_run(db, NULL, e, "insert into asaan_files values (?, ?)", (an_db_value[]){{.type = AN_DB_TEXT, .s = text}, {.type = AN_DB_BYTES, .s = data}}, 2);
    an_release(data), an_release(text);
  }
  fclose(f);
}

static void an_saved_files(an_db *db, const char *folder, an_db_error *e) {
#ifdef _WIN32
  char where[40];
  WIN32_FIND_DATAA found;
  snprintf(where, sizeof where, "%s\\*", folder);
  HANDLE all = FindFirstFileA(where, &found);
  if (all == INVALID_HANDLE_VALUE) return;
  do an_saved_add(db, folder, found.cFileName, e); while (FindNextFileA(all, &found));
  FindClose(all);
#else
  DIR *all = opendir(folder);
  if (!all) return;
  for (struct dirent *d; (d = readdir(all));) an_saved_add(db, folder, d->d_name, e);
  closedir(all);
#endif
}

static an_db *an_saved_open(const char *file, an_db_error *e) {
  char url[300];
  snprintf(url, sizeof url, "sqlite:%s", file);
  an_str *text = an_from_c(url);
  an_db *db = an_db_open_as(text, NULL, true, e);
  an_release(text);
  return db;
}

static bool an_saved_ends(an_db *db, an_db_error *e, const char *words) { // closes it, and says what went wrong
  bool ok = !e->kind;
  if (db) an_db_close(db);
  if (!ok) {
    printf("%s: %.*s\n", words, (int)(e->message ? e->message->len : 0), e->message ? e->message->data : ""), fflush(stdout); // for the programmer
    an_saved_says(words);
  }
  an_db_error_free(e);
  remove(AN_SAVED_FILE);
  return ok;
}

static bool an_saved_make(void) {
  an_db_error e = {0};
  an_db *db = NULL;
  remove(AN_SAVED_FILE);
  an_str *file = an_from_c(AN_SAVED_FILE);
  an_data_sql s = {.base = &an_db_main};
  an_data_put(&s, "vacuum into ");
  an_data_put_value(&s, an_db_text(file));
  an_data_go(&s, NULL, 0, NULL, &e);
  an_release(file);
  if (!e.kind) db = an_saved_open(AN_SAVED_FILE, &e);
  if (db) {
    static const char *const all[] = {"drop table if exists asaan_backup", "drop table if exists asaan_files", "create table asaan_backup (version integer)", "insert into asaan_backup values (1)",
                                      "create table asaan_files (name text primary key, data blob)"};
    for (int i = 0; i < 5 && !e.kind; i++) an_db_exec(db, all[i], &e);
    if (!e.kind && an_db_begin(db, &e)) {
      an_saved_files(db, "photos", &e), an_saved_files(db, "sounds", &e);
      if (e.kind) { an_db_error none = {0}; an_db_rollback(db, &none), an_db_error_free(&none); }
      else an_db_commit(db, &e);
    }
  }
  if (!e.kind) return an_db_close(db), true;
  return an_saved_ends(db, &e, "The backup could not be made");
}

// "name" with each " two times
static void an_saved_quote(an_buf *b, const an_str *name) {
  an_put_c(b, "\"");
  for (int64_t i = 0; i < name->len; i++) an_put(b, name->data + i, 1), name->data[i] == '"' ? an_put_c(b, "\"") : (void)0;
  an_put_c(b, "\"");
}

// The rows of one table: all go, and those of the file come. A new field gets its normal value, and `was` finds an old name.
static bool an_saved_table(an_db *db, const an_db_table *t, int *found, an_db_error *e) {
  an_db_rows old = {0};
  an_str *name = an_from_c(t->name);
  bool ok = an_saved_run(db, &old, e, "select name, lower(type) from pragma_table_info(?, 'saved')", (an_db_value[]){an_db_text(name)}, 1);
  if (!ok || !old.count) return an_db_rows_free(&old), an_release(name), ok; // the old version did not have this table
  an_db_value *values = an_db_zeroed(t->count, sizeof *values);
  an_buf clear = {0}, b = {0};
  int count = 0;
  ++*found;
  an_put_c(&clear, "delete from main."), an_saved_quote(&clear, name), an_put(&clear, "", 1);
  an_put_c(&b, "insert into main."), an_saved_quote(&b, name);
  for (int i = 0; i < t->count; i++) an_put_c(&b, i ? ", \"" : " (\""), an_put_c(&b, t->fields[i].name), an_put_c(&b, "\"");
  an_put_c(&b, ") select ");
  for (int i = 0; ok && i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    int64_t from = an_data_find(&old, f->name);
    if (from < 0 && f->was) from = an_data_find(&old, f->was);
    if (from >= 0 && !an_data_same_type(f, &old, from)) ok = an_db_fail(e, AN_DB_BAD_USE, "The field `%s` of the table `%s` has another type now", f->name, t->name);
    bool filled = !f->automatic && !(from >= 0 && f->nullable) && an_data_fill(f, &values[count]);
    an_put_c(&b, i ? ", " : "");
    if (from >= 0) an_put_c(&b, filled ? "coalesce(" : ""), an_saved_quote(&b, old.cells[from * old.columns].s), an_put_c(&b, filled ? ", ?)" : "");
    else an_put_c(&b, filled ? "?" : "null"); // null is refused where the field needs a value
    if (filled) count++;
  }
  an_put_c(&b, " from saved."), an_saved_quote(&b, name);
  ok = ok && an_db_exec(db, clear.data, e);
  an_put(&b, "", 1);
  ok = ok && an_saved_run(db, NULL, e, b.data, values, count);
  for (int i = 0; i < count; i++) an_data_fill_end(&values[i]);
  free(values), free(clear.data), free(b.data);
  an_db_rows_free(&old), an_release(name);
  return ok;
}

static bool an_saved_put_back(void) {
  an_db_error e = {0};
  an_db_rows tables = {0}, files = {0};
  int found = 0;
  an_db *db = an_db_open_as(an_db_main.url, an_db_main.password, true, &e);
  bool ok = db && an_db_exec(db, "attach database '" AN_SAVED_FILE "' as saved", &e) && an_db_exec(db, "pragma foreign_keys = off", &e);
  ok = ok && an_saved_run(db, &tables, &e, "select version from saved.asaan_backup", NULL, 0);
  if (!ok) return an_saved_ends(db, &e, "This file is not a backup of this app");
  an_db_rows_free(&tables);
  ok = an_db_begin(db, &e);
  for (int i = 0; ok && i < an_data_table_count; i++) ok = an_saved_table(db, an_data_all_tables[i], &found, &e);
  if (ok && !found) ok = an_db_fail(&e, AN_DB_BAD_USE, "It has other tables");
  if (ok) ok = an_db_commit(db, &e);
  else if (db->in_transaction) { an_db_error none = {0}; an_db_rollback(db, &none), an_db_error_free(&none); }
  if (ok && an_saved_run(db, &files, &e, "select name from saved.asaan_files", NULL, 0))
    for (int64_t i = 0; i < files.count; i++) {
      char name[101];
      an_db_rows one = {0};
      if (files.cells[i].type != AN_DB_TEXT || !an_saved_name_ok(files.cells[i].s->data, (size_t)files.cells[i].s->len)) continue;
      snprintf(name, sizeof name, "%.*s", (int)files.cells[i].s->len, files.cells[i].s->data);
      FILE *f = fopen(name, "rb");
      if (f) { fclose(f); continue; } // it is still here
#ifdef _WIN32
      CreateDirectoryA("photos", NULL), CreateDirectoryA("sounds", NULL);
#else
      mkdir("photos", 0700), mkdir("sounds", 0700);
#endif
      if (!an_saved_run(db, &one, &e, "select data from saved.asaan_files where name = ?", &files.cells[i], 1)) break;
      f = one.count && one.cells[0].type == AN_DB_BYTES ? fopen(name, "wb") : NULL;
      if (f) fwrite(one.cells[0].s->data, 1, (size_t)one.cells[0].s->len, f), fclose(f);
      an_db_rows_free(&one);
    }
  an_db_rows_free(&files);
  ok = an_saved_ends(db, &e, "The backup could not be put back. Nothing was changed");
  if (ok) __atomic_add_fetch(&an_data_versions[AN_DATA_TABLES], 1, __ATOMIC_SEQ_CST); // `live` lines look again
  return ok;
}

static bool an_saved_busy; // two at once would write into the same file
static void an_saved_over(void *data) { (void)data, an_saved_busy = false; }

static bool an_phone_backup(void) {
  char name[60];
  time_t now = time(NULL);
  if (an_saved_busy) return false;
  an_saved_busy = true;
  an_end *end = an_on_end(an_saved_over, NULL);
  strftime(name, sizeof name, "backup-%Y-%m-%d.db", localtime(&now));
  an_str *text = an_from_c(name);
  bool ok = an_saved_make() && an_saved_give(text);
  an_release(text);
  remove(AN_SAVED_FILE);
  if (end) an_end_done(end, true); else an_saved_busy = false;
  return ok;
}

static bool an_phone_restore(void) {
  if (an_saved_busy) return false;
  an_saved_busy = true;
  an_end *end = an_on_end(an_saved_over, NULL);
  remove(AN_SAVED_FILE);
  bool ok = an_saved_take() && an_saved_put_back();
  remove(AN_SAVED_FILE);
  if (end) an_end_done(end, true); else an_saved_busy = false;
  return ok;
}
#endif

// ---------- app.update("https://example.com/app.json") ----------
// The file has {"version": "1.3", "url": "https://example.com/shop.apk", "text": "Faster lists"}. When that version is higher, the app
// asks once a day. A yes opens the address in the browser. The person installs the new version, the app never does.

static const char *an_update_url, *an_update_version;

static int an_update_order(const char *a, const char *b) { // "1.10" is higher than "1.9"
  while (*a || *b) {
    char *x, *y;
    long long m = strtoll(a, &x, 10), n = strtoll(b, &y, 10);
    if (m != n) return m < n ? -1 : 1;
    if ((*x && *x != '.') || (*y && *y != '.')) return 0;
    a = *x ? x + 1 : x, b = *y ? y + 1 : y;
  }
  return 0;
}

static bool an_update_word(const an_json *all, const char *name, char *to, size_t size) {
  const an_json *v = an_json_find(all, name, (int64_t)strlen(name));
  if (!v || v->kind != AN_JSON_TEXT || v->text->len >= (int64_t)size) return *to = 0, false;
  int n = 0;
  for (int64_t i = 0; i < v->text->len; i++) to[n++] = (unsigned char)v->text->data[i] < 32 ? ' ' : v->text->data[i];
  return to[n] = 0, n > 0;
}

static void an_update_look(void) {
  an_str *text = an_update_get(an_update_url);
  an_json tree;
  an_json_error bad;
  char version[40], url[1000], words[400], asked[60] = "", now[60], title[80];
  bool read = text && an_json_parse(text, NULL, &tree, &bad);
  if (text) an_release(text);
  if (!read) return;
  bool good = an_update_word(&tree, "version", version, sizeof version) && an_update_word(&tree, "url", url, sizeof url);
  an_update_word(&tree, "text", words, sizeof words);
  an_json_free(&tree);
  bool safe = !strncmp(url, "https://", 8) || (!strncmp(an_update_url, "http://", 7) && !strncmp(url, "http://", 7));
  if (!good || !safe || an_update_order(version, an_update_version) <= 0) return;
  snprintf(now, sizeof now, "%s %lld", version, (long long)(time(NULL) / 86400));
  FILE *f = fopen("asaan-update.txt", "rb");
  if (f) fread(asked, 1, sizeof asked - 1, f), fclose(f);
  if (!strcmp(asked, now)) return;
  if ((f = fopen("asaan-update.txt", "wb"))) fputs(now, f), fclose(f);
  snprintf(title, sizeof title, "New version: %s", version);
  an_update_ask(title, words, url);
}

static void an_update_start(void) { an_win_start(NULL, NULL, NULL, false)->phone_job = -1; }
static void an_app_update(const char *url, const char *version) {
  an_update_url = url, an_update_version = version;
  an_app_started = an_update_start, an_app_looks = an_update_look;
}
#endif
