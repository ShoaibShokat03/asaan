// The SQL box of the database page. Included by db_page.h.

typedef struct { bool known, writes, only_code; char first[16]; } an_desk_order;

static bool an_desk_letter(char c) { return an_db_is_letter(c) || (c >= '0' && c <= '9') || c == '_' || (unsigned char)c > 127; }

// What does this command do? Words in texts and comments do not count.
static an_desk_order an_desk_understand(const an_str *sql) {
  static const char *const reads = " select with values explain show describe desc table ";
  static const char *const writes = " insert update delete replace merge ";
  an_desk_order o = {0};
  const char *p = sql->data, *end = p + sql->len;
  bool any = false;
  while (p < end) {
    char c = *p;
    if (c == '\'' || c == '"' || c == '`') {
      for (p++; p < end && *p != c;) p++;
      p += p < end;
    } else if (c == '-' && end - p > 1 && p[1] == '-') while (p < end && *p != '\n') p++;
    else if (c == '/' && end - p > 1 && p[1] == '*') {
      for (p += 2; end - p > 1 && !(*p == '*' && p[1] == '/');) p++;
      p = end - p > 1 ? p + 2 : end;
    } else if (!an_desk_letter(c)) p++;
    else {
      char word[16];
      size_t n = 0, len = 0;
      for (; p < end && an_desk_letter(*p); p++, len++) if (n < 15) word[n++] = *p >= 'A' && *p <= 'Z' ? (char)(*p + 32) : *p;
      word[n] = 0;
      if (!any) memcpy(o.first, word, sizeof word), o.known = an_db_one_of(word, reads) || an_db_one_of(word, writes);
      any = true;
      if (len < 16 && an_db_one_of(word, writes)) o.writes = true;
      if (len < 16 && an_db_one_of(word, " outfile dumpfile ")) o.known = false;
    }
  }
  return o;
}

// Is this name anywhere in the command? Texts and comments count too, so there is no way around it.
static bool an_desk_names(const an_str *sql, const char *name) {
  size_t n = strlen(name);
  for (const char *p = sql->data, *end = p + sql->len; p + n <= end; p++)
    if (!_strnicmp(p, name, n) && (p == sql->data || !an_desk_letter(p[-1])) && (p + n == end || !an_desk_letter(p[n]))) return true;
  return false;
}

static int an_desk_compare(const void *a, const void *b) {
  const an_str *x = *(an_str *const *)a, *y = *(an_str *const *)b;
  int order = memcmp(x->data, y->data, (size_t)(x->len < y->len ? x->len : y->len));
  return order ? order : (x->len > y->len) - (x->len < y->len);
}

typedef struct { int64_t count; an_str **texts; bool has_table; } an_desk_secrets;

// The secret values of the tables in this command. With them a secret is also found under another name.
static bool an_desk_find_secrets(const an_desk_base *d, const an_str *sql, an_desk_secrets *out, an_db_error *e) {
  for (int k = 0; k < d->count; k++) {
    const an_db_table *t = d->tables[k];
    if (!an_desk_names(sql, t->name)) continue;
    for (int i = 0; i < t->count; i++) {
      if (!t->fields[i].secret) continue;
      out->has_table = true;
      an_data_sql s = {.base = d->base};
      an_db_rows rows;
      an_data_put(&s, "select ");
      an_data_put_name(&s, t->fields[i].name);
      an_data_put(&s, " from ");
      an_data_put_name(&s, t->name);
      if (!an_data_go(&s, &rows, 100000, NULL, e)) return false;
      out->texts = realloc(out->texts, (size_t)(out->count + rows.count + 1) * sizeof *out->texts);
      if (!out->texts) an_stop(0, "The computer is out of memory");
      for (int64_t r = 0; r < rows.count; r++) {
        an_db_buf b = {0};
        an_desk_put_text(&b, NULL, &rows.cells[r]);
        if (b.len > 3) out->texts[out->count++] = an_db_own(b.data, (int64_t)b.len); // hiding every `1` would hide too much
        free(b.data);
      }
      an_db_rows_free(&rows);
    }
  }
  if (out->count) qsort(out->texts, (size_t)out->count, sizeof *out->texts, an_desk_compare);
  return true;
}

static bool an_desk_hides(const an_desk_base *d, const an_desk_secrets *secrets, const an_db_value *v) {
  if (!secrets->has_table || v->type == AN_DB_NULL) return false;
  // PostgreSQL can give a whole row as one value.
  if (d->base->kind == AN_DB_POSTGRES && v->type == AN_DB_TEXT && v->s->len && strchr("({[", v->s->data[0])) return true;
  an_db_buf b = {0};
  an_desk_put_text(&b, NULL, v);
  an_str *text = an_db_own(b.data, (int64_t)b.len);
  bool found = secrets->count && bsearch(&text, secrets->texts, (size_t)secrets->count, sizeof *secrets->texts, an_desk_compare);
  an_db_disown(text);
  free(b.data);
  return found;
}

static void an_desk_put_result(const an_desk_base *d, const an_db_rows *r, const an_desk_secrets *secrets, an_db_buf *b) {
  an_db_puts(b, "\"columns\":[");
  for (int i = 0; i < r->columns; i++) {
    bool number = false, hidden = false;
    for (int64_t k = 0; k < r->count && k < AN_DESK_SHOWN; k++) {
      an_db_type type = r->cells[k * r->columns + i].type;
      if (type != AN_DB_NULL) { number = type == AN_DB_INT || type == AN_DB_FLOAT || type == AN_DB_DECIMAL; break; }
    }
    for (int k = 0; k < d->count; k++)
      for (int c = 0; c < d->tables[k]->count; c++) hidden |= d->tables[k]->fields[c].secret && (size_t)r->names[i]->len == strlen(d->tables[k]->fields[c].name) && !_strnicmp(r->names[i]->data, d->tables[k]->fields[c].name, (size_t)r->names[i]->len);
    an_db_puts(b, i ? ",{\"name\":" : "{\"name\":");
    an_desk_quote(b, r->names[i]->data, r->names[i]->len);
    an_db_puts(b, hidden ? ",\"kind\":\"secret\"}" : number ? ",\"kind\":\"int\"}" : ",\"kind\":\"string\"}");
    if (hidden) r->names[i]->len = 0; // a sign for the rows below
  }
  an_db_puts(b, "],\"total\":");
  an_db_put_int(b, r->count);
  an_db_puts(b, ",\"rows\":[");
  for (int64_t k = 0; k < r->count && k < AN_DESK_SHOWN; k++) {
    an_db_puts(b, k ? ",[" : "[");
    for (int i = 0; i < r->columns; i++) {
      const an_db_value *v = &r->cells[k * r->columns + i];
      if (i) an_db_puts(b, ",");
      if (v->type != AN_DB_NULL && (!r->names[i]->len || an_desk_hides(d, secrets, v))) an_db_puts(b, "{\"secret\":true}");
      else an_desk_put_cell(b, NULL, v, 2000);
    }
    an_db_puts(b, "]");
  }
  an_db_puts(b, "]");
}

// Only reading, and the database itself makes sure of it.
static bool an_desk_read_only(an_database *b, bool on, an_db_error *e) {
  an_data_seat *s = an_data_take(b, false);
  const char *order = b->kind == AN_DB_SQLITE ? on ? "pragma query_only = on" : "pragma query_only = off" : on ? "start transaction read only" : "rollback";
  bool ok = s->db && an_db_exec(s->db, order, &s->error);
  if (!ok && !on && s->db) s->db->lost = true; // connect again, so nothing stays open
  if (!ok) *e = s->error, s->error = (an_db_error){0};
  an_data_give(s);
  return ok;
}

// Without `save`, a command that changes something runs, is counted and is undone. Then the browser asks.
static void an_desk_sql(const an_desk_base *d, const an_desk_form *f, an_db_buf *b) {
  static an_str empty = {-1, 0};
  an_str *sql = an_desk_get(f, "", "sql");
  if (!sql) sql = &empty;
  bool save = an_desk_get(f, "", "save") != NULL;
  an_desk_order order = an_desk_understand(sql);
  an_db_error e = {0};
  if (!*order.first) return an_desk_say(b, "Write a command first, such as: select * from users");
  if (an_db_one_of(order.first, " create alter drop truncate rename ")) return an_desk_say(b, "The classes of your program decide about the tables. Change the class and start the program, then the table is changed");
  if (!order.known) return an_desk_say(b, "Here you can use select, insert, update and delete");
  if (order.writes && !an_desk_may_change(d, NULL, b)) return;
  for (int k = 0; k < d->count; k++)
    for (int i = 0; i < d->tables[k]->count; i++)
      if (d->tables[k]->fields[i].secret && an_desk_names(sql, d->tables[k]->fields[i].name)) {
        an_db_fail(&e, AN_DB_BAD_USE, "`%s` is secret, so it cannot be used here", d->tables[k]->fields[i].name);
        return an_desk_problem(b, d->base, &e);
      }
  for (int k = 0; order.writes && k < d->count; k++) if ((d->tables[k]->history || d->tables[k]->trash) && an_desk_names(sql, d->tables[k]->name)) {
    an_db_fail(&e, AN_DB_BAD_USE, "`%s` has a `%s`, and SQL would go around it. Change the rows in the table itself", d->tables[k]->name, d->tables[k]->history ? "history" : "trash");
    return an_desk_problem(b, d->base, &e);
  }
  an_desk_secrets secrets = {0};
  an_query q = {0, &sql, NULL, 0};
  an_db_rows rows = {0};
  int64_t changed = 0, from = an_data_ping_us();
  bool ok = an_desk_find_secrets(d, sql, &secrets, &e);
  if (ok && order.writes) {
    ok = an_desk_begin(d->base, &e);
    if (ok) ok = an_data_command(d->base, &q, &rows, 100000, &changed, &e), ok = ok ? an_desk_end(d->base, save, &e) : (an_desk_end(d->base, false, NULL), false);
  } else if (ok && (ok = an_desk_read_only(d->base, true, &e))) {
    an_db_error second = {0};
    ok = an_data_command(d->base, &q, &rows, 100000, NULL, &e);
    if (!an_desk_read_only(d->base, false, ok ? &e : &second)) ok = false;
    an_db_error_free(&second);
  }
  if (!ok) an_desk_problem(b, d->base, &e);
  else {
    an_db_puts(b, "{");
    if (order.writes) an_db_puts(b, save ? "\"saved\":true,\"changed\":" : "\"ask\":true,\"changed\":"), an_db_put_int(b, changed), an_db_puts(b, ",");
    an_db_puts(b, "\"ms\":");
    an_db_put_int(b, (an_data_ping_us() - from) / 1000);
    an_db_puts(b, ",");
    an_desk_put_result(d, &rows, &secrets, b);
    an_db_puts(b, "}");
  }
  an_db_rows_free(&rows);
  for (int64_t i = 0; i < secrets.count; i++) an_db_disown(secrets.texts[i]);
  free(secrets.texts);
}
