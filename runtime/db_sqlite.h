// SQLite, through winsqlite3.dll, which is part of Windows 10 and 11.
// Only included by db.h.
//
// SQLite has no exact decimal type. A decimal is saved as plain text, such as 12.5, in a
// column with the sorting rule `an_decimal`. That rule compares by number, so sorting,
// `=`, `<`, `min`, `max` and `unique` are exact. But SQLite's own maths (+ * sum avg) uses
// floats. Reading such a result as a decimal is an error, never a slightly wrong number.
// `decimal_sum(column)` adds up exactly.

#define AN_SQLITE_FUNCTIONS(X) \
  X(int, libversion_number, (void)) \
  X(int, open_v2, (const char *, void **, int, const char *)) \
  X(int, close, (void *)) \
  X(int, exec, (void *, const char *, void *, void *, char **)) \
  X(int, busy_timeout, (void *, int)) \
  X(void, progress_handler, (void *, int, int (*)(void *), void *)) \
  X(int, stmt_readonly, (void *)) \
  X(int, db_config, (void *, int, ...)) \
  X(int, extended_errcode, (void *)) \
  X(const char *, errmsg, (void *)) \
  X(int, get_autocommit, (void *)) \
  X(int, total_changes, (void *)) \
  X(int, changes, (void *)) \
  X(int64_t, last_insert_rowid, (void *)) \
  X(int, prepare_v2, (void *, const char *, int, void **, const char **)) \
  X(int, bind_parameter_count, (void *)) \
  X(int, bind_null, (void *, int)) \
  X(int, bind_int64, (void *, int, int64_t)) \
  X(int, bind_double, (void *, int, double)) \
  X(int, bind_text, (void *, int, const char *, int, void *)) \
  X(int, bind_blob, (void *, int, const void *, int, void *)) \
  X(int, step, (void *)) \
  X(int, reset, (void *)) \
  X(int, clear_bindings, (void *)) \
  X(const char *, sql, (void *)) \
  X(int, finalize, (void *)) \
  X(int, column_count, (void *)) \
  X(const char *, column_name, (void *, int)) \
  X(int, column_type, (void *, int)) \
  X(int64_t, column_int64, (void *, int)) \
  X(double, column_double, (void *, int)) \
  X(const void *, column_text, (void *, int)) \
  X(const void *, column_blob, (void *, int)) \
  X(int, column_bytes, (void *, int)) \
  X(int, create_collation, (void *, const char *, int, void *, int (*)(void *, int, const void *, int, const void *))) \
  X(int, create_function_v2, (void *, const char *, int, int, void *, void *, void (*)(void *, int, void **), void (*)(void *), void *)) \
  X(void *, aggregate_context, (void *, int)) \
  X(int, value_type, (void *)) \
  X(int64_t, value_int64, (void *)) \
  X(const void *, value_text, (void *)) \
  X(int, value_bytes, (void *)) \
  X(void, result_text, (void *, const char *, int, void *)) \
  X(void, result_error, (void *, const char *, int)) \
  X(void, result_null, (void *))

static struct {
#define X(result, name, inputs) result (*name) inputs;
  AN_SQLITE_FUNCTIONS(X)
#undef X
} an_sqlite;
static bool an_sqlite_loaded;

#ifdef AN_DB_LITE_ONLY // it is part of the app
#define X(result, name, inputs) extern result sqlite3_##name inputs;
AN_SQLITE_FUNCTIONS(X)
#undef X
static bool an_sqlite_load(an_db_error *e) {
  (void)e;
  if (an_sqlite_loaded) return true;
#define X(result, name, inputs) an_sqlite.name = sqlite3_##name;
  AN_SQLITE_FUNCTIONS(X)
#undef X
  return an_sqlite_loaded = true;
}
#else
static bool an_sqlite_load(an_db_error *e) {
  static const an_db_symbol symbols[] = {
#define X(result, name, inputs) {"sqlite3_" #name, offsetof(__typeof__(an_sqlite), name)},
    AN_SQLITE_FUNCTIONS(X)
#undef X
  };
#ifdef _WIN32
#define AN_SQLITE_FILE "winsqlite3.dll"
#define AN_SQLITE_WHAT "winsqlite3.dll, which is part of Windows 10 and 11,"
  static const wchar_t *const names[] = {L"winsqlite3.dll", NULL};
#else
#define AN_SQLITE_FILE "This SQLite"
#define AN_SQLITE_WHAT "SQLite library (libsqlite3-0 on Ubuntu and Debian)"
  static const char *const *names = an_db_sqlite_names;
#endif
  if (an_sqlite_loaded) return true;
  void *lib = an_db_load(names, NULL, AN_SQLITE_WHAT, e);
  if (!lib) return false;
  if (an_db_find_all(lib, &an_sqlite, symbols, sizeof symbols / sizeof *symbols, AN_SQLITE_FILE, e)) return an_sqlite_loaded = true;
  an_db_win_free(lib);
  return false;
}
#endif

// Text that is not a decimal comes after all decimals.
static int an_sqlite_compare(void *unused, int a_len, const void *a, int b_len, const void *b) {
  (void)unused;
  an_dec x, y;
  bool a_ok = an_db_parse_dec(a, a_len, false, &x), b_ok = an_db_parse_dec(b, b_len, false, &y);
  if (a_ok && b_ok) return (x > y) - (x < y);
  if (a_ok != b_ok) return a_ok ? -1 : 1;
  int r = memcmp(a, b, (size_t)(a_len < b_len ? a_len : b_len));
  return r ? r : a_len - b_len;
}

typedef struct { uint64_t low, high; int state; } an_sqlite_sum; // state: 0 empty, 1 has a sum, 2 too big, 3 not a decimal

static void an_sqlite_sum_step(void *context, int count, void **values) {
  (void)count;
  an_sqlite_sum *sum = an_sqlite.aggregate_context(context, sizeof *sum);
  int type = an_sqlite.value_type(values[0]);
  if (!sum || type == 5 || sum->state > 1) return;
  an_dec d, total = AN_DEC(sum->high, sum->low);
  if (type == 1) d = (an_dec)an_sqlite.value_int64(values[0]) * AN_ONE;
  else {
    const char *text = type == 3 ? an_sqlite.value_text(values[0]) : NULL;
    if (!text || !an_db_parse_dec(text, an_sqlite.value_bytes(values[0]), false, &d)) { sum->state = 3; return; }
  }
  if (__builtin_add_overflow(total, d, &total)) { sum->state = 2; return; }
  sum->state = 1;
  sum->low = (uint64_t)total;
  sum->high = (uint64_t)((an_big)total >> 64);
}

static void an_sqlite_sum_end(void *context) {
  an_sqlite_sum *sum = an_sqlite.aggregate_context(context, 0);
  if (!sum || !sum->state) an_sqlite.result_null(context);
  else if (sum->state == 1) {
    an_str *s = an_db_dec_text(AN_DEC(sum->high, sum->low));
    an_sqlite.result_text(context, s->data, (int)s->len, (void *)-1); // -1: SQLite makes its own copy
    an_db_disown(s);
  } else an_sqlite.result_error(context, sum->state == 2 ? "decimal_sum: the result is too big" : "decimal_sum: a value is not a decimal", -1);
}

static bool an_sqlite_decimal(void *value, an_dec *d) {
  int type = an_sqlite.value_type(value);
  if (type == 1) return *d = (an_dec)an_sqlite.value_int64(value) * AN_ONE, true;
  const char *text = type == 3 ? an_sqlite.value_text(value) : NULL;
  return text && an_db_parse_dec(text, an_sqlite.value_bytes(value), false, d);
}
static void an_sqlite_add(void *context, int count, void **values) {
  (void)count;
  an_dec a, b;
  if (!an_sqlite_decimal(values[0], &a) || !an_sqlite_decimal(values[1], &b)) return an_sqlite.result_error(context, "decimal_add: a value is not a decimal", -1);
  if (__builtin_add_overflow(a, b, &a)) return an_sqlite.result_error(context, "decimal_add: the result is too big", -1);
  an_str *s = an_db_dec_text(a);
  an_sqlite.result_text(context, s->data, (int)s->len, (void *)-1);
  an_db_disown(s);
}

// The `lower` and `upper` of SQLite only know a to z. These do the same as text.lower() and text.upper().
static void an_sqlite_change_case(void *context, void *value, bool upper) {
  if (an_sqlite.value_type(value) == 5) return an_sqlite.result_null(context);
  const char *text = an_sqlite.value_text(value);
  an_str *s = an_db_own(text ? text : "", text ? an_sqlite.value_bytes(value) : 0), *changed = an_change_case(s, upper);
  an_db_disown(s);
  an_sqlite.result_text(context, changed->data, (int)changed->len, (void *)-1);
  an_release(changed);
}
static void an_sqlite_lower(void *context, int count, void **values) { (void)count; an_sqlite_change_case(context, values[0], false); }
static void an_sqlite_upper(void *context, int count, void **values) { (void)count; an_sqlite_change_case(context, values[0], true); }

static bool an_sqlite_error(an_db *db, an_db_error *e) {
  int code = an_sqlite.extended_errcode(db->handle);
  an_db_problem kind = code == 2067 || code == 1555 || code == 2579 ? AN_DB_UNIQUE
    : code == 787 ? AN_DB_REFERENCE : code == 1299 ? AN_DB_REQUIRED
    : (code & 255) == 19 || (code & 255) == 18 ? AN_DB_REFUSED
    : (code & 255) == 5 || (code & 255) == 6 ? AN_DB_BUSY : AN_DB_FAILED;
  if (kind != AN_DB_FAILED) return an_db_fail_known(e, kind);
  return an_db_fail(e, kind, "SQLite: %s", an_sqlite.errmsg(db->handle));
}

// Getting a command ready often takes longer than running it. So the last ones stay ready.
static void *an_sqlite_kept(an_db *db, const an_str *sql) {
  db->quick = 0;
  for (int i = 0; i < 24; i++) {
    void *s = db->kept[i].statement;
    const char *text = s ? an_sqlite.sql(s) : NULL;
    if (!text || strlen(text) != (size_t)sql->len || memcmp(text, sql->data, (size_t)sql->len)) continue;
    db->kept[i].statement = NULL; // it is in use
    db->quick = db->kept[i].quick;
    return s;
  }
  return NULL;
}

static void an_sqlite_end(void *s) {
  an_sqlite.finalize(s);
  an_live_statements--;
}

static void an_sqlite_keep(an_db *db, void *s, const an_str *sql) {
  char first = sql->len ? sql->data[0] | 32 : 0;
  if (sql->len > 4000 || !first || !strchr("siudw", first)) return an_sqlite_end(s); // select, insert, update, delete, with
  an_sqlite.reset(s); // else it would still read the file
  an_sqlite.clear_bindings(s);
  int oldest = 0;
  for (int i = 0; i < 24 && db->kept[oldest].statement; i++) if (!db->kept[i].statement || db->kept[i].used < db->kept[oldest].used) oldest = i;
  if (db->kept[oldest].statement) an_sqlite_end(db->kept[oldest].statement);
  db->kept[oldest].statement = s;
  db->kept[oldest].used = ++db->turn;
  db->kept[oldest].quick = db->quick;
}

#ifdef AN_TASK_H
// To give a command to another thread, and to hear that it is ready, takes much longer than a small question. So a command
// that only reads, and that was quick 3 times, runs in the thread of the tasks. There it may not wait, and only do a little
// work. When it needs more, it stops, runs again on another thread, and must be quick 3 times again. An answer that was
// only late (the computer was busy) counts against it, but one of them does not end this.
enum { AN_SQLITE_QUICK = 3, AN_SQLITE_BEST = 12, AN_SQLITE_LATE = 4, AN_SQLITE_STEPS = 4000, AN_SQLITE_IN_A_ROW = 16 };

static bool an_sqlite_direct(an_db *db, const an_str *sql) {
  if (!an_task_now || !db->handle) return false;
  if (db->direct_turn != an_loop.turns) db->direct_turn = an_loop.turns, db->direct_count = 0;
  if (db->direct_count >= AN_SQLITE_IN_A_ROW) return false; // the other tasks want to work too
  for (int i = 0; i < 24; i++) {
    if (db->kept[i].quick < AN_SQLITE_QUICK) continue;
    const char *text = db->kept[i].statement ? an_sqlite.sql(db->kept[i].statement) : NULL;
    if (text && !strncmp(text, sql->data, (size_t)sql->len) && !text[sql->len]) return db->direct_count++, true;
  }
  return false;
}

// SQLite counts the steps of a kept command from its first run on, so the first call can come after any number of steps.
static int an_sqlite_too_long(void *calls) { return ++*(int *)calls > 1; }
#endif

static void an_sqlite_close(an_db *db) {
  for (int i = 0; i < 24; i++) if (db->kept[i].statement) an_sqlite_end(db->kept[i].statement), db->kept[i].statement = NULL;
  // This refuses to close while a statement is still open. The tests check for that.
  if (an_sqlite.close(db->handle) == 0) an_live_dbs--;
  db->handle = NULL;
}

static bool an_sqlite_exec(an_db *db, const char *sql, an_db_error *e) {
  // After a full disk or a similar error, SQLite has already rolled back.
  if (!strcmp(sql, "rollback") && an_sqlite.get_autocommit(db->handle)) return true;
  return an_sqlite.exec(db->handle, sql, NULL, NULL, NULL) == 0 || an_sqlite_error(db, e);
}

static bool an_sqlite_query(an_db *db, const an_str *sql, int count, const an_db_value *values, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  void *s = an_sqlite_kept(db, sql);
#ifdef AN_TASK_H
  int64_t began = an_net_us();
  int calls = 0;
  if (db->direct) an_sqlite.busy_timeout(db->handle, 0), an_sqlite.progress_handler(db->handle, AN_SQLITE_STEPS, an_sqlite_too_long, &calls);
#endif
  int before = an_sqlite.total_changes(db->handle);
  if (!s) {
    if (an_sqlite.prepare_v2(db->handle, sql->data, (int)sql->len + 1, &s, NULL)) return an_sqlite_error(db, e);
    if (!s) return an_db_fail(e, AN_DB_BAD_USE, "This command is empty");
    an_live_statements++;
  }
  bool ok = true;
  if (an_sqlite.bind_parameter_count(s) != count) ok = an_db_fail(e, AN_DB_BAD_USE, "Do not write ? in SQL. Put the value in { }");
  for (int i = 0; ok && i < count; i++) {
    const an_db_value *v = &values[i];
    int r = 0;
    switch (v->type) {
      case AN_DB_NULL: r = an_sqlite.bind_null(s, i + 1); break;
      case AN_DB_BOOL: r = an_sqlite.bind_int64(s, i + 1, v->b); break;
      case AN_DB_INT: r = an_sqlite.bind_int64(s, i + 1, v->i); break;
      case AN_DB_FLOAT: r = an_sqlite.bind_double(s, i + 1, v->f); break;
      case AN_DB_DECIMAL: {
        an_str *t = an_db_dec_text(v->d);
        r = an_sqlite.bind_text(s, i + 1, t->data, (int)t->len, (void *)-1);
        an_db_disown(t);
        break;
      }
      // NULL as the last input: the text stays in place until the statement is closed.
      case AN_DB_TEXT: r = an_sqlite.bind_text(s, i + 1, v->s->data, (int)v->s->len, NULL); break;
      case AN_DB_BYTES: r = an_sqlite.bind_blob(s, i + 1, v->s->data, (int)v->s->len, NULL); break;
    }
    if (r) ok = an_sqlite_error(db, e);
  }
  int columns = 0;
  for (bool first = true; ok; first = false) {
    int r = an_sqlite.step(s);
    if (r != 100 && r != 101) { ok = an_sqlite_error(db, e); break; }
    if (first && rows) { // not before the first step: when a table was changed, `select *` of a kept command can have other columns now
      columns = an_sqlite.column_count(s);
      an_db_set_columns(rows, columns);
      for (int c = 0; c < columns; c++) an_db_set_name(rows, c, an_sqlite.column_name(s, c));
    }
    if (r == 101) break; // done. 100 is a row
    if (!rows) continue;
    if (!an_db_new_row(rows, e)) { ok = false; break; }
    for (int c = 0; ok && c < columns; c++) {
      an_db_value v = {0};
      int type = an_sqlite.column_type(s, c);
      if (type == 1) v = an_db_int(an_sqlite.column_int64(s, c));
      else if (type == 2) v = an_db_float(an_sqlite.column_double(s, c));
      if (type != 3 && type != 4) {
        ok = an_db_fits(rows, 0, e);
        if (ok) an_db_add(rows, v);
        continue;
      }
      const void *data = type == 3 ? an_sqlite.column_text(s, c) : an_sqlite.column_blob(s, c);
      int len = an_sqlite.column_bytes(s, c);
      if (len && !data) ok = an_db_fail(e, AN_DB_FAILED, "SQLite: out of memory");
      if (!ok || !(ok = an_db_fits(rows, len, e))) break;
      an_str *t = an_db_own(data, len);
      an_db_add(rows, type == 3 ? an_db_text(t) : an_db_bytes(t));
    }
  }
#ifdef AN_TASK_H
  if (db->direct) {
    int code = ok ? 0 : an_sqlite.extended_errcode(db->handle) & 255;
    db->again = code == 5 || code == 6 || code == 9; // someone writes, or it was too much work
    an_sqlite.progress_handler(db->handle, 0, NULL, NULL);
    an_sqlite.busy_timeout(db->handle, 5000);
  }
  int late = db->direct ? AN_SQLITE_LATE : 1;
  if (!ok || !an_sqlite.stmt_readonly(s)) db->quick = 0;
  else if (an_net_us() - began < (db->direct ? 2000 : 400)) db->quick += db->quick < AN_SQLITE_BEST;
  else db->quick = db->quick > late ? db->quick - late : 0;
#endif
  if (!ok) return an_sqlite_end(s), false;
  an_sqlite_keep(db, s, sql);
  if (changed) *changed = an_sqlite.total_changes(db->handle) == before ? 0 : an_sqlite.changes(db->handle);
  if (new_id) *new_id = an_sqlite.last_insert_rowid(db->handle);
  return true;
}

// Sets a rule and checks that it is really on.
static bool an_sqlite_setting(an_db *db, const char *command, const char *check, const char *wanted, an_db_error *e) {
  if (!an_sqlite_exec(db, command, e)) return false;
  an_db_rows rows = {.max_rows = 1};
  an_str *sql = an_db_own(check, (int64_t)strlen(check) + 1);
  sql->len--;
  bool ok = an_sqlite_query(db, sql, 0, NULL, &rows, NULL, NULL, e);
  if (ok) {
    const an_db_value *v = rows.count ? rows.cells : NULL;
    bool right = v && (v->type == AN_DB_INT ? v->i == atoi(wanted) : v->type == AN_DB_TEXT && (size_t)v->s->len == strlen(wanted) && !memcmp(v->s->data, wanted, (size_t)v->s->len));
    if (!right) ok = an_db_fail(e, AN_DB_FAILED, "SQLite could not turn on a needed setting (%s). The file must be on a normal local disk", check);
  }
  an_db_rows_free(&rows);
  an_db_disown(sql);
  return ok;
}

static bool an_sqlite_open(an_db *db, const an_db_address *a, an_db_error *e) {
  if (!an_sqlite_load(e)) return false;
  if (an_sqlite.libversion_number() < 3031000) return an_db_fail(e, AN_DB_FAILED, "The SQLite on this computer is too old. Version 3.31 or newer is needed");
  int r = an_sqlite.open_v2(a->path, &db->handle, 2 | (a->existing ? 0 : 4) | 0x10000, NULL); // read and write, create, safe between threads
  if (db->handle) an_live_dbs++;
  if (r == 14 && a->existing) return an_db_fail(e, AN_DB_LOST, "There is no SQLite file with this name, or it cannot be opened: %s", a->path);
  if (r) return db->handle ? an_db_fail(e, AN_DB_FAILED, "SQLite could not open the database file: %s", an_sqlite.errmsg(db->handle)) : an_db_fail(e, AN_DB_FAILED, "SQLite could not start");
  void *h = db->handle;
  // Wait up to 5 seconds when another program is writing.
  // 1010: a bad command cannot damage the file. 1013 and 1014: "x" is always a name, never text.
  if (an_sqlite.busy_timeout(h, 5000) || an_sqlite.db_config(h, 1010, 1, NULL) || an_sqlite.db_config(h, 1013, 0, NULL) || an_sqlite.db_config(h, 1014, 0, NULL)
      || an_sqlite.create_collation(h, "an_decimal", 1, NULL, an_sqlite_compare)
      || an_sqlite.create_function_v2(h, "decimal_sum", 1, 1 | 0x800 | 0x200000, NULL, NULL, an_sqlite_sum_step, an_sqlite_sum_end, NULL)
      || an_sqlite.create_function_v2(h, "decimal_add", 2, 1 | 0x800 | 0x200000, NULL, an_sqlite_add, NULL, NULL, NULL)
      || an_sqlite.create_function_v2(h, "an_lower", 1, 1 | 0x800 | 0x200000, NULL, an_sqlite_lower, NULL, NULL, NULL)
      || an_sqlite.create_function_v2(h, "an_upper", 1, 1 | 0x800 | 0x200000, NULL, an_sqlite_upper, NULL, NULL, NULL)) return an_sqlite_error(db, e);
  return an_sqlite_setting(db, "pragma trusted_schema = off", "pragma trusted_schema", "0", e)
    && an_sqlite_setting(db, "pragma foreign_keys = on", "pragma foreign_keys", "1", e)
    && (a->existing || an_sqlite_setting(db, "pragma journal_mode = wal", "pragma journal_mode", strcmp(a->path, ":memory:") ? "wal" : "memory", e));
}

static const an_db_driver an_sqlite_driver = {an_sqlite_open, an_sqlite_close, "begin immediate", an_sqlite_exec, an_sqlite_query, NULL};
