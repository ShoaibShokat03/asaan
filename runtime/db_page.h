// The database page of `asaan db`: a small website that shows and changes the rows of the tables of a program.
// It is only in the program that `asaan db` makes, never in a finished website. It answers this computer only,
// and only a browser that knows the key of this start. One thing happens at a time, so there are no tasks here.
#ifndef AN_DB_PAGE_H
#define AN_DB_PAGE_H
#include <errno.h>
#ifdef _WIN32
__declspec(dllimport) HINSTANCE WINAPI ShellExecuteA(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT); // shellapi.h is not in the small gcc of the setup
#else
#include <sys/select.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define closesocket(s) close(s)
#endif

typedef struct {
  an_database *base;
  const char *name;
  const an_db_table *const *tables;
  int count;
} an_desk_base;

typedef struct { int count; an_str **names, **values; } an_desk_form;

static const an_desk_base *an_desk_bases;
static int an_desk_count;
static bool an_desk_edit; // --edit
static const char *an_desk_program;
static char an_desk_key[33];

enum { AN_DESK_PORT = 27236, AN_DESK_PORTS = 20, AN_DESK_VISITORS = 40, AN_DESK_PAGE = 50, AN_DESK_CELL = 200, AN_DESK_SHOWN = 500, AN_DESK_MISTAKES = 20 };
#define AN_DESK_HEAD 16384
#define AN_DESK_BODY (64 << 20)
#define AN_DESK_FILE (400 << 20)

// ---------- Texts ----------

static void an_desk_quote(an_db_buf *b, const char *s, int64_t len) {
  an_db_puts(b, "\"");
  for (int64_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    char t[8] = {(char)c};
    if (c == '"' || c == '\\') snprintf(t, sizeof t, "\\%c", c);
    else if (c < 32) snprintf(t, sizeof t, "\\u%04x", c);
    an_db_put(b, t, strlen(t) + !c);
  }
  an_db_puts(b, "\"");
}
static void an_desk_word(an_db_buf *b, const char *s) { an_desk_quote(b, s, (int64_t)strlen(s)); }

static bool an_desk_is(const an_str *s, const char *word) { return s && (size_t)s->len == strlen(word) && !memcmp(s->data, word, (size_t)s->len); }

// a=1&b=two+words
static an_desk_form an_desk_read_form(const char *p, size_t len) {
  an_desk_form f = {0};
  int room = 1;
  for (size_t i = 0; i < len; i++) room += p[i] == '&';
  f.names = an_db_zeroed(room, sizeof *f.names);
  f.values = an_db_zeroed(room, sizeof *f.values);
  for (const char *end = p + len; p < end;) {
    const char *stop = memchr(p, '&', (size_t)(end - p));
    if (!stop) stop = end;
    const char *is = memchr(p, '=', (size_t)(stop - p));
    if (!is) is = stop;
    for (int part = 0; part < 2; part++) {
      const char *c = part ? is + (is < stop) : p, *to = part ? stop : is;
      an_str *s = an_db_own(c, to - c);
      int64_t n = 0;
      for (; c < to; c++) {
        int v;
        char hex[3] = {c[0], to - c > 2 ? c[1] : 0, to - c > 2 ? c[2] : 0};
        if (*c == '%' && to - c > 2 && sscanf(hex + 1, "%2x", &v) == 1) s->data[n++] = (char)v, c += 2;
        else s->data[n++] = *c == '+' ? ' ' : *c;
      }
      s->len = n;
      (part ? f.values : f.names)[f.count] = s;
    }
    f.count++;
    p = stop + 1;
  }
  return f;
}

static void an_desk_free_form(an_desk_form *f) {
  for (int i = 0; i < f->count; i++) an_db_disown(f->names[i]), an_db_disown(f->values[i]);
  free(f->names);
  free(f->values);
}

static an_str *an_desk_get(const an_desk_form *f, const char *first, const char *name) {
  size_t a = strlen(first), n = strlen(name);
  for (int i = 0; i < f->count; i++)
    if ((size_t)f->names[i]->len == a + n && !memcmp(f->names[i]->data, first, a) && !memcmp(f->names[i]->data + a, name, n)) return f->values[i];
  return NULL;
}

// ---------- Fields ----------

static an_kind an_desk_kind(const an_db_field *f) { return f->value ? f->value->kind : AN_TEXT; }
static bool an_desk_is_time(const an_db_field *f) { return f->type == AN_DB_INT && f->value && f->value->kind == AN_TIME; }
static bool an_desk_is_json(const an_db_field *f) { return f->type == AN_DB_TEXT && an_desk_kind(f) != AN_TEXT; }
static bool an_desk_is_choice(const an_db_field *f) {
  if (!f->value || f->value->kind != AN_ENUM || f->value->is_union) return false;
  for (int i = 0; i < f->value->field_count; i++) if (f->value->choices[i].field_count) return false;
  return true;
}
static bool an_desk_is_own(const an_db_table *t) { return !strncmp(t->name, "asaan_", 6); } // of the language: waiting jobs
static int an_desk_id(const an_db_table *t) {
  for (int i = 0; i < t->count; i++) if (t->fields[i].automatic) return i;
  return 0;
}

static bool an_desk_near(const an_database *b) {
  return b->kind == AN_DB_SQLITE || !*b->host || !strcmp(b->host, "localhost") || !strncmp(b->host, "127.", 4) || !strcmp(b->host, "::1");
}
static bool an_desk_only_read(const an_database *b) { return !an_desk_edit && !an_desk_near(b); }

// A value of a row in the type of its field. The three databases give a bool or a decimal in different ways.
static an_db_value an_desk_value(const an_db_field *f, const an_db_rows *r, int64_t row, int column) {
  an_db_value v = r->cells[row * r->columns + column], out = {.type = f->type};
  if (v.type == AN_DB_NULL) return v;
  if (f->secret) return an_db_bool(v.type == AN_DB_BOOL ? v.b : v.type != AN_DB_INT || v.i);
  an_db_error e = {0};
  bool ok = f->type == AN_DB_BOOL ? an_db_read_bool(r, row, column, &out.b, &e) : f->type == AN_DB_INT ? an_db_read_int(r, row, column, &out.i, &e)
    : f->type == AN_DB_FLOAT ? an_db_read_float(r, row, column, &out.f, &e) : f->type == AN_DB_DECIMAL ? an_db_read_decimal(r, row, column, &out.d, &e) : false;
  an_db_error_free(&e);
  return ok ? out : v;
}

// `f` is NULL for a result of the SQL box.
static void an_desk_put_text(an_db_buf *b, const an_db_field *f, const an_db_value *v) {
  an_str *s = NULL;
  char time[AN_TIME_TEXT];
  switch (v->type) {
    case AN_DB_BOOL: an_db_puts(b, v->b ? "true" : "false"); break;
    case AN_DB_INT:
      if (f && an_desk_is_time(f) && an_time_ok(v->i)) an_time_write(v->i, time), an_db_puts(b, time);
      else an_db_put_int(b, v->i);
      break;
    case AN_DB_FLOAT: s = an_text_float(v->f); break;
    case AN_DB_DECIMAL: s = an_text_dec(v->d); break;
    case AN_DB_TEXT: an_db_put(b, v->s->data, (size_t)v->s->len); break;
    default: break;
  }
  if (s) an_db_put(b, s->data, (size_t)s->len), an_release(s);
}

// For the browser: null, true, false or a text. A number is a text too, because JavaScript would round a long one.
// A long text is cut, and a secret is only `true`.
static void an_desk_put_cell(an_db_buf *b, const an_db_field *f, const an_db_value *v, int64_t most) {
  char t[60];
  if (v->type == AN_DB_NULL) an_db_puts(b, "null");
  else if (f && f->secret) an_db_puts(b, v->b ? "true" : "null");
  else if (v->type == AN_DB_BOOL) an_db_puts(b, v->b ? "true" : "false");
  else if (v->type == AN_DB_BYTES || (v->type == AN_DB_TEXT && !an_db_utf8(v->s->data, v->s->len))) snprintf(t, sizeof t, "{\"bytes\":%lld}", (long long)v->s->len), an_db_puts(b, t);
  else if (v->type == AN_DB_TEXT && most && v->s->len > most) {
    int64_t n = most;
    while (n && (v->s->data[n] & 0xC0) == 0x80) n--;
    an_db_puts(b, "{\"cut\":");
    an_desk_quote(b, v->s->data, n);
    snprintf(t, sizeof t, ",\"length\":%lld}", (long long)an_db_letters(v->s));
    an_db_puts(b, t);
  } else {
    an_db_buf text = {0};
    an_desk_put_text(&text, f, v);
    an_desk_quote(b, text.data, (int64_t)text.len);
    free(text.data);
  }
}

// Reads what a person wrote. A text in `out` belongs to the caller, who releases it. An empty value is not handled here.
static bool an_desk_parse(const an_db_field *f, const an_str *s, an_db_value *out, an_db_error *e) {
  const char *p = s->data;
  int64_t len = s->len;
  *out = (an_db_value){.type = f->type};
  if (f->type == AN_DB_BOOL) {
    static const char *const words[] = {"true", "false", "1", "0", "yes", "no", "wahr", "falsch"}; // the last two are from a German Excel
    for (int i = 0; i < 8; i++) if ((size_t)len == strlen(words[i]) && !_strnicmp(p, words[i], (size_t)len)) return out->b = !(i % 2), true;
    return an_db_fail(e, AN_DB_REFUSED, "`%s` is a bool, so write true or false", f->name);
  }
  if (an_desk_is_time(f)) {
    if (an_time_read(p, len, &out->i)) return true;
    return an_db_fail(e, AN_DB_REFUSED, "`%s` is a time, so write it like this: 2026-12-26T14:30:00Z", f->name);
  }
  if (f->type == AN_DB_INT) {
    char t[24], *end;
    if (len > 0 && len < 22) {
      memcpy(t, p, (size_t)len), t[len] = 0;
      errno = 0;
      out->i = strtoll(t, &end, 10);
      if (!errno && !*end && end == t + len && *t != ' ' && *t != '\t') return true;
    }
    return an_db_fail(e, AN_DB_REFUSED, "`%s` is an int, so write a whole number such as 12", f->name);
  }
  if (f->type == AN_DB_DECIMAL) return an_db_parse_dec(p, len, false, &out->d) || an_db_fail(e, AN_DB_REFUSED, "`%s` is a decimal, so write a number such as 12.50, with at most 12 digits after the point", f->name);
  if (f->type == AN_DB_FLOAT) {
    char t[400], *end;
    if (len > 0 && len < 400 && (int64_t)strspn(p, "+-.0123456789eE") >= len) {
      memcpy(t, p, (size_t)len), t[len] = 0;
      out->f = strtod(t, &end);
      if (end == t + len && isfinite(out->f)) return true;
    }
    return an_db_fail(e, AN_DB_REFUSED, "`%s` is a float, so write a number such as 1.5", f->name);
  }
  if (f->type == AN_DB_BYTES) return an_db_fail(e, AN_DB_REFUSED, "`%s` is `bytes`, so it cannot be written here", f->name);
  if (!an_desk_is_json(f)) {
    out->s = an_db_copy(p, len);
    if (an_db_check_value(out, e)) return true;
    return an_release(out->s), out->type = AN_DB_NULL, false;
  }
  // The class decides which JSON is right. Written again, so it looks the same as from the program.
  void *place = an_db_zeroed(1, f->value->size > sizeof(void *) ? f->value->size : sizeof(void *));
  bool ok = an_db_utf8(p, len) && an_data_from_json(f->value, place, s, f->name, e);
  an_str *text = ok ? an_data_json(f->value, place, 0) : NULL;
  if (ok && *(void **)place) an_drop(*(void **)place);
  free(place);
  if (!ok) {
    if (an_desk_is_choice(f)) an_db_fail(e, AN_DB_REFUSED, "`%s` must be one of the choices of `%s`", f->name, f->value->name);
    else if (!e->kind) an_db_fail(e, AN_DB_REFUSED, "This text is not valid UTF-8");
    out->type = AN_DB_NULL;
    return false;
  }
  *out = an_sql_text(text);
  return true;
}

static void an_desk_drop(an_db_value *v) { if (an_db_has_text(v)) an_release(v->s); v->type = AN_DB_NULL; }

// The value of a field that nobody filled in. False: it needs one.
static bool an_desk_missing(const an_db_field *f, an_db_value *out) {
  *out = an_db_null();
  if (f->now) *out = an_data_now(f->type);
  else if (f->fallback) {
    *out = f->fallback();
    if (an_failure) return an_release(an_take_failure()), *out = an_db_null(), f->nullable;
  } else return f->nullable;
  return true;
}

// ---------- Transactions ----------

static bool an_desk_begin(an_database *b, an_db_error *e) {
  an_data_seat *s = an_data_take(b, true);
  bool ok = s->db && an_db_begin(s->db, &s->error);
  if (!ok) *e = s->error, s->error = (an_db_error){0};
  an_data_give(s);
  s->depth = ok;
  return ok;
}

static bool an_desk_end(an_database *b, bool keep, an_db_error *e) {
  an_data_seat *s = &b->seats[0];
  if (!s->depth) return true;
  s->depth = 0;
  if (keep) return an_db_commit(s->db, e);
  an_db_error second = {0};
  an_db_rollback(s->db, &second); // the first mistake is the interesting one
  an_db_error_free(&second);
  return true;
}

// ---------- Rows ----------

static void an_desk_put_columns(an_data_sql *s, const an_db_table *t) {
  for (int i = 0; i < t->count; i++) {
    if (i) an_data_put(s, ", ");
    if (t->fields[i].secret) an_data_put(s, "(");
    an_data_put_name(s, t->fields[i].name);
    if (t->fields[i].secret) an_data_put(s, " is not null)"); // the secret itself never leaves the database
  }
}

static bool an_desk_read_row(an_database *b, const an_db_table *t, int64_t id, an_db_rows *rows, an_db_error *e) {
  an_data_sql s = {.base = b};
  an_data_put(&s, "select ");
  an_desk_put_columns(&s, t);
  an_data_put(&s, " from ");
  an_data_put_name(&s, t->name);
  an_data_put_where(&s, t, &(an_data_which){.by_id = true, .id = id});
  return an_data_go(&s, rows, 1, NULL, e);
}

// A short sign of everything in a row, to see if somebody else changed it meanwhile.
static uint64_t an_desk_sign(const an_db_table *t, const an_db_rows *r) {
  uint64_t hash = 14695981039346656037u;
  for (int i = 0; i < t->count; i++) {
    an_db_value v = an_desk_value(&t->fields[i], r, 0, i);
    an_db_buf b = {0};
    an_desk_put_text(&b, &t->fields[i], &v);
    hash = (hash ^ (uint64_t)(v.type + 1)) * 1099511628211u;
    for (size_t k = 0; k < b.len; k++) hash = (hash ^ (unsigned char)b.data[k]) * 1099511628211u;
    hash = (hash ^ b.len) * 1099511628211u;
    free(b.data);
  }
  return hash;
}

static bool an_desk_look(an_database *b, an_data_sql *s, int64_t *number, bool *found, an_db_error *e) {
  an_db_rows rows;
  if (!an_data_go(s, &rows, 1, NULL, e)) return false;
  *found = rows.count > 0;
  bool ok = !*found || an_db_read_int(&rows, 0, 0, number, e);
  an_db_rows_free(&rows);
  (void)b;
  return ok;
}

// The database only says that something is used twice, or points to nothing. This finds out what. Gives the field, or -1.
static int an_desk_explain(const an_desk_base *d, const an_db_table *t, int64_t id, int count, const int *fields, const an_db_value *values, an_db_error *e) {
  const char *id_name = t->fields[an_desk_id(t)].name;
  for (int i = 0; i < count; i++) {
    const an_db_field *f = &t->fields[fields[i]];
    bool unique = e->kind == AN_DB_UNIQUE && f->unique, points = e->kind == AN_DB_REFERENCE && f->references;
    if ((!unique && !points) || values[i].type == AN_DB_NULL) continue;
    an_data_sql s = {.base = d->base};
    an_db_error second = {0};
    int64_t other = 0;
    bool found = false;
    an_data_put(&s, "select ");
    an_data_put_name(&s, unique ? id_name : f->references_field ? f->references_field : "id");
    an_data_put(&s, " from ");
    an_data_put_name(&s, unique ? t->name : f->references);
    an_data_put(&s, " where ");
    an_data_put_name(&s, unique ? f->name : f->references_field ? f->references_field : "id");
    an_data_put(&s, " = ");
    an_data_put_value(&s, values[i]);
    if (unique && id) an_data_put(&s, " and "), an_data_put_name(&s, id_name), an_data_put(&s, " <> "), an_data_put_value(&s, an_db_int(id));
    bool ok = an_desk_look(d->base, &s, &other, &found, &second);
    an_db_error_free(&second);
    if (ok && unique && found) return an_db_fail(e, AN_DB_UNIQUE, "`%s` must be unique, and the row with `%s` %lld already has this value", f->name, id_name, (long long)other), fields[i];
    if (ok && points && !found) return an_db_fail(e, AN_DB_REFERENCE, "There is no row %lld in `%s`", (long long)values[i].i, f->references), fields[i];
  }
  return -1;
}

// Which rows still point to this one?
static void an_desk_explain_delete(const an_desk_base *d, const an_db_table *t, int64_t id, an_db_error *e) {
  for (int k = 0; e->kind == AN_DB_REFERENCE && k < d->count; k++)
    for (int i = 0; i < d->tables[k]->count; i++) {
      const an_db_field *f = &d->tables[k]->fields[i];
      if (!f->references || strcmp(f->references, t->name)) continue;
      an_data_sql s = {.base = d->base};
      an_db_error second = {0};
      int64_t rows = 0;
      bool found = false;
      an_data_put(&s, "select count(*) from ");
      an_data_put_name(&s, d->tables[k]->name);
      an_data_put(&s, " where ");
      an_data_put_name(&s, f->name);
      an_data_put(&s, " = ");
      an_data_put_value(&s, an_db_int(id));
      bool ok = an_desk_look(d->base, &s, &rows, &found, &second);
      an_db_error_free(&second);
      if (ok && rows) { an_db_fail(e, AN_DB_REFERENCE, "%lld row%s in `%s` still point%s to this row. Delete or change %s first", (long long)rows, rows == 1 ? "" : "s", d->tables[k]->name, rows == 1 ? "s" : "", rows == 1 ? "it" : "them"); return; }
    }
}

static bool an_desk_update(an_database *b, const an_db_table *t, int64_t id, int count, const int *fields, const an_db_value *values, an_db_error *e) {
  const an_data_which which = {.by_id = true, .id = id};
  an_data_sql s = {.base = b};
  an_db_rows old = {0};
  int64_t changed = 0;
  if (!count) return true;
  if (t->history && !an_past_before(b, t, &which, &old, e)) return false;
  an_data_put(&s, "update ");
  an_data_put_name(&s, t->name);
  for (int i = 0; i < count; i++) {
    an_data_put(&s, i ? ", " : " set ");
    an_data_put_name(&s, t->fields[fields[i]].name);
    an_data_put(&s, " = ");
    an_data_put_value(&s, values[i]);
  }
  an_data_put_where(&s, t, &which);
  bool ok = an_data_go(&s, NULL, 0, &changed, e) && (!t->history || an_past_after(b, t, &old, changed, e));
  an_db_rows_free(&old);
  return ok;
}

// The rows that the search box and a link to another row ask for.
static const char *an_desk_put_filter(an_data_sql *s, const an_db_table *t, const an_desk_form *f) {
  const an_str *search = an_desk_get(f, "", "search"), *by = an_desk_get(f, "", "by"), *is = an_desk_get(f, "", "is");
  const char *next = " where ";
  for (int i = 0; by && is && i < t->count; i++) {
    an_db_error e = {0};
    an_db_value v;
    if (!an_desk_is(by, t->fields[i].name) || t->fields[i].type != AN_DB_INT || t->fields[i].secret) continue;
    if (an_desk_parse(&t->fields[i], is, &v, &e)) an_data_put(s, next), an_data_put_name(s, t->fields[i].name), an_data_put(s, " = "), an_data_put_value(s, v), next = " and ";
    an_db_error_free(&e);
  }
  if (!search || !search->len || !an_db_utf8(search->data, search->len)) return next;
  an_data_put(s, next);
  an_data_put(s, "(1 = 0");
  an_db_buf like = {0};
  an_db_puts(&like, "%");
  for (int64_t i = 0; i < search->len; i++) {
    if (strchr("%_!", search->data[i])) an_db_puts(&like, "!");
    an_db_put(&like, &search->data[i], 1);
  }
  an_db_puts(&like, "%");
  bool post = an_data_base(s)->kind == AN_DB_POSTGRES;
  for (int i = 0; i < t->count; i++) {
    const an_db_field *field = &t->fields[i];
    if (field->secret) continue;
    if (field->type == AN_DB_TEXT) {
      an_data_put(s, " or lower(");
      an_data_put_name(s, field->name);
      an_data_put(s, ") like lower(");
      an_str *own = an_db_own(like.data, (int64_t)like.len);
      own->count = AN_DATA_OWN;
      an_data_put_value(s, an_db_text(own));
      an_data_put(s, post ? "::text) escape '!'" : ") escape '!'");
    } else if ((field->type == AN_DB_INT && !an_desk_is_time(field)) || field->type == AN_DB_DECIMAL) {
      an_db_value v;
      an_db_error e = {0};
      if (an_desk_parse(field, search, &v, &e)) an_data_put(s, " or "), an_data_put_name(s, field->name), an_data_put(s, " = "), an_data_put_value(s, v);
      an_db_error_free(&e);
    }
  }
  free(like.data);
  an_data_put(s, ")");
  return " and ";
}

// ---------- Answers ----------

static void an_desk_problem(an_db_buf *b, const an_database *base, an_db_error *e) {
  an_db_puts(b, "{\"error\":");
  an_db_buf text = {0};
  if (e->message) an_db_put(&text, e->message->data, (size_t)e->message->len); else an_db_puts(&text, "The database did not answer");
  if (base && e->kind == AN_DB_LOST && base->kind == AN_DB_SQLITE && !strstr(base->place, ":memory:")) an_db_puts(&text, ". Start your program once, then the file is made");
  an_desk_quote(b, text.data, (int64_t)text.len);
  free(text.data);
  an_db_puts(b, "}");
  an_db_error_free(e);
}

// The table is not there yet, or has other columns than the class.
static void an_desk_no_fit(an_db_buf *b, const an_database *base, const an_db_table *t, an_db_error *e) {
  if (e->kind == AN_DB_FAILED) an_db_fail(e, AN_DB_FAILED, "The table `%s` does not fit its class yet. Start your program once, then it is made or changed", t->name);
  an_desk_problem(b, base, e);
}

static void an_desk_say(an_db_buf *b, const char *text) { an_db_puts(b, "{\"error\":"), an_desk_word(b, text), an_db_puts(b, "}"); }

static void an_desk_say_column(an_db_buf *b, const an_db_field *f) {
  static const char *const plain[] = {"null", "bool", "int", "float", "decimal", "string", "bytes"};
  bool choice = an_desk_is_choice(f);
  an_db_puts(b, "{\"name\":");
  an_desk_word(b, f->name);
  an_db_puts(b, ",\"kind\":");
  an_desk_word(b, an_desk_is_time(f) ? "time" : choice ? "choice" : an_desk_is_json(f) ? "json" : plain[f->type]);
  an_db_puts(b, ",\"type\":");
  an_desk_word(b, f->value ? f->value->name : plain[f->type]);
  if (f->automatic) an_db_puts(b, ",\"auto\":true");
  if (f->unique) an_db_puts(b, ",\"unique\":true");
  if (f->nullable) an_db_puts(b, ",\"nullable\":true");
  if (f->index) an_db_puts(b, ",\"index\":true");
  if (f->secret) an_db_puts(b, ",\"secret\":true");
  if (f->now) an_db_puts(b, ",\"now\":true");
  if (f->max) an_db_puts(b, ",\"max\":"), an_db_put_int(b, f->max);
  if (f->references) an_db_puts(b, ",\"references\":"), an_desk_word(b, f->references), an_db_puts(b, ",\"field\":"), an_desk_word(b, f->references_field ? f->references_field : "id");
  if (choice) {
    an_db_puts(b, ",\"choices\":[");
    for (int i = 0; i < f->value->field_count; i++) an_db_puts(b, i ? "," : ""), an_desk_word(b, f->value->choices[i].name);
    an_db_puts(b, "]");
  }
  an_db_value v;
  if (f->fallback && !f->secret && !f->now && an_desk_missing(f, &v)) {
    an_db_puts(b, ",\"usual\":");
    an_desk_put_cell(b, f, &v, 0);
    an_desk_drop(&v);
  }
  an_db_puts(b, "}");
}

static void an_desk_start_page(an_db_buf *b) {
  an_db_puts(b, "{\"program\":");
  an_desk_word(b, an_desk_program);
  an_db_puts(b, ",\"bases\":[");
  for (int i = 0; i < an_desk_count; i++) {
    const an_desk_base *d = &an_desk_bases[i];
    const an_database *base = d->base;
    an_db_puts(b, i ? ",{\"name\":" : "{\"name\":");
    an_desk_word(b, d->name);
    an_db_puts(b, ",\"kind\":");
    an_desk_word(b, an_db_names[base->kind]);
    an_db_puts(b, ",\"place\":");
    an_desk_word(b, base->place);
    if (base->kind != AN_DB_SQLITE) an_db_puts(b, ",\"host\":"), an_desk_word(b, base->host);
    an_db_puts(b, an_desk_near(base) ? ",\"near\":true" : ",\"near\":false");
    an_db_puts(b, an_desk_only_read(base) ? ",\"edit\":false,\"tables\":[" : ",\"edit\":true,\"tables\":[");
    an_db_error first = {0};
    if (strstr(base->place, ":memory:")) an_db_fail(&first, AN_DB_LOST, "This database is only in the memory of your program, so it cannot be shown");
    for (int k = 0; k < d->count; k++) {
      const an_db_table *t = d->tables[k];
      an_db_error e = {0};
      an_data_sql s = {.base = d->base};
      int64_t rows = 0;
      bool found = false, own = an_desk_is_own(t);
      an_db_puts(b, k ? ",{\"name\":" : "{\"name\":");
      an_desk_word(b, t->name);
      an_data_put(&s, "select count(*) from ");
      an_data_put_name(&s, t->name);
      an_db_puts(b, ",\"rows\":");
      if (first.kind != AN_DB_LOST && an_desk_look(d->base, &s, &rows, &found, &e)) an_db_put_int(b, rows); else an_db_puts(b, "null");
      if (first.kind == AN_DB_LOST) an_data_put(&s, ""), free(s.text.data); // not sent
      if (e.kind && !first.kind) first = e; else an_db_error_free(&e);
      if (own) an_db_puts(b, ",\"own\":true");
      const char *secret = NULL;
      for (int c = 0; c < t->count; c++) if (t->fields[c].secret && !t->fields[c].nullable && !t->fields[c].fallback) secret = t->fields[c].name;
      if (secret) an_db_puts(b, ",\"needs\":"), an_desk_word(b, secret);
      an_db_puts(b, ",\"columns\":[");
      for (int c = 0; c < t->count; c++) an_db_puts(b, c ? "," : ""), an_desk_say_column(b, &t->fields[c]);
      an_db_puts(b, "],\"indexes\":[");
      for (int c = 0; c < t->index_count; c++) {
        an_db_puts(b, c ? "," : "");
        an_db_puts(b, t->indexes[c].unique ? "{\"unique\":true,\"columns\":[" : "{\"columns\":[");
        for (int n = 0; n < t->indexes[c].count; n++) an_db_puts(b, n ? "," : ""), an_desk_word(b, t->fields[t->indexes[c].fields[n]].name);
        an_db_puts(b, "]}");
      }
      an_db_puts(b, "]}");
    }
    if (!d->count && !first.kind) { // nothing was asked yet, so ask if it answers
      an_data_sql s = {.base = d->base};
      int64_t one;
      bool found;
      an_data_put(&s, "select 1");
      an_desk_look(d->base, &s, &one, &found, &first);
    }
    an_db_puts(b, "]");
    if (first.kind == AN_DB_LOST || (first.kind && !d->count)) {
      an_db_puts(b, ",\"problem\":");
      an_desk_problem(b, d->base, &first);
    }
    an_db_error_free(&first);
    an_db_puts(b, "}");
  }
  an_db_puts(b, "]}");
}

static void an_desk_rows(const an_desk_base *d, const an_db_table *t, const an_desk_form *f, an_db_buf *b) {
  const an_str *sort = an_desk_get(f, "", "sort"), *page = an_desk_get(f, "", "page");
  int id = an_desk_id(t), by = id;
  int64_t total = 0, at = 1;
  char number[12] = {0};
  if (page && page->len < 10) memcpy(number, page->data, (size_t)page->len), at = atoll(number);
  if (at < 1) at = 1;
  bool found, down = an_desk_get(f, "", "down") != NULL;
  for (int i = 0; i < t->count; i++) if (!t->fields[i].secret && an_desk_is(sort, t->fields[i].name)) by = i;
  an_db_error e = {0};
  an_data_sql s = {.base = d->base};
  an_data_put(&s, "select count(*) from ");
  an_data_put_name(&s, t->name);
  an_desk_put_filter(&s, t, f);
  if (!an_desk_look(d->base, &s, &total, &found, &e)) return an_desk_no_fit(b, d->base, t, &e);
  int64_t last = total ? (total - 1) / AN_DESK_PAGE + 1 : 1;
  if (at > last) at = last;
  s = (an_data_sql){.base = d->base};
  an_data_put(&s, "select ");
  an_desk_put_columns(&s, t);
  an_data_put(&s, " from ");
  an_data_put_name(&s, t->name);
  an_desk_put_filter(&s, t, f);
  an_data_put(&s, " order by ");
  an_data_put_name(&s, t->fields[by].name);
  if (down) an_data_put(&s, " desc");
  if (by != id) an_data_put(&s, ", "), an_data_put_name(&s, t->fields[id].name);
  an_data_put(&s, " limit ");
  an_data_put_value(&s, an_db_int(AN_DESK_PAGE));
  an_data_put(&s, " offset ");
  an_data_put_value(&s, an_db_int((at - 1) * AN_DESK_PAGE));
  an_db_rows rows;
  if (!an_data_go(&s, &rows, AN_DESK_PAGE, NULL, &e)) return an_desk_no_fit(b, d->base, t, &e);
  an_db_puts(b, "{\"total\":");
  an_db_put_int(b, total);
  an_db_puts(b, ",\"page\":");
  an_db_put_int(b, at);
  an_db_puts(b, ",\"size\":");
  an_db_put_int(b, AN_DESK_PAGE);
  an_db_puts(b, ",\"rows\":[");
  for (int64_t r = 0; r < rows.count; r++) {
    an_db_puts(b, r ? ",[" : "[");
    for (int i = 0; i < t->count; i++) {
      an_db_value v = an_desk_value(&t->fields[i], &rows, r, i);
      if (i) an_db_puts(b, ",");
      an_desk_put_cell(b, &t->fields[i], &v, AN_DESK_CELL);
    }
    an_db_puts(b, "]");
  }
  an_db_puts(b, "]}");
  an_db_rows_free(&rows);
}

static void an_desk_put_row(an_db_buf *b, const an_db_table *t, const an_db_rows *rows) {
  char sign[20];
  snprintf(sign, sizeof sign, "%016llx", (unsigned long long)an_desk_sign(t, rows));
  an_db_puts(b, "\"sign\":");
  an_desk_word(b, sign);
  an_db_puts(b, ",\"row\":[");
  for (int i = 0; i < t->count; i++) {
    an_db_value v = an_desk_value(&t->fields[i], rows, 0, i);
    if (i) an_db_puts(b, ",");
    an_desk_put_cell(b, &t->fields[i], &v, 0);
  }
  an_db_puts(b, "]");
}

// Which row does the browser mean? False: an answer is already written.
static bool an_desk_which(const an_db_table *t, const an_desk_form *f, int64_t *id, an_db_buf *b) {
  an_db_value v;
  an_db_error e = {0};
  const an_str *text = an_desk_get(f, "", "id");
  if (text && an_desk_parse(&t->fields[an_desk_id(t)], text, &v, &e)) return *id = v.i, true;
  an_db_error_free(&e);
  return an_desk_say(b, "This row is not known"), false;
}

static void an_desk_row(const an_desk_base *d, const an_db_table *t, const an_desk_form *f, an_db_buf *b) {
  int64_t id;
  an_db_rows rows;
  an_db_error e = {0};
  if (!an_desk_which(t, f, &id, b)) return;
  if (!an_desk_read_row(d->base, t, id, &rows, &e)) return an_desk_problem(b, d->base, &e);
  if (!rows.count) an_desk_say(b, "This row does not exist any more");
  else an_db_puts(b, "{"), an_desk_put_row(b, t, &rows), an_db_puts(b, "}");
  an_db_rows_free(&rows);
}

static bool an_desk_may_change(const an_desk_base *d, const an_db_table *t, an_db_buf *b) {
  if (an_desk_only_read(d->base)) return an_desk_say(b, "This database is on another computer, so it is only for reading. To change it, start the page with --edit"), false;
  if (t && an_desk_is_own(t)) return an_desk_say(b, "Asaan itself uses this table, so it is only for reading"), false;
  return true;
}

// Inside a transaction: is the row still as the browser has seen it? False: an answer is already written.
static bool an_desk_same(const an_desk_base *d, const an_db_table *t, const an_desk_form *f, int64_t id, an_db_buf *b, an_db_error *e) {
  an_db_rows rows;
  char sign[20];
  if (!an_desk_read_row(d->base, t, id, &rows, e)) return an_desk_end(d->base, false, NULL), an_desk_problem(b, d->base, e), false;
  bool same = false;
  if (!rows.count) an_db_puts(b, "{\"gone\":true,\"error\":\"This row does not exist any more. Somebody else deleted it\"}");
  else {
    snprintf(sign, sizeof sign, "%016llx", (unsigned long long)an_desk_sign(t, &rows));
    same = an_desk_is(an_desk_get(f, "", "sign"), sign);
    if (!same) an_db_puts(b, "{\"changed\":true,\"error\":\"Somebody else changed this row meanwhile, so nothing was saved\","), an_desk_put_row(b, t, &rows), an_db_puts(b, "}");
  }
  an_db_rows_free(&rows);
  if (!same) an_desk_end(d->base, false, NULL);
  return same;
}

static void an_desk_say_field(an_db_buf *b, const an_db_field *f, an_db_error *e) {
  an_desk_word(b, f->name);
  an_db_puts(b, ":");
  an_desk_quote(b, e->message->data, e->message->len);
  an_db_error_free(e);
}

// Adds a row, or changes one when there is an `id`. v.name=value, or n.name for null.
static void an_desk_save(const an_desk_base *d, const an_db_table *t, const an_desk_form *f, an_db_buf *b) {
  int fields[AN_DB_MAX_FIELDS], count = 0, id_field = an_desk_id(t);
  an_db_value values[AN_DB_MAX_FIELDS];
  int64_t id = 0;
  an_db_error e = {0};
  bool is_new = !an_desk_get(f, "", "id"), bad = false;
  if (!an_desk_may_change(d, t, b) || (!is_new && !an_desk_which(t, f, &id, b))) return;
  size_t from = b->len;
  an_db_puts(b, "{\"error\":\"Some fields are not right yet\",\"fields\":{");
  for (int i = 0; i < t->count; i++) {
    const an_db_field *field = &t->fields[i];
    const an_str *text = an_desk_get(f, "v.", field->name);
    bool is_null = an_desk_get(f, "n.", field->name) != NULL, ok;
    if (i == id_field || (!text && !is_null && !is_new)) continue;
    an_db_value v = an_db_null();
    if (field->secret || (!text && !is_null)) {
      if (!is_new) continue;
      ok = an_desk_missing(field, &v);
      if (!ok) an_db_fail(&e, AN_DB_REQUIRED, field->secret ? "`%s` is secret and needs a value, so only your program can add this row" : "`%s` needs a value", field->name);
    } else ok = is_null || an_desk_parse(field, text, &v, &e);
    if (ok) ok = an_db_check_field(field, &v, &e);
    if (!ok) {
      if (bad) an_db_puts(b, ",");
      an_desk_say_field(b, field, &e);
      an_desk_drop(&v);
      bad = true;
    } else fields[count] = i, values[count++] = v;
  }
  an_db_puts(b, "}}");
  if (!bad) {
    b->len = from;
    an_db_rows rows = {0};
    bool ok = false, answered = false;
    if (is_new) {
      ok = an_past_add(d->base, t, count, fields, values, &rows, &e);
      if (ok) id = rows.cells[id_field].i, an_db_rows_free(&rows);
    } else if (an_desk_begin(d->base, &e)) {
      if (!an_desk_same(d, t, f, id, b, &e)) answered = true;
      else ok = an_desk_update(d->base, t, id, count, fields, values, &e), ok = ok ? an_desk_end(d->base, true, &e) : (an_desk_end(d->base, false, NULL), false);
    }
    if (ok) an_db_puts(b, "{\"id\":\""), an_db_put_int(b, id), an_db_puts(b, "\"}");
    else if (!answered) {
      int field = an_desk_explain(d, t, id, count, fields, values, &e);
      if (field < 0) an_desk_problem(b, d->base, &e);
      else an_db_puts(b, "{\"error\":\"Some fields are not right yet\",\"fields\":{"), an_desk_say_field(b, &t->fields[field], &e), an_db_puts(b, "}}");
    }
  }
  while (count) an_desk_drop(&values[--count]);
}

static void an_desk_delete(const an_desk_base *d, const an_db_table *t, const an_desk_form *f, an_db_buf *b) {
  int64_t id;
  an_db_error e = {0};
  if (!an_desk_may_change(d, t, b) || !an_desk_which(t, f, &id, b)) return;
  if (!an_desk_begin(d->base, &e)) return an_desk_problem(b, d->base, &e);
  if (!an_desk_same(d, t, f, id, b, &e)) return;
  const an_data_which which = {.by_id = true, .id = id};
  int64_t gone;
  bool ok;
  if (t->trash || t->history) ok = an_data_remove(d->base, t, &which, false, &gone, &e);
  else {
    an_data_sql s = {.base = d->base};
    an_data_put(&s, "delete from ");
    an_data_put_name(&s, t->name);
    an_data_put_where(&s, t, &which);
    ok = an_data_go(&s, NULL, 0, NULL, &e);
  }
  if (ok) ok = an_desk_end(d->base, true, &e); else an_desk_end(d->base, false, NULL);
  if (ok) return an_db_puts(b, "{}");
  an_desk_explain_delete(d, t, id, &e);
  an_desk_problem(b, d->base, &e);
}

#include "db_page_sql.h"
#include "db_page_csv.h"
#include "db_page_server.h"
#include "db_page_copy.h"
#endif
