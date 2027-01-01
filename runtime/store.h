// The database of a program: rows and objects, commands made from a class, transactions, and
// making the tables fit the classes. Included by web.h.
#ifndef AN_STORE_H
#define AN_STORE_H
#include "runtime.h"
#include "values.h"
#include "db.h"
#include <time.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Connections ----------
// With tasks (task.h), a command runs on a worker thread, so other visitors go on. A connection does one
// thing at a time: it belongs to one command, or to the task with the open transaction and its children.
// Everything a worker writes is in the seat and not on the stack of the task, which can stop meanwhile.

typedef struct an_database an_database;
#define AN_DATA_TABLES 256
static void (*an_data_told)(int place); // set by servers.h
static void (*an_data_followed)(void);  // set by live.h: something was saved
static int64_t an_data_own_versions[AN_DATA_TABLES + 1], *an_data_versions = an_data_own_versions; // with app.cores(), all copies share them

typedef struct {
  an_db *db;
  an_database *base;
  int depth;  // how many `db.transaction` blocks are open. The inner ones join the first one
  bool busy, starting, writing;
  bool reading; // the open transaction only reads, so it does not hold up others
  bool changed_all;              // the tables that were changed, for `keep`. See an_data_touch
  unsigned char changed[AN_DATA_TABLES];
  void *task; // that opened the transaction
  an_db_rows rows;
  an_db_error error;
} an_data_seat;

#define AN_DATA_SEATS 32 // the most. DB_CONNECTIONS says how many of them are used, and 4 is normal

// One database: `db`, or one that the program made with Database(...). It lives as long as the program.
struct an_database {
  an_head head;     // a value of the program can point to it. It is never freed
  const char *name; // of its variable. NULL: this is `db`
  an_data_seat seats[AN_DATA_SEATS];
  int most;                 // a database in memory has only one connection
  an_str *url, *password;   // to connect again. They do not belong to a request
  an_db_kind kind;
  char host[256], user[256], place[1024]; // for `status`. Never the password
  int port;
  an_database *next;
  int64_t company, used; // see company.h. 0: it is not the database of a company
  an_database *same;     // another company in the same place of the list
  bool ready, opening;
};
static an_database an_db_main = {.head = {.count = -1}, .most = 1};
static an_database *an_data_at = &an_db_main; // the one that is used when nothing else is said. Only another one while the tables of a test are made
#define an_data_seats (an_db_main.seats)
#define an_data (an_data_seats[0].db)
#define an_data_kind (an_db_main.kind)
#define AN_EACH_DATABASE(b) for (an_database *b = &an_db_main; b; b = b->next)

// The connection with the open transaction of this task, or NULL.
static an_data_seat *an_data_open(an_database *b) {
#ifdef AN_TASK_H
  if (an_task_now) {
    for (int i = 0; i < b->most; i++)
      for (an_task *t = an_task_now; t && b->seats[i].depth; t = t->parent) if (b->seats[i].task == t) return &b->seats[i];
    return NULL;
  }
#endif
  return b->seats[0].depth ? &b->seats[0] : NULL;
}

#ifdef AN_TASK_H
// Tasks that wait for a connection, in the order in which they came. A task that is stopped leaves with an_data_wait_end.
typedef struct an_data_waiter {
  struct an_data_waiter *next;
  an_database *base;
  an_task *task;
  bool writes, own; // own: for the connection of its open transaction
} an_data_waiter;
static an_data_waiter *an_data_waiters;

// SQLite lets one connection write at a time.
static bool an_data_is_written(const an_database *b) {
  for (int i = 0; b->kind == AN_DB_SQLITE && i < b->most; i++) if (b->seats[i].writing || (b->seats[i].depth && !b->seats[i].reading)) return true;
  return false;
}

// The first that can go on is woken. It wakes the next one. A writer that must wait for another writer does not hold up those who read.
static void an_data_next(const an_database *b) {
  if (!an_data_waiters) return;
  bool written = an_data_is_written(b), found = false;
  for (an_data_waiter *w = an_data_waiters; w; w = w->next) {
    if (w->base != b || (!w->own && (found || (w->writes && written)))) continue;
    found |= !w->own;
    an_wake(w->task);
  }
}

static void an_data_wait_end(void *data) {
  an_data_waiter *w = data, **link = &an_data_waiters;
  while (*link && *link != w) link = &(*link)->next;
  if (*link) *link = w->next;
  const an_database *b = w->base;
  free(w);
  an_data_next(b);
}
#endif

// ---------- Which tables were changed ----------

// Every table has a number that grows after each change. An answer that was kept with another number is not used any more.
// Two tables can share a number. Then more is thrown away than needed, but never less.
static int an_data_place(const an_database *b, const char *name, size_t len) {
  uint32_t hash = 2166136261u;
  for (const char *p = b->name ? b->name : ""; *p; p++) hash = (hash ^ (unsigned char)*p) * 16777619u;
  for (size_t i = 0; i < len; i++) hash = (hash ^ (unsigned char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] | 32 : name[i])) * 16777619u;
  return (int)((hash ^ hash >> 16) % AN_DATA_TABLES);
}

static const char *an_data_sql_word(const char **at, size_t *len) {
  const char *p = *at;
  while (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r') p++;
  char quote = *p == '"' || *p == '`' ? *p++ : 0;
  const char *start = p;
  while (quote ? *p && *p != quote : an_db_is_letter(*p) || *p == '_' || (*p >= '0' && *p <= '9') || (unsigned char)*p >= 0x80) p++;
  *len = (size_t)(p - start);
  *at = p + (quote && *p);
  return start;
}

// Remembers the table of: insert into x, update x set, delete from x. For everything else: all tables.
static void an_data_touch(an_data_seat *s, const char *sql) {
  size_t len;
  const char *p = sql, *word = an_data_sql_word(&p, &len), *skip = NULL;
  bool update = len == 6 && !_strnicmp(word, "update", 6);
  if (len == 6 && !_strnicmp(word, "insert", 6)) skip = "into";
  if (len == 6 && !_strnicmp(word, "delete", 6)) skip = "from";
  if (skip) {
    word = an_data_sql_word(&p, &len);
    if (len != 4 || _strnicmp(word, skip, 4)) skip = NULL;
  }
  if (skip || update) {
    size_t set;
    word = an_data_sql_word(&p, &len);
    const char *next = p, *after = an_data_sql_word(&next, &set);
    if (len && *p != '.' && (!update || (set == 3 && !_strnicmp(after, "set", 3)))) {
      s->changed[an_data_place(s->base, word, len)] = 1;
      return;
    }
  }
  s->changed_all = true;
}

// After the change is saved, and not before.
static void an_data_tell(an_data_seat *s) {
  bool any = s->changed_all;
  for (int i = 0; an_data_followed && !any && i < AN_DATA_TABLES; i++) any = s->changed[i];
  for (int i = 0; i < AN_DATA_TABLES; i++) if (s->changed[i]) __atomic_add_fetch(&an_data_versions[i], 1, __ATOMIC_SEQ_CST), s->changed[i] = an_data_told ? 2 : 0;
  if (s->changed_all) __atomic_add_fetch(&an_data_versions[AN_DATA_TABLES], 1, __ATOMIC_SEQ_CST);
  for (int i = 0; an_data_told && i < AN_DATA_TABLES; i++) if (s->changed[i]) an_data_told(i), s->changed[i] = 0;
  if (s->changed_all && an_data_told) an_data_told(AN_DATA_TABLES);
  s->changed_all = false;
  if (any && an_data_followed) an_data_followed();
}

static void an_data_connect(void *data) {
  an_data_seat *s = data;
  an_db_close(s->db);
  #ifdef AN_DB_PAGE // `asaan db` never makes a file
  s->db = an_db_open_as(s->base->url, s->base->password, true, &s->error);
#else
  s->db = an_db_open_as(s->base->url, s->base->password, s->base->name != NULL, &s->error);
#endif
}

// The command has ended, or its task was stopped.
static void an_data_leave(void *data) {
  an_data_seat *s = data;
  an_db_rows_free(&s->rows);
  an_db_error_free(&s->error);
  if (s->starting) { // nobody knows if the transaction was opened
    s->starting = false;
    if (s->db) s->db->in_transaction = true, an_db_rollback(s->db, &s->error);
    an_db_error_free(&s->error);
  }
  if (s->writing && !s->depth) an_data_tell(s);
  s->busy = s->writing = false;
#ifdef AN_TASK_H
  if (s->base) an_data_next(s->base);
#endif
}

#ifdef AN_TASK_H
static void an_data_leave_early(void *data) {
  an_data_seat *s = data;
  if (s->depth) s->db->failed = true; // half of the work of an `await all` must not be saved
  an_data_leave(s);
}

static void an_data_remember(void (*run)(void *), void *data) { if (!an_on_end(run, data)) an_stop(0, "The computer is out of memory"); }

// Ends inside a block are gone when the block is left, so the first one found is the right one. data: NULL is any.
static void an_data_forget(void (*run)(void *), const void *data) {
  if (an_task_now) for (an_end *e = an_task_now->ends; e; e = e->next) if (e->run == run && (!data || e->data == data)) { an_end_done(e, false); return; }
}
#endif

// Only commands on a seat go to a worker. The connection is the first part of every kind of `data`.
#ifdef AN_TASK_H
static void an_data_away(void (*run)(void *), void *data) {
  AN_EACH_DATABASE(b) for (int i = 0; i < b->most; i++) if (b->seats[i].busy && (*(an_db **)data == b->seats[i].db || data == &b->seats[i])) { an_off_thread(run, data); return; }
  run(data);
}
#endif

// Waits for a connection. Never NULL, but after a problem `db` can be NULL, with the reason in `error`.
static an_data_seat *an_data_take(an_database *b, bool writes) {
  an_data_seat *s = an_data_open(b);
#ifdef AN_TASK_H
  for (an_data_waiter *me = NULL; an_task_now; s = an_data_open(b)) {
    bool written = an_data_is_written(b), wait = writes && written;
    for (an_data_waiter *w = an_data_waiters; !s && w && w != me; w = w->next) wait |= w->base == b && !w->own && !(w->writes && written); // they were first
    for (int i = 0; !s && !wait && i < b->most; i++) if (!b->seats[i].busy && !b->seats[i].depth) s = &b->seats[i];
    if (s && !s->busy) {
      s->busy = true, s->writing = writes;
      if (me) an_data_forget(an_data_wait_end, me), an_data_wait_end(me);
      break;
    }
    if (!me) {
      me = an_get(sizeof *me);
      *me = (an_data_waiter){.base = b, .task = an_task_now, .writes = writes};
      an_data_remember(an_data_wait_end, me);
      an_data_waiter **last = &an_data_waiters;
      while (*last) last = &(*last)->next;
      *last = me;
    }
    me->own = s != NULL;
    an_park(an_net_ms() + 100, true); // it is woken. The time is only for safety
  }
  if (an_task_now && !an_on_end(an_data_leave_early, s)) s->busy = s->writing = false, an_stop(0, "The computer is out of memory");
#endif
  if (!s) s = &b->seats[0];
  s->base = b;
  s->busy = true;
  s->writing = writes;
  if (!s->depth && s->db && !s->db->lost && s->db->driver->gone && s->db->driver->gone(s->db)) s->db->lost = true;
  if (!s->depth && (!s->db || s->db->lost) && b->url) {
#ifdef AN_TASK_H
    an_owner *owner = an_owner_use(NULL);
    an_db_away(an_data_connect, s); // the memory of this task is not used in here, so it may stop
    an_owner_use(owner);
#else
    an_data_connect(s);
#endif
  }
  return s;
}

static void an_data_give(an_data_seat *s) {
#ifdef AN_TASK_H
  an_data_forget(an_data_leave_early, s);
#endif
  an_data_leave(s);
}

// Can this command change something? When it is not sure: yes.
static bool an_data_writes(const an_query *q) {
  static const char *const reads[] = {"select", "with", "values", "vacuum"}; // db.backup only reads
  const char *p = q->pieces[0]->data, *end = p + q->pieces[0]->len;
  while (p < end && (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r' || *p == '(')) p++;
  for (int i = 0; i < 4; i++) {
    size_t n = strlen(reads[i]), k = 0;
    while (k < n && p + k < end && (p[k] | 32) == reads[i][k]) k++;
    if (k == n) return false;
  }
  return true;
}

// A transaction protects one database. So inside it, nothing else can be changed: that could not be undone.
static const char *(*an_data_holds)(void); // set by ai.h: why nothing can be changed now, as in an action before the person said yes
static bool an_data_own;            // the next command is not of the program, but of the login
static bool an_data_may_change(an_database *b, an_db_error *e) {
  bool own = an_data_own;
  an_data_own = false;
  const char *held = !own && an_data_holds ? an_data_holds() : NULL;
  if (held) return an_db_fail(e, AN_DB_BAD_USE, "%s", held);
  if (b->company) return true; // see an_company_commit
  AN_EACH_DATABASE(other) {
    an_data_seat *open = other == b ? NULL : an_data_open(other);
    if (!open) continue;
    open->db->failed = true;
    return an_db_fail(e, AN_DB_BAD_USE, "`%s` cannot be changed inside `%s.transaction`, because that can only undo changes of `%s`. Do it before or after the block. Reading is fine", b->name ? b->name : "db", other->name ? other->name : "db", other->name ? other->name : "db");
  }
  return true;
}

#ifdef AN_DEV
// Says in `asaan dev` which command is slow. Every command only once.
static int64_t an_data_ping_us(void);
static void an_data_slow(const an_query *q, int64_t us) {
  static uint32_t told[64];
  static int count;
  if (us < 200000) return;
  uint32_t hash = 2166136261u;
  for (int i = 0; i <= q->count; i++) for (int64_t k = 0; k < q->pieces[i]->len; k++) hash = (hash ^ (unsigned char)q->pieces[i]->data[k]) * 16777619u;
  for (int i = 0; i < count && i < 64; i++) if (told[i] == hash) return;
  told[count++ % 64] = hash;
  fprintf(stderr, "Slow: the database needed %lld ms for this command. If the table is big, add `index` to the fields in its condition.\n  ", (long long)(us / 1000));
  for (int i = 0; i <= q->count; i++) fprintf(stderr, "%.*s%s", (int)(q->pieces[i]->len > 2000 ? 2000 : q->pieces[i]->len), q->pieces[i]->data, i < q->count ? "?" : "\n");
}
#endif

// Runs one command on a free connection. `rows` and `changed` may be NULL.
static void (*an_data_seen)(const an_database *b, const an_query *q); // set by static_page.h
static bool an_data_command(an_database *b, const an_query *q, an_db_rows *rows, int64_t max_rows, int64_t *changed, an_db_error *e) {
  if (an_data_seen) an_data_seen(b, q);
  bool writes = an_data_writes(q);
  if (writes && !an_data_may_change(b, e)) return false;
  an_data_own = false;
  an_data_seat *seat = an_data_take(b, writes);
  if (writes) an_data_touch(seat, q->pieces[0]->data);
#ifdef AN_DEV
  int64_t from = an_data_ping_us();
#endif
  an_trace_call trace = {0};
  if (an_trace.begin) an_trace.begin(&trace);
  bool ok = seat->db && an_db_do(seat->db, q, rows ? &seat->rows : NULL, max_rows, changed, NULL, &seat->error);
  if (trace.on) an_trace.queried(&trace, q, (int)b->kind, ok);
#ifdef AN_DEV
  an_data_slow(q, an_data_ping_us() - from);
#endif
  if (ok && rows) *rows = seat->rows, seat->rows = (an_db_rows){0};
  if (!ok) *e = seat->error, seat->error = (an_db_error){0};
  an_data_give(seat);
  return ok;
}

static bool an_data_add(an_database *b, const an_db_table *table, int count, const int *fields, const an_db_value *values, an_db_rows *rows, an_db_error *e) {
  if (!an_data_may_change(b, e)) return false;
  an_data_seat *seat = an_data_take(b, true);
  seat->changed[an_data_place(b, table->name, strlen(table->name))] = 1;
  an_trace_call trace = {0};
  if (an_trace.begin) an_trace.begin(&trace);
  bool ok = seat->db && an_db_insert(seat->db, table, count, fields, values, rows ? &seat->rows : NULL, &seat->error);
  if (trace.on) an_trace.added(&trace, table->name, (int)b->kind, ok);
  if (ok && rows) *rows = seat->rows, seat->rows = (an_db_rows){0};
  if (!ok) *e = seat->error, seat->error = (an_db_error){0};
  an_data_give(seat);
  return ok;
}

static void an_data_fail(const an_database *b, an_db_error *e, int line) {
  const char *kind = e->kind == AN_DB_UNIQUE ? "duplicate" : e->kind == AN_DB_REFERENCE ? "reference" : e->kind == AN_DB_REQUIRED ? "missing"
    : e->kind == AN_DB_REFUSED ? "refused" : e->kind == AN_DB_BUSY ? "busy" : e->kind == AN_DB_LOST ? "noConnection" : "server";
  an_db_buf text = {0};
  if (b->name) an_db_puts(&text, "Database `"), an_db_puts(&text, b->name), an_db_puts(&text, "`: ");
  if (e->message) an_db_put(&text, e->message->data, (size_t)e->message->len); else an_db_puts(&text, "The database did not answer");
  an_fail_as(kind, an_db_finish(&text), line);
  an_db_error_free(e);
}

// ---------- Values ----------

#define AN_DATA_OWN (-2) // the count of a text that is freed with its command
#define AN_DB_LIST ((an_db_type)(AN_DB_BYTES + 1)) // `in {ids}`. an_sql_list writes its items one by one

// The value stays with its owner until the command has finished.
static an_db_value an_sql_value(const an_type *t, const void *place) {
  if (an_is_null(t, place)) return an_db_null();
  place = an_inside(t, place);
  switch (t->kind) {
    case AN_BOOL: return an_db_bool(*(const bool *)place);
    case AN_INT: return an_db_int(*(const int64_t *)place);
    case AN_FLOAT: return an_db_float(*(const double *)place);
    case AN_DECIMAL: return an_db_decimal(*(const an_dec *)place);
    case AN_TIME: return an_db_int(*(const int64_t *)place); // milliseconds, so that every database can compare them
    case AN_TEXT: return an_db_text(*(an_str *const *)place);
    default: an_stop(0, "This kind of value cannot be saved in a database");
  }
}
static an_db_value an_sql_text(an_str *s) { return s ? an_db_text(s) : an_db_null(); }

// A list has its type in front, so that the place in the SQL can be filled when the kind of database is known.
typedef struct { an_str head; const an_type *type; const an_list *list; } an_sql_items;
// Parts of a condition in normal code, which depend on the kind of database. AN_DB_NAMED: the name of a column.
#define AN_DB_NAMED ((an_db_type)(AN_DB_BYTES + 2))
#define AN_DB_WORD ((an_db_type)(AN_DB_BYTES + 3)) // i: its number in an_data_words
#define AN_DB_SAME ((an_db_type)(AN_DB_BYTES + 4)) // = value or <> value, that is also right for null
enum { AN_SQL_FIND, AN_SQL_LENGTH, AN_SQL_LOWER, AN_SQL_UPPER, AN_SQL_DECIMAL };
static const char *const an_data_words[][3] = { // SQLite, MySQL, PostgreSQL
  {"instr", "instr", "strpos"}, {"length", "char_length", "char_length"}, {"an_lower", "lower", "lower"}, {"an_upper", "upper", "upper"}, {" collate an_decimal", "", ""}};
typedef struct { an_db_value value; const char *column; bool other; } an_sql_same; // column: the one before it, when it can be null. other: <>
#define an_sql_list(of, items) ((an_db_value){.type = AN_DB_LIST, .s = (an_str *)&(an_sql_items){{-1, 0}, of, items}})

// Lists, maps, classes and enums are saved as JSON. A choice without data is only its name.
static an_str *an_data_json(const an_type *t, const void *place, int line) {
  if (an_is_null(t, place)) return NULL;
  if (t->kind == AN_ENUM) {
    const an_choice *c = &t->choices[(*(an_enum *const *)place)->choice];
    if (!c->field_count) return an_from_c(c->name);
  }
  return an_value_to_json(t, place, line);
}

// passwordHash is password_hash in the database.
static void an_data_name(const char *name, char *out, size_t room) {
  size_t n = 0;
  for (; *name && n + 2 < room; name++) {
    if (*name >= 'A' && *name <= 'Z') out[n++] = '_', out[n++] = (char)(*name + 32);
    else out[n++] = *name;
  }
  out[n] = 0;
}

static bool an_data_from_json(const an_type *t, void *place, const an_str *text, const char *name, an_db_error *e) {
  for (int i = 0; t->kind == AN_ENUM && i < t->field_count; i++)
    if (!t->choices[i].field_count && an_is_name(text, t->choices[i].name)) return *(void **)place = t->choices[i].only, true;
  if (t->kind == AN_ENUM && (!text->len || text->data[0] != '{')) return an_db_fail(e, AN_DB_BAD_USE, "Column `%s` has a value that is not a choice of `%s`", name, t->name);
  an_value_from_json(t, text, place, 0);
  if (!an_failure) return true;
  an_str *m = an_take_failure();
  an_db_fail(e, AN_DB_BAD_USE, "Column `%s` cannot be read as %s. %.*s", name, t->name, (int)(m->len > 500 ? 500 : m->len), m->data);
  an_release(m);
  return false;
}

static bool an_data_ruled(const an_type *t, const void *place, const char *name, an_db_error *e) {
  char b[160];
  return !t->rules || an_rules_ok(t->rules, t, place, b, sizeof b) || an_db_fail(e, AN_DB_BAD_USE, "Column `%s` %s, because it is `%s`", name, b, t->name);
}

static bool an_data_read(const an_type *t, void *place, const char *name, const an_db_rows *r, int64_t row, int column, an_db_error *e) {
  if (t->maybe && an_db_is_null(r, row, column)) return true; // the memory is already empty
  void *inside = (void *)an_inside(t, place);
  bool ok;
  switch (t->kind) {
    case AN_BOOL: ok = an_db_read_bool(r, row, column, inside, e); break;
    case AN_INT: ok = an_db_read_int(r, row, column, inside, e); break;
    case AN_FLOAT: ok = an_db_read_float(r, row, column, inside, e); break;
    case AN_DECIMAL: ok = an_db_read_decimal(r, row, column, inside, e); break;
    case AN_TIME:
      ok = an_db_read_int(r, row, column, inside, e);
      if (ok && !an_time_ok(*(int64_t *)inside)) ok = an_db_fail(e, AN_DB_BAD_USE, "Column `%s` has a time that is out of range", name);
      break;
    case AN_TEXT:
      if (!an_db_read_text(r, row, column, inside, e)) return false;
      if (an_data_ruled(t, place, name, e)) return true;
      an_release(*(an_str **)inside);
      return *(an_str **)inside = NULL, false;
    default: {
      an_str *text;
      if (!an_db_read_text(r, row, column, &text, e)) return false;
      ok = an_data_from_json(t, place, text, name, e);
      an_release(text);
      return ok;
    }
  }
  if (ok && t->maybe) *(bool *)place = true;
  return ok && an_data_ruled(t, place, name, e);
}

// The columns are found once for all rows. NULL when one is missing.
static int *an_data_columns(const an_type *t, const an_db_rows *r, const an_db_view *view, bool by_sql, an_db_error *e) {
  char name[256];
  int *columns = an_db_zeroed(t->field_count, sizeof *columns);
  for (int i = 0; i < t->field_count; i++) {
    an_data_name(t->fields[i].name, name, sizeof name);
    const an_db_related *other = NULL;
    for (int k = 0; view && k < view->count; k++) if (view->related[k].field == i) other = &view->related[k];
    columns[i] = other && (other->kind != AN_DB_COUNT || !by_sql) ? -1 : an_db_column(r, name);
    if (columns[i] >= 0 || other) continue; // -1: it is read later
    an_db_fail(e, AN_DB_BAD_USE, "The result has no column `%s`, but %s needs it. Add it to the `select`", name, t->name);
    free(columns);
    return NULL;
  }
  return columns;
}

static void *an_data_object(const an_type *t, const an_db_rows *r, int64_t row, const int *columns, an_db_error *e) {
  char *object = an_new(t, an_object_size(t));
  for (int i = 0; i < t->field_count; i++)
    if (columns[i] >= 0 && !an_data_read(t->fields[i].type, object + t->fields[i].offset, t->fields[i].name, r, row, columns[i], e)) {
      an_drop(object);
      return NULL;
    }
  return object;
}

// ---------- Building commands ----------

typedef struct {
  an_db_buf text;      // after the last value
  an_str **pieces;
  an_db_value *values;
  int count, room;
  an_database *base; // NULL: an_data_at
  int64_t keep;      // minutes. 0: ask the database every time
  const char *const *tables; // that the answer is made of. The last one is NULL
  int line;
} an_data_sql;
static an_database *an_data_base(const an_data_sql *s) { return s->base ? s->base : an_data_at; }

static void an_data_put(an_data_sql *s, const char *text) { an_db_puts(&s->text, text); }
static void an_data_put_name(an_data_sql *s, const char *name) { an_db_put_name(&s->text, an_data_base(s)->kind, name); }

static void an_data_put_value(an_data_sql *s, an_db_value v) {
  if (s->count == s->room) {
    s->room = s->room ? s->room * 2 : 8;
    s->pieces = realloc(s->pieces, (size_t)(s->room + 1) * sizeof *s->pieces);
    s->values = realloc(s->values, (size_t)s->room * sizeof *s->values);
    if (!s->pieces || !s->values) an_stop(0, "The computer is out of memory");
  }
  s->pieces[s->count] = an_db_finish(&s->text);
  s->values[s->count++] = v;
}

static void an_data_put_list(an_data_sql *s, const an_sql_items *items) {
  static const char *const types[] = {[AN_BOOL] = "boolean", [AN_INT] = "bigint", [AN_FLOAT] = "double precision", [AN_DECIMAL] = "numeric", [AN_TIME] = "bigint", [AN_TEXT] = "text"};
  const an_list *l = items->list;
  const an_type *t = items->type->item;
  an_db_kind kind = an_data_base(s)->kind;
  if (!l || !l->len) { // SQL has no empty list. This one is right for `in` and for `not in`
    an_data_put(s, kind == AN_DB_MYSQL ? "(select null from dual where 1 = 0)" : kind == AN_DB_SQLITE ? "(select null where 1 = 0)" : "(select null::");
    if (kind == AN_DB_POSTGRES) an_data_put(s, t->kind <= AN_TEXT ? types[t->kind] : "text"), an_data_put(s, " where false)");
    return;
  }
  an_data_put(s, "(");
  for (int64_t i = 0; i < l->len; i++) {
    const void *place = l->data + (size_t)i * t->size;
    if (i) an_data_put(s, ",");
    if (t->kind == AN_ENUM) {
      const char *name = t->choices[(*(an_enum *const *)place)->choice].name;
      an_str *own = an_db_own(name, (int64_t)strlen(name));
      own->count = AN_DATA_OWN;
      an_data_put_value(s, an_db_text(own));
    } else an_data_put_value(s, an_sql_value(t, place));
  }
  an_data_put(s, ")");
}

static void an_data_put_query(an_data_sql *s, const an_query *q) {
  for (int i = 0; i <= q->count; i++) {
    an_db_put(&s->text, q->pieces[i]->data, (size_t)q->pieces[i]->len);
    if (i == q->count) break;
    const an_db_value *v = &q->values[i];
    if (v->type == AN_DB_LIST) an_data_put_list(s, (const an_sql_items *)v->s);
    else if (v->type == AN_DB_NAMED) an_data_put_name(s, (const char *)v->s);
    else if (v->type == AN_DB_WORD) an_data_put(s, an_data_words[v->i][an_data_base(s)->kind]);
    else if (v->type == AN_DB_SAME) {
      const an_sql_same *same = (const an_sql_same *)v->s;
      if (same->value.type == AN_DB_NULL) an_data_put(s, same->other ? " is not null" : " is null");
      else an_data_put(s, same->other ? " <> " : " = "), an_data_put_value(s, same->value);
      if (same->value.type != AN_DB_NULL && same->other && same->column) an_data_put(s, " or "), an_data_put_name(s, same->column), an_data_put(s, " is null");
    } else an_data_put_value(s, *v);
  }
}

static void an_data_end_sql(an_data_sql *s) {
  for (int i = 0; i <= s->count; i++) an_release(s->pieces[i]);
  for (int i = 0; i < s->count; i++) if (an_db_has_text(&s->values[i]) && s->values[i].s->count == AN_DATA_OWN) an_db_disown(s->values[i].s);
  free(s->pieces);
  free(s->values);
  *s = (an_data_sql){0};
}
static void an_data_forget_sql(an_data_sql *s) { // it is not used after all
  if (!s->room) s->pieces = an_db_zeroed(1, sizeof *s->pieces);
  s->pieces[s->count] = an_db_finish(&s->text);
  an_data_end_sql(s);
}

// Set by cache.h, when the program uses `keep`.
static bool (*an_data_kept)(an_data_sql *s, const an_query *q, an_db_rows *rows, int64_t max_rows, an_db_error *e);

// Runs the command, and frees what it was made of. After an error there are no rows to free.
static bool an_data_go(an_data_sql *s, an_db_rows *rows, int64_t max_rows, int64_t *changed, an_db_error *e) {
  if (!s->room) s->pieces = an_db_zeroed(1, sizeof *s->pieces);
  s->pieces[s->count] = an_db_finish(&s->text);
  an_query q = {s->count, s->pieces, s->values, 0};
  bool ok = s->keep && rows && an_data_kept && !an_data_open(an_data_base(s)) ? an_data_kept(s, &q, rows, max_rows, e) : an_data_command(an_data_base(s), &q, rows, max_rows, changed, e);
  an_data_end_sql(s);
  return ok;
}

// search, filter and after
typedef struct {
  char kind; // 's', 'f' or 'a'
  an_db_value value; // null, an empty word and an empty list mean: leave it out
  const char *column;
  int count;
  const char *const *columns; // of a search
  bool down;
} an_data_extra;

// Which rows. Everything that is given must be true.
typedef struct {
  const an_query *where; // a condition, or NULL
  bool by_id;
  int64_t id;
  const char *owner; // the column with the owner, when only the rows of `user` may be used
  int64_t user;
  bool own; // `user` is given, also for the rows inside the rows
  const char *link; // ali.orders(): only rows with this value in this column
  an_db_value link_value;
  const an_db_view *nested;
  int extra_count;
  const an_data_extra *extras;
  int64_t keep;
  const char *const *tables;
} an_data_which;

// Gives false when it is left out.
static bool an_data_put_extra(an_data_sql *s, const an_data_extra *x, const char *next) {
  const an_db_value *v = &x->value;
  if (v->type == AN_DB_NULL) return false;
  if (v->type == AN_DB_LIST) {
    const an_sql_items *items = (const an_sql_items *)v->s;
    if (!items->list || !items->list->len) return false;
    an_data_put(s, next), an_data_put_name(s, x->column), an_data_put(s, " in "), an_data_put_list(s, items);
    return true;
  }
  if (x->kind != 's') {
    an_data_put(s, next), an_data_put_name(s, x->column), an_data_put(s, x->kind == 'f' ? " = " : x->kind == '>' ? " >= " : x->kind == '<' ? " <= " : x->down ? " < " : " > "), an_data_put_value(s, *v);
    return true;
  }
  bool word = false;
  for (int64_t i = 0; i < v->s->len && !word; i++) word = (unsigned char)v->s->data[i] > ' ';
  if (!word) return false;
  int kind = an_data_base(s)->kind;
  an_data_put(s, next);
  for (int i = 0; i < x->count; i++) {
    an_data_put(s, i ? " or " : "("), an_data_put(s, an_data_words[AN_SQL_FIND][kind]), an_data_put(s, "("), an_data_put(s, an_data_words[AN_SQL_LOWER][kind]), an_data_put(s, "(");
    an_data_put_name(s, x->columns[i]);
    an_data_put(s, "), "), an_data_put(s, an_data_words[AN_SQL_LOWER][kind]), an_data_put(s, "("), an_data_put_value(s, *v), an_data_put(s, ")) > 0");
  }
  an_data_put(s, ")");
  return true;
}

static void an_data_put_where(an_data_sql *s, const an_db_table *t, const an_data_which *w) {
  const char *next = " where ";
  s->keep = w->keep, s->tables = w->tables;
  if (w->where) {
    an_data_put(s, " where (");
    an_data_put_query(s, w->where);
    an_data_put(s, "\n)"); // a new line, because the condition can end with a comment
    next = " and ";
  }
  for (int i = 0; w->by_id && i < t->count; i++) {
    if (!t->fields[i].automatic) continue;
    an_data_put(s, next);
    an_data_put_name(s, t->fields[i].name);
    an_data_put(s, " = ");
    an_data_put_value(s, an_db_int(w->id));
    next = " and ";
  }
  for (int i = 0; i < w->extra_count; i++) if (an_data_put_extra(s, &w->extras[i], next)) next = " and ";
  if (w->link) {
    an_data_put(s, next);
    if (w->link_value.type == AN_DB_NULL) an_data_put(s, "1 = 0"); // it points to nothing
    else an_data_put_name(s, w->link), an_data_put(s, " = "), an_data_put_value(s, w->link_value);
    next = " and ";
  }
  if (!w->owner) return;
  an_data_put(s, next);
  an_data_put_name(s, w->owner);
  an_data_put(s, " = ");
  an_data_put_value(s, an_db_int(w->user));
}

// ---------- What the program calls ----------

// sort: chosen by the visitor, so only a name from the list `can` is used. A `-` in front turns the order around.
typedef struct {
  const an_str *sort;
  int count;
  const char *const *can, *const *columns;
  const char *id; // makes the order complete, so that pages do not overlap. NULL: not known
  bool paged, limited, many; // many: a page can have up to 10,000 rows, for the CSV of a `dataTable`
  int64_t page, size, take;
  const an_db_view *nested;
} an_data_view;

// sort: "-ordersCount"
static bool an_data_put_count(an_data_sql *s, const an_db_view *v, const char *column) {
  char name[256];
  for (int i = 0; v && i < v->count; i++) {
    const an_db_related *r = &v->related[i];
    if (r->kind != AN_DB_COUNT) continue;
    an_data_name(r->name, name, sizeof name);
    if (strcmp(name, column)) continue;
    an_data_put(s, "(select count(*) from "), an_data_put_name(s, r->table->name), an_data_put(s, " r1 where r1."), an_data_put_name(s, r->table->fields[r->key].name);
    an_data_put(s, " = "), an_data_put_name(s, v->table->name), an_data_put(s, "."), an_data_put_name(s, v->table->fields[v->id].name), an_data_put(s, ")");
    return true;
  }
  return false;
}

static void an_data_put_view(an_data_sql *s, const an_data_view *v) {
  if (v->count) {
    const char *name = v->sort ? v->sort->data : "";
    int64_t len = v->sort ? v->sort->len : 0;
    bool down = len && *name == '-';
    int use = 0, found = -1;
    if (down) name++, len--;
    for (int i = 0; i < v->count; i++) if ((int64_t)strlen(v->can[i]) == len && !memcmp(v->can[i], name, (size_t)len)) found = i;
    if (found >= 0) use = found; else down = false;
    an_data_put(s, "\norder by ");
    if (!an_data_put_count(s, v->nested, v->columns[use])) an_data_put_name(s, v->columns[use]);
    if (down) an_data_put(s, " desc");
    if (v->id && strcmp(v->id, v->columns[use])) an_data_put(s, ", "), an_data_put_name(s, v->id);
  }
  if (v->paged) {
    int64_t size = v->size < 1 ? 1 : v->size > (v->many ? 10000 : 1000) ? (v->many ? 10000 : 1000) : v->size, page = v->page < 1 ? 1 : v->page > INT32_MAX ? INT32_MAX : v->page;
    an_data_put(s, "\nlimit ");
    an_data_put_value(s, an_db_int(size));
    an_data_put(s, " offset ");
    an_data_put_value(s, an_db_int((page - 1) * size));
  }
  if (v->limited) an_data_put(s, "\nlimit "), an_data_put_value(s, an_db_int(v->take < 0 ? 0 : v->take));
}

static bool an_data_try_begin(an_database *b, an_db_error *e);
static bool an_data_try_commit(an_database *b, an_db_error *e);
static void an_data_begin(an_database *b, int line);
static void an_data_commit(an_database *b, int line);
static void an_data_undo(an_database *b);
static void an_data_undo_seat(void *data);
#include "store_nested.h"

// `q` is NULL for all rows of the table, and `view` when there is no sorting or paging.
static an_list *an_data_all(an_database *b, const an_type *list, const an_db_table *t, const an_query *q, const an_data_which *w, const an_data_view *view, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  if (q) an_data_put_query(&s, q);
  else an_data_put(&s, "select * from "), an_data_put_name(&s, t->name), an_data_put_where(&s, t, w);
  if (view) an_data_put_view(&s, view);
  const an_db_view *nested = w ? w->nested : NULL;
  bool opened = nested && an_data_snapshot(b, &e);
  if (e.kind || !an_data_go(&s, &rows, AN_DB_MAX_ROWS, NULL, &e)) {
    if (opened) an_data_undo(b);
    return an_data_fail(b, &e, line), NULL;
  }
  an_list *l = NULL;
  int *columns = an_data_columns(list->item, &rows, nested, q != NULL, &e);
  if (columns) l = an_new_list(list, rows.count);
  for (int64_t i = 0; l && i < rows.count; i++) {
    void *object = an_data_object(list->item, &rows, i, columns, &e);
    if (object) ((void **)l->data)[l->len++] = object;
    else an_drop(l), l = NULL;
  }
  free(columns);
  an_db_rows_free(&rows);
  if (l && nested && !an_data_nest(b, list->item, nested, (void **)l->data, l->len, w, &e)) an_drop(l), l = NULL;
  if (opened) an_data_undo(b);
  if (!l) an_data_fail(b, &e, line);
  return l;
}

static void *an_data_one(an_database *b, const an_type *object, const an_db_table *t, const an_query *q, const an_data_which *w, const an_data_view *view, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  void *result = NULL;
  if (q) an_data_put_query(&s, q);
  else an_data_put(&s, "select * from "), an_data_put_name(&s, t->name), an_data_put_where(&s, t, w);
  if (view) an_data_put_view(&s, view);
  const an_db_view *nested = w ? w->nested : NULL;
  bool opened = nested && an_data_snapshot(b, &e);
  if (e.kind || !an_data_go(&s, &rows, 1, NULL, &e)) {
    if (opened) an_data_undo(b);
    return an_data_fail(b, &e, line), NULL;
  }
  int *columns = rows.count ? an_data_columns(object, &rows, nested, q != NULL, &e) : NULL;
  if (columns) result = an_data_object(object, &rows, 0, columns, &e);
  if (result && nested && !an_data_nest(b, object, nested, &result, 1, w, &e)) an_drop(result), result = NULL;
  if (opened) an_data_undo(b);
  if (rows.count && !result) an_data_fail(b, &e, line);
  free(columns);
  an_db_rows_free(&rows);
  return result;
}

static an_str *an_server_db_kind(int line) { (void)line; return an_from_c(an_db_names[an_data_kind]); }

static an_str *an_data_kind_of(const an_database *b) { return an_from_c(an_db_names[b->kind]); }

// Asks the database itself, so it also shows if the database answers.
static an_str *an_data_version(an_database *b, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  an_data_put(&s, b->kind == AN_DB_SQLITE ? "select sqlite_version()" : b->kind == AN_DB_MYSQL ? "select version()" : "select split_part(current_setting('server_version'), ' ', 1)");
  if (!an_data_go(&s, &rows, 1, NULL, &e)) return an_data_fail(b, &e, line), NULL;
  const an_str *found = rows.count && (rows.cells[0].type == AN_DB_TEXT || rows.cells[0].type == AN_DB_BYTES) ? rows.cells[0].s : NULL;
  an_str *text = found ? an_db_copy(found->data, found->len) : an_from_c("");
  an_db_rows_free(&rows);
  return text;
}

// Everything about the connection. It never fails: the reason is in `error`.
typedef struct { bool works; an_str *error, *version; int64_t ping, connections; } an_data_state;
static int64_t an_data_ping_us(void) { // in microseconds. Not clock_gettime: on Windows that needs a DLL of gcc
#ifdef AN_TASK_H
  return an_net_us();
#else
  return (int64_t)GetTickCount64() * 1000;
#endif
}
static an_data_state an_data_status(an_database *b, int line) {
  an_data_state r = {0};
  int64_t from = an_data_ping_us();
  r.version = an_data_version(b, line);
  int64_t took = an_data_ping_us() - from;
  if (an_failure) {
    r.error = an_take_failure();
    r.version = an_from_c("");
  } else r.works = true, r.error = an_from_c("");
  r.ping = r.works ? took / 1000 : 0;
  for (int i = 0; i < b->most; i++) r.connections += b->seats[i].db && !b->seats[i].db->lost;
  return r;
}

static void an_data_run(an_database *b, const an_query *q, int line) {
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  an_data_put_query(&s, q);
  if (!an_data_go(&s, NULL, 0, NULL, &e)) an_data_fail(b, &e, line);
}

// The time in UTC: 2026-12-23T14:30:00.000Z, or milliseconds since 1970 in a `time` or an `int`. As text it also sorts by time.
#ifdef _WIN32
void __stdcall an_data_clock(uint64_t *) __asm__("GetSystemTimeAsFileTime");
#else
static void an_data_clock(uint64_t *ticks) {
  FILETIME t;
  GetSystemTimeAsFileTime(&t);
  *ticks = (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime;
}
#endif
static an_db_value an_data_now(an_db_type type) {
  uint64_t ticks;
  an_data_clock(&ticks);
  int64_t ms = (int64_t)(ticks / 10000) - 11644473600000;
#ifdef AN_FAKES
  if (an_fake_ms) ms = an_fake_ms;
#endif
  if (type == AN_DB_INT) return an_db_int(ms);
  time_t seconds = (time_t)(ms / 1000);
  struct tm *t = gmtime(&seconds);
  char b[64];
  snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec, (int)(ms % 1000));
  return an_db_text(an_from_c(b));
}

#ifdef AN_WEB_H // for mistakes of a visitor, see server_rows.h
static bool an_web_row_fits(const an_db_table *t, int count, const int *fields, const an_db_value *values, int line);
static bool an_web_row_used(const an_db_table *t, int count, const int *fields, const an_db_error *e, int line);
#else
#define an_web_row_fits(table, count, fields, values, line) true
#define an_web_row_used(table, count, fields, e, line) false
#endif

// company limit maxInvoices: fails when the company would have more than its number. `adding`: rows that are not saved yet.
static bool an_data_limit(an_database *b, const an_db_table *t, int64_t company, int64_t adding, int line) {
  const an_db_limit *l = t->limit;
  an_db_rows most = {0}, now = {0};
  an_db_error e = {0};
  an_db_value c = an_db_int(company);
  if (!l) return true;
  // The lock on the company makes others wait who add a row at the same moment. In SQLite, only one can write at all.
  if (!an_data_do_in(&an_db_main, &most, NULL, &e, an_db_main.kind == AN_DB_SQLITE ? "select %n from %n where %n = {}" : "select %n from %n where %n = {} for update", l->most, l->companies, l->id, &c)) return an_data_fail(&an_db_main, &e, line), false;
  bool none = !most.count || most.cells[0].type == AN_DB_NULL; // null is no limit
  int64_t limit = none ? 0 : most.cells[0].i;
  an_db_rows_free(&most);
  if (none) return true;
  if (!an_data_do_in(b, &now, NULL, &e, "select count(*) from %n where %n = {}", t->name, t->fields[l->field].name, &c)) return an_data_fail(b, &e, line), false;
  bool full = now.cells[0].i + adding > limit;
  an_db_rows_free(&now);
  if (!full) return true;
  char text[120];
  snprintf(text, sizeof text, "Your company has reached its limit of %lld", (long long)limit);
  an_fail(an_from_c(text), true, line);
  an_failure_about = "limit";
  an_data_seat *open = an_data_open(b);
  if (open) open->db->failed = true;
  return false;
}

static void *an_data_insert_now(an_database *b, const an_type *object, const an_db_table *table, int count, const int *fields, const an_db_value *values, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  if (!an_web_row_fits(table, count, fields, values, line)) {
    an_data_seat *open = an_data_open(b);
    if (open) open->db->failed = true;
    return NULL;
  }
  int all[AN_DB_MAX_FIELDS], n = 0;
  an_db_value given[AN_DB_MAX_FIELDS];
  for (; n < count; n++) all[n] = fields[n], given[n] = values[n];
  for (int i = 0; i < table->count && n < AN_DB_MAX_FIELDS; i++) {
    bool has = !table->fields[i].now;
    for (int k = 0; !has && k < count; k++) has = fields[k] == i;
    if (!has) all[n] = i, given[n++] = an_data_now(table->fields[i].type);
  }
  void *result = NULL;
  if (an_past_add(b, table, n, all, given, &rows, &e)) {
    int *columns = an_data_columns(object, &rows, NULL, false, &e);
    if (columns) result = an_data_object(object, &rows, 0, columns, &e);
    free(columns);
    an_db_rows_free(&rows);
  }
  while (n-- > count) if (an_db_has_text(&given[n])) an_release(given[n].s);
  if (!result && an_web_row_used(table, count, fields, &e, line)) an_db_error_free(&e);
  else if (!result) an_data_fail(b, &e, line);
  return result;
}

// A table with a limit: the transaction begins before the rows are counted. For a company with an own database on a server, the
// lock is in `db`, so that one begins first.
static bool an_data_limit_begin(an_database *b, int line) {
  bool two = b != &an_db_main && an_db_main.kind != AN_DB_SQLITE;
  if (two) an_data_begin(&an_db_main, line);
  if (an_failure) return false;
  an_data_begin(b, line);
  if (an_failure && two) an_data_undo(&an_db_main);
  return !an_failure;
}
static void an_data_limit_end(an_database *b, bool ok, int line) {
  bool two = b != &an_db_main && an_db_main.kind != AN_DB_SQLITE;
  if (ok) an_data_commit(b, line); else an_data_undo(b);
  if (two && ok && !an_failure) an_data_commit(&an_db_main, line); else if (two) an_data_undo(&an_db_main);
}

static void *an_data_insert(an_database *b, const an_type *object, const an_db_table *table, int count, const int *fields, const an_db_value *values, int line) {
  int at = 0;
  while (table->limit && at < count && fields[at] != table->limit->field) at++;
  if (!table->limit || at == count) return an_data_insert_now(b, object, table, count, fields, values, line);
  if (!an_data_limit_begin(b, line)) return NULL;
  void *row = an_data_limit(b, table, values[at].i, 1, line) ? an_data_insert_now(b, object, table, count, fields, values, line) : NULL;
  an_data_limit_end(b, row != NULL, line);
  if (an_failure && row) an_drop(row), row = NULL;
  return row;
}

// Gives how many rows were changed.
static int64_t an_data_change_rows(an_database *b, const an_db_table *t, const an_data_which *w, bool plus, int count, const int *fields, const an_db_value *values, int line) {
  an_db_error e = {0};
  an_db_rows old = {0};
  an_data_sql s = {.base = b};
  int64_t changed = 0;
  for (int i = 0; i < count; i++)
    if (plus && values[i].type == AN_DB_NULL ? !an_db_fail(&e, AN_DB_REQUIRED, "Field `%s` needs a number", t->fields[fields[i]].name) : !an_db_check_field(&t->fields[fields[i]], &values[i], &e)) {
      an_data_seat *open = an_data_open(b);
      if (open) open->db->failed = true;
      return an_data_fail(b, &e, line), 0;
    }
  if (t->history) {
    if (!an_data_try_begin(b, &e)) return an_data_fail(b, &e, line), 0;
    if (!an_past_before(b, t, w, &old, &e)) return an_data_undo(b), an_data_fail(b, &e, line), 0;
  }
  an_data_put(&s, "update ");
  an_data_put_name(&s, t->name);
  for (int i = 0; i < count; i++) {
    an_data_put(&s, i ? ", " : " set ");
    const an_db_field *f = &t->fields[fields[i]];
    an_data_put_name(&s, f->name);
    an_data_put(&s, " = ");
    bool own = plus && b->kind == AN_DB_SQLITE && f->type == AN_DB_DECIMAL; // SQLite would add up decimals as floats
    if (plus) an_data_put(&s, own ? "decimal_add(coalesce(" : "coalesce("), an_data_put_name(&s, f->name), an_data_put(&s, own ? ", 0), " : ", 0) + ");
    an_data_put_value(&s, values[i]);
    if (own) an_data_put(&s, ")");
  }
  an_db_value now[AN_DB_MAX_FIELDS];
  int more = 0;
  for (int i = 0; i < t->count; i++) { // the time of the last change
    bool has = !t->fields[i].changed;
    for (int k = 0; !has && k < count; k++) has = fields[k] == i;
    if (has) continue;
    now[more] = an_data_now(t->fields[i].type);
    an_data_put(&s, ", "), an_data_put_name(&s, t->fields[i].name), an_data_put(&s, " = "), an_data_put_value(&s, now[more++]);
  }
  an_data_put_where(&s, t, w);
  bool ok = an_data_go(&s, NULL, 0, &changed, &e);
  if (t->history) {
    ok = ok && an_past_after(b, t, &old, changed, &e);
    if (ok) ok = an_data_try_commit(b, &e); else an_data_undo(b);
    an_db_rows_free(&old);
  }
  if (!ok) an_data_fail(b, &e, line);
  while (more) if (an_db_has_text(&now[--more])) an_release(now[more].s);
  return changed;
}
static int64_t an_data_update(an_database *b, const an_db_table *t, const an_data_which *w, int count, const int *fields, const an_db_value *values, int line) { return an_data_change_rows(b, t, w, false, count, fields, values, line); }

// db.save<Product>(by: "code", ...): changes the row with this value, or adds it. `given`: false for a normal value of the class.
static void *an_data_save(an_database *b, const an_type *object, const an_db_table *t, const an_data_which *w, int by_count, const int *by, int count, const int *fields, const bool *given, const an_db_value *values, int line) {
  an_data_extra same[AN_DB_MAX_FIELDS];
  int places[AN_DB_MAX_FIELDS], n = 0;
  an_db_value news[AN_DB_MAX_FIELDS];
  for (int i = 0; i < by_count; i++) {
    same[i] = (an_data_extra){.kind = 'f', .column = t->fields[by[i]].name};
    for (int k = 0; k < count; k++) if (fields[k] == by[i]) same[i].value = values[k];
    if (same[i].value.type != AN_DB_NULL) continue;
    an_db_error e = {0};
    an_db_fail(&e, AN_DB_REQUIRED, "`db.save` needs a value for `%s`, not `null`", t->fields[by[i]].name);
    return an_data_fail(b, &e, line), NULL;
  }
  for (int i = 0; i < count; i++) {
    bool key = !given[i];
    for (int k = 0; k < by_count; k++) key |= by[k] == fields[i];
    if (!key) places[n] = fields[i], news[n++] = values[i];
  }
  an_data_which which = *w;
  which.extra_count = by_count, which.extras = same;
  for (int round = 0;; round++) {
    void *row = an_data_one(b, object, t, NULL, &which, NULL, line);
    if (an_failure || (row && !n)) return row;
    if (row) {
      an_drop(row);
      an_data_update(b, t, &which, n, places, news, line);
      if (!an_failure) row = an_data_one(b, object, t, NULL, &which, NULL, line);
      if (an_failure || row || round > 2) return an_failure ? NULL : row;
      continue; // somebody deleted it just now
    }
    row = an_data_insert(b, object, t, count, fields, values, line);
    if (row || round > 2 || !an_failure || strcmp(an_failure_about, "duplicate") || an_data_open(b)) return row;
    an_release(an_take_failure()); // somebody added it just now
  }
}

// db.insertAll(list): all of them, or none. The database chooses the ids.
static void an_data_insert_all(an_database *b, const an_db_table *t, const an_list *list, const an_data_which *w, int line) {
  const an_type *object = list->head.type->item;
  int columns = t->count - 1, part = columns > 0 ? 2000 / columns : 500;
  if (part > 500) part = 500;
  if (t->history || an_row_is_watched(t)) part = 1; // each row needs its own id
  if (part < 1) part = 1;
  if (!list->len) return;
  if (t->limit) an_data_limit_begin(b, line); else an_data_begin(b, line);
  if (an_failure) return;
  an_db_error e = {0};
  an_str **texts = an_db_zeroed((int64_t)part * t->count, sizeof *texts);
  bool ok = true;
  for (int64_t at = 0; ok && at < list->len; at += part) {
    an_data_sql s = {.base = b};
    int text_count = 0;
    an_data_put(&s, "insert into ");
    an_data_put_name(&s, t->name);
    an_data_put(&s, " (");
    for (int i = 0, k = 0; i < t->count; i++) if (!t->fields[i].automatic || !columns) an_data_put(&s, k++ ? ", " : ""), an_data_put_name(&s, t->fields[i].name);
    an_data_put(&s, ") values ");
    for (int64_t r = at; r < list->len && r < at + part; r++) {
      const char *row = ((char *const *)list->data)[r];
      an_data_put(&s, r > at ? ", (" : "(");
      for (int i = 0, k = 0; i < t->count; i++) {
        const an_db_field *f = &t->fields[i];
        if (f->automatic && columns) continue;
        an_data_put(&s, k++ ? "," : "");
        if (f->automatic) { an_data_put(&s, b->kind == AN_DB_SQLITE ? "null" : "default"); continue; }
        const an_type *type = object->fields[i].type;
        const void *place = row + object->fields[i].offset;
        const an_type *inside = type;
        an_db_value v = {0};
        if (inside->kind <= AN_TEXT || inside->kind == AN_TIME) v = an_sql_value(type, place);
        else {
          an_str *json = an_data_json(type, place, line);
          if (json) texts[text_count++] = json;
          v = an_sql_text(json);
        }
        if (w->own && w->owner && !strcmp(w->owner, f->name)) v = an_db_int(w->user);
        if (f->now && (v.type == AN_DB_NULL || (v.type == AN_DB_INT && !v.i) || (v.type == AN_DB_TEXT && !v.s->len))) {
          v = an_data_now(f->type);
          if (v.type == AN_DB_TEXT) texts[text_count++] = v.s;
        }
        if (ok) ok = an_db_check_field(f, &v, &e);
        an_data_put_value(&s, v);
      }
      an_data_put(&s, ")");
    }
    if (ok) ok = an_data_go(&s, NULL, 0, NULL, &e) && ((!t->history && !an_row_is_watched(t)) || an_past_added_last(b, t, &e));
    else an_data_forget_sql(&s);
    while (text_count) an_release(texts[--text_count]);
  }
  free(texts);
  int64_t looked = 0;
  for (int64_t r = 0; ok && t->limit && r < list->len; r++) { // all rows are there now, but not kept yet
    int64_t company = w->own ? w->user : *(const int64_t *)(const void *)(((char *const *)list->data)[r] + object->fields[t->limit->field].offset);
    if (company == looked) continue;
    if (!an_data_limit(b, t, looked = company, 0, line)) { an_data_limit_end(b, false, line); return; }
  }
  if (ok) {
    if (t->limit) an_data_limit_end(b, true, line); else an_data_commit(b, line);
    if (!an_failure && an_row_is_watched(t)) an_row_over();
    return;
  }
  if (t->limit) an_data_limit_end(b, false, line); else an_data_undo(b);
  an_data_fail(b, &e, line);
}

static int64_t an_data_delete(an_database *b, const an_db_table *t, const an_data_which *w, int line) {
  an_db_error e = {0};
  int64_t changed = 0;
  if (t->child_count || t->trash || t->history) { // first the rows that point here. All of it, or nothing
    an_data_begin(b, line);
    if (an_failure) return 0;
    if (an_data_remove(b, t, w, false, &changed, &e)) return an_data_commit(b, line), changed;
    an_data_undo(b);
    return an_data_fail(b, &e, line), 0;
  }
  an_data_sql s = {.base = b};
  an_data_put(&s, "delete from ");
  an_data_put_name(&s, t->name);
  an_data_put_where(&s, t, w);
  if (!an_data_go(&s, NULL, 0, &changed, &e)) an_data_fail(b, &e, line);
  return changed;
}

// db.count, and db.sum with the position of a field. `out` starts as 0, which is also the answer without rows.
static void an_data_total(an_database *b, const an_db_table *t, int field, const an_data_which *w, void *out, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  an_db_type type = field < 0 ? AN_DB_INT : t->fields[field].type;
  if (field < 0) an_data_put(&s, "select count(*) from ");
  else {
    // SQLite would add up decimals as floats.
    an_data_put(&s, type == AN_DB_DECIMAL && b->kind == AN_DB_SQLITE ? "select decimal_sum(" : "select sum(");
    an_data_put_name(&s, t->fields[field].name);
    an_data_put(&s, ") from ");
  }
  an_data_put_name(&s, t->name);
  an_data_put_where(&s, t, w);
  if (!an_data_go(&s, &rows, 1, NULL, &e)) return an_data_fail(b, &e, line);
  bool ok = an_db_is_null(&rows, 0, 0) || (type == AN_DB_INT ? an_db_read_int(&rows, 0, 0, out, &e)
    : type == AN_DB_FLOAT ? an_db_read_float(&rows, 0, 0, out, &e) : an_db_read_decimal(&rows, 0, 0, out, &e));
  an_db_rows_free(&rows);
  if (!ok) an_data_fail(b, &e, line);
}

static bool an_data_exists(an_database *b, const an_db_table *t, const an_data_which *w, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  an_data_put(&s, "select 1 from ");
  an_data_put_name(&s, t->name);
  an_data_put_where(&s, t, w);
  an_data_put(&s, "\nlimit 1");
  if (!an_data_go(&s, &rows, 1, NULL, &e)) return an_data_fail(b, &e, line), false;
  bool found = rows.count > 0;
  an_db_rows_free(&rows);
  return found;
}

// db.average ('a'), db.min ('i') and db.max ('x') of a field. Gives false when there are no rows with a value.
static bool an_data_pick(an_database *b, const an_db_table *t, int field, char what, const an_data_which *w, void *out, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  an_db_type type = t->fields[field].type;
  bool average = what == 'a';
  // SQLite would add up decimals as floats. `min` and `max` use the order of the column, so they are right.
  an_data_put(&s, average ? (type == AN_DB_DECIMAL && b->kind == AN_DB_SQLITE ? "select decimal_sum(" : "select sum(") : what == 'i' ? "select min(" : "select max(");
  an_data_put_name(&s, t->fields[field].name);
  an_data_put(&s, average ? "), count(" : ")");
  if (average) an_data_put_name(&s, t->fields[field].name), an_data_put(&s, ")");
  an_data_put(&s, " from ");
  an_data_put_name(&s, t->name);
  an_data_put_where(&s, t, w);
  if (!an_data_go(&s, &rows, 1, NULL, &e)) return an_data_fail(b, &e, line), false;
  bool has = !an_db_is_null(&rows, 0, 0), ok = true;
  int64_t count = 1, whole = 0;
  if (has && average) ok = an_db_read_int(&rows, 0, 1, &count, &e);
  if (has && ok) ok = type == AN_DB_INT ? an_db_read_int(&rows, 0, 0, average ? &whole : out, &e) : type == AN_DB_FLOAT ? an_db_read_float(&rows, 0, 0, out, &e) : an_db_read_decimal(&rows, 0, 0, out, &e);
  an_db_rows_free(&rows);
  if (!ok) return an_data_fail(b, &e, line), false;
  if (!has || !average) return has;
  if (type == AN_DB_INT) *(double *)out = (double)whole / (double)count;
  else if (type == AN_DB_FLOAT) *(double *)out /= (double)count;
  else *(an_dec *)out = an_divide_dec(*(an_dec *)out, (an_dec)count * AN_ONE, line);
  return true;
}

// ---------- Transactions ----------

static void an_data_undo_seat(void *data) {
  an_data_seat *s = data;
  if (!s->depth) return;
  if (--s->depth) { s->db->failed = true; return; }
  s->busy = s->writing = true;
  s->reading = s->changed_all = false;
  memset(s->changed, 0, sizeof s->changed); // undone
  s->task = NULL;
  an_db_rollback(s->db, &s->error);
  an_data_leave(s);
}

static bool an_data_try_begin(an_database *b, an_db_error *e) {
  if (!an_data_may_change(b, e)) return false;
  an_data_seat *s = an_data_take(b, true);
  bool ok = s->db != NULL;
  if (ok && s->depth) ok = an_db_ready(s->db, &s->error);
  else if (ok) {
    s->starting = true; // only for a task that stops right here
    ok = an_db_begin(s->db, &s->error);
    s->starting = false;
  }
  if (!ok) *e = s->error, s->error = (an_db_error){0};
#ifdef AN_TASK_H
  if (ok && !s->depth) s->task = an_task_now;
#endif
  s->depth += ok;
  an_data_give(s);
#ifdef AN_TASK_H
  if (ok && an_task_now) an_data_remember(an_data_undo_seat, s);
#endif
  return ok;
}
static void an_data_begin(an_database *b, int line) {
  an_db_error e = {0};
  if (!an_data_try_begin(b, &e)) an_data_fail(b, &e, line);
}

static bool an_data_try_commit(an_database *b, an_db_error *e) {
  an_data_seat *s = an_data_take(b, true);
  bool ok = s->depth > 1 ? an_db_ready(s->db, &s->error) : an_db_commit(s->db, &s->error);
  if (!ok) *e = s->error, s->error = (an_db_error){0};
  an_data_give(s);
#ifdef AN_TASK_H
  an_data_forget(an_data_undo_seat, s);
#endif
  if (!--s->depth) s->task = NULL, an_data_tell(s);
#ifdef AN_TASK_H
  an_data_next(b);
#endif
  return ok;
}
static void an_data_commit(an_database *b, int line) {
  an_db_error e = {0};
  if (!an_data_try_commit(b, &e)) an_data_fail(b, &e, line);
}

// An inner block that fails also stops the outer one from being saved, even when the program handles the error.
static void an_data_undo(an_database *b) {
  an_data_seat *s = an_data_open(b);
  if (!s) return;
#ifdef AN_TASK_H
  an_data_forget(an_data_undo_seat, s);
#endif
  an_data_undo_seat(s);
}

// ---------- A copy of the database ----------

#ifdef AN_STD_H
// Safe while the program works. An existing file is never overwritten.
static void an_data_backup(an_database *b, const an_str *path, int line) {
  an_db_error e = {0};
  an_std_error wrong = {0};
  if (!an_path_ok(path, &wrong)) { an_std_failed(&wrong, line); return; }
  if (b->kind != AN_DB_SQLITE) an_db_fail(&e, AN_DB_BAD_USE, "`db.backup` is only for SQLite. For %s, use the program %s", an_db_names[b->kind], b->kind == AN_DB_MYSQL ? "mysqldump" : "pg_dump");
  else if (an_data_open(b)) an_db_fail(&e, AN_DB_BAD_USE, "`db.backup` cannot be used inside `db.transaction`");
  else if (an_std_exists(path)) an_db_fail(&e, AN_DB_BAD_USE, "The file for the backup already exists. Choose another name");
  else {
    an_data_sql s = {.base = b};
    an_data_put(&s, "vacuum into ");
    an_data_put_value(&s, an_db_text((an_str *)path));
    an_data_go(&s, NULL, 0, NULL, &e);
  }
  if (e.kind) an_data_fail(b, &e, line);
}
#endif

// ---------- Making the tables fit the program ----------

typedef struct { const char *name; void (*run)(void); } an_data_change; // change "2026-12 split names" { ... }

static void an_data_end(void) {
  an_database *next;
  for (an_database *b = &an_db_main; b; b = next) {
    for (int i = 0; i < AN_DATA_SEATS; i++) an_db_close(b->seats[i].db), b->seats[i] = (an_data_seat){0}; // this also undoes open transactions
    an_db_disown(b->url), an_db_disown(b->password);
    b->url = b->password = NULL;
    b->most = 1;
    next = b->next;
    b->next = NULL;
    if (b->company) free(b);
  }
}

static _Noreturn void an_data_stop(an_db_error *e) {
  char b[1200];
  snprintf(b, sizeof b, "%.*s", e->message ? (int)(e->message->len > 1100 ? 1100 : e->message->len) : 0, e->message ? e->message->data : "");
  an_data_end();
  an_stop(0, b);
}

// A command with names in it: %n is replaced by the next name in quotes, %t by plain text, and {} by the next value.
static bool an_data_do_in(an_database *b, an_db_rows *rows, int64_t *changed, an_db_error *e, const char *sql, ...) {
  an_data_sql s = {.base = b};
  va_list args;
  va_start(args, sql);
  for (; *sql; sql++) {
    if (*sql == '%' && sql[1] == 'n') an_data_put_name(&s, va_arg(args, const char *)), sql++;
    else if (*sql == '%' && sql[1] == 't') an_data_put(&s, va_arg(args, const char *)), sql++;
    else if (*sql == '{' && sql[1] == '}') an_data_put_value(&s, *va_arg(args, const an_db_value *)), sql++;
    else an_db_put(&s.text, sql, 1);
  }
  va_end(args);
  return an_data_go(&s, rows, 100000, changed, e);
}
#define an_data_do(...) an_data_do_in(NULL, __VA_ARGS__) // in an_data_at

static bool an_data_is(const an_db_rows *r, int64_t row, int column, const char *text) {
  const an_db_value *v = &r->cells[row * r->columns + column];
  return v->type == AN_DB_TEXT && (size_t)v->s->len == strlen(text) && !memcmp(v->s->data, text, strlen(text));
}

static int64_t an_data_find(const an_db_rows *r, const char *name) {
  for (int64_t i = 0; i < r->count; i++) if (an_data_is(r, i, 0, name)) return i;
  return -1;
}

// The columns that the database has now: name, type, and 1 when it cannot be null. No rows: there is no such table.
static bool an_data_look(const char *table, an_db_rows *r, an_db_error *e) {
  static const char *const looks[] = {
    "select name, lower(type), \"notnull\" from pragma_table_info({})",
    "select column_name as name, data_type as kind, is_nullable = 'NO' as needed from information_schema.columns where table_schema = database() and table_name = {} order by ordinal_position",
    "select column_name::text, data_type::text, is_nullable = 'NO' from information_schema.columns where table_schema = current_schema() and table_name = {} order by ordinal_position",
  };
  an_str *name = an_from_c(table);
  an_db_value v = an_db_text(name);
  bool ok = an_data_do(r, NULL, e, looks[an_data_at->kind], &v);
  an_release(name);
  return ok;
}

static bool an_data_same_type(const an_db_field *f, const an_db_rows *r, int64_t row) {
  static const char *const types[3][7] = {
    {"", "integer", "integer", "real", "text", "text", "blob"},
    {"", "tinyint", "bigint", "double", "decimal", "longtext", "longblob"},
    {"", "boolean", "bigint", "double precision", "numeric", "text", "bytea"},
  };
  if (an_data_is(r, row, 1, types[an_data_at->kind][f->type])) return true;
  return an_data_at->kind == AN_DB_MYSQL && f->type >= AN_DB_TEXT && an_data_is(r, row, 1, f->type == AN_DB_TEXT ? "varchar" : "varbinary");
}

static bool an_data_make(const an_db_table *t, an_db_error *e) {
  an_str *sql = an_db_table_sql(an_data_at->kind, t, e);
  if (!sql) return false;
  an_query q = {0, &sql, NULL, 0};
  bool ok = an_db_run(an_data_at->seats[0].db, &q, NULL, e);
  an_release(sql);
  return ok;
}

// The value for old rows in a new column. False when there is none.
static bool an_data_fill(const an_db_field *f, an_db_value *v) {
  if (f->fallback) *v = f->fallback();
  else if (f->now) *v = an_data_now(f->type);
  else *v = an_db_null();
  return v->type != AN_DB_NULL || f->nullable;
}
static void an_data_fill_end(an_db_value *v) { if (an_db_has_text(v)) an_release(v->s); }

// Compares a table with the class. Finds what is dangerous before anything is changed.
// from[i]: the old column for field i, or -1 when it is new.
static bool an_data_compare(const an_db_table *t, const an_db_rows *old, int64_t *from, an_db_error *e) {
  bool *used = an_db_zeroed(old->count, sizeof *used), ok = true, any = false;
  an_db_rows first = {0};
  for (int i = 0; ok && i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    from[i] = an_data_find(old, f->name);
    if (from[i] < 0 && f->was) from[i] = an_data_find(old, f->was);
    if (from[i] >= 0) {
      used[from[i]] = true;
      if (!an_data_same_type(f, old, from[i]))
        ok = an_db_fail(e, AN_DB_BAD_USE, "The field for column `%s` of table `%s` has another type now, and nothing was changed. Give the field its old type back, or make a field with a new name and copy the values with a `change` step", f->name, t->name);
      continue;
    }
    an_db_value v;
    bool filled = an_data_fill(f, &v);
    an_data_fill_end(&v);
    if (filled) continue;
    if (!any) ok = any = an_data_do(&first, NULL, e, "select 1 from %n limit 1", t->name);
    if (ok && first.count) ok = an_db_fail(e, AN_DB_BAD_USE, "Table `%s` has rows, but they have no value for the new column `%s`. Give the field a default value in the class, or write `?` after its type. If it is an old column with a new name, write `was OLD_NAME` after it in the table", t->name, f->name);
  }
  an_db_rows_free(&first);
  for (int64_t k = 0; ok && k < old->count; k++) {
    const an_str *name = old->cells[k * old->columns].s;
    for (int i = 0; !used[k] && i < t->removed_count; i++) used[k] = an_data_is(old, k, 0, t->removed[i]);
    if (!used[k]) ok = an_db_fail(e, AN_DB_BAD_USE, "Table `%s` has the column `%.*s`, but the class has no such field. Nothing was deleted. If it has a new name, write `was %.*s` after the new field in the table. To delete it with all its values, write in the table: %.*s: removed",
      t->name, (int)name->len, name->data, (int)name->len, name->data, (int)name->len, name->data);
  }
  free(used);
  return ok;
}

// The part of `create table` after the name. A table that Asaan did not make has another form.
static const char *an_data_body(const an_str *sql, int64_t *len) {
  const char *p = memchr(sql->data, '(', (size_t)sql->len);
  *len = p ? sql->data + sql->len - p : 0;
  return p;
}

// SQLite can hardly change a table. So this makes a new one, copies every row, and puts it in the old place.
// The rules of the new table are checked while copying, so rows are never lost or cut off.
static bool an_data_rebuild(const an_db_table *t, const int64_t *from, const an_db_rows *old, an_db_error *e) {
  an_db_table made = *t;
  an_db_rows extra = {0}, last = {0};
  an_data_sql s = {0};
  an_str *name = an_from_c(t->name);
  an_db_value v = an_db_text(name), *fills = an_db_zeroed(t->count, sizeof *fills);
  made.name = "asaan_new";
  bool ok = an_data_do(&extra, NULL, e, "select sql from sqlite_master where tbl_name = {} and type in ('index', 'trigger') and sql is not null and name not like 'an\\_%' escape '\\'", &v)
    && an_data_do(&last, NULL, e, "select seq from sqlite_sequence where name = {}", &v)
    && an_data_make(&made, e);
  if (ok) {
    an_data_put(&s, "insert into asaan_new (");
    for (int i = 0; i < t->count; i++) an_data_put(&s, i ? ", " : ""), an_data_put_name(&s, t->fields[i].name);
    an_data_put(&s, ") select ");
    for (int i = 0; i < t->count; i++) {
      bool filled = !t->fields[i].automatic && an_data_fill(&t->fields[i], &fills[i]) && fills[i].type != AN_DB_NULL && !t->fields[i].nullable;
      if (i) an_data_put(&s, ", ");
      if (from[i] < 0 && !filled) { // a new one that may be empty still gets its default value
        an_data_put_value(&s, fills[i]);
        continue;
      }
      if (filled) an_data_put(&s, from[i] < 0 ? "" : "coalesce(");
      if (from[i] >= 0) {
        an_str *column = old->cells[from[i] * old->columns].s;
        char b[64];
        snprintf(b, sizeof b, "%.*s", (int)column->len, column->data);
        an_data_put_name(&s, b);
      }
      if (filled) an_data_put(&s, from[i] < 0 ? "" : ", "), an_data_put_value(&s, fills[i]), an_data_put(&s, from[i] < 0 ? "" : ")");
    }
    an_data_put(&s, " from ");
    an_data_put_name(&s, t->name);
    ok = an_data_go(&s, NULL, 0, NULL, e);
    if (!ok) {
      an_str *why = an_db_own(e->message->data, e->message->len);
      an_db_fail(e, AN_DB_REFUSED, "The rows of table `%s` do not fit the new rules of its class, so nothing was changed. %.*s", t->name, (int)why->len, why->data);
      an_db_disown(why);
    }
  }
  ok = ok && an_data_do(NULL, NULL, e, "drop table %n", t->name) && an_data_do(NULL, NULL, e, "alter table asaan_new rename to %n", t->name);
  // Ids of deleted rows are not used again.
  if (ok && last.count) ok = an_data_do(NULL, NULL, e, "delete from sqlite_sequence where name = {}", &v) && an_data_do(NULL, NULL, e, "insert into sqlite_sequence (name, seq) values ({}, {})", &v, &last.cells[0]);
  for (int64_t i = 0; ok && i < extra.count; i++) {
    an_str *sql = extra.cells[i].s;
    an_query q = {0, &sql, NULL, 0};
    ok = an_db_run(an_data_at->seats[0].db, &q, NULL, e);
  }
  for (int i = 0; i < t->count; i++) an_data_fill_end(&fills[i]);
  free(fills);
  an_db_rows_free(&extra);
  an_db_rows_free(&last);
  an_release(name);
  return ok;
}

static bool an_data_fit_sqlite(const an_db_table *t, const an_db_rows *old, int64_t *from, an_db_error *e) {
  an_db_rows now = {0};
  an_str *name = an_from_c(t->name), *want = an_db_table_sql(AN_DB_SQLITE, t, e);
  an_db_value v = an_db_text(name);
  bool ok = want && an_data_do(&now, NULL, e, "select sql from sqlite_master where type = 'table' and name = {}", &v);
  if (ok && now.count) {
    int64_t a_len, b_len;
    const char *a = an_data_body(now.cells[0].s, &a_len), *b = an_data_body(want, &b_len);
    bool same = a_len == b_len && !memcmp(a, b, (size_t)a_len), ours = a_len > 5 && !memcmp(a, "(\n  \"", 5);
    // `string` and `decimal` have the same type in SQLite, apart from how they are compared.
    for (int i = 0; ours && !same && ok && i < t->count; i++) {
      if (t->fields[i].type != AN_DB_DECIMAL || from[i] < 0) continue;
      an_db_buf column = {0};
      an_str *c = old->cells[from[i] * old->columns].s, *text = an_db_copy(now.cells[0].s->data, now.cells[0].s->len + 1);
      text->data[text->len - 1] = 0;
      an_db_puts(&column, "\"");
      an_db_put(&column, c->data, (size_t)c->len);
      an_db_puts(&column, "\" text collate an_decimal");
      an_str *find = an_db_finish(&column);
      if (!strstr(text->data, find->data)) ok = an_db_fail(e, AN_DB_BAD_USE, "The field for column `%s` of table `%s` was a `string` before, and nothing was changed. Make a field with a new name, and copy the values with a `change` step", t->fields[i].name, t->name);
      an_release(find);
      an_release(text);
    }
    if (ok && !same && ours) ok = an_data_rebuild(t, from, old, e);
    else if (ok && !same)
      for (int i = 0; ok && i < t->count; i++)
        if (from[i] < 0) ok = an_db_fail(e, AN_DB_BAD_USE, "Table `%s` has no column `%s`, and it was not made by Asaan. Add the column yourself", t->name, t->fields[i].name);
  }
  if (want) an_release(want);
  an_release(name);
  an_db_rows_free(&now);
  return ok;
}

// MySQL and PostgreSQL: changes column by column. The rules of old columns are in an_data_fit_rules.
static bool an_data_fit_server(const an_db_table *t, const an_db_rows *old, const int64_t *from, an_db_error *e) {
  bool ok = true, my = an_data_at->kind == AN_DB_MYSQL;
  for (int i = 0; ok && i < t->removed_count; i++)
    if (an_data_find(old, t->removed[i]) >= 0) ok = an_data_do(NULL, NULL, e, "alter table %n drop column %n", t->name, t->removed[i]);
  for (int i = 0; ok && i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    if (from[i] >= 0 && !an_data_is(old, from[i], 0, f->name)) ok = an_data_do(NULL, NULL, e, "alter table %n rename column %n to %n", t->name, f->was, f->name);
    const an_db_value *needed = from[i] >= 0 ? &old->cells[from[i] * old->columns + 2] : NULL;
    bool was_needed = needed && (needed->type == AN_DB_BOOL ? needed->b : needed->type == AN_DB_INT && needed->i);
    if (!ok || f->automatic || (needed && was_needed == !f->nullable)) continue;
    an_db_field loose = *f;
    loose.nullable = true;
    loose.unique = f->unique && !needed; // an old column already has it
    an_db_field strict = loose;
    strict.nullable = f->nullable;
    strict.unique = false;
    an_db_buf a = {0}, b = {0};
    an_db_put_column(&a, an_data_at->kind, &loose);
    an_db_put_column(&b, an_data_at->kind, &strict);
    an_str *add = an_db_finish(&a), *set = an_db_finish(&b);
    if (!needed) ok = an_data_do(NULL, NULL, e, "alter table %n add column %t", t->name, add->data);
    an_db_value v;
    an_data_fill(f, &v);
    if (ok && v.type != AN_DB_NULL && (!needed || !f->nullable)) ok = an_data_do(NULL, NULL, e, "update %n set %n = {} where %n is null", t->name, f->name, &v, f->name);
    an_data_fill_end(&v);
    if (ok && my && (needed || !f->nullable)) ok = an_data_do(NULL, NULL, e, "alter table %n modify column %t", t->name, set->data);
    else if (ok && !my && (needed || !f->nullable)) ok = an_data_do(NULL, NULL, e, f->nullable ? "alter table %n alter column %n drop not null" : "alter table %n alter column %n set not null", t->name, f->name);
    if (ok && !needed && f->references) ok = an_data_do(NULL, NULL, e, "alter table %n add foreign key (%n) references %n (%n)", t->name, f->name, f->references, f->references_field ? f->references_field : "id");
    an_release(add);
    an_release(set);
  }
  return ok;
}

// A rule that a column has now on the server: 'u' unique, 'f' references, 'l' the length of a varchar,
// 'c' a check of the length, 'k' the same as a part of the column (MariaDB), which goes when the column is written again.
typedef struct { char name[200], column[200], other[200], kind; int64_t number; } an_data_rule;

static void an_data_rule_text(char out[200], const an_db_value *v) {
  if (v->type == AN_DB_TEXT) snprintf(out, 200, "%.*s", (int)(v->s->len < 199 ? v->s->len : 199), v->s->data);
  else *out = 0;
}

static bool an_data_find_rules(const char *table, an_data_rule **rules, int *count, an_db_error *e) {
  static const char *const postgres[] = {
    "select c.conname::text, c.contype::text, a.attname::text, coalesce(r.relname::text, ''), pg_get_constraintdef(c.oid)::text from pg_constraint c"
    " join pg_attribute a on a.attrelid = c.conrelid and a.attnum = c.conkey[1] left join pg_class r on r.oid = c.confrelid"
    " join pg_class o on o.oid = c.conrelid join pg_namespace n on n.oid = o.relnamespace"
    " where n.nspname = current_schema() and o.relname = {} and cardinality(c.conkey) = 1 and c.contype in ('u', 'f', 'c')", NULL};
  static const char *const mysql[] = {
    "select index_name, 'u', min(column_name), '', '' from information_schema.statistics where table_schema = database() and table_name = {} and non_unique = 0 and index_name <> 'PRIMARY' group by index_name having count(*) = 1",
    "select constraint_name, 'f', column_name, referenced_table_name, '' from information_schema.key_column_usage where table_schema = database() and table_name = {} and referenced_table_name is not null",
    "select column_name, 'l', column_name, '', concat('<= ', character_maximum_length) from information_schema.columns where table_schema = database() and table_name = {} and data_type = 'varchar'",
    "select c.constraint_name, 'c', '', '', c.check_clause from information_schema.check_constraints c join information_schema.table_constraints t on t.constraint_schema = c.constraint_schema and t.constraint_name = c.constraint_name"
    " where c.constraint_schema = database() and t.table_name = {} and t.constraint_type = 'CHECK'", NULL};
  static const char *const maria[] = {
    "select index_name, 'u', min(column_name), '', '' from information_schema.statistics where table_schema = database() and table_name = {} and non_unique = 0 and index_name <> 'PRIMARY' group by index_name having count(*) = 1",
    "select constraint_name, 'f', column_name, referenced_table_name, '' from information_schema.key_column_usage where table_schema = database() and table_name = {} and referenced_table_name is not null",
    "select column_name, 'l', column_name, '', concat('<= ', character_maximum_length) from information_schema.columns where table_schema = database() and table_name = {} and data_type = 'varchar'",
    "select constraint_name, 'k', '', '', check_clause from information_schema.check_constraints where constraint_schema = database() and table_name = {}", NULL};
  const char *const *looks = an_data_at->kind == AN_DB_MYSQL ? mysql : postgres;
  if (looks == mysql) {
    an_db_rows is_maria;
    if (!an_data_do(&is_maria, NULL, e, "select 1 from information_schema.schemata where version() like '%MariaDB%' limit 1")) return *rules = NULL, *count = 0, false;
    if (is_maria.count) looks = maria;
    an_db_rows_free(&is_maria);
  }
  an_str *name = an_from_c(table);
  an_db_value v = an_db_text(name);
  bool ok = true;
  *rules = NULL, *count = 0;
  for (int k = 0; ok && looks[k]; k++) {
    an_db_rows r;
    if (!(ok = an_data_do(&r, NULL, e, looks[k], &v))) break;
    *rules = an_grow(*rules, (size_t)(*count + r.count + 1), sizeof **rules);
    for (int64_t i = 0; i < r.count; i++) {
      const an_db_value *cell = &r.cells[i * r.columns];
      an_data_rule *x = &(*rules)[*count];
      char kind[200], text[200];
      an_data_rule_text(x->name, &cell[0]), an_data_rule_text(kind, &cell[1]), an_data_rule_text(x->column, &cell[2]);
      an_data_rule_text(x->other, &cell[3]), an_data_rule_text(text, &cell[4]);
      x->kind = *kind;
      const char *most = strstr(text, "<= ");
      x->number = most ? strtoll(most + 3, NULL, 10) : 0;
      if (x->kind == 'c' || x->kind == 'k') { // only our own form: char_length(name) <= 5
        const char *from = strstr(text, "char_length(");
        if (!from || !x->number) continue;
        if (!*x->column && (from[12] == '`' || from[12] == '"')) snprintf(x->column, sizeof x->column, "%.*s", (int)strcspn(from + 13, "`\""), from + 13); // MariaDB writes "name"
      }
      (*count)++;
    }
    an_db_rows_free(&r);
  }
  an_release(name);
  return ok;
}

// Did Asaan or the server choose this name? A rule with a name of its own was made by somebody else, and stays.
static bool an_data_plain_name(const an_db_table *t, const an_db_field *f, const char *name) {
  size_t n = strlen(t->name);
  if (!strncmp(name, t->name, n) && name[n] == '_') return true; // notes_text_key, notes_ibfk_1, notes_chk_1
  return !strcmp(name, f->name) || (f->was && !strcmp(name, f->was));
}

// Old columns get the `unique`, `references` and `max` that their class has now. `loose`: only a `max` that is gone, after its index is gone.
static bool an_data_fit_rules(const an_db_table *t, const int64_t *from, bool loose, an_db_error *e) {
  bool my = an_data_at->kind == AN_DB_MYSQL, ok;
  an_data_rule *rules;
  int count;
  ok = an_data_find_rules(t->name, &rules, &count, e);
  for (int i = 0; ok && i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    if (from[i] < 0 || f->automatic) continue;
    bool unique = false, linked = false, sized = false, other_size = false;
    for (int k = 0; ok && k < count; k++) {
      an_data_rule *x = &rules[k];
      if (strcmp(x->column, f->name)) continue;
      bool ours = an_data_plain_name(t, f, x->name);
      if (x->kind == 'u') {
        if (f->unique) unique = true;
        else if (!loose && ours) ok = an_data_do(NULL, NULL, e, my ? "alter table %n drop index %n" : "alter table %n drop constraint %n", t->name, x->name);
      } else if (x->kind == 'f') {
        if (f->references && !strcmp(x->other, f->references)) linked = true;
        else if (!loose && ours) ok = an_data_do(NULL, NULL, e, my ? "alter table %n drop foreign key %n" : "alter table %n drop constraint %n", t->name, x->name);
      } else if (f->type == AN_DB_TEXT) {
        if (f->max && x->number == f->max) sized = true;
        else if (loose == !f->max) {
          other_size = true;
          if (x->kind == 'c' && ours) ok = an_data_do(NULL, NULL, e, "alter table %n drop constraint %n", t->name, x->name);
        }
      }
    }
    if (ok && f->type == AN_DB_TEXT && (loose ? other_size && !f->max : f->max && !sized)) {
      if (my) {
        an_db_field plain = *f;
        plain.unique = false;
        an_db_buf b = {0};
        an_db_put_column(&b, AN_DB_MYSQL, &plain);
        an_str *column = an_db_finish(&b);
        ok = an_data_do(NULL, NULL, e, "alter table %n modify column %t", t->name, column->data);
        an_release(column);
      } else if (f->max) {
        char most[32];
        snprintf(most, sizeof most, "%d", (int)f->max);
        ok = an_data_do(NULL, NULL, e, "alter table %n add check (char_length(%n) <= %t)", t->name, f->name, most);
      }
      if (!ok && e->kind == AN_DB_REFUSED) an_db_fail(e, AN_DB_REFUSED, "The rows of table `%s` do not fit the new rules of its class, so nothing was changed. A text in `%s` is longer than %d characters", t->name, f->name, (int)f->max);
    }
    if (loose) continue;
    if (ok && f->unique && !unique) {
      ok = an_data_do(NULL, NULL, e, "alter table %n add unique (%n)", t->name, f->name);
      if (!ok && e->kind == AN_DB_UNIQUE) an_db_fail(e, AN_DB_UNIQUE, "Table `%s` already has rows with the same values, so `unique` cannot be added. Nothing was changed. Remove or change those rows first", t->name);
    }
    if (ok && f->references && !linked) {
      ok = an_data_do(NULL, NULL, e, "alter table %n add foreign key (%n) references %n (%n)", t->name, f->name, f->references, f->references_field ? f->references_field : "id");
      if (!ok && e->kind == AN_DB_REFERENCE) an_db_fail(e, AN_DB_REFERENCE, "Some rows of table `%s` point to missing rows, so nothing was changed. Look at the column `%s`", t->name, f->name);
    }
  }
  free(rules);
  return ok;
}

// an_index_notes_user_id. A long name is cut, and gets a number so that it stays different.
static void an_data_index_name(const an_db_table *t, bool unique, int count, const int *fields, char out[64]) {
  char b[4000];
  unsigned hash = 5381;
  int n = snprintf(b, sizeof b, "an_%s_%s", unique ? "unique" : "index", t->name);
  for (int i = 0; i < count && n < (int)sizeof b - 70; i++) n += snprintf(b + n, sizeof b - (size_t)n, "_%s", t->fields[fields[i]].name);
  for (const char *p = b; *p; p++) hash = hash * 33 + (unsigned char)*p;
  if (n > 63) n = 54, snprintf(b + n, 10, "_%08x", hash);
  for (int cut = 54; !an_db_utf8(b, (int64_t)strlen(b)) && cut > 40;) snprintf(b + --cut, 10, "_%08x", hash); // not in the middle of a letter
  memcpy(out, b, 63);
  out[63] = 0;
  if (strlen(b) < 63) strcpy(out, b);
}

static bool an_data_fit_indexes(const an_db_table *t, an_db_error *e) {
  static const char *const looks[] = {
    "select name from sqlite_master where type = 'index' and tbl_name = {}",
    "select distinct index_name as name from information_schema.statistics where table_schema = database() and table_name = {}",
    "select indexname::text from pg_indexes where schemaname = current_schema() and tablename = {}",
  };
  an_db_rows old;
  an_str *table = an_from_c(t->name);
  an_db_value v = an_db_text(table);
  bool ok = an_data_do(&old, NULL, e, looks[an_data_at->kind], &v);
  an_release(table);
  if (!ok) return false;
  bool *keep = an_db_zeroed(old.count, sizeof *keep);
  for (int i = 0; ok && i < t->count + t->index_count; i++) {
    const an_db_field *f = i < t->count ? &t->fields[i] : NULL;
    an_db_index one = {false, 1, &i}, x = f ? one : t->indexes[i - t->count];
    char name[64];
    // MySQL makes its own index for `references`, and `unique` already has one.
    if (f && (f->unique || f->automatic || !(f->index || (f->references && an_data_at->kind != AN_DB_MYSQL)))) continue;
    an_data_index_name(t, x.unique, x.count, x.fields, name);
    int64_t at = an_data_find(&old, name);
    if (at >= 0) { keep[at] = true; continue; }
    an_data_sql s = {0};
    an_data_put(&s, x.unique ? "create unique index " : "create index ");
    an_data_put_name(&s, name);
    an_data_put(&s, " on ");
    an_data_put_name(&s, t->name);
    for (int k = 0; k < x.count; k++) an_data_put(&s, k ? ", " : " ("), an_data_put_name(&s, t->fields[x.fields[k]].name);
    an_data_put(&s, ")");
    ok = an_data_go(&s, NULL, 0, NULL, e);
    if (!ok && e->kind == AN_DB_UNIQUE) an_db_fail(e, AN_DB_UNIQUE, "Table `%s` already has rows with the same values, so `unique` cannot be added. Nothing was changed. Remove or change those rows first", t->name);
  }
  for (int64_t i = 0; ok && i < old.count; i++) {
    const an_str *n = old.cells[i].s;
    if (keep[i] || n->len > 63 || !(an_db_starts(n, "an_index_") || an_db_starts(n, "an_unique_"))) continue;
    char name[64];
    snprintf(name, sizeof name, "%.*s", (int)n->len, n->data);
    ok = an_data_at->kind == AN_DB_MYSQL ? an_data_do(NULL, NULL, e, "drop index %n on %n", name, t->name) : an_data_do(NULL, NULL, e, "drop index %n", name);
  }
  free(keep);
  an_db_rows_free(&old);
  return ok;
}

static bool an_data_fit(const an_db_table *t, an_db_error *e) {
  an_db_rows old;
  int id;
  if (!an_db_check_table(t, &id, e) || !an_data_look(t->name, &old, e)) return false;
  bool ok, lite = an_data_at->kind == AN_DB_SQLITE;
  int64_t *from = an_db_zeroed(t->count, sizeof *from);
  if (!old.count) ok = an_data_make(t, e);
  else ok = an_data_compare(t, &old, from, e) && (lite ? an_data_fit_sqlite(t, &old, from, e) : an_data_fit_server(t, &old, from, e) && an_data_fit_rules(t, from, false, e));
  ok = ok && an_data_fit_indexes(t, e) && (lite || !old.count || an_data_fit_rules(t, from, true, e));
  free(from);
  an_db_rows_free(&old);
  return ok;
}

// Runs each `change` once, in the order of the program. A new database is made in its last form, so it skips them all.
// A change runs in a task, so it can wait, for example for `await all`.
typedef struct { void (*run)(void); bool failed; int line; char problem[600]; } an_data_step;
static bool an_data_step_run(void *data) {
  an_data_step *s = data;
#ifdef AN_TASK_H
  if (an_data_seats[0].depth) an_data_seats[0].task = an_task_now;
#endif
  s->run();
  if (!an_failure) return true;
  s->failed = true;
  s->line = an_failure_line;
  an_str *m = an_take_failure();
  snprintf(s->problem, sizeof s->problem, "%.*s", (int)(m->len > 500 ? 500 : m->len), m->data);
  an_release(m);
  return true;
}

static bool an_data_run_changes(const an_db_table *const *tables, int count, const an_data_change *changes, int change_count, an_db_error *e) {
  static const an_db_field fields[] = {{.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "name", .type = AN_DB_TEXT, .unique = true, .max = 200}, {.name = "done_at", .type = AN_DB_TEXT}};
  static const an_db_table log = {.name = "asaan_changes", .count = 3, .fields = fields};
  if (!change_count) return true;
  an_db_rows rows, done = {0};
  bool is_new = true, ok = true;
  for (int i = 0; ok && is_new && i < count; i++) {
    ok = an_data_look(tables[i]->name, &rows, e);
    if (ok) is_new = !rows.count, an_db_rows_free(&rows);
  }
  ok = ok && an_data_look(log.name, &rows, e);
  if (!ok) return false;
  bool has_log = rows.count;
  an_db_rows_free(&rows);
  if (!has_log) ok = an_data_make(&log, e);
  ok = ok && an_data_do(&done, NULL, e, "select name from asaan_changes order by id");
  for (int i = 0; ok && i < change_count; i++) {
    if (an_data_find(&done, changes[i].name) >= 0) continue;
    // MySQL saves at each change of a table, so there is no transaction around everything. Each step has its own, with its line in the log:
    // so a step that fails leaves nothing behind, and a step that worked never runs again.
    bool alone = an_data_at->kind == AN_DB_MYSQL && !is_new;
    if (alone && !(ok = an_db_begin(an_data, e))) break;
    if (alone) an_data_seats[0].depth = 1;
    if (!is_new) {
      an_data_step step = {.run = changes[i].run};
#ifdef AN_TASK_H
      an_run_main(an_data_step_run, &step);
      an_data_seats[0].task = NULL;
#else
      an_data_step_run(&step);
#endif
      if (step.failed) {
        const char *file = an_file_at(&step.line);
        ok = an_db_fail(e, AN_DB_FAILED, "The change \"%s\" did not work: %s (%s, line %d)", changes[i].name, step.problem, file, step.line);
        if (alone) {
          an_db_error other = {0};
          an_db_rollback(an_data, &other);
          an_db_error_free(&other);
          an_data_seats[0].depth = 0;
        }
        break;
      }
    }
    an_str *name = an_from_c(changes[i].name);
    an_db_value v = an_db_text(name), now = an_data_now(AN_DB_TEXT);
    ok = an_data_do(NULL, NULL, e, "insert into asaan_changes (name, done_at) values ({}, {})", &v, &now);
    if (alone) ok = ok && an_db_commit(an_data, e), an_data_seats[0].depth = 0;
    an_release(now.s);
    an_release(name);
  }
  an_db_rows_free(&done);
  return ok;
}

// A table must be made after the ones it points to.
static bool an_data_fit_all(const an_db_table *const *tables, int count, an_db_error *e) {
  char *state = an_db_zeroed(count, 1); // 1: done
  bool ok = true;
  for (int left = count; ok && left;) {
    int before = left;
    for (int i = 0; ok && i < count; i++) {
      bool ready = !state[i];
      for (int k = 0; ready && k < tables[i]->count; k++)
        for (int j = 0; j < count; j++)
          if (j != i && !state[j] && tables[i]->fields[k].references && !strcmp(tables[j]->name, tables[i]->fields[k].references)) ready = false;
      if (ready || (!state[i] && left == before && i == count - 1 && an_data_at->kind == AN_DB_SQLITE)) ok = an_data_fit(tables[i], e), state[i] = 1, left--;
    }
    if (ok && left == before) ok = an_db_fail(e, AN_DB_BAD_USE, "Some tables point to each other in a circle, so none of them can be made first");
  }
  free(state);
  return ok;
}

// What app.port(3000) and the others in the program say. A setting from the system or from .env comes first.
static struct { const char *name; an_str *value; } an_app[20];
static int an_app_count;

static void an_app_set(const char *name, an_str *value) { // takes the value over. NULL: not given
  if (!value) return;
  an_app[an_app_count].name = name;
  an_app[an_app_count++].value = value;
}

static void an_app_end(void) { while (an_app_count) an_release(an_app[--an_app_count].value); }

// From the system, or from the .env file, or from app.port(...) in the program. NULL when it is not there, or empty.
static an_str *an_web_setting(const char *name) {
#ifdef AN_STD_H
  an_str *key = an_from_c(name), *value = an_env(key);
  an_release(key);
#else
  const char *text = getenv(name);
  an_str *value = text ? an_from_c(text) : NULL;
#endif
  if (value && !value->len) an_release(value), value = NULL;
  for (int i = 0; !value && i < an_app_count; i++)
    if (!strcmp(an_app[i].name, name) && an_app[i].value->len) value = an_keep(an_app[i].value);
  return value;
}

// What db.connect(...) in the program says. NULL: there is none.
static an_str *an_data_code_url, *an_data_code_password;

static an_str *an_db_int_text(int64_t n) {
  char b[24];
  snprintf(b, sizeof b, "%lld", (long long)n);
  return an_from_c(b);
}

static bool an_data_word(const an_str *s, const char *word) { return (size_t)s->len == strlen(word) && !memcmp(s->data, word, (size_t)s->len); }

// Adds one part of an address. A character with a special meaning, such as @, becomes %40.
static void an_data_add_part(an_db_buf *b, const an_str *s) {
  for (int64_t i = 0; i < s->len; i++) {
    unsigned char c = (unsigned char)s->data[i];
    char hex[4] = {(char)c};
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.", c)) || !c) snprintf(hex, sizeof hex, "%%%02X", c);
    an_db_puts(b, hex);
  }
}

#define AN_WRONG(text) (snprintf(wrong, sizeof wrong, "%s " text, what), an_stop(line, wrong))
// db.connect("mysql", host: ..., name: ...) or db.connect("mysql://..."). A value that is not in the .env file is NULL.
// The same for Database(...). Takes over all the texts, and gives a new url and password.
typedef struct { an_str *url, *password; } an_data_login;
static an_data_login an_data_address(const char *what, int line, an_str *first, an_str *host, an_str *port, an_str *user, an_str *password, an_str *name, an_str *ca) {
  char wrong[300];
  an_str *url;
  an_str *all[] = {host, port, user, name, ca};
  if (!first || !first->len) AN_WRONG("has no kind or address: the first value is missing or empty. Is it in the file .env?");
  bool whole = memchr(first->data, ':', (size_t)first->len);
  if (whole) {
    for (int i = 0; i < 5; i++) if (all[i]) AN_WRONG("has a whole address, so only `password` can come after it");
    url = first;
  } else {
    bool my = an_data_word(first, "mysql") || an_data_word(first, "mariadb");
    if (!my && !an_data_word(first, "postgres") && !an_data_word(first, "postgresql"))
      AN_WRONG("does not know this kind of database. Use \"mysql\", \"mariadb\" or \"postgres\", or an address such as \"sqlite:app.db\"");
    if (!user || !user->len) AN_WRONG("has no `user`, or it is empty. Is it in the file .env?");
    if (!name || !name->len) AN_WRONG("has no `name` of a database, or it is empty. Is it in the file .env?");
    an_db_buf b = {0};
    an_db_puts(&b, my ? "mysql://" : "postgres://");
    an_data_add_part(&b, user);
    an_db_puts(&b, "@");
    bool six = host && memchr(host->data, ':', (size_t)host->len); // an address such as ::1
    if (six) an_db_puts(&b, "[");
    if (host && host->len) an_db_put(&b, host->data, (size_t)host->len); else an_db_puts(&b, "localhost");
    if (six) an_db_puts(&b, "]");
    if (port && port->len) an_db_puts(&b, ":"), an_db_put(&b, port->data, (size_t)port->len);
    an_db_puts(&b, "/");
    an_data_add_part(&b, name);
    if (ca && ca->len) an_db_puts(&b, "?ca="), an_data_add_part(&b, ca);
    url = an_db_finish(&b);
    an_release(first);
  }
  for (int i = 0; i < 5; i++) if (all[i]) an_release(all[i]);
  return (an_data_login){url, password ? password : whole ? NULL : an_from_c("")};
}
#undef AN_WRONG

static void an_data_from_code(int line, an_str *first, an_str *host, an_str *port, an_str *user, an_str *password, an_str *name, an_str *ca) {
  an_data_login l = an_data_address("db.connect", line, first, host, port, user, password, name, ca);
  an_data_code_url = l.url, an_data_code_password = l.password;
}

// Keeps what is needed to connect. After an error, nothing is kept.
static bool an_data_remember_address(an_database *b, const an_str *url, const an_str *password, an_db_error *e) {
  an_db_address a;
  bool ok = an_db_parse_address(url, password, &a, e);
  if (ok) {
    b->kind = a.kind;
    b->port = a.port;
    memcpy(b->host, a.host, sizeof b->host);
    memcpy(b->user, a.user, sizeof b->user);
    snprintf(b->place, sizeof b->place, "%s", a.kind == AN_DB_SQLITE ? a.path : a.name);
    b->url = an_db_own(url->data, url->len);
    if (password) b->password = an_db_own(password->data, password->len);
  }
  an_db_wipe(&a, sizeof a);
  return ok;
}

static bool an_data_in_memory(const an_str *url) {
  for (int64_t i = 0; i + 8 <= url->len; i++) if (!memcmp(url->data + i, ":memory:", 8)) return true;
  return false;
}

#ifdef AN_TASK_H
// The helper threads are always more than all connections, so that a waiting `begin` cannot keep a `commit` from running.
static int an_data_most(void) {
  static int total;
  an_str *s = an_web_setting("DB_CONNECTIONS");
  int n = s ? 0 : 4;
  for (int64_t i = 0; s && i < s->len; i++) n = s->data[i] >= '0' && s->data[i] <= '9' && n < 1000 ? n * 10 + (s->data[i] - '0') : 1000;
  if (s) an_release(s);
  if (n < 1 || n > AN_DATA_SEATS) an_stop(0, "The setting DB_CONNECTIONS must be a number from 1 to 32");
  total += n;
  if (total + 4 > an_pool_most) an_pool_most = total + 4 < AN_WORKERS ? total + 4 : AN_WORKERS;
  return n;
}
#endif

static void an_database_add(an_database *b) {
  an_database *last = &an_db_main;
  while (last->next) last = last->next;
  last->next = b;
}

static void an_database_open(an_database *b) { // only a database in memory: a new connection would be an empty database
  an_db_error e = {0};
  b->most = 1;
  b->seats[0].db = an_db_open(b->url, b->password, &e);
  an_db_disown(b->url), b->url = NULL;
  if (!b->seats[0].db) an_data_stop(&e);
}

// let oldShop = Database("mysql", host: ...). It connects when it is used for the first time, so the program also starts without it.
static void an_database_start(an_database *b, int line, an_str *first, an_str *host, an_str *port, an_str *user, an_str *password, an_str *name, an_str *ca) {
  char what[200], text[700];
  an_db_error e = {0};
  snprintf(what, sizeof what, "Database `%s`", b->name);
  an_data_login l = an_data_address(what, line, first, host, port, user, password, name, ca);
#ifdef AN_TASK_H
  an_owner *owner = an_owner_use(NULL);
  b->most = an_data_most();
#endif
  if (!an_data_remember_address(b, l.url, l.password, &e)) {
    snprintf(text, sizeof text, "%s: %.*s", what, (int)(e.message->len > 480 ? 480 : e.message->len), e.message->data);
    an_stop(line, text);
  }
  if (an_data_in_memory(l.url)) an_database_open(b);
#ifdef AN_TASK_H
  an_owner_use(owner);
#endif
  an_db_wipe(l.url->data, (size_t)l.url->len), an_release(l.url);
  if (l.password) an_db_wipe(l.password->data, (size_t)l.password->len), an_release(l.password);
  an_database_add(b);
}

// Makes the tables of a database fit the program. an_data_at must be this database.
static bool an_data_fit_now(an_database *b, const an_db_table *const *tables, int count, const an_data_change *changes, int change_count, an_db_error *e) {
  bool lite = b->kind == AN_DB_SQLITE, my = b->kind == AN_DB_MYSQL;
  bool ok = !lite || an_db_exec(b->seats[0].db, "pragma foreign_keys = off", e); // or `drop table` in a rebuild would empty other tables
  for (int tries = 0; ok && !my; tries++) { // waits up to a minute for the changes of another program
    an_db_error_free(e);
    if (an_db_begin(b->seats[0].db, e)) break;
    ok = e->kind == AN_DB_BUSY && tries < 11;
  }
  b->seats[0].depth = ok && !my;
  if (ok && !lite) ok = an_data_do(NULL, NULL, e, my ? "select get_lock('asaan', 60)" : "select pg_advisory_xact_lock(4151313)");
  ok = ok && an_data_run_changes(tables, count, changes, change_count, e) && an_data_fit_all(tables, count, e);
  if (ok && lite) {
    an_db_rows bad;
    ok = an_data_do(&bad, NULL, e, "select * from pragma_foreign_key_check");
    if (ok && bad.count) ok = an_db_fail(e, AN_DB_REFERENCE, "Table `%.*s` has rows that point to missing rows, so nothing was changed", (int)bad.cells[0].s->len, bad.cells[0].s->data);
    if (ok || bad.columns) an_db_rows_free(&bad);
  }
  if (ok && !my) ok = an_db_commit(b->seats[0].db, e);
  if (ok && my) ok = an_data_do(NULL, NULL, e, "select release_lock('asaan')");
  if (ok && lite) ok = an_sqlite_setting(b->seats[0].db, "pragma foreign_keys = on", "pragma foreign_keys", "1", e);
  b->seats[0].depth = 0;
  b->seats[0].task = NULL;
  return ok;
}

// Opens the database from db.connect, or from the setting DATABASE_URL, or the file app.db, and makes the tables fit
// the program. Everything happens in one transaction, and a second program that starts at the same time waits.
// MySQL cannot undo changes to tables, so there each step is saved alone.
// Tests get their own empty database, so they cannot change real data.
static const an_db_table *const *an_data_all_tables; // the tables of the program, for phone.restore()
static int an_data_table_count;
static void an_data_start(const an_db_table *const *tables, int count, const an_data_change *changes, int change_count, bool is_test) {
  an_data_all_tables = tables, an_data_table_count = count;
  an_db_error e = {0};
  an_str *url = is_test ? an_from_c("sqlite::memory:") : an_data_code_url ? an_data_code_url : an_web_setting("DATABASE_URL");
  if (!url) url = an_from_c("sqlite:app.db");
  an_str *password = is_test ? NULL : an_data_code_password ? an_data_code_password : an_web_setting("DATABASE_PASSWORD");
#ifdef AN_TASK_H
  an_owner *owner = an_owner_use(NULL);
  an_db_away = an_data_away;
#endif
  bool in_memory = an_data_in_memory(url);
#ifdef AN_TASK_H
  if (!in_memory) an_db_main.most = an_data_most();
#endif
  if (an_data_remember_address(&an_db_main, url, password, &e)) an_data = an_db_open(an_db_main.url, an_db_main.password, &e);
#ifdef AN_TASK_H
  an_owner_use(owner);
#endif
  if (in_memory) an_db_disown(an_db_main.url), an_db_main.url = NULL; // a new connection would be an empty database
  an_db_wipe(url->data, (size_t)url->len);
  an_release(url);
  if (password) an_db_wipe(password->data, (size_t)password->len), an_release(password);
  if (!an_data) an_data_stop(&e);
  if (!count && !change_count) return;

  if (!an_data_fit_now(&an_db_main, tables, count, changes, change_count, &e)) an_data_stop(&e);
  if (an_trash_used || an_history_used) an_past_clean_in(&an_db_main);
}

#include "company.h"

// In tests, every other database is empty and in memory too, with the tables that the program uses there.
static void an_database_test(an_database *b, const an_db_table *const *tables, int count) {
  an_db_error e = {0};
  an_str *url = an_from_c("sqlite::memory:");
#ifdef AN_TASK_H
  an_owner *owner = an_owner_use(NULL);
#endif
  if (!an_data_remember_address(b, url, NULL, &e)) an_data_stop(&e);
  an_database_open(b);
#ifdef AN_TASK_H
  an_owner_use(owner);
#endif
  an_release(url);
  an_database_add(b);
  an_data_at = b;
  bool ok = an_data_fit_all(tables, count, &e);
  an_data_at = &an_db_main;
  if (!ok) an_data_stop(&e);
}

#pragma GCC diagnostic pop
#endif
