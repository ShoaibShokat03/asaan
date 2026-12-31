// The trash and the history: table products of Product { trash: "30 days", history: true }. Included by store.h.
//
// A deleted row goes to the table asaan_trash as text. So no list, search or count can ever find it, and a unique value is free again.
// The rows that go together with it are kept too, and come back together.

enum { AN_TRASH_TABLE = 1, AN_TRASH_ROW, AN_TRASH_WITH, AN_TRASH_OWNER, AN_TRASH_DATA, AN_TRASH_MADE, AN_TRASH_ENDS };
static const an_db_field an_trash_fields[] = {
  {.name = "id", .type = AN_DB_INT, .automatic = true},
  {.name = "table_name", .type = AN_DB_TEXT, .max = 100},
  {.name = "row_id", .type = AN_DB_INT, .index = true},
  {.name = "with_id", .type = AN_DB_INT, .nullable = true, .index = true}, // the row here that it was deleted together with
  {.name = "owner_id", .type = AN_DB_INT, .nullable = true},
  {.name = "data", .type = AN_DB_TEXT, .secret = true}, // a JSON list: column, value, column, value
  {.name = "made_at", .type = AN_DB_INT},
  {.name = "ends_at", .type = AN_DB_INT, .index = true}, // then it is really deleted
};
static const an_db_table an_trash_table = {.name = "asaan_trash", .count = 8, .fields = an_trash_fields};
static bool an_trash_used; // does this program have a table with `trash`?

static bool an_data_do_in(an_database *b, an_db_rows *rows, int64_t *changed, an_db_error *e, const char *sql, ...);
static bool an_data_limit(an_database *b, const an_db_table *t, int64_t company, int64_t adding, int line);
static bool an_data_fill(const an_db_field *f, an_db_value *v);
static void an_data_fill_end(an_db_value *v);
static an_db_value an_data_now(an_db_type type);

// Who changed what and when. Secret fields are never in it.
enum { AN_HISTORY_TABLE = 1, AN_HISTORY_ROW, AN_HISTORY_WHAT, AN_HISTORY_OWNER, AN_HISTORY_USER, AN_HISTORY_PLACE, AN_HISTORY_CHANGES, AN_HISTORY_MADE, AN_HISTORY_ENDS };
static const an_db_field an_history_fields[] = {
  {.name = "id", .type = AN_DB_INT, .automatic = true},
  {.name = "table_name", .type = AN_DB_TEXT, .max = 100},
  {.name = "row_id", .type = AN_DB_INT, .index = true},
  {.name = "what", .type = AN_DB_TEXT, .max = 20}, // added, changed, deleted or restored
  {.name = "owner_id", .type = AN_DB_INT, .nullable = true}, // of the row
  {.name = "user_id", .type = AN_DB_INT, .nullable = true},  // who did it
  {.name = "place", .type = AN_DB_TEXT, .max = 300},         // such as POST /save
  {.name = "changes", .type = AN_DB_TEXT}, // a JSON list: column, old, new, column, old, new
  {.name = "made_at", .type = AN_DB_INT},
  {.name = "ends_at", .type = AN_DB_INT, .nullable = true, .index = true},
};
static const an_db_table an_history_table = {.name = "asaan_history", .count = 10, .fields = an_history_fields};
static bool an_history_used;
static int64_t (*an_past_who)(char *place, size_t room); // set by web.h. Gives the id of the visitor, or 0

static int an_past_id(const an_db_table *t) {
  int id = 0;
  while (id < t->count - 1 && !t->fields[id].automatic) id++;
  return id;
}

// ---------- A row as text ----------

// NULL without an error: the value is null.
static an_str *an_past_text(const an_db_field *f, const an_db_rows *r, int64_t row, int column, an_db_error *e) {
  char b[40];
  bool yes;
  int64_t n;
  double x;
  an_dec d;
  an_str *text = NULL;
  if (an_db_is_null(r, row, column)) return NULL;
  switch (f->type) {
    case AN_DB_BOOL: return an_db_read_bool(r, row, column, &yes, e) ? an_from_c(yes ? "true" : "false") : NULL;
    case AN_DB_INT: return an_db_read_int(r, row, column, &n, e) ? snprintf(b, sizeof b, "%lld", (long long)n), an_from_c(b) : NULL;
    case AN_DB_FLOAT: return an_db_read_float(r, row, column, &x, e) ? snprintf(b, sizeof b, "%.17g", x), an_from_c(b) : NULL;
    case AN_DB_DECIMAL: return an_db_read_decimal(r, row, column, &d, e) ? an_db_dec_text(d) : NULL;
    default: return an_db_read_text(r, row, column, &text, e) ? text : NULL;
  }
}

static an_str *an_past_row(const an_db_table *t, const an_db_rows *r, int64_t row, an_db_error *e) {
  an_json_out o = {0};
  an_json_open(&o, '[');
  for (int i = 0; i < t->count; i++) {
    int column = an_db_column(r, t->fields[i].name);
    if (column < 0) continue;
    an_str *text = an_past_text(&t->fields[i], r, row, column, e), *name = an_from_c(t->fields[i].name);
    an_json_put_text(&o, name);
    if (text) an_json_put_text(&o, text), an_release(text); else an_json_put_null(&o);
    an_release(name);
  }
  an_json_close(&o, ']');
  return an_json_ended(&o, true, 0);
}

static an_db_value an_past_value(const an_db_field *f, const an_str *s) {
  an_dec d = 0;
  char number[400]; // a text has no 0 at its end, and strtoll needs one
  int n = s->len < (int64_t)sizeof number ? (int)s->len : (int)sizeof number - 1;
  memcpy(number, s->data, (size_t)n);
  number[n] = 0;
  switch (f->type) {
    case AN_DB_BOOL: return an_db_bool(s->len == 4);
    case AN_DB_INT: return an_db_int(strtoll(number, NULL, 10));
    case AN_DB_FLOAT: return an_db_float(strtod(number, NULL));
    case AN_DB_DECIMAL: an_db_parse_dec(s->data, s->len, true, &d); return an_db_decimal(d);
    default: return an_db_text(an_db_own(s->data, s->len));
  }
}

// Adds the row as the table is now, also when the class has got other fields since.
static bool an_past_read(const an_db_table *t, an_str *data, an_db_rows *out, an_db_error *e) {
  an_json list;
  an_json_error wrong;
  if (!an_json_parse(data, NULL, &list, &wrong)) return an_db_fail(e, AN_DB_BAD_USE, "A row in the trash cannot be read");
  bool ok = an_db_new_row(out, e);
  for (int i = 0; ok && i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    const an_json *found = NULL;
    for (int k = 0; k + 1 < list.count; k += 2) {
      const an_str *name = list.items[k].kind == AN_JSON_TEXT ? list.items[k].text : NULL;
      if (name && (an_is_name(name, f->name) || (f->was && !found && an_is_name(name, f->was)))) found = &list.items[k + 1];
    }
    an_db_value v = an_db_null();
    if (found && found->kind == AN_JSON_TEXT) v = an_past_value(f, found->text);
    else if (!f->nullable) {
      an_db_value fill;
      ok = an_data_fill(f, &fill) || an_db_fail(e, AN_DB_REQUIRED, "A row in the trash of `%s` is older than the field `%s`. Give the field a normal value in the class, like: %s: int = 0", t->name, f->name, f->name);
      v = fill;
      if (an_db_has_text(&fill)) v.s = an_db_own(fill.s->data, fill.s->len), an_data_fill_end(&fill);
    }
    an_db_add(out, v);
  }
  an_json_free(&list);
  return ok;
}

static void an_past_columns(const an_db_table *t, an_db_rows *out) {
  *out = (an_db_rows){.max_rows = AN_DB_MAX_ROWS};
  an_db_set_columns(out, t->count);
  for (int i = 0; i < t->count; i++) an_db_set_name(out, i, t->fields[i].name);
}

// How rows are deleted now. NULL: they do not go to the trash.
typedef struct {
  int64_t with, ends; // the row in the trash that all of them belong to. 0: the first one is still to come. `ends` 0: nothing of them stays
} an_past_way;

static bool an_trash_put(an_database *b, const an_db_table *t, const an_db_rows *r, int64_t row, an_past_way *way, an_db_error *e) {
  static const int fields[] = {AN_TRASH_TABLE, AN_TRASH_ROW, AN_TRASH_WITH, AN_TRASH_OWNER, AN_TRASH_DATA, AN_TRASH_MADE, AN_TRASH_ENDS};
  int64_t id = 0;
  bool ok = an_db_read_int(r, row, an_db_column(r, t->fields[an_past_id(t)].name), &id, e);
  an_str *data = ok ? an_past_row(t, r, row, e) : NULL, *name = an_from_c(t->name);
  an_db_value owner = an_db_null();
  if (ok && t->owner) owner = r->cells[row * r->columns + an_db_column(r, t->fields[t->owner - 1].name)];
  const an_db_value values[] = {an_db_text(name), an_db_int(id), way->with ? an_db_int(way->with) : an_db_null(), owner, data ? an_db_text(data) : an_db_null(), an_data_now(AN_DB_INT), an_db_int(way->ends)};
  an_db_rows made = {0};
  ok = ok && !e->kind && an_data_add(b, &an_trash_table, 7, fields, values, &made, e);
  if (ok && !way->with) way->with = made.cells[0].i;
  an_db_rows_free(&made);
  if (data) an_release(data);
  an_release(name);
  return ok;
}

// ---------- The history ----------

static an_str *an_past_show(const an_db_field *f, const an_db_rows *r, int64_t row, an_db_error *e) {
  int column = an_db_column(r, f->name);
  int64_t ms;
  if (column < 0) return NULL;
  if (!f->value || f->value->kind != AN_TIME || an_db_is_null(r, row, column)) return an_past_text(f, r, row, column, e);
  if (!an_db_read_int(r, row, column, &ms, e)) return NULL;
  time_t seconds = (time_t)(ms / 1000 - (ms % 1000 < 0));
  const struct tm *t = gmtime(&seconds);
  char b[80];
  if (!t) return an_from_c("");
  snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02dZ", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec);
  return an_from_c(b);
}

// `old` or `new` is NULL when the row was not there. NULL: nothing is different.
static an_str *an_past_changes(const an_db_table *t, const an_db_rows *old, int64_t old_row, const an_db_rows *new, int64_t new_row, an_db_error *e) {
  an_json_out o = {0};
  bool any = false;
  an_json_open(&o, '[');
  for (int i = 0; i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    if (f->secret || f->automatic) continue;
    an_str *a = old ? an_past_show(f, old, old_row, e) : NULL, *b = new ? an_past_show(f, new, new_row, e) : NULL;
    if (a && b ? a->len != b->len || memcmp(a->data, b->data, (size_t)a->len) : a != b) {
      an_str *name = an_from_c(f->name);
      any = true;
      an_json_put_text(&o, name);
      if (a) an_json_put_text(&o, a); else an_json_put_null(&o);
      if (b) an_json_put_text(&o, b); else an_json_put_null(&o);
      an_release(name);
    }
    if (a) an_release(a);
    if (b) an_release(b);
  }
  an_json_close(&o, ']');
  an_str *text = an_json_ended(&o, true, 0);
  return any ? text : (an_release(text), NULL);
}

// `changes` may be NULL. `r` is the row as it is, or was.
static bool an_history_put(an_database *b, const an_db_table *t, const char *what, const an_db_rows *r, int64_t row, an_str *changes, an_db_error *e) {
  static const int fields[] = {AN_HISTORY_TABLE, AN_HISTORY_ROW, AN_HISTORY_WHAT, AN_HISTORY_OWNER, AN_HISTORY_USER, AN_HISTORY_PLACE, AN_HISTORY_CHANGES, AN_HISTORY_MADE, AN_HISTORY_ENDS};
  char place[300] = "the program";
  int64_t id = 0, user = an_past_who ? an_past_who(place, sizeof place) : 0;
  if (!an_db_read_int(r, row, an_db_column(r, t->fields[an_past_id(t)].name), &id, e)) return false;
  an_str *texts[] = {an_from_c(t->name), an_from_c(what), an_from_c(place), changes ? an_keep(changes) : an_from_c("[]")};
  an_db_value now = an_data_now(AN_DB_INT), owner = t->owner ? r->cells[row * r->columns + an_db_column(r, t->fields[t->owner - 1].name)] : an_db_null();
  const an_db_value values[] = {an_db_text(texts[0]), an_db_int(id), an_db_text(texts[1]), owner, user ? an_db_int(user) : an_db_null(), an_db_text(texts[2]), an_db_text(texts[3]), now, t->history > 0 ? an_db_int(now.i + t->history) : an_db_null()};
  bool ok = an_data_add(b, &an_history_table, 9, fields, values, NULL, e);
  for (int i = 0; i < 4; i++) an_release(texts[i]);
  return ok;
}

static bool an_history_forget(an_database *b, const an_db_table *t, int64_t row, an_db_error *e) {
  if (!t->history) return true;
  an_str *name = an_from_c(t->name);
  an_db_value table = an_db_text(name), id = an_db_int(row);
  bool ok = an_data_do_in(b, NULL, NULL, e, "delete from asaan_history where table_name = {} and row_id = {}", &table, &id);
  an_release(name);
  return ok;
}

// `when row Order` of a task, see work.h. Its work is put in the queue together with the row, so never one without the other
static bool (*an_row_watched)(const an_db_table *t);
static bool (*an_row_added)(const an_db_table *t, int64_t id, an_db_error *e);
static void (*an_row_over)(void); // in a test, the work runs now
static bool an_row_is_watched(const an_db_table *t) { return an_row_watched && an_row_watched(t); }

// Adds a row, with its line in the history.
static bool an_past_add(an_database *b, const an_db_table *t, int count, const int *fields, const an_db_value *values, an_db_rows *rows, an_db_error *e) {
  bool watched = an_row_is_watched(t);
  if (!t->history && !watched) return an_data_add(b, t, count, fields, values, rows, e);
  an_db_rows own = {0};
  int64_t id = 0;
  if (!an_data_try_begin(b, e)) return false;
  bool ok = an_data_add(b, t, count, fields, values, &own, e) && (!t->history || an_history_put(b, t, "added", &own, 0, NULL, e));
  if (ok && watched) ok = an_db_read_int(&own, 0, an_db_column(&own, t->fields[an_past_id(t)].name), &id, e) && an_row_added(t, id, e);
  if (ok) ok = an_data_try_commit(b, e); else an_data_undo(b);
  if (ok && rows) *rows = own; else an_db_rows_free(&own);
  if (ok && watched) an_row_over();
  return ok;
}

static bool an_past_look(an_database *b, const an_db_table *t, const char *column, const int64_t *ids, int count, an_db_rows *rows, an_db_error *e);

// After an insert of one row that did not give the row.
static bool an_past_added_last(an_database *b, const an_db_table *t, an_db_error *e) {
  const char *id_name = t->fields[an_past_id(t)].name;
  an_data_sql s = {.base = b};
  an_db_rows rows = {0};
  int64_t id = 0;
  if (b->kind == AN_DB_POSTGRES) {
    an_db_buf name = {0};
    an_db_put_name(&name, b->kind, t->name);
    an_str *table = an_db_finish(&name), *column = an_from_c(id_name);
    an_data_put(&s, "select currval(pg_get_serial_sequence("), an_data_put_value(&s, an_db_text(table)), an_data_put(&s, "::text, "), an_data_put_value(&s, an_db_text(column)), an_data_put(&s, "::text))");
    bool ok = an_data_go(&s, &rows, 1, NULL, e);
    an_release(table);
    an_release(column);
    if (!ok) return false;
  } else {
    an_data_put(&s, b->kind == AN_DB_MYSQL ? "select last_insert_id()" : "select last_insert_rowid()");
    if (!an_data_go(&s, &rows, 1, NULL, e)) return false;
  }
  bool ok = an_db_read_int(&rows, 0, 0, &id, e);
  an_db_rows_free(&rows);
  if (ok && an_row_is_watched(t)) ok = an_row_added(t, id, e);
  if (!t->history) return ok;
  ok = ok && an_past_look(b, t, id_name, &id, 1, &rows, e);
  for (int64_t i = 0; ok && i < rows.count; i++) ok = an_history_put(b, t, "added", &rows, i, NULL, e);
  an_db_rows_free(&rows);
  return ok;
}

// The rows that change now. They stay locked until the end of the transaction.
static bool an_past_before(an_database *b, const an_db_table *t, const an_data_which *w, an_db_rows *old, an_db_error *e) {
  an_data_sql s = {.base = b};
  an_data_put(&s, "select * from "), an_data_put_name(&s, t->name);
  an_data_put_where(&s, t, w);
  s.keep = 0;
  if (b->kind != AN_DB_SQLITE) an_data_put(&s, " for update");
  return an_data_go(&s, old, AN_DB_MAX_ROWS, NULL, e);
}

static bool an_past_after(an_database *b, const an_db_table *t, const an_db_rows *old, int64_t changed, an_db_error *e) {
  const char *id_name = t->fields[an_past_id(t)].name;
  int from = an_db_column(old, id_name);
  bool ok = changed == old->count || an_db_fail(e, AN_DB_BUSY, "Somebody else changed the same rows of `%s` just now. Try it again", t->name);
  int64_t ids[AN_DATA_PART], was[AN_DATA_PART];
  for (int64_t at = 0; ok && at < old->count; at += AN_DATA_PART) {
    int count = (int)(old->count - at < AN_DATA_PART ? old->count - at : AN_DATA_PART);
    an_db_rows rows;
    for (int i = 0; ok && i < count; i++) ok = an_db_read_int(old, was[i] = at + i, from, &ids[i], e);
    if (!ok || !an_past_look(b, t, id_name, ids, count, &rows, e)) return false;
    for (int64_t k = 0; ok && k < rows.count; k++) {
      int64_t id;
      int place = 0;
      ok = an_db_read_int(&rows, k, an_db_column(&rows, id_name), &id, e);
      while (place < count && ids[place] != id) place++;
      an_str *changes = ok && place < count ? an_past_changes(t, old, was[place], &rows, k, e) : NULL;
      if (changes) ok = an_history_put(b, t, "changed", &rows, k, changes, e), an_release(changes);
      ok = ok && !e->kind;
    }
    an_db_rows_free(&rows);
  }
  return ok;
}

// ---------- Deleting ----------

// The rows that go now. They stay locked until the end of the transaction.
static bool an_past_look(an_database *b, const an_db_table *t, const char *column, const int64_t *ids, int count, an_db_rows *rows, an_db_error *e) {
  an_data_sql s = {.base = b};
  an_data_put(&s, "select * from "), an_data_put_name(&s, t->name), an_data_put(&s, " where "), an_data_put_name(&s, column), an_data_put(&s, " in ");
  an_data_put_ids(&s, ids, count);
  if (b->kind != AN_DB_SQLITE) an_data_put(&s, " for update");
  return an_data_go(&s, rows, AN_DB_MAX_ROWS, NULL, e);
}

// Before rows are deleted.
static bool an_past_keep(an_database *b, const an_db_table *t, const char *column, const int64_t *ids, int count, an_past_way *way, an_db_error *e) {
  an_db_rows rows;
  if (!way && !t->history) return true;
  if (!an_past_look(b, t, column, ids, count, &rows, e)) return false;
  bool ok = true;
  for (int64_t i = 0; ok && i < rows.count; i++) {
    if (way && way->ends) ok = an_trash_put(b, t, &rows, i, way, e);
    if (!ok || !t->history) continue;
    int64_t id = 0;
    bool stays = !way || way->ends; // else only: somebody deleted it
    an_str *changes = stays ? an_past_changes(t, &rows, i, NULL, 0, e) : NULL;
    if (!stays) ok = an_db_read_int(&rows, i, an_db_column(&rows, t->fields[an_past_id(t)].name), &id, e) && an_history_forget(b, t, id, e);
    ok = ok && !e->kind && an_history_put(b, t, "deleted", &rows, i, changes, e);
    if (changes) an_release(changes);
  }
  an_db_rows_free(&rows);
  return ok;
}

static bool an_trash_drop(an_database *b, int64_t id, int64_t *gone, an_db_error *e) {
  an_db_value v = an_db_int(id);
  return an_data_do_in(b, NULL, gone, e, "delete from asaan_trash where id = {} or with_id = {}", &v, &v);
}

// A row is really gone, so its rows in the trash must go too: they could never come back.
static bool an_trash_follow(an_database *b, const an_db_table *t, int64_t row, bool forever, int depth, an_db_error *e) {
  for (int i = 0; an_trash_used && depth < 200 && i < t->child_count; i++) {
    const an_db_table *child = t->children[i].table;
    if (!child->trash) continue;
    an_str *name = an_from_c(child->name);
    an_db_value v = an_db_text(name);
    an_db_rows rows;
    bool ok = an_data_do_in(b, &rows, NULL, e, "select id, row_id, data from asaan_trash where table_name = {}", &v);
    an_release(name);
    if (!ok) return false;
    for (int64_t k = 0; ok && k < rows.count; k++) {
      an_db_rows old;
      an_past_columns(child, &old);
      an_db_error unread = {0};
      if (an_past_read(child, rows.cells[k * 3 + 2].s, &old, &unread)) {
        const an_db_value *key = &old.cells[t->children[i].key];
        if (key->type == AN_DB_INT && key->i == row) ok = an_trash_drop(b, rows.cells[k * 3].i, NULL, e) && (!forever || an_history_forget(b, child, rows.cells[k * 3 + 1].i, e)) && an_trash_follow(b, child, rows.cells[k * 3 + 1].i, forever, depth + 1, e);
      }
      an_db_error_free(&unread);
      an_db_rows_free(&old);
    }
    an_db_rows_free(&rows);
    if (!ok) return false;
  }
  return true;
}

static bool an_data_delete_ids(an_database *b, const an_db_table *t, const char *column, const int64_t *ids, int64_t count, int depth, an_past_way *way, int64_t *changed, an_db_error *e);

// Deletes rows inside an open transaction. `forever`: not to the trash.
static bool an_data_remove(an_database *b, const an_db_table *t, const an_data_which *w, bool forever, int64_t *changed, an_db_error *e) {
  const char *id = t->fields[an_past_id(t)].name;
  an_data_sql s = {.base = b};
  an_db_rows rows;
  an_data_put(&s, "select "), an_data_put_name(&s, id), an_data_put(&s, " from "), an_data_put_name(&s, t->name);
  an_data_put_where(&s, t, w);
  if (!an_data_go(&s, &rows, AN_DB_MAX_ROWS, NULL, e)) return false;
  int64_t *ids = an_db_zeroed(rows.count, sizeof *ids), count = rows.count;
  bool ok = true, trash = t->trash && !forever;
  for (int64_t i = 0; ok && i < count; i++) ok = an_db_read_int(&rows, i, 0, &ids[i], e);
  an_db_rows_free(&rows);
  if (ok && !trash) ok = an_data_delete_ids(b, t, id, ids, count, 0, forever ? &(an_past_way){0} : NULL, changed, e);
  for (int64_t i = 0; ok && trash && i < count; i++) {
    an_past_way way = {.ends = an_data_now(AN_DB_INT).i + t->trash};
    ok = an_past_keep(b, t, id, &ids[i], 1, &way, e); // first of all, because the others need its number
    if (ok && way.with) ok = an_data_delete_ids(b, t, id, &ids[i], 1, 0, &way, changed, e);
  }
  free(ids);
  return ok;
}

// ---------- What the program calls ----------

static bool an_trash_find(an_database *b, const char *what, const an_db_table *t, const an_data_which *w, an_db_rows *rows, an_db_error *e) {
  an_str *name = an_from_c(t->name);
  an_db_value table = an_db_text(name), now = an_data_now(AN_DB_INT), user = an_db_int(w->user), id = an_db_int(w->id);
  bool ok = w->owner && w->by_id ? an_data_do_in(b, rows, NULL, e, "select %t from asaan_trash where table_name = {} and with_id is null and ends_at > {} and owner_id = {} and row_id = {} order by id desc", what, &table, &now, &user, &id)
    : w->owner ? an_data_do_in(b, rows, NULL, e, "select %t from asaan_trash where table_name = {} and with_id is null and ends_at > {} and owner_id = {} order by id desc", what, &table, &now, &user)
    : w->by_id ? an_data_do_in(b, rows, NULL, e, "select %t from asaan_trash where table_name = {} and with_id is null and ends_at > {} and row_id = {} order by id desc", what, &table, &now, &id)
    : an_data_do_in(b, rows, NULL, e, "select %t from asaan_trash where table_name = {} and with_id is null and ends_at > {} order by id desc", what, &table, &now);
  an_release(name);
  return ok;
}

// db.trash<Product>(): the newest one first.
static an_list *an_data_trash(an_database *b, const an_type *list, const an_db_table *t, const an_data_which *w, int line) {
  an_db_rows rows, old;
  an_db_error e = {0};
  if (!an_trash_find(b, "data", t, w, &rows, &e)) return an_data_fail(b, &e, line), NULL;
  an_past_columns(t, &old);
  bool ok = true;
  for (int64_t i = 0; ok && i < rows.count; i++) ok = an_past_read(t, rows.cells[i].s, &old, &e);
  int *columns = ok ? an_data_columns(list->item, &old, NULL, false, &e) : NULL;
  an_list *l = columns ? an_new_list(list, rows.count) : NULL;
  for (int64_t i = 0; l && i < rows.count; i++) {
    void *object = an_data_object(list->item, &old, i, columns, &e);
    if (object) ((void **)l->data)[l->len++] = object;
    else an_drop(l), l = NULL;
  }
  free(columns);
  an_db_rows_free(&old);
  an_db_rows_free(&rows);
  if (!l) an_data_fail(b, &e, line);
  return l;
}

// The table of a row that went together with one of `t`.
static const an_db_table *an_past_table(const an_db_table *t, const an_str *name, int depth) {
  if (an_is_name(name, t->name)) return t;
  const an_db_table *found = NULL;
  for (int i = 0; depth < 20 && !found && i < t->child_count; i++) if (t->children[i].table != t) found = an_past_table(t->children[i].table, name, depth + 1);
  return found;
}

static bool an_trash_back(an_database *b, const an_db_table *t, an_str *data, an_db_error *e) {
  an_db_rows row;
  an_past_columns(t, &row);
  bool ok = an_past_read(t, data, &row, e);
  if (ok) {
    an_data_sql s = {.base = b};
    an_data_put(&s, "insert into "), an_data_put_name(&s, t->name), an_data_put(&s, " (");
    for (int i = 0; i < t->count; i++) an_data_put(&s, i ? ", " : ""), an_data_put_name(&s, t->fields[i].name);
    an_data_put(&s, b->kind == AN_DB_POSTGRES ? ") overriding system value values (" : ") values (");
    for (int i = 0; i < t->count; i++) an_data_put(&s, i ? "," : ""), an_data_put_value(&s, row.cells[i]);
    an_data_put(&s, ")");
    ok = an_data_go(&s, NULL, 0, NULL, e) && (!t->history || an_history_put(b, t, "restored", &row, 0, NULL, e));
  }
  an_db_rows_free(&row);
  if (ok || (e->kind != AN_DB_UNIQUE && e->kind != AN_DB_REFERENCE)) return ok;
  an_str *why = e->message;
  e->message = NULL;
  an_db_fail(e, e->kind, "A row of `%s` cannot come back from the trash, because %s. %.*s", t->name, e->kind == AN_DB_UNIQUE ? "another row has the same value now" : "it belongs to a row that does not exist any more", why ? (int)why->len : 0, why ? why->data : "");
  if (why) an_db_disown(why);
  return false;
}

// db.restore<Product>(id): gives 1, or 0 when it is not in the trash.
static int64_t an_data_restore(an_database *b, const an_db_table *t, const an_data_which *w, int line) {
  an_db_error e = {0};
  an_db_rows found = {0}, all = {0};
  int64_t gone = 0;
  an_data_begin(b, line);
  if (an_failure) return 0;
  bool ok = an_trash_find(b, "id", t, w, &found, &e);
  if (ok && found.count) {
    an_db_value id = an_db_int(found.cells[0].i);
    ok = an_data_do_in(b, &all, NULL, &e, "select table_name, data from asaan_trash where id = {} or with_id = {} order by with_id is not null, id desc", &id, &id) // the row itself, and then the last one that went
      && an_data_do_in(b, NULL, &gone, &e, "delete from asaan_trash where id = {}", &id) && (!gone || an_trash_drop(b, id.i, NULL, &e));
    for (int64_t i = 0; ok && gone && i < all.count; i++) {
      const an_db_table *table = an_past_table(t, all.cells[i * 2].s, 0);
      if (!table) ok = an_db_fail(&e, AN_DB_BAD_USE, "The row had rows in `%.*s`, and that table does not belong to `%s` any more", (int)all.cells[i * 2].s->len, all.cells[i * 2].s->data, t->name);
      else ok = an_trash_back(b, table, all.cells[i * 2 + 1].s, &e);
    }
  }
  an_db_rows_free(&found);
  an_db_rows_free(&all);
  if (ok && gone && t->limit && w->own && !an_data_limit(b, t, w->user, 0, line)) return an_data_undo(b), 0;
  if (ok) return an_data_commit(b, line), gone;
  an_data_undo(b);
  return an_data_fail(b, &e, line), 0;
}

// db.deleteForever<Product>(id): the row, or the one in the trash. Nothing of it stays, also not in the trash.
static int64_t an_data_delete_forever(an_database *b, const an_db_table *t, const an_data_which *w, int line) {
  an_db_error e = {0};
  an_db_rows found = {0};
  int64_t gone = 0;
  an_data_begin(b, line);
  if (an_failure) return 0;
  bool ok = an_data_remove(b, t, w, true, &gone, &e) && (!an_trash_used || an_trash_find(b, "id", t, w, &found, &e));
  for (int64_t i = 0; ok && i < found.count; i++) {
    an_db_rows with = {0};
    an_db_value id = an_db_int(found.cells[i].i);
    ok = an_data_do_in(b, &with, NULL, &e, "select table_name, row_id from asaan_trash where id = {} or with_id = {}", &id, &id) && an_trash_drop(b, id.i, NULL, &e);
    for (int64_t k = 0; ok && k < with.count; k++) {
      const an_db_table *table = an_past_table(t, with.cells[k * 2].s, 0);
      if (table) ok = an_history_forget(b, table, with.cells[k * 2 + 1].i, &e) && an_trash_follow(b, table, with.cells[k * 2 + 1].i, true, 0, &e);
    }
    an_db_rows_free(&with);
    gone++;
  }
  an_db_rows_free(&found);
  if (ok) return an_data_commit(b, line), gone;
  an_data_undo(b);
  return an_data_fail(b, &e, line), 0;
}

// db.history<Product>(id): one line for each field that changed, the newest first.
static an_list *an_data_history(an_database *b, const an_type *list, const an_type *object, const an_db_table *t, const an_data_which *w, int line) {
  static const char *const names[] = {"time", "what", "field", "old", "new", "user_id", "place"};
  an_db_error e = {0};
  an_db_rows rows = {0}, lines = {.max_rows = AN_DB_MAX_ROWS};
  an_str *name = an_from_c(t->name);
  an_db_value table = an_db_text(name), id = an_db_int(w->id), user = an_db_int(w->user), now = an_data_now(AN_DB_INT);
  bool ok = w->owner ? an_data_do_in(b, &rows, NULL, &e, "select made_at, what, user_id, place, changes from asaan_history where table_name = {} and row_id = {} and owner_id = {} and (ends_at is null or ends_at > {}) order by id desc", &table, &id, &user, &now)
    : an_data_do_in(b, &rows, NULL, &e, "select made_at, what, user_id, place, changes from asaan_history where table_name = {} and row_id = {} and (ends_at is null or ends_at > {}) order by id desc", &table, &id, &now);
  an_release(name);
  if (!ok) return an_data_fail(b, &e, line), NULL;
  an_db_set_columns(&lines, 7);
  for (int i = 0; i < 7; i++) an_db_set_name(&lines, i, names[i]);
  for (int64_t r = 0; ok && r < rows.count; r++) {
    const an_db_value *c = &rows.cells[r * 5];
    an_json changes;
    an_json_error wrong;
    if (!an_json_parse(c[4].s, NULL, &changes, &wrong)) continue;
    for (int k = 0; ok && (k + 2 < changes.count || !k); k += 3) {
      ok = an_db_new_row(&lines, &e);
      if (!ok) break;
      an_db_add(&lines, c[0]);
      an_db_add(&lines, an_db_text(an_db_own(c[1].s->data, c[1].s->len)));
      const char *field = "";
      for (int i = 0; k + 2 < changes.count && i < t->count; i++) { // passwordHash, and not password_hash
        char column[256];
        an_data_name(object->fields[i].name, column, sizeof column);
        if (an_is_name(changes.items[k].text, column)) field = object->fields[i].name;
      }
      const an_str *text = !*field && k + 2 < changes.count ? changes.items[k].text : NULL; // the class has it no more
      an_db_add(&lines, an_db_text(text ? an_db_own(text->data, text->len) : an_db_own(field, (int64_t)strlen(field))));
      for (int i = 1; i < 3; i++) {
        const an_json *v = k + 2 < changes.count ? &changes.items[k + i] : NULL;
        an_db_add(&lines, v && v->kind == AN_JSON_TEXT ? an_db_text(an_db_own(v->text->data, v->text->len)) : an_db_null());
      }
      an_db_add(&lines, c[2]);
      an_db_add(&lines, an_db_text(an_db_own(c[3].s->data, c[3].s->len)));
    }
    an_json_free(&changes);
  }
  int *columns = ok ? an_data_columns(list->item, &lines, NULL, false, &e) : NULL;
  an_list *l = columns ? an_new_list(list, lines.count) : NULL;
  for (int64_t i = 0; l && i < lines.count; i++) {
    void *one = an_data_object(list->item, &lines, i, columns, &e);
    if (one) ((void **)l->data)[l->len++] = one;
    else an_drop(l), l = NULL;
  }
  free(columns);
  an_db_rows_free(&lines);
  an_db_rows_free(&rows);
  if (!l) an_data_fail(b, &e, line);
  return l;
}

// What was in the trash or the history long enough. When a database is opened, and each hour in a website.
static void an_past_clean_in(an_database *b) {
  an_db_error e = {0};
  an_db_value now = an_data_now(AN_DB_INT);
  if ((an_trash_used && !an_data_do_in(b, NULL, NULL, &e, "delete from asaan_trash where ends_at <= {}", &now)) || (an_history_used && !an_data_do_in(b, NULL, NULL, &e, "delete from asaan_history where ends_at <= {}", &now)))
    fprintf(stderr, "Error: old rows could not be removed from the trash or the history. %.*s\n", e.message ? (int)e.message->len : 0, e.message ? e.message->data : "");
  an_db_error_free(&e);
}
static void an_past_clean(void) { AN_EACH_DATABASE(b) if (b == &an_db_main || b->ready) an_past_clean_in(b); }
