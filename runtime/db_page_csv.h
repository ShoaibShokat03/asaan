// CSV files for the database page, made so that Excel reads and writes them. Included by db_page.h.

// Excel runs a text such as =1+1 as a formula. A ' in front stops that, and is taken away again when the file is read.
static bool an_desk_formula(const char *p, int64_t len) {
  int64_t n = 0;
  while (n < len && p[n] == '\'') n++;
  return n < len && strchr("=+-@\t\r", p[n]) && p[n];
}

static void an_desk_put_csv(an_db_buf *b, const char *p, size_t len, char between, bool is_text) {
  bool quote = is_text && !len; // "" is an empty text, and nothing at all is null
  bool shield = is_text && an_desk_formula(p, (int64_t)len);
  for (size_t i = 0; i < len; i++) quote |= p[i] == between || p[i] == '"' || p[i] == '\n' || p[i] == '\r';
  quote |= len && (*p == ' ' || p[len - 1] == ' ');
  if (quote) an_db_puts(b, "\"");
  if (shield) an_db_puts(b, "'");
  for (size_t i = 0; i < len; i++) an_db_put(b, p + i, 1), p[i] == '"' ? an_db_puts(b, "\"") : (void)0;
  if (quote) an_db_puts(b, "\"");
}

static char an_desk_between(const an_desk_form *f) {
  const an_str *s = an_desk_get(f, "", "between");
  return s && s->len == 1 && strchr(",;\t", s->data[0]) ? s->data[0] : ',';
}

// The rows are read in parts, so a big table does not have to fit in the memory twice.
static bool an_desk_export(const an_desk_base *d, const an_db_table *t, const an_desk_form *f, an_db_buf *b) {
  char between = an_desk_between(f), text[2] = {between, 0};
  int id = an_desk_id(t);
  an_db_error e = {0};
  an_db_buf file = {0};
  bool first = true;
  an_db_puts(&file, "\xEF\xBB\xBF"); // so Excel knows that it is UTF-8
  for (int i = 0; i < t->count; i++) if (!t->fields[i].secret) an_db_puts(&file, first ? "" : text), an_db_puts(&file, t->fields[i].name), first = false;
  an_db_puts(&file, "\r\n");
  int64_t last = 0, got = 0;
  for (bool more = false; !more || got == 1000; more = true) {
    an_data_sql s = {.base = d->base};
    an_db_rows rows;
    an_data_put(&s, "select ");
    an_desk_put_columns(&s, t);
    an_data_put(&s, " from ");
    an_data_put_name(&s, t->name);
    const char *next = an_desk_put_filter(&s, t, f);
    if (more) an_data_put(&s, next), an_data_put_name(&s, t->fields[id].name), an_data_put(&s, " > "), an_data_put_value(&s, an_db_int(last));
    an_data_put(&s, " order by ");
    an_data_put_name(&s, t->fields[id].name);
    an_data_put(&s, " limit 1000");
    bool ok = an_data_go(&s, &rows, 1000, NULL, &e);
    if (ok && file.len > AN_DESK_FILE) an_db_rows_free(&rows), ok = an_db_fail(&e, AN_DB_BAD_USE, "This table is too big for one CSV file. Search for a part of the rows first");
    if (!ok) return free(file.data), an_desk_problem(b, d->base, &e), false;
    got = rows.count;
    for (int64_t r = 0; r < rows.count; r++) {
      first = true;
      for (int i = 0; i < t->count; i++) {
        const an_db_field *field = &t->fields[i];
        an_db_value v = an_desk_value(field, &rows, r, i);
        if (i == id && v.type == AN_DB_INT) last = v.i;
        if (field->secret) continue;
        if (!first) an_db_puts(&file, text);
        first = false;
        if (v.type == AN_DB_NULL) continue;
        an_db_buf cell = {0};
        an_desk_put_text(&cell, field, &v);
        if (between == ';' && (v.type == AN_DB_DECIMAL || v.type == AN_DB_FLOAT)) for (size_t k = 0; k < cell.len; k++) if (cell.data[k] == '.') cell.data[k] = ','; // 12,50 is a number in such an Excel
        an_desk_put_csv(&file, cell.data, cell.len, between, field->type == AN_DB_TEXT);
        free(cell.data);
      }
      an_db_puts(&file, "\r\n");
    }
    an_db_rows_free(&rows);
  }
  *b = file;
  return true;
}

// ---------- Reading ----------

typedef struct { const char *p, *end; char between; int line; bool bad; } an_desk_file;
typedef struct { an_str *text; bool quoted; } an_desk_cell;

// Reads one line of cells. A cell in quotes can have several lines. Gives how many cells, or 0 at the end.
static int an_desk_read_line(an_desk_file *f, an_desk_cell *cells, int room) {
  int count = 0;
  if (f->p >= f->end) return 0;
  for (;;) {
    an_db_buf b = {0};
    bool quoted = f->p < f->end && *f->p == '"';
    if (quoted) {
      for (f->p++;; f->p++) {
        if (f->p >= f->end) { f->bad = true; break; }
        if (*f->p == '"') {
          if (f->p + 1 < f->end && f->p[1] == '"') f->p++;
          else { f->p++; break; }
        }
        f->line += *f->p == '\n';
        an_db_put(&b, f->p, 1);
      }
    }
    while (f->p < f->end && *f->p != f->between && *f->p != '\n' && *f->p != '\r') an_db_put(&b, f->p++, 1);
    if (count < room) cells[count++] = (an_desk_cell){an_db_own(b.data, (int64_t)b.len), quoted}; else f->bad = true;
    free(b.data);
    if (f->p < f->end && *f->p == f->between) { f->p++; continue; }
    if (f->p < f->end && *f->p == '\r') f->p++;
    if (f->p < f->end && *f->p == '\n') f->p++;
    f->line++;
    return count;
  }
}

static char an_desk_find_between(const char *p, const char *end) {
  int64_t counts[3] = {0};
  bool in = false;
  for (; p < end && (in || (*p != '\n' && *p != '\r')); p++) {
    if (*p == '"') in = !in;
    else if (!in) counts[0] += *p == ',', counts[1] += *p == ';', counts[2] += *p == '\t';
  }
  return counts[1] > counts[0] && counts[1] >= counts[2] ? ';' : counts[2] > counts[0] ? '\t' : ',';
}

typedef struct { int count; an_db_buf text; } an_desk_mistakes;
static void an_desk_add_mistake(an_desk_mistakes *m, int line, an_db_error *e) {
  if (m->count++ < AN_DESK_MISTAKES) {
    an_db_buf one = {0};
    if (line) an_db_puts(&one, "Line "), an_db_put_int(&one, line), an_db_puts(&one, ": ");
    if (e->message) an_db_put(&one, e->message->data, (size_t)e->message->len);
    if (m->text.len) an_db_puts(&m->text, ",");
    an_desk_quote(&m->text, one.data, (int64_t)one.len);
    free(one.data);
  }
  an_db_error_free(e);
}

// One cell as a value. `given` is false when the field gets its usual value.
static bool an_desk_read_cell(const an_db_field *f, const an_desk_cell *c, char between, bool is_new, bool *given, an_db_value *v, an_db_error *e) {
  bool plain = f->type == AN_DB_TEXT && !an_desk_is_json(f);
  *given = true;
  *v = an_db_null();
  if (!c->text->len && (!plain || (f->nullable && !c->quoted))) {
    if (is_new && !f->nullable) return *given = false, true;
    return f->nullable || an_db_fail(e, AN_DB_REQUIRED, "`%s` needs a value", f->name);
  }
  an_str *s = c->text;
  if (f->type == AN_DB_TEXT && s->len > 1 && s->data[0] == '\'' && an_desk_formula(s->data, s->len)) memmove(s->data, s->data + 1, (size_t)--s->len);
  if (between == ';' && (f->type == AN_DB_DECIMAL || f->type == AN_DB_FLOAT) && !memchr(s->data, '.', (size_t)s->len)) {
    char *comma = memchr(s->data, ',', (size_t)s->len);
    if (comma) *comma = '.';
  }
  return an_desk_parse(f, s, v, e) && an_db_check_field(f, v, e);
}

// A line with an `id` changes that row, and one without adds a row. All lines are saved, or none.
// Without `save`, everything is tried and undone, so that the browser can ask first.
static void an_desk_import(const an_desk_base *d, const an_db_table *t, const an_desk_form *f, const char *data, size_t len, an_db_buf *b) {
  if (!an_desk_may_change(d, t, b)) return;
  if (len > 2 && !memcmp(data, "\xEF\xBB\xBF", 3)) data += 3, len -= 3;
  an_desk_file file = {data, data + len, an_desk_find_between(data, data + len), 1, false};
  an_desk_cell cells[AN_DB_MAX_FIELDS];
  int map[AN_DB_MAX_FIELDS], id_field = an_desk_id(t), id_cell = -1, width = an_desk_read_line(&file, cells, AN_DB_MAX_FIELDS);
  bool save = an_desk_get(f, "", "save") != NULL;
  an_desk_mistakes wrong = {0};
  an_db_error e = {0};
  int64_t added = 0, changed = 0, same = 0;
  for (int i = 0; i < width; i++) {
    an_str *name = cells[i].text;
    map[i] = -1;
    while (name->len && strchr(" \t", name->data[name->len - 1])) name->len--;
    for (int k = 0; k < t->count; k++) if ((size_t)name->len == strlen(t->fields[k].name) && !_strnicmp(name->data, t->fields[k].name, (size_t)name->len)) map[i] = k;
    int shown = name->len > 100 ? 100 : (int)name->len;
    if (map[i] < 0 && name->len) an_db_fail(&e, AN_DB_BAD_USE, "The table `%s` has no column `%.*s`. The first line must have the names of the columns", t->name, shown, name->data);
    else if (map[i] >= 0 && t->fields[map[i]].secret) an_db_fail(&e, AN_DB_BAD_USE, "`%s` is secret, so it cannot be imported. Remove this column", t->fields[map[i]].name);
    for (int k = 0; k < i; k++) if (map[i] >= 0 && map[k] == map[i]) an_db_fail(&e, AN_DB_BAD_USE, "The column `%s` is there twice", t->fields[map[i]].name);
    if (map[i] == id_field) id_cell = i;
    if (e.kind) an_desk_add_mistake(&wrong, 0, &e);
  }
  for (int i = 0; i < width; i++) an_db_disown(cells[i].text);
  if (!width) an_db_fail(&e, AN_DB_BAD_USE, "This file is empty"), an_desk_add_mistake(&wrong, 0, &e);
  if (!wrong.count && !an_desk_begin(d->base, &e)) return an_desk_problem(b, d->base, &e);

  for (int line = file.line, count; wrong.count < AN_DESK_MISTAKES && width && (count = an_desk_read_line(&file, cells, AN_DB_MAX_FIELDS)); line = file.line) {
    int fields[AN_DB_MAX_FIELDS], n = 0;
    an_db_value values[AN_DB_MAX_FIELDS];
    int64_t id = 0;
    bool blank = true, given, ok = !file.bad;
    for (int i = 0; i < count; i++) blank &= !cells[i].text->len && (!cells[i].quoted || count > 1);
    if (!ok) an_db_fail(&e, AN_DB_BAD_USE, "A `\"` is not closed, or the line has too many cells"), an_desk_add_mistake(&wrong, line, &e);
    else if (!blank && count != width) ok = false, an_db_fail(&e, AN_DB_BAD_USE, "This line has %d cells, but the first line has %d", count, width), an_desk_add_mistake(&wrong, line, &e);
    if (blank || !ok) goto next;
    if (id_cell >= 0 && cells[id_cell].text->len) {
      an_db_value v;
      if (an_desk_parse(&t->fields[id_field], cells[id_cell].text, &v, &e)) id = v.i; else ok = false, an_desk_add_mistake(&wrong, line, &e);
    }
    bool is_new = !(id_cell >= 0 && cells[id_cell].text->len);
    for (int k = 0; k < t->count; k++) {
      int cell = -1;
      an_db_value v = an_db_null();
      given = false;
      for (int i = 0; i < width; i++) if (map[i] == k) cell = i;
      if (k == id_field || (cell < 0 && !is_new)) continue;
      bool fine = cell < 0 || an_desk_read_cell(&t->fields[k], &cells[cell], file.between, is_new, &given, &v, &e);
      if (fine && !given && !(fine = an_desk_missing(&t->fields[k], &v)))
        an_db_fail(&e, AN_DB_REQUIRED, t->fields[k].secret ? "`%s` is secret and needs a value, so only your program can add rows" : "`%s` needs a value", t->fields[k].name);
      if (!fine) ok = false, an_desk_drop(&v), an_desk_add_mistake(&wrong, line, &e);
      else fields[n] = k, values[n++] = v;
    }
    if (wrong.count) goto next; // the other lines are only looked at
    if (is_new) ok = an_data_add(d->base, t, n, fields, values, NULL, &e), added += ok;
    else {
      an_db_rows rows;
      ok = an_desk_read_row(d->base, t, id, &rows, &e);
      if (ok && !rows.count) ok = an_db_fail(&e, AN_DB_BAD_USE, "There is no row with `%s` %lld. To add a new row, leave this cell empty", t->fields[id_field].name, (long long)id);
      int other = 0;
      for (int i = 0; ok && i < n; i++) { // only what is different
        an_db_value now = an_desk_value(&t->fields[fields[i]], &rows, 0, fields[i]);
        an_db_buf x = {0}, y = {0};
        an_desk_put_text(&x, NULL, &now), an_desk_put_text(&y, NULL, &values[i]);
        if (now.type == values[i].type && x.len == y.len && (!x.len || !memcmp(x.data, y.data, x.len))) an_desk_drop(&values[i]);
        else fields[other] = fields[i], values[other++] = values[i];
        free(x.data), free(y.data);
      }
      if (ok) n = other, ok = an_desk_update(d->base, t, id, n, fields, values, &e), n ? (changed += ok) : (same += ok);
      an_db_rows_free(&rows);
    }
    if (!ok) {
      an_desk_end(d->base, false, NULL);
      an_desk_explain(d, t, id, n, fields, values, &e);
      an_desk_add_mistake(&wrong, line, &e);
    }
  next:
    while (n) an_desk_drop(&values[--n]);
    for (int i = 0; i < count; i++) an_db_disown(cells[i].text);
    if (file.bad) break;
  }
  if (!wrong.count && !(added + changed + same)) an_db_fail(&e, AN_DB_BAD_USE, "This file has no rows, only the names of the columns"), an_desk_add_mistake(&wrong, 0, &e);
  if (!an_desk_end(d->base, save && !wrong.count, &e)) an_desk_add_mistake(&wrong, 0, &e);
  if (wrong.count) {
    an_db_puts(b, "{\"error\":\"Nothing was imported\",\"mistakes\":[");
    an_db_put(b, wrong.text.data, wrong.text.len);
    an_db_puts(b, "]}");
  } else {
    an_db_puts(b, save ? "{\"saved\":true,\"added\":" : "{\"ask\":true,\"added\":");
    an_db_put_int(b, added);
    an_db_puts(b, ",\"changed\":");
    an_db_put_int(b, changed);
    an_db_puts(b, ",\"same\":");
    an_db_put_int(b, same);
    an_db_puts(b, "}");
  }
  free(wrong.text.data);
}
