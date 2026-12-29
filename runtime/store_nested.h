// Data of other tables in one answer: class OrderView extends Order { customer: User  items: [OrderItem] }
// Every kind of data takes one command for up to 512 rows, never one for each row. A part of store.h, which includes it.

#define AN_DATA_PART 512 // ids in one command

typedef struct { int64_t id, at; } an_data_pair; // at: which object
static int an_data_by_id(const void *a, const void *b) {
  const an_data_pair *x = a, *y = b;
  return x->id != y->id ? (x->id > y->id) - (x->id < y->id) : (x->at > y->at) - (x->at < y->at);
}
static int64_t an_data_first(const an_data_pair *pairs, int64_t count, int64_t id) { // the first pair with this id, or `count`
  int64_t low = 0, high = count;
  while (low < high) {
    int64_t middle = (low + high) / 2;
    if (pairs[middle].id < id) low = middle + 1; else high = middle;
  }
  return low < count && pairs[low].id == id ? low : count;
}

// (1,2,3): the number of values is 1, 2, 4, 8 ... so that the database sees only a few different commands, and keeps them ready.
static void an_data_put_ids(an_data_sql *s, const int64_t *ids, int count) {
  int room = 1;
  while (room < count) room *= 2;
  an_data_put(s, "(");
  for (int i = 0; i < room; i++) {
    if (i) an_data_put(s, ",");
    an_data_put_value(s, an_db_int(ids[i < count ? i : count - 1]));
  }
  an_data_put(s, ")");
}

static void an_data_put_related(an_data_sql *s, const an_db_related *r, const int64_t *ids, int count, const an_data_which *w) {
  const an_db_table *t = r->table;
  const char *id = "id", *key;
  for (int i = 0; i < t->count; i++) if (t->fields[i].automatic) id = t->fields[i].name;
  key = r->kind == AN_DB_ONE ? id : t->fields[r->key].name;
  if (r->kind == AN_DB_COUNT) an_data_put(s, "select "), an_data_put_name(s, key), an_data_put(s, ", count(*) from ");
  else an_data_put(s, "select * from ");
  an_data_put_name(s, t->name);
  an_data_put(s, " where ");
  if (r->kind == AN_DB_LATEST) an_data_put_name(s, id), an_data_put(s, " in (select max("), an_data_put_name(s, id), an_data_put(s, ") from "), an_data_put_name(s, t->name), an_data_put(s, " where ");
  an_data_put_name(s, key);
  an_data_put(s, " in ");
  an_data_put_ids(s, ids, count);
  if (r->owner && w && w->own) an_data_put(s, " and "), an_data_put_name(s, r->owner), an_data_put(s, " = "), an_data_put_value(s, an_db_int(w->user));
  if (r->kind == AN_DB_COUNT || r->kind == AN_DB_LATEST) an_data_put(s, " group by "), an_data_put_name(s, key);
  if (r->kind == AN_DB_LATEST) an_data_put(s, ")");
  if (r->kind == AN_DB_MANY) an_data_put(s, " order by "), an_data_put_name(s, id);
}

static bool an_data_nest(an_database *b, const an_type *t, const an_db_view *v, void **objects, int64_t count, const an_data_which *w, an_db_error *e);

// The rows of one command, for the objects in `pairs`.
static bool an_data_take_related(an_database *b, const an_type *t, const an_db_related *r, void **objects, const an_data_pair *pairs, int64_t pair_count, const an_db_rows *rows, const an_data_which *w, an_db_error *e) {
  const an_field *field = &t->fields[r->field];
  if (r->kind == AN_DB_COUNT) {
    for (int64_t i = 0; i < rows->count; i++) {
      int64_t id, n;
      if (!an_db_read_int(rows, i, 0, &id, e) || !an_db_read_int(rows, i, 1, &n, e)) return false;
      for (int64_t k = an_data_first(pairs, pair_count, id); k < pair_count && pairs[k].id == id; k++) *(int64_t *)((char *)objects[pairs[k].at] + field->offset) = n;
    }
    return true;
  }
  if (!rows->count) return true;
  int key = -1;
  for (int i = 0; i < r->table->count; i++) if (r->kind == AN_DB_ONE ? r->table->fields[i].automatic : i == r->key) key = an_db_column(rows, r->table->fields[i].name);
  int *columns = an_data_columns(r->type, rows, r->nested, false, e);
  if (!columns || key < 0) return free(columns), columns ? an_db_fail(e, AN_DB_BAD_USE, "The table `%s` has no column for `%s`", r->table->name, field->name) : false;
  void **made = an_db_zeroed(rows->count, sizeof *made);
  int64_t *ids = an_db_zeroed(rows->count, sizeof *ids), *sizes = an_db_zeroed(pair_count, sizeof *sizes);
  bool ok = true;
  for (int64_t i = 0; ok && i < rows->count; i++) {
    ok = an_db_read_int(rows, i, key, &ids[i], e) && (made[i] = an_data_object(r->type, rows, i, columns, e)) != NULL;
    for (int64_t k = ok ? an_data_first(pairs, pair_count, ids[i]) : pair_count; k < pair_count && pairs[k].id == ids[i]; k++) sizes[k]++;
  }
  if (ok && r->nested) ok = an_data_nest(b, r->type, r->nested, made, rows->count, w, e);
  for (int64_t i = 0; ok && i < rows->count; i++) {
    bool given = false; // the first place gets the object itself, all others share it
    for (int64_t k = an_data_first(pairs, pair_count, ids[i]); k < pair_count && pairs[k].id == ids[i]; k++) {
      void **place = (void **)((char *)objects[pairs[k].at] + field->offset);
      if (r->kind == AN_DB_MANY) {
        if (!*place) *place = an_new_list(field->type, sizes[k]);
        an_list *l = *place;
        ((void **)l->data)[l->len++] = given ? an_share(made[i]) : made[i];
      } else if (!*place) *place = given ? an_share(made[i]) : made[i];
      else continue;
      given = true;
    }
    if (given) made[i] = NULL;
  }
  for (int64_t i = 0; i < rows->count; i++) an_drop(made[i]);
  free(made);
  free(ids);
  free(sizes);
  free(columns);
  return ok;
}

static bool an_data_nest(an_database *b, const an_type *t, const an_db_view *v, void **objects, int64_t count, const an_data_which *w, an_db_error *e) {
  bool ok = true;
  if (!count) return true;
  an_data_pair *pairs = an_db_zeroed(count, sizeof *pairs);
  for (int i = 0; ok && i < v->count; i++) {
    const an_db_related *r = &v->related[i];
    const an_field *from = &t->fields[r->kind == AN_DB_ONE ? r->key : v->id], *field = &t->fields[r->field];
    int64_t n = 0, ids[AN_DATA_PART];
    for (int64_t k = 0; k < count; k++) {
      const char *place = (const char *)objects[k] + from->offset;
      if (!an_is_null(from->type, place)) pairs[n++] = (an_data_pair){*(const int64_t *)an_inside(from->type, place), k};
    }
    qsort(pairs, (size_t)n, sizeof *pairs, an_data_by_id);
    for (int64_t k = 0; ok && k < n;) {
      int have = 0;
      for (; k < n && have < AN_DATA_PART; k++) if (!k || pairs[k].id != pairs[k - 1].id) ids[have++] = pairs[k].id;
      if (!have) break;
      const char *const tables[] = {r->table->name, NULL};
      an_data_sql s = {.base = b, .keep = w ? w->keep : 0, .tables = tables};
      an_db_rows rows;
      an_data_put_related(&s, r, ids, have, w);
      ok = an_data_go(&s, &rows, AN_DB_MAX_ROWS, NULL, e);
      if (!ok) break;
      ok = an_data_take_related(b, t, r, objects, pairs, n, &rows, w, e);
      an_db_rows_free(&rows);
    }
    for (int64_t k = 0; ok && k < count; k++) {
      void **place = (void **)((char *)objects[k] + field->offset);
      if (r->kind == AN_DB_MANY && !*place) *place = an_new_list(field->type, 0);
      if (r->kind == AN_DB_ONE && !r->maybe && !*place) ok = an_db_fail(e, AN_DB_BAD_USE, "`%s` of a `%s` was not found in the table `%s`%s", field->name, t->name, r->table->name, r->owner && w && w->own ? ", because the row belongs to another user" : "");
    }
  }
  free(pairs);
  return ok;
}

// ---------- One state of the database for several commands ----------

// Opens a transaction that only reads, unless one is open already. Others can still save.
static bool an_data_snapshot(an_database *b, an_db_error *e) {
  if (an_data_open(b)) return false;
  an_data_seat *s = an_data_take(b, false);
  bool ok = s->db != NULL && an_db_ready(s->db, &s->error);
  if (ok) {
    s->starting = true;
    ok = an_db_exec(s->db, b->kind == AN_DB_SQLITE ? "begin" : b->kind == AN_DB_MYSQL ? "start transaction with consistent snapshot, read only" : "begin isolation level repeatable read read only", &s->error);
    if (ok) s->db->in_transaction = true;
    s->starting = false;
  }
  if (!ok) *e = s->error, s->error = (an_db_error){0};
  if (ok) {
#ifdef AN_TASK_H
    s->task = an_task_now;
#endif
    s->reading = true;
    s->depth = 1;
  }
  an_data_give(s);
#ifdef AN_TASK_H
  if (ok && an_task_now) an_data_remember(an_data_undo_seat, s);
#endif
  return ok;
}

// ---------- `delete together` ----------

#include "past.h"

// The ids of the rows of `t` whose `key` is one of `ids`.
static bool an_data_child_ids(an_database *b, const an_db_child *child, const char *own, const int64_t *ids, int64_t count, int64_t **out, int64_t *found, an_db_error *e) {
  int64_t room = 0;
  *out = NULL, *found = 0;
  for (int64_t at = 0; at < count; at += AN_DATA_PART) {
    an_data_sql s = {.base = b};
    an_db_rows rows;
    an_data_put(&s, "select ");
    an_data_put_name(&s, own);
    an_data_put(&s, " from ");
    an_data_put_name(&s, child->table->name);
    an_data_put(&s, " where ");
    an_data_put_name(&s, child->table->fields[child->key].name);
    an_data_put(&s, " in ");
    an_data_put_ids(&s, ids + at, (int)(count - at < AN_DATA_PART ? count - at : AN_DATA_PART));
    if (!an_data_go(&s, &rows, AN_DB_MAX_ROWS, NULL, e)) return false;
    if (*found + rows.count > room) {
      room = (*found + rows.count) * 2;
      int64_t *more = realloc(*out, (size_t)room * sizeof **out);
      if (!more) an_stop(0, "The computer is out of memory");
      *out = more;
    }
    bool ok = true;
    for (int64_t i = 0; ok && i < rows.count; i++) ok = an_db_read_int(&rows, i, 0, *out + (*found)++, e);
    an_db_rows_free(&rows);
    if (!ok) return false;
  }
  return true;
}

// `way`: they go to the trash, see past.h.
static bool an_data_delete_ids(an_database *b, const an_db_table *t, const char *column, const int64_t *ids, int64_t count, int depth, an_past_way *way, int64_t *changed, an_db_error *e) {
  if (depth > 200) return an_db_fail(e, AN_DB_BAD_USE, "The rows of `%s` point to each other in a circle, so they cannot be deleted together", t->name);
  for (int i = 0; count && i < t->child_count; i++) {
    const an_db_child *child = &t->children[i];
    const char *key = child->table->fields[child->key].name, *own = "id";
    int64_t *found = NULL, many = 0;
    if (!child->table->child_count) {
      if (!an_data_delete_ids(b, child->table, key, ids, count, depth + 1, way, NULL, e)) return false;
      continue;
    }
    for (int k = 0; k < child->table->count; k++) if (child->table->fields[k].automatic) own = child->table->fields[k].name;
    bool ok = an_data_child_ids(b, child, own, ids, count, &found, &many, e) && an_data_delete_ids(b, child->table, own, found, many, depth + 1, way, NULL, e);
    free(found);
    if (!ok) return false;
  }
  for (int64_t i = 0; an_trash_used && !(way && way->ends) && t->child_count && i < count; i++) if (!an_trash_follow(b, t, ids[i], way != NULL, 0, e)) return false;
  for (int64_t at = 0; at < count; at += AN_DATA_PART) {
    an_data_sql s = {.base = b};
    int64_t gone = 0;
    if ((depth || !way || !way->ends) && !an_past_keep(b, t, column, ids + at, (int)(count - at < AN_DATA_PART ? count - at : AN_DATA_PART), way, e)) return false;
    an_data_put(&s, "delete from ");
    an_data_put_name(&s, t->name);
    an_data_put(&s, " where ");
    an_data_put_name(&s, column);
    an_data_put(&s, " in ");
    an_data_put_ids(&s, ids + at, (int)(count - at < AN_DATA_PART ? count - at : AN_DATA_PART));
    if (!an_data_go(&s, NULL, 0, &gone, e)) return false;
    if (changed) *changed += gone;
  }
  return true;
}
