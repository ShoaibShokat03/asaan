// Websites: connects a program to the web server, JSON and the database.
// The compiler writes the list of routes and tables, and calls the functions here.
#ifndef AN_WEB_H
#define AN_WEB_H
#include "runtime.h"
#include "json.h"
#include "http.h"
#include "db.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Rows and objects ----------

static an_db *an_data; // the database of this program

static void an_data_fail(an_db_error *e, int line) {
  an_fail(e->message ? e->message : an_from_c("The database did not answer"), false, line);
  e->message = NULL;
}

// The value stays with its owner until the command has finished.
static an_db_value an_sql_value(const an_type *t, const void *place) {
  if (an_is_null(t, place)) return an_db_null();
  place = an_inside(t, place);
  switch (t->kind) {
    case AN_BOOL: return an_db_bool(*(const bool *)place);
    case AN_INT: return an_db_int(*(const int64_t *)place);
    case AN_FLOAT: return an_db_float(*(const double *)place);
    case AN_DECIMAL: return an_db_decimal(*(const an_dec *)place);
    case AN_TEXT: return an_db_text(*(an_str *const *)place);
    default: an_stop(0, "This kind of value cannot be saved in a database");
  }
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

static size_t an_object_size(const an_type *t) {
  size_t size = sizeof(an_head);
  for (int i = 0; i < t->field_count; i++) {
    size_t end = t->fields[i].offset + t->fields[i].type->size;
    if (end > size) size = end;
  }
  return (size + 15) & ~(size_t)15;
}

static bool an_data_read(const an_type *t, void *place, const an_db_rows *r, int64_t row, int column, an_db_error *e) {
  if (t->maybe && an_db_is_null(r, row, column)) return true; // the memory is already empty
  void *inside = (void *)an_inside(t, place);
  bool ok;
  switch (t->kind) {
    case AN_BOOL: ok = an_db_read_bool(r, row, column, inside, e); break;
    case AN_INT: ok = an_db_read_int(r, row, column, inside, e); break;
    case AN_FLOAT: ok = an_db_read_float(r, row, column, inside, e); break;
    case AN_DECIMAL: ok = an_db_read_decimal(r, row, column, inside, e); break;
    case AN_TEXT: ok = an_db_read_text(r, row, column, inside, e); break;
    default: return an_db_fail(e, AN_DB_BAD_USE, "A field of type %s cannot be read from a database", t->name);
  }
  if (ok && t->maybe && t->kind != AN_TEXT) *(bool *)place = true;
  return ok;
}

static void *an_data_object(const an_type *t, const an_db_rows *r, int64_t row, an_db_error *e) {
  char name[256];
  char *object = an_new(t, an_object_size(t));
  for (int i = 0; i < t->field_count; i++) {
    const an_field *f = &t->fields[i];
    an_data_name(f->name, name, sizeof name);
    int column = an_db_column(r, name);
    if (column < 0) an_db_fail(e, AN_DB_BAD_USE, "The result has no column `%s`, but %s needs it. Add it to the `select`", name, t->name);
    if (column < 0 || !an_data_read(f->type, object + f->offset, r, row, column, e)) {
      an_drop(object);
      return NULL;
    }
  }
  return object;
}

static an_list *an_data_all(const an_type *list, const an_query *q, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  if (!an_db_all(an_data, q, &rows, &e)) return an_data_fail(&e, line), NULL;
  an_list *l = an_new_list(list, rows.count);
  for (int64_t i = 0; i < rows.count; i++) {
    void *object = an_data_object(list->item, &rows, i, &e);
    if (!object) {
      an_drop(l);
      an_db_rows_free(&rows);
      return an_data_fail(&e, line), NULL;
    }
    ((void **)l->data)[l->len++] = object;
  }
  an_db_rows_free(&rows);
  return l;
}

static void *an_data_one(const an_type *object, const an_query *q, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  void *result = NULL;
  if (!an_db_one(an_data, q, &rows, &e)) return an_data_fail(&e, line), NULL;
  if (rows.count && !(result = an_data_object(object, &rows, 0, &e))) an_data_fail(&e, line);
  an_db_rows_free(&rows);
  return result;
}

static void an_data_run(const an_query *q, int line) {
  an_db_error e = {0};
  if (!an_db_run(an_data, q, NULL, &e)) an_data_fail(&e, line);
}

static void *an_data_insert(const an_type *object, const an_db_table *table, int count, const int *fields, const an_db_value *values, int line) {
  an_db_rows rows;
  an_db_error e = {0};
  if (!an_db_insert(an_data, table, count, fields, values, &rows, &e)) return an_data_fail(&e, line), NULL;
  void *result = an_data_object(object, &rows, 0, &e);
  if (!result) an_data_fail(&e, line);
  an_db_rows_free(&rows);
  return result;
}

// ---------- Opening the database ----------

// Does the database have this table, with all the fields that the program uses?
static bool an_data_has_table(const an_db_table *t, an_db_error *e) {
  an_db_buf b = {0};
  an_db_puts(&b, "select ");
  for (int i = 0; i < t->count; i++) {
    if (i) an_db_puts(&b, ", ");
    an_db_put_name(&b, an_data->kind, t->name);
    an_db_puts(&b, ".");
    an_db_put_name(&b, an_data->kind, t->fields[i].name);
  }
  an_db_puts(&b, " from ");
  an_db_put_name(&b, an_data->kind, t->name);
  an_db_puts(&b, " where 1 = 0");
  an_str *sql = an_db_finish(&b);
  an_query q = {0, &sql, NULL, 0};
  bool ok = an_db_run(an_data, &q, NULL, e);
  an_release(sql);
  return ok;
}

static bool an_data_make_table(const an_db_table *t, an_db_error *e) {
  an_str *sql = an_db_table_sql(an_data->kind, t, e);
  if (!sql) return false;
  an_query q = {0, &sql, NULL, 0};
  bool ok = an_db_run(an_data, &q, NULL, e);
  an_release(sql);
  return ok;
}

static _Noreturn void an_data_stop(an_db_error *e) {
  char b[1200];
  snprintf(b, sizeof b, "%.*s", e->message ? (int)(e->message->len > 1100 ? 1100 : e->message->len) : 0, e->message ? e->message->data : "");
  an_stop(0, b);
}

// Opens the database from the setting DATABASE_URL, or the file app.db, and makes missing
// tables. Tests get their own empty database, so they cannot change real data.
static void an_data_start(const an_db_table *const *tables, int count, bool is_test) {
  an_db_error e = {0};
  an_str *url = is_test ? an_from_c("sqlite::memory:") : an_db_env(L"DATABASE_URL");
  if (!url->len) an_release(url), url = an_from_c("sqlite:app.db");
  an_str *password = is_test ? NULL : an_db_env(L"DATABASE_PASSWORD");
  an_data = an_db_open(url, password, &e);
  an_db_wipe(url->data, (size_t)url->len);
  an_release(url);
  if (password) an_db_wipe(password->data, (size_t)password->len), an_release(password);
  if (!an_data) an_data_stop(&e);

  // A table can point to another one that comes later, so this goes around until nothing changes.
  bool *done = an_db_zeroed(count, sizeof *done);
  for (int left = count, before = count + 1; left && left < before;) {
    before = left;
    for (int i = 0; i < count; i++) {
      if (done[i]) continue;
      done[i] = an_data_has_table(tables[i], &e) || an_data_make_table(tables[i], &e);
      an_db_error_free(&e);
      left -= done[i];
    }
  }
  for (int i = 0; i < count; i++) {
    if (done[i]) continue;
    char b[400];
    snprintf(b, sizeof b, "The table `%s` could not be made, or it already exists with other fields than in the program", tables[i]->name);
    an_db_close(an_data);
    an_stop(0, b);
  }
  free(done);
}

static void an_data_end(void) {
  if (an_data) an_db_close(an_data);
  an_data = NULL;
}

// ---------- JSON from any value ----------

#define AN_WEB_DEPTH 60

static void an_web_put_name(an_json_out *o, const char *name) {
  an_str *s = an_from_c(name);
  an_json_put_text(o, s);
  an_release(s);
}

// False when it is too deep, which also happens when a value leads back to itself.
static bool an_web_json(an_json_out *o, const an_type *t, const void *place, int depth) {
  if (depth > AN_WEB_DEPTH) return false;
  if (an_is_null(t, place)) return an_json_put_null(o), true;
  place = an_inside(t, place);
  const void *p = t->kind >= AN_TEXT ? *(void *const *)place : NULL;
  bool ok = true;
  switch (t->kind) {
    case AN_BOOL: an_json_put_bool(o, *(const bool *)place); break;
    case AN_INT: an_json_put_int(o, *(const int64_t *)place); break;
    case AN_FLOAT: an_json_put_float(o, *(const double *)place); break;
    case AN_DECIMAL: an_json_put_dec(o, *(const an_dec *)place); break;
    case AN_TEXT: an_json_put_text(o, p); break;
    case AN_LIST: {
      const an_list *l = p;
      an_json_open(o, '[');
      for (int64_t i = 0; ok && i < l->len; i++) ok = an_web_json(o, t->item, l->data + (size_t)i * t->item->size, depth + 1);
      an_json_close(o, ']');
      break;
    }
    case AN_MAP: {
      const an_map *m = p;
      an_json_open(o, '{');
      for (int64_t i = 0; ok && i < m->used; i++) {
        if (!m->hashes[i]) continue;
        an_buf name = {0};
        if (t->key->kind == AN_TEXT) an_put(&name, m->keys[i].s->data, m->keys[i].s->len);
        else an_put_value(&name, t->key, &m->keys[i]);
        an_json_put_name(o, name.len ? name.data : "", name.len);
        free(name.data);
        ok = an_web_json(o, t->item, m->values + (size_t)i * t->item->size, depth + 1);
      }
      an_json_close(o, '}');
      break;
    }
    case AN_ENUM: {
      const an_enum *e = p;
      const an_choice *c = &t->choices[e->choice];
      if (!c->field_count) {
        an_web_put_name(o, c->name);
        break;
      }
      an_json_open(o, '{');
      an_json_put_name(o, c->name, (int64_t)strlen(c->name));
      an_json_open(o, '{');
      for (int i = 0; ok && i < c->field_count; i++) {
        an_json_put_name(o, c->fields[i].name, (int64_t)strlen(c->fields[i].name));
        ok = an_web_json(o, c->fields[i].type, (const char *)e + c->fields[i].offset, depth + 1);
      }
      an_json_close(o, '}');
      an_json_close(o, '}');
      break;
    }
    case AN_OBJECT: // only what the declared type has, so a child class cannot show more by accident
      an_json_open(o, '{');
      for (int i = 0; ok && i < t->field_count; i++) {
        const an_field *f = &t->fields[i];
        if (f->is_private) continue;
        an_json_put_name(o, f->name, (int64_t)strlen(f->name));
        ok = an_web_json(o, f->type, (const char *)p + f->offset, depth + 1);
      }
      an_json_close(o, '}');
      break;
    default: return false;
  }
  return ok;
}

// ---------- Safe HTML ----------

static void an_web_escape(an_buf *b, const char *s, int64_t len) {
  int64_t from = 0;
  for (int64_t i = 0; i < len; i++) {
    const char *safe = s[i] == '&' ? "&amp;" : s[i] == '<' ? "&lt;" : s[i] == '>' ? "&gt;" : s[i] == '"' ? "&quot;" : s[i] == '\'' ? "&#39;" : !s[i] ? "\xEF\xBF\xBD" : NULL;
    if (!safe) continue;
    an_put(b, s + from, i - from);
    an_put_c(b, safe);
    from = i + 1;
  }
  an_put(b, s + from, len - from);
}

// A page of this site, or a normal link. Not javascript: or data:, which can run code.
static bool an_web_link_ok(const an_str *s) {
  static const char *const starts[] = {"http://", "https://", "mailto:", "tel:"};
  for (int64_t i = 0; i < s->len; i++)
    if ((unsigned char)s->data[i] < 0x20 || s->data[i] == 0x7F) return false;
  if (s->len && s->data[0] == ' ') return false;
  for (size_t k = 0; k < sizeof starts / sizeof *starts; k++) {
    int64_t n = (int64_t)strlen(starts[k]), i = 0;
    while (i < n && i < s->len && an_lower(s->data[i]) == starts[k][i]) i++;
    if (i == n) return true;
  }
  for (int64_t i = 0; i < s->len && !strchr("/?#", s->data[i]); i++)
    if (s->data[i] == ':') return false;
  return true;
}

static void an_web_put_link(an_buf *b, const an_str *s) {
  if (an_web_link_ok(s)) an_web_escape(b, s->data, s->len);
  else an_put_c(b, "#");
}

static void an_web_put_part(an_buf *b, const an_str *s) { // of an address: everything special becomes %XX
  for (int64_t i = 0; i < s->len; i++) {
    unsigned char c = (unsigned char)s->data[i];
    char code[4];
    bool plain = (c >= '0' && c <= '9') || (an_lower((char)c) >= 'a' && an_lower((char)c) <= 'z') || (c && strchr("-_.~", c));
    snprintf(code, sizeof code, plain ? "%c" : "%%%02X", c);
    an_put_c(b, code);
  }
}

// html"..." with n values between n + 1 pieces. The compiler found the place of each value.
static an_str *an_html(int n, an_str *const *pieces, const char *places, an_str *const *values) {
  an_buf b = {0};
  for (int i = 0; i <= n; i++) {
    an_put(&b, pieces[i]->data, pieces[i]->len);
    if (i == n) break;
    if (places[i] == 'h') an_put(&b, values[i]->data, values[i]->len);
    else if (places[i] == 'u') an_web_put_link(&b, values[i]);
    else if (places[i] == 'p') an_web_put_part(&b, values[i]);
    else an_web_escape(&b, values[i]->data, values[i]->len);
  }
  return an_buf_text(&b);
}

// ---------- One visit ----------

typedef struct an_web_call an_web_call;
typedef struct { const char *name; const an_type *type; } an_web_input;

typedef struct {
  const char *method, *path; // the path can have parts such as {id}
  bool is_page;
  int input_count;
  const an_web_input *inputs;
  void (*run)(an_web_call *call);
} an_web_route;

struct an_web_call {
  const an_http_request *request;
  const an_web_route *route;
  an_http_pairs form;    // from a normal form
  an_json json;          // or from a JSON body
  bool has_form, has_json, wants_page;
  int status;            // 0 while everything is fine
  char problem[400];     // for the visitor, when `status` is set
  an_str *title, *go_to, *answer;
  an_buf body;
};

typedef struct { const an_web_route *routes; int count; } an_web_site;

static an_web_call *an_web_now;
static void *an_web_end[5]; // where to go on when a visit stops with an error
static char an_web_stop_message[1024];
static int an_web_stop_line;
static bool an_web_stopped;

static void an_web_on_stop(int line, const char *message) {
  if (!an_web_now || !line) return; // line 0: something is wrong with the whole program
  snprintf(an_web_stop_message, sizeof an_web_stop_message, "%s", message);
  an_web_stop_line = line;
  __builtin_longjmp(an_web_end, 1);
}

static __attribute__((format(gnu_printf, 3, 4))) void an_web_refuse(an_web_call *c, int status, const char *format, ...) {
  va_list args;
  if (c->status) return; // the first problem is the one to show
  c->status = status;
  va_start(args, format);
  __mingw_vsnprintf(c->problem, sizeof c->problem, format, args);
  va_end(args);
}

// Takes the next part of a path such as /notes/5. False at the end.
static bool an_web_part(an_view *path, an_view *part) {
  if (!path->len) return false;
  path->data++, path->len--; // the /
  const char *end = path->len ? memchr(path->data, '/', (size_t)path->len) : NULL;
  *part = (an_view){path->data, end ? end - path->data : path->len};
  *path = (an_view){path->data + part->len, path->len - part->len};
  return true;
}

static bool an_web_is_input(an_view part) { return part.len > 2 && part.data[0] == '{'; }

static bool an_web_matches(const an_web_route *r, an_view path) {
  an_view want = an_view_of(r->path), a, b;
  for (;;) {
    bool more = an_web_part(&want, &a), has = an_web_part(&path, &b);
    if (more != has) return false;
    if (!more) return true;
    if (an_web_is_input(a) ? !b.len : a.len != b.len || memcmp(a.data, b.data, (size_t)a.len)) return false;
  }
}

// /notes/new is chosen before /notes/{id}.
static bool an_web_better(const an_web_route *r, const an_web_route *than) {
  an_view x = an_view_of(r->path), y = an_view_of(than->path), a, b;
  while (an_web_part(&x, &a) && an_web_part(&y, &b))
    if (an_web_is_input(a) != an_web_is_input(b)) return an_web_is_input(b);
  return false;
}

static bool an_web_path_value(const an_web_call *c, const char *name, an_view *value) {
  an_view want = an_view_of(c->route->path), path = an_str_view(c->request->path), a, b;
  while (an_web_part(&want, &a) && an_web_part(&path, &b))
    if (an_web_is_input(a) && a.len - 2 == (int64_t)strlen(name) && !memcmp(a.data + 1, name, (size_t)a.len - 2)) return *value = b, true;
  return false;
}

static bool an_web_reads_body(const an_web_call *c) { return strcmp(c->route->method, "GET") != 0; }

static an_str *an_web_text_value(const an_web_call *c, const char *name) {
  if (!an_web_reads_body(c)) return an_http_pairs_get(c->request->query, name);
  return c->has_form ? an_http_pairs_get(&c->form, name) : NULL;
}

// False: this input was not sent. A form sends empty text for a number field that was left empty.
static bool an_web_has(an_web_call *c, int input) {
  const an_web_input *in = &c->route->inputs[input];
  an_view value;
  if (an_web_path_value(c, in->name, &value)) return true;
  if (c->has_json) {
    const an_json *v = an_json_find(&c->json, in->name, (int64_t)strlen(in->name));
    return v && (v->kind != AN_JSON_NULL || in->type->maybe);
  }
  const an_str *s = an_web_text_value(c, in->name);
  return s && (s->len || in->type->kind == AN_TEXT);
}

static bool an_web_is_word(const an_str *s, const char *a, const char *b, const char *c) {
  an_view v = an_view_trim(an_str_view(s));
  return an_view_is(v, a) || an_view_is(v, b) || an_view_is(v, c);
}

static bool an_web_read_text(const an_type *t, const an_str *s, void *place) {
  if (t->kind == AN_TEXT) {
    an_str *copy = an_new_text(s->len);
    memcpy(copy->data, s->data, (size_t)s->len);
    *(an_str **)place = copy;
    return true;
  }
  if (t->kind == AN_BOOL) {
    *(bool *)place = an_web_is_word(s, "true", "on", "1");
    return *(bool *)place || an_web_is_word(s, "false", "off", "0");
  }
  an_str *number = an_trim(s);
  if (t->kind == AN_INT) *(int64_t *)place = an_parse_int(number, 0);
  else if (t->kind == AN_FLOAT) *(double *)place = an_parse_float(number, 0);
  else *(an_dec *)place = an_parse_dec(number, 0);
  an_release(number);
  if (!an_failure) return true;
  an_release(an_take_failure());
  return false;
}

static bool an_web_read_json(const an_type *t, const an_json *v, void *place) {
  switch (t->kind) {
    case AN_BOOL: return an_json_to_bool(v, place);
    case AN_INT: return an_json_to_int(v, place);
    case AN_FLOAT: return an_json_to_float(v, place);
    case AN_DECIMAL: return an_json_to_dec(v, place);
    case AN_TEXT: return v->kind == AN_JSON_TEXT && an_web_read_text(t, v->text, place);
    default: return false;
  }
}

// Gives the program its own value. False when it is missing or wrong; the visitor is told.
static bool an_web_read(an_web_call *c, int input, void *place) {
  static const char *const wanted[] = {"true or false", "a whole number", "a number", "a number", "text"};
  const an_web_input *in = &c->route->inputs[input];
  const an_type *t = in->type;
  an_view part;
  memset(place, 0, t->size);
  if (!an_web_has(c, input)) {
    if (!t->maybe) an_web_refuse(c, 400, "`%s` is missing", in->name);
    return t->maybe;
  }
  void *inside = (void *)an_inside(t, place);
  bool ok, from_path = an_web_path_value(c, in->name, &part);
  if (from_path) {
    an_str *s = an_new_text(part.len);
    memcpy(s->data, part.data, (size_t)part.len);
    ok = an_web_read_text(t, s, inside);
    an_release(s);
  } else if (c->has_json) {
    const an_json *v = an_json_find(&c->json, in->name, (int64_t)strlen(in->name));
    if (v->kind == AN_JSON_NULL) return true;
    ok = an_web_read_json(t, v, inside);
  } else ok = an_web_read_text(t, an_web_text_value(c, in->name), inside);
  if (ok && t->maybe && t->kind != AN_TEXT) *(bool *)place = true;
  if (!ok) {
    memset(place, 0, t->size);
    if (from_path) an_web_refuse(c, 404, "This page does not exist");
    else an_web_refuse(c, 400, "`%s` must be %s", in->name, wanted[t->kind]);
  }
  return ok;
}

// ---------- What a program does during a visit ----------

static void an_web_answer(an_web_call *c, const an_type *t, const void *place) {
  if (!t) return; // this address only does something
  an_json_out o = {0};
  const char *reason;
  bool ok = an_web_json(&o, t, place, 0);
  an_str *text = an_json_done(&o, &reason);
  if (ok && text) {
    if (c->answer) an_release(c->answer);
    c->answer = text;
    return;
  }
  if (text) an_release(text);
  if (!an_failure) an_fail(an_from_c(ok ? reason : "This answer leads back to itself, or it is too deep, so it cannot be sent"), false, 0);
}

static void an_web_title(an_str *s) {
  an_str *old = an_web_now->title;
  an_web_now->title = an_keep(s);
  if (old) an_release(old);
}

static void an_web_put_tag(const char *open, const an_str *s, const char *close) {
  an_put_c(&an_web_now->body, open);
  an_web_escape(&an_web_now->body, s->data, s->len);
  an_put_c(&an_web_now->body, close);
}

static void an_web_heading(an_str *s) {
  if (!an_web_now->title) an_web_title(s);
  an_web_put_tag("<h1>", s, "</h1>\n");
}

static void an_web_text(an_str *s) { an_web_put_tag("<p>", s, "</p>\n"); }

static void an_web_link(an_str *s, an_str *to) {
  an_put_c(&an_web_now->body, "<p><a href=\"");
  an_web_put_link(&an_web_now->body, to);
  an_web_put_tag("\">", s, "</a></p>\n");
}

static void an_web_raw(an_str *html) {
  an_put(&an_web_now->body, html->data, html->len);
  an_put_c(&an_web_now->body, "\n");
}

static void an_web_go_to(an_str *path, int line) {
  an_http_response r = {0};
  bool ok = an_http_go_to(&r, an_str_view(path));
  an_http_response_free(&r);
  if (!ok) an_stop(line, "goTo needs a page of this site, such as \"/notes\"");
  if (an_web_now->go_to) an_release(an_web_now->go_to);
  an_web_now->go_to = an_keep(path);
}

// ---------- Answering ----------

static const char an_web_style[] =
  ":root{color-scheme:light dark;--line:#8884;--main:#2563eb}*{box-sizing:border-box}"
  "body{max-width:44rem;margin:0 auto;padding:2rem 1rem;font:1.0625rem/1.6 system-ui,sans-serif}"
  "h1,h2,h3{line-height:1.25}a{color:var(--main)}img{max-width:100%}"
  "form{display:grid;gap:.75rem;margin:1rem 0}input,textarea,select,button{font:inherit;padding:.55rem .75rem;border:1px solid var(--line);border-radius:.5rem}"
  "input[type=checkbox],input[type=radio]{width:1.1rem;height:1.1rem;padding:0}"
  "button{background:var(--main);color:#fff;border-color:transparent;cursor:pointer;justify-self:start}"
  "table{border-collapse:collapse;width:100%}th,td{text-align:left;padding:.5rem;border-bottom:1px solid var(--line)}"
  "@media(prefers-color-scheme:dark){a{color:#7aa7ff}}";

static void an_web_send_page(an_http_response *out, int status, const an_str *title, const an_buf *body) {
  an_buf b = {0};
  an_put_c(&b, "<!doctype html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>");
  if (title) an_web_escape(&b, title->data, title->len);
  an_put_c(&b, "</title>\n<style>");
  an_put_c(&b, an_web_style);
  an_put_c(&b, "</style>\n</head>\n<body>\n");
  an_put(&b, body->data, body->len);
  an_put_c(&b, "</body>\n</html>\n");
  an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of(
    "default-src 'none'; script-src 'self'; connect-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' https: data:; "
    "media-src 'self' https:; font-src 'self' https:; form-action 'self'; base-uri 'none'; frame-ancestors 'self'"));
  an_http_send(out, status, "text/html; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
}

static void an_web_send_problem(const an_web_call *c, an_http_response *out, int status, const char *message, int64_t len) {
  if (c->wants_page) {
    an_buf b = {0};
    an_str *title = an_from_c(an_http_status_name(status));
    an_put_c(&b, "<h1>");
    an_put(&b, title->data, title->len);
    an_put_c(&b, "</h1>\n<p>");
    an_web_escape(&b, message, len);
    an_put_c(&b, "</p>\n");
    an_web_send_page(out, status, title, &b);
    an_release(title);
    free(b.data);
    return;
  }
  an_json_out o = {0};
  const char *reason;
  an_str *text = an_new_text(len);
  if (len) memcpy(text->data, message, (size_t)len);
  an_json_open(&o, '{');
  an_json_put_name(&o, "error", 5);
  an_json_put_text(&o, text);
  an_release(text);
  an_json_close(&o, '}');
  an_str *json = an_json_done(&o, &reason);
  if (json) an_http_send(out, status, "application/json; charset=utf-8", an_str_view(json)), an_release(json);
  else out->status = 500;
}

// The visitor sees a number, and the full problem goes to the program's window.
static void an_web_send_mistake(const an_web_call *c, an_http_response *out, int line, const char *message, int64_t len) {
  static unsigned count;
  char b[160];
  unsigned long long id = (unsigned long long)time(NULL) * 1000 + ++count % 1000;
  const an_http_request *r = c->request;
  fflush(stdout);
  fprintf(stderr, "Error %llu: %.*s\n  in %s", id, (int)(len > 2000 ? 2000 : len), message, an_file);
  if (line) fprintf(stderr, ", line %d", line);
  fprintf(stderr, ", for %.*s %.*s\n", (int)r->method.len, r->method.data, (int)(r->target.len > 200 ? 200 : r->target.len), r->target.data);
  int n = snprintf(b, sizeof b, "Something went wrong. The number of this problem is %llu.", id);
  an_web_send_problem(c, out, 500, b, n);
}

// A form or script on another website may not change anything here.
static bool an_web_from_elsewhere(const an_http_request *r) {
  an_view origin, host, site;
  if (an_http_header(r, "origin", &origin)) {
    const char *at = origin.len > 3 ? strstr(origin.data, "://") : NULL;
    if (!at || at + 3 > origin.data + origin.len || !an_http_header(r, "host", &host)) return true;
    return !an_view_same((an_view){at + 3, origin.data + origin.len - at - 3}, host);
  }
  return an_http_header(r, "sec-fetch-site", &site) && !an_view_is(site, "same-origin") && !an_view_is(site, "none");
}

static void an_web_read_body(an_web_call *c) {
  an_view type = {0}, first = {0};
  if (!an_web_reads_body(c) || !c->request->body.len) return;
  if (an_http_header(c->request, "content-type", &type)) an_view_next(&type, ';', &first), first = an_view_trim(first);
  if (an_view_is(first, "application/json")) {
    an_json_error e;
    c->has_json = an_json_parse_bytes(c->request->body.data, c->request->body.len, NULL, &c->json, &e);
    if (!c->has_json) an_web_refuse(c, 400, "The JSON is not correct in line %d: %s", e.line, e.reason);
    else if (c->json.kind != AN_JSON_OBJECT) an_web_refuse(c, 400, "The JSON must be an object, such as {\"name\": \"Ali\"}");
  } else if (an_view_is(first, "application/x-www-form-urlencoded")) {
    c->has_form = an_http_form(c->request, &c->form);
    if (!c->has_form) an_web_refuse(c, 400, "The form is not correct");
  } else an_web_refuse(c, 415, "Send a form or JSON");
}

// In its own function, because names in the function that waits for a jump are not safe to use after it.
static an_http_server *an_web_server;

static __attribute__((noinline)) bool an_web_run_route(void) {
  if (__builtin_setjmp(an_web_end)) return false;
  an_web_now->route->run(an_web_now);
  return true;
}

static void an_web_handle(const an_http_request *r, an_http_response *out, void *data) {
  const an_web_site *site = data;
  an_web_call c = {.request = r};
  an_view accept, method = r->method;
  char allowed[200] = "";
  if (an_view_is(method, "HEAD")) method = an_view_of("GET");
  if (an_http_header(r, "accept", &accept))
    for (int64_t i = 0; i + 9 <= accept.len && !c.wants_page; i++) c.wants_page = !memcmp(accept.data + i, "text/html", 9);
  for (int i = 0; i < site->count; i++) {
    const an_web_route *route = &site->routes[i];
    if (!an_web_matches(route, an_str_view(r->path))) continue;
    if (method.len != (int64_t)strlen(route->method) || memcmp(method.data, route->method, (size_t)method.len)) {
      size_t n = strlen(allowed);
      if (!strstr(allowed, route->method)) snprintf(allowed + n, sizeof allowed - n, "%s%s", n ? ", " : "", route->method);
    } else if (!c.route || an_web_better(route, c.route)) c.route = route;
  }
  if (an_check_memory && an_view_is(an_str_view(r->path), "/-stop")) an_http_stop(an_web_server); // only for our own tests
  if (!c.route) {
    if (*allowed) an_http_set_header(out, an_view_of("Allow"), an_view_of(allowed));
    const char *m = *allowed ? "This address cannot be used in this way" : "This page does not exist";
    an_web_send_problem(&c, out, *allowed ? 405 : 404, m, (int64_t)strlen(m));
    return;
  }
  c.wants_page |= c.route->is_page;
  if (an_web_reads_body(&c) && an_web_from_elsewhere(r)) an_web_refuse(&c, 403, "This request came from another website");
  if (!c.status) an_web_read_body(&c);

  bool finished = true;
  if (!c.status) {
    an_web_now = &c;
    finished = an_web_run_route();
    an_web_now = NULL;
  }
  if (!finished) {
    an_web_stopped = true; // what the visit was using is not freed
    if (an_failure) an_release(an_take_failure());
    an_web_send_mistake(&c, out, an_web_stop_line, an_web_stop_message, (int64_t)strlen(an_web_stop_message));
  } else if (an_failure) {
    bool is_public = an_failure_public;
    int line = an_failure_line;
    an_str *m = an_take_failure();
    if (is_public) an_web_send_problem(&c, out, 400, m->data, m->len);
    else an_web_send_mistake(&c, out, line, m->data, m->len);
    an_release(m);
  } else if (c.status) an_web_send_problem(&c, out, c.status, c.problem, (int64_t)strlen(c.problem));
  else if (c.go_to) an_http_go_to(out, an_str_view(c.go_to));
  else if (c.route->is_page) an_web_send_page(out, 200, c.title, &c.body);
  else if (c.answer) an_http_send(out, 200, "application/json; charset=utf-8", an_str_view(c.answer));
  else out->status = 204;

  if (c.title) an_release(c.title);
  if (c.go_to) an_release(c.go_to);
  if (c.answer) an_release(c.answer);
  free(c.body.data);
  an_http_pairs_free(&c.form);
  if (c.has_json) an_json_free(&c.json);
}

// ---------- The server ----------

static int __stdcall an_web_on_close(unsigned long event) { // Ctrl+C: finish what is running, then stop
  (void)event;
  if (an_web_server) an_http_stop(an_web_server);
  return 1;
}

static void an_web_serve(const an_web_route *routes, int count) {
  an_web_site site = {routes, count};
  const char *reason, *port_text = getenv("PORT"), *host = getenv("HOST");
  char *end = NULL, message[300];
  long port = port_text && *port_text ? strtol(port_text, &end, 10) : 8080;
  if (port < 1 || port > 65535 || (end && *end)) an_stop(0, "The setting PORT must be a number from 1 to 65535");
  if (host && !*host) host = NULL;
  an_web_server = an_http_listen(host, (int)port, NULL, an_web_handle, &site, &reason);
  if (!an_web_server) {
    snprintf(message, sizeof message, "The website could not start on port %ld: %s\nTo use another port, set PORT. For example: $env:PORT = 8081", port, reason);
    an_stop(0, message);
  }
  an_on_stop = an_web_on_stop;
  SetConsoleCtrlHandler((void *)an_web_on_close, 1);
  printf("Your website is ready: http://localhost:%ld\nPress Ctrl+C to stop it.\n", port);
  fflush(stdout);
  an_http_run(an_web_server);
  an_web_server = NULL;
  an_on_stop = NULL;
  if (an_web_stopped) an_check_memory = false;
}

#pragma GCC diagnostic pop
#endif
