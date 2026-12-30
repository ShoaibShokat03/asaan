// dataTable<Product>(columns: ["name", "price"], search: ["name"], size: 20). What the visitor chose stands in the address, so
// going back, loading again and sharing a link work, also without JavaScript. Only names that the compiler wrote here are used
// from it: anything else in the address is left out. The rows come from the normal calls of store.h, see src/table_check.h
#ifndef AN_TABLE_H
#define AN_TABLE_H
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_TABLE_CSV 10000   // the most rows in one CSV file
#define AN_TABLE_OPTIONS 100 // with more values, the visitor writes one
#define AN_TABLE_WORD 200    // letters of a search

typedef struct { const char *name; bool plain, sortable, hideable, own; } an_table_column; // plain: a CSV file has it. own: the program says what a cell shows
typedef struct { const char *in_address; const an_type *type; int field; char side; } an_table_filter; // side: '>' for the lowest value, '<' for the highest one
typedef struct {
  const char *prefix, *sort, *file, *id, *choose_name;
  const an_type *row;
  int column_count, filter_count, choose_count, size;
  const an_table_column *columns;
  const an_table_filter *filters;
  const char *const *paths; // of the buttons for the chosen rows
  bool csv, can_search, can_sort, can_hide, is_list; // is_list: the program shows each row itself
} an_table_info;

typedef struct {
  an_str *text; // what is chosen, by the type of the field
  an_maybe_int number;
  an_maybe_bool yes;
  an_maybe_float part;
  an_maybe_dec exact;
  an_maybe_time when;
  an_head *choice;
  an_str *chosen; // the same as text, or NULL
  an_str **options;
  int64_t *counts; // how many rows have it
  int option_count;
  bool many;
} an_table_chosen;

typedef struct {
  const an_table_info *info;
  an_page *p;
  const an_str *label, *empty, *const *titles, *const *labels; // of the program
  an_str *search, *sort;
  int64_t page, size, count, last;
  bool in_csv, *hidden, narrowed; // narrowed: there is a search or a filter
  int id, form;
  int64_t mark; // where this cell begins
  bool first;
  const char *object;
  an_buf csv;
  an_table_chosen filters[];
} an_table;

static void an_table_free(void *place) {
  for (an_table *t = place, *next; t; t = next) {
    next = *((an_table **)(void *)t - 2);
    if (t->search) an_release(t->search);
    if (t->sort) an_release(t->sort);
    for (int i = 0; i < t->info->filter_count; i++) {
      an_table_chosen *f = &t->filters[i];
      if (f->text) an_release(f->text);
      if (f->chosen) an_release(f->chosen);
      for (int k = 0; k < f->option_count; k++) an_release(f->options[k]);
      free(f->options), free(f->counts);
    }
    free(t->hidden);
    free(t->csv.data);
    free((an_table **)(void *)t - 2);
  }
}

// ---------- The address ----------

static bool an_table_named(const an_table *t, const an_str *name, const char *own) {
  size_t n = strlen(t->info->prefix), m = strlen(own);
  return (size_t)name->len == n + m && !memcmp(name->data, t->info->prefix, n) && !memcmp(name->data + n, own, m);
}

// What the address says for this name, or NULL. Empty is the same as not there.
static const an_str *an_table_sent(const an_table *t, const char *own) {
  const an_http_pairs *q = an_web_now->request->query;
  for (int i = 0; i < q->count; i++) if (an_table_named(t, q->items[i].name, own)) return q->items[i].value->len && an_utf8_ok(q->items[i].value->data, q->items[i].value->len) && !memchr(q->items[i].value->data, 0, (size_t)q->items[i].value->len) ? q->items[i].value : NULL;
  return NULL;
}

static bool an_table_filter_named(const an_table *t, const an_str *name) {
  for (int i = 0; i < t->info->filter_count; i++) if (an_is_name(name, t->info->filters[i].in_address)) return true;
  return false;
}

static void an_table_put_path(an_buf *b) {
  an_view rest = an_web_now->request->target, path = rest;
  an_view_next(&rest, '?', &path);
  bool odd = path.len < 1 || *path.data != '/' || (path.len > 1 && (path.data[1] == '/' || path.data[1] == '\\')); // //x would be another website
  if (odd) an_put_c(b, "/"); else an_put(b, path.data, path.len);
}

// This same address with another value for one name. NULL as the value takes it out. Another order or search begins at page 1.
static an_str *an_table_address(const an_table *t, const char *name, const char *value, bool clear) {
  const an_http_pairs *q = an_web_now->request->query;
  an_buf b = {0};
  an_table_put_path(&b);
  char mark = '?';
  for (int i = 0; i < q->count; i++) {
    const an_str *is = q->items[i].name;
    if (!q->items[i].value->len || an_table_named(t, is, "page") || an_table_named(t, is, "save") || (name && an_table_named(t, is, name))) continue;
    if (clear && (an_table_named(t, is, "search") || an_table_filter_named(t, is))) continue;
    an_put(&b, &mark, 1), mark = '&';
    an_web_put_part(&b, is), an_put_c(&b, "="), an_web_put_part(&b, q->items[i].value);
  }
  if (name && value) {
    an_put(&b, &mark, 1), an_put_c(&b, t->info->prefix), an_put_c(&b, name), an_put_c(&b, "=");
    an_str *v = an_from_c(value);
    an_web_put_part(&b, v);
    an_release(v);
  }
  return an_buf_text(&b);
}

static void an_table_href(const an_table *t, const char *name, const char *value, bool clear) {
  an_str *to = an_table_address(t, name, value, clear);
  an_part_address(t->p, "href", to);
  an_release(to);
}

static bool an_table_has_name(const an_str *list, const char *name) { // stock,brand
  an_view rest = an_str_view(list), part;
  while (an_view_next(&rest, ',', &part)) if (an_view_is(part, name)) return true;
  return false;
}

static void an_table_read_filter(an_table *t, int i) {
  const an_table_filter *f = &t->info->filters[i];
  an_table_chosen *c = &t->filters[i];
  const an_str *s = an_table_sent(t, f->in_address + strlen(t->info->prefix));
  if (!s || s->len > 1000) return;
  if (f->type->kind == AN_TEXT) c->text = an_copy_text(s);
  else if (f->type->kind == AN_FLOAT) { if (s->len > 40 || !an_web_read_text(f->type, s, &c->part.v)) return; c->part.has = true; }
  else if (f->type->kind == AN_DECIMAL) { if (s->len > 40 || !an_web_read_text(f->type, s, &c->exact.v)) return; c->exact.has = true; }
  else if (f->type->kind == AN_TIME) {
    if (s->len > 40 || !an_web_read_text(f->type, s, &c->when.v)) return;
    if (f->side == '<' && s->len == 10) c->when.v += AN_TIME_DAY - 1; // the whole last day
    c->when.has = true;
  } else if (f->type->kind == AN_INT) { if (s->len > 20 || !an_web_read_text(f->type, s, &c->number.v)) return; c->number.has = true; }
  else if (f->type->kind == AN_BOOL) { if (!an_is_name(s, "true") && !an_is_name(s, "false")) return; c->yes = (an_maybe_bool){true, an_is_name(s, "true")}; }
  else for (int k = 0; k < f->type->field_count; k++) if (an_is_name(s, f->type->choices[k].name)) c->choice = f->type->choices[k].only;
  if (f->type->kind == AN_ENUM && !c->choice) return;
  c->chosen = an_copy_text(s);
  t->narrowed = true;
}

static an_table *an_table_new(an_page *p, const an_table_info *info, const char *look, const an_str *label, const an_str *empty, const an_str *const *titles, const an_str *const *labels) {
  an_table **room = an_grow(NULL, 1, 2 * sizeof(an_table *) + sizeof(an_table) + sizeof(an_table_chosen) * (size_t)info->filter_count);
  memset(room, 0, 2 * sizeof(an_table *) + sizeof(an_table) + sizeof(an_table_chosen) * (size_t)info->filter_count);
  an_table *t = (an_table *)(void *)(room + 2); // a `decimal` must begin at a multiple of 16
  an_web_call *c = an_web_now;
  *room = c->tables, c->tables = t, c->free_tables = an_table_free; // it ends with the visit, also after an error
  t->info = info, t->p = p, t->label = label, t->empty = empty, t->titles = titles, t->labels = labels, t->page = 1, t->size = info->size;
  t->hidden = an_grow(NULL, (size_t)info->column_count + 1, sizeof *t->hidden);
  memset(t->hidden, 0, sizeof *t->hidden * ((size_t)info->column_count + 1));
  t->id = an_part_id(), t->form = an_part_id();
  c->has_table = true;

  const an_str *s = info->can_search ? an_table_sent(t, "search") : NULL;
  if (s) {
    int64_t len = s->len < AN_TABLE_WORD ? s->len : AN_TABLE_WORD;
    while (len < s->len && len && ((unsigned char)s->data[len] & 0xC0) == 0x80) len--;
    t->search = an_new_text(len);
    memcpy(t->search->data, s->data, (size_t)len);
    t->narrowed = true;
  }
  if ((s = an_table_sent(t, "sort"))) for (int i = 0; i < info->column_count; i++)
    if (info->columns[i].sortable && (an_is_name(s, info->columns[i].name) || (*s->data == '-' && (size_t)s->len == strlen(info->columns[i].name) + 1 && !memcmp(s->data + 1, info->columns[i].name, (size_t)s->len - 1)))) t->sort = an_copy_text(s);
  if (!t->sort) t->sort = an_from_c(info->sort);
  if ((s = an_table_sent(t, "page")) && s->len < 12) for (int64_t i = t->page = 0; i < s->len; i++) {
    if (s->data[i] < '0' || s->data[i] > '9') { t->page = 1; break; }
    t->page = t->page * 10 + s->data[i] - '0';
  }
  if (t->page < 1) t->page = 1;
  s = info->can_hide ? an_table_sent(t, "hide") : NULL;
  for (int i = 0; s && i < info->column_count; i++) t->hidden[i] = info->columns[i].hideable && an_table_has_name(s, info->columns[i].name);
  for (int i = 0; i < info->filter_count; i++) an_table_read_filter(t, i);
  if (info->csv && (s = an_table_sent(t, "save")) && an_is_name(s, "csv")) t->in_csv = true, t->page = 1, t->size = AN_TABLE_CSV;

  an_ui_start(p, "section", "an-data", look);
  an_part_format(p, " id=\"an%d\"", t->id);
  an_ui_attribute(p, "aria-label", label);
  an_part_put(p, ">\n");
  an_part_done(p);
  return t;
}

static void an_table_total(an_table *t, int64_t count) {
  t->count = count;
  t->last = count > 0 ? (count - 1) / t->info->size + 1 : 1;
  if (t->page > t->last) t->page = t->last; // rows can be gone since the link was made
}

// The values that a filter can have. Only of the rows that this visitor may see: `w` says which.
static void an_table_options(an_table *t, int i, an_database *b, const an_db_table *table, const an_data_which *w, int line) {
  if (t->in_csv) return;
  an_table_chosen *f = &t->filters[i];
  const char *column = table->fields[t->info->filters[i].field].name;
  bool is_int = t->info->filters[i].type->kind == AN_INT, is_bool = t->info->filters[i].type->kind == AN_BOOL;
  an_db_rows rows;
  an_db_error e = {0};
  an_data_sql s = {.base = b};
  an_data_put(&s, "select "), an_data_put_name(&s, column), an_data_put(&s, ", count(*) from "), an_data_put_name(&s, table->name);
  an_data_which which = *w; // all filters but this one. They stand in the order of the table, after the search
  an_data_extra *others = an_grow(NULL, (size_t)w->extra_count + 1, sizeof *others);
  for (int k = 0; k < w->extra_count; k++) others[k] = w->extras[k];
  others[w->extra_count - t->info->filter_count + i].value = an_db_null();
  which.extras = others;
  an_data_put_where(&s, table, &which);
  free(others);
  an_data_put(&s, " group by "), an_data_put_name(&s, column), an_data_put(&s, " order by "), an_data_put_name(&s, column), an_data_put(&s, " limit "), an_data_put_value(&s, an_db_int(AN_TABLE_OPTIONS + 1));
  if (!an_data_go(&s, &rows, AN_TABLE_OPTIONS + 1, NULL, &e)) return an_data_fail(b, &e, line);
  f->options = an_grow(NULL, (size_t)rows.count + 1, sizeof *f->options);
  f->counts = an_grow(NULL, (size_t)rows.count + 1, sizeof *f->counts);
  bool ok = true;
  for (int64_t r = 0; ok && r < rows.count; r++) {
    if (an_db_is_null(&rows, r, 0)) continue;
    an_str *text = NULL;
    int64_t n = 0, count = 0;
    bool yes = false;
    ok = is_bool ? an_db_read_bool(&rows, r, 0, &yes, &e) : is_int ? an_db_read_int(&rows, r, 0, &n, &e) : an_db_read_text(&rows, r, 0, &text, &e);
    if (!ok) break;
    if (is_int) text = an_text_int(n);
    if (is_bool) text = an_text_bool(yes);
    ok = an_db_read_int(&rows, r, 1, &count, &e);
    if (!text->len || f->option_count == AN_TABLE_OPTIONS) { f->many |= text->len > 0; an_release(text); continue; }
    f->counts[f->option_count] = count;
    f->options[f->option_count++] = text;
  }
  an_db_rows_free(&rows);
  if (!ok) an_data_fail(b, &e, line);
}

// ---------- Above the rows ----------

static void an_table_put_word(an_page *p, const char *english) {
  const char *s = an_part_word(english);
  an_page_safe(&p->body, s, (int64_t)strlen(s));
}

// How many rows have this value, or -1 when it is not known.
static int64_t an_table_many(const an_table_chosen *c, const char *value) {
  for (int k = 0; k < c->option_count; k++) if (an_is_name(c->options[k], value)) return c->counts[k];
  return 0;
}

static void an_table_option(an_page *p, const an_str *value, const char *shown, bool chosen, int64_t count) {
  an_part_put(p, "<option");
  an_ui_attribute(p, "value", value);
  an_part_put(p, chosen ? " selected>" : ">");
  if (shown) an_table_put_word(p, shown); else an_part_safe(p, value);
  if (count >= 0) an_part_format(p, " (%lld)", (long long)count);
  an_part_put(p, "</option>");
}

static void an_table_filter_field(an_table *t, int i) {
  an_page *p = t->p;
  const an_table_filter *f = &t->info->filters[i];
  const an_table_chosen *c = &t->filters[i];
  int kind = f->type->kind;
  if (f->side == '<') return; // it stands beside the lowest value
  if (f->side) {
    an_part_put(p, "<fieldset class=\"an-field\"><legend class=\"an-label\">");
    an_part_safe(p, t->titles[t->info->column_count + i]);
    an_part_put(p, "</legend><div class=\"an-range\">");
    for (int k = 0; k < 2; k++) {
      an_part_format(p, "<input class=\"an-input\" type=\"%s\"%s name=\"%s\" placeholder=\"%s\" aria-label=\"%s\"", kind == AN_TIME ? "date" : "number", kind == AN_TIME || kind == AN_INT ? "" : " step=\"any\"", f[k].in_address, an_part_word(k ? "To" : "From"), an_part_word(k ? "To" : "From"));
      if (c[k].chosen) an_ui_attribute(p, "value", c[k].chosen);
      an_part_put(p, ">");
    }
    an_part_put(p, "</div></fieldset>");
    return;
  }
  an_part_put(p, "<label class=\"an-field\">");
  an_part_put(p, "<span class=\"an-label\">");
  an_part_safe(p, t->titles[t->info->column_count + i]);
  an_part_put(p, "</span>");
  if (c->many) {
    int list = an_part_id();
    an_part_format(p, "<input class=\"an-input\" name=\"%s\" list=\"an%d\" autocomplete=\"off\"", f->in_address, list);
    if (c->chosen) an_ui_attribute(p, "value", c->chosen);
    an_part_format(p, "><datalist id=\"an%d\">", list);
    for (int k = 0; k < c->option_count; k++) an_table_option(p, c->options[k], NULL, false, -1);
    an_part_put(p, "</datalist></label>");
    return;
  }
  an_part_format(p, "<select class=\"an-input\" name=\"%s\"><option value=\"\">", f->in_address);
  an_table_put_word(p, "All"), an_part_put(p, "</option>");
  if (kind == AN_BOOL) for (int k = 1; k >= 0; k--) {
    an_part_format(p, "<option value=\"%s\"%s>", k ? "true" : "false", c->yes.has && c->yes.v == k ? " selected" : "");
    an_table_put_word(p, k ? "Yes" : "No"), an_part_format(p, " (%lld)</option>", (long long)an_table_many(c, k ? "true" : "false"));
  } else if (kind == AN_ENUM) for (int k = 0; k < f->type->field_count; k++) {
    an_str *name = an_from_c(f->type->choices[k].name);
    an_table_option(p, name, NULL, c->choice && c->choice == f->type->choices[k].only, an_table_many(c, f->type->choices[k].name));
    an_release(name);
  } else {
    bool seen = false;
    for (int k = 0; k < c->option_count; k++) {
      bool chosen = c->chosen && an_part_same(c->options[k], c->chosen);
      seen |= chosen;
      an_table_option(p, c->options[k], NULL, chosen, c->counts[k]);
    }
    if (c->chosen && !seen) an_table_option(p, c->chosen, NULL, true, 0); // no row has it any more
  }
  an_part_put(p, "</select></label>");
}

static bool an_table_sorted(const an_table *t, int column, bool down) {
  const char *name = t->info->columns[column].name;
  const an_str *s = t->sort;
  return down ? *s->data == '-' && (size_t)s->len == strlen(name) + 1 && !memcmp(s->data + 1, name, (size_t)s->len - 1) : an_is_name(s, name);
}

static void an_table_tools(an_table *t) {
  an_page *p = t->p;
  const an_table_info *info = t->info;
  if (!info->can_search && !info->filter_count && !info->can_sort) return;
  an_buf path = {0};
  an_table_put_path(&path);
  an_str *to = an_buf_text(&path);
  an_part_format(p, "<form class=\"an-data-tools%s\" method=\"get\" role=\"search\"", info->can_search || info->filter_count ? "" : " an-data-phone");
  an_part_address(p, "action", to);
  an_release(to);
  an_part_put(p, ">");
  const an_http_pairs *q = an_web_now->request->query;
  for (int i = 0; i < q->count; i++) { // the rest of the address stays
    const an_str *name = q->items[i].name;
    if (!q->items[i].value->len || an_table_named(t, name, "page") || an_table_named(t, name, "save") || an_table_named(t, name, "search") || an_table_filter_named(t, name) || (info->can_sort && an_table_named(t, name, "sort"))) continue;
    an_part_put(p, "<input type=\"hidden\"");
    an_ui_attribute(p, "name", name), an_ui_attribute(p, "value", q->items[i].value);
    an_part_put(p, ">");
  }
  if (info->can_search) {
    an_part_put(p, "<label class=\"an-field an-data-search\"><span class=\"an-label\">");
    an_table_put_word(p, "Search");
    an_part_format(p, "</span><input class=\"an-input\" type=\"search\" name=\"%ssearch\" maxlength=\"%d\" autocomplete=\"off\"", info->prefix, AN_TABLE_WORD);
    if (t->search) an_ui_attribute(p, "value", t->search);
    an_part_put(p, "></label>");
  }
  for (int i = 0; i < info->filter_count; i++) an_table_filter_field(t, i);
  if (info->can_sort) { // a phone has no head with links
    bool chosen = false;
    an_part_put(p, "<label class=\"an-field");
    an_part_put(p, info->is_list ? "\"><span class=\"an-label\">" : " an-data-phone\"><span class=\"an-label\">");
    an_table_put_word(p, "Order");
    an_part_format(p, "</span><select class=\"an-input\" name=\"%ssort\">", info->prefix);
    for (int i = 0; i < info->column_count; i++) for (int down = 0; info->columns[i].sortable && down < 2; down++) chosen |= an_table_sorted(t, i, down);
    if (!chosen) an_part_put(p, "<option value=\"\" selected></option>");
    for (int i = 0; i < info->column_count; i++) for (int down = 0; info->columns[i].sortable && down < 2; down++) {
      an_part_format(p, "<option value=\"%s%s\"%s>", down ? "-" : "", info->columns[i].name, an_table_sorted(t, i, down) ? " selected" : "");
      an_part_safe(p, t->titles[i]);
      an_part_put(p, down ? " \xE2\x86\x93</option>" : " \xE2\x86\x91</option>");
    }
    an_part_put(p, "</select></label>");
  }
  an_part_put(p, "<button class=\"an-button an-plain\" type=\"submit\">");
  an_table_put_word(p, info->can_search ? "Search" : "Show"), an_part_put(p, "</button>");
  if (t->narrowed) {
    an_part_put(p, "<a class=\"an-link an-data-clear\"");
    an_table_href(t, NULL, NULL, true);
    an_part_put(p, ">"), an_table_put_word(p, "Clear"), an_part_put(p, "</a>");
  }
  an_part_put(p, "</form>\n");
}

static void an_table_columns(an_table *t) {
  an_page *p = t->p;
  const an_table_info *info = t->info;
  an_part_format(p, "<details class=\"an-data-columns\" id=\"an%d-columns\"><summary class=\"an-button an-plain\">", t->id);
  an_table_put_word(p, "Columns");
  an_part_put(p, "</summary><div class=\"an-data-list\">");
  for (int i = 0; i < info->column_count; i++) {
    if (!info->columns[i].hideable) continue;
    an_buf now = {0};
    for (int k = 0; k < info->column_count; k++) if (t->hidden[k] != (k == i)) an_put_c(&now, now.len ? "," : ""), an_put_c(&now, info->columns[k].name);
    an_str *list = an_buf_text(&now);
    an_part_format(p, "<a class=\"%s\"", t->hidden[i] ? "an-data-off" : "an-data-on");
    an_table_href(t, "hide", list->len ? list->data : NULL, false);
    an_part_put(p, "><span class=\"an-hidden\">"), an_table_put_word(p, t->hidden[i] ? "Show" : "Hide"), an_part_put(p, ": </span>");
    an_part_safe(p, t->titles[i]), an_part_put(p, "</a>");
    an_release(list);
  }
  an_part_put(p, "</div></details>");
}

static const an_field *an_table_field(const an_table_info *info, const char *name) {
  for (int i = 0; i < info->row->field_count; i++) if (!strcmp(info->row->fields[i].name, name)) return &info->row->fields[i];
  return NULL;
}

static bool an_table_is_number(const an_table_info *info, int column) {
  const an_field *f = an_table_field(info, info->columns[column].name);
  return f && (f->type->kind == AN_INT || f->type->kind == AN_FLOAT || f->type->kind == AN_DECIMAL);
}

static void an_table_head(an_table *t) {
  an_page *p = t->p;
  const an_table_info *info = t->info;
  an_table_tools(t);
  an_part_put(p, "<div class=\"an-data-bar\">");
  an_part_format(p, "<p class=\"an-data-count\" role=\"status\">%lld ", (long long)t->count);
  an_table_put_word(p, t->count == 1 ? "row" : "rows"), an_part_put(p, "</p>");
  if (info->choose_count && t->count) {
    an_part_format(p, "<form class=\"an-data-choose\" id=\"an%d\" method=\"post\" action=\"%s\">", t->form, info->paths[0]);
    for (int i = 0; i < info->choose_count; i++) {
      an_part_format(p, "<button class=\"an-button an-plain\" type=\"submit\" formaction=\"%s\">", info->paths[i]);
      an_part_safe(p, t->labels[i]), an_part_put(p, "</button>");
    }
    an_part_put(p, "</form>");
  }
  if (info->can_hide) an_table_columns(t);
  if (info->csv && t->count) {
    an_part_put(p, "<a class=\"an-button an-plain\" download");
    an_table_href(t, "save", "csv", false);
    an_part_put(p, ">"), an_table_put_word(p, t->count > AN_TABLE_CSV ? "Save the first 10,000 as CSV" : "Save as CSV"), an_part_put(p, "</a>");
  }
  if (info->is_list) {
    an_part_put(p, "</div>\n<div class=\"an-data-cards\">\n");
    an_part_done(p);
    return;
  }
  an_part_format(p, "</div>\n<div class=\"an-data-box\" role=\"region\" tabindex=\"0\" aria-labelledby=\"an%d-name\"><table role=\"table\"><caption class=\"an-hidden\" id=\"an%d-name\">", t->id, t->id);
  an_part_safe(p, t->label);
  an_part_put(p, "</caption><thead role=\"rowgroup\"><tr role=\"row\">");
  if (info->choose_count) {
    an_part_put(p, "<th role=\"columnheader\" scope=\"col\" class=\"an-data-pick\"><span class=\"an-hidden\">");
    an_table_put_word(p, "Choose"), an_part_put(p, "</span></th>");
  }
  for (int i = 0; i < info->column_count; i++) {
    const an_table_column *c = &info->columns[i];
    if (t->hidden[i]) continue;
    bool up = c->sortable && an_table_sorted(t, i, false), down = c->sortable && an_table_sorted(t, i, true);
    an_part_format(p, "<th role=\"columnheader\" scope=\"col\"%s%s>", c->plain && !c->own ? an_table_is_number(info, i) ? " class=\"an-number\"" : "" : "", up ? " aria-sort=\"ascending\"" : down ? " aria-sort=\"descending\"" : "");
    if (c->sortable) {
      char order[300];
      snprintf(order, sizeof order, "%s%s", up ? "-" : "", c->name);
      an_part_put(p, "<a"), an_table_href(t, "sort", order, false), an_part_put(p, ">");
    }
    an_part_safe(p, t->titles[i]);
    an_part_put(p, c->sortable ? "</a></th>" : "</th>");
  }
  an_part_put(p, "</tr></thead><tbody role=\"rowgroup\">\n");
  an_part_done(p);
}

// ---------- The rows ----------

static void an_table_start(an_table *t) {
  if (!t->in_csv) return an_table_head(t);
  an_put_c(&t->csv, "\xEF\xBB\xBF"); // without this mark, Excel does not know that it is UTF-8
  t->first = true;
  for (int i = 0; i < t->info->column_count; i++) {
    if (t->hidden[i] || !t->info->columns[i].plain) continue;
    if (!t->first) an_put_c(&t->csv, ",");
    t->first = false;
    an_web_put_cell(&t->csv, t->titles[i]);
  }
  an_put_c(&t->csv, "\r\n");
}

static void an_table_row(an_table *t, const void *object) {
  t->object = object, t->first = true;
  if (t->in_csv) return;
  an_part_put(t->p, "<tr role=\"row\">");
  if (!t->info->choose_count) return;
  const an_field *id = an_table_field(t->info, t->info->id);
  long long number = id ? (long long)*(const int64_t *)(const void *)(t->object + id->offset) : 0;
  an_part_format(t->p, "<td role=\"cell\" class=\"an-data-pick\"><label><input class=\"an-checkbox\" type=\"checkbox\" form=\"an%d\" name=\"%s\" value=\"%lld\" aria-label=\"", t->form, t->info->choose_name, number);
  an_table_put_word(t->p, "Choose");
  an_part_format(t->p, " %lld\"></label></td>", number);
}

static void an_table_shown(an_table *t, const an_type *type, const void *place) {
  if (an_is_null(type, place)) return;
  place = an_inside(type, place);
  an_str *s = NULL;
  if (type->kind == AN_TEXT) s = an_keep(*(an_str *const *)place);
  else if (type->kind == AN_BOOL && !t->in_csv) s = an_from_c(an_part_word(*(const bool *)place ? "Yes" : "No"));
  else if (type->kind == AN_BOOL) s = an_text_bool(*(const bool *)place);
  else if (type->kind == AN_INT) s = an_text_int(*(const int64_t *)place);
  else if (type->kind == AN_FLOAT) s = an_text_float(*(const double *)place);
  else if (type->kind == AN_DECIMAL) s = an_text_dec(*(const an_dec *)place);
  else if (type->kind == AN_TIME) s = an_text_time(*(const int64_t *)place);
  else s = an_text_of(type, place);
  if (t->in_csv && (type->kind == AN_TEXT || type->kind == AN_ENUM)) an_web_put_cell(&t->csv, s);
  else if (t->in_csv) an_put(&t->csv, s->data, s->len);
  else if (type->kind == AN_TIME && s->len >= 16) { // 2026-03-01T09:30:00Z
    an_part_put(t->p, "<time dir=\"ltr\""), an_ui_attribute(t->p, "datetime", s);
    an_part_format(t->p, ">%.10s %.5s</time>", s->data, s->data + 11);
  } else if (s->len) an_part_put(t->p, "<bdi>"), an_part_safe(t->p, s), an_part_put(t->p, "</bdi>"); // English in an Urdu table keeps its signs in place
  an_release(s);
}

// Begins a cell. True when the program shows something in it: an_table_cell_end comes after that.
static bool an_table_cell(an_table *t, int i) {
  const an_table_column *c = &t->info->columns[i];
  if (t->hidden[i] || (t->in_csv && !c->plain)) return false;
  if (t->in_csv) {
    if (!t->first) an_put_c(&t->csv, ",");
    t->first = false;
  } else {
    an_part_put(t->p, "<td role=\"cell\""), an_ui_attribute(t->p, "data-label", t->titles[i]);
    an_part_put(t->p, !c->own && an_table_is_number(t->info, i) ? " class=\"an-number\">" : ">");
  }
  if (c->own) {
    an_part_done(t->p);
    return t->mark = an_web_now->body.len, true;
  }
  const an_field *f = an_table_field(t->info, c->name);
  if (f && !f->is_private) an_table_shown(t, f->type, t->object + f->offset);
  if (!t->in_csv) an_part_put(t->p, "</td>");
  return false;
}

static void an_table_text(an_table *t, const an_str *s) {
  if (s->len) an_part_put(t->p, "<bdi>"), an_part_safe(t->p, s), an_part_put(t->p, "</bdi>");
  an_part_done(t->p);
}
static void an_table_html(an_table *t, const an_str *s) { an_part_done(t->p), an_put(&an_web_now->body, s->data, s->len); }

// A CSV file has what people see in the cell, and not more: a cell can hide a part of the value. Takes the tags out of the HTML.
static an_str *an_table_seen(const char *s, int64_t len) {
  static const struct { const char *code, *is; } codes[] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#34;", "\""}, {"&#39;", "'"}, {"&amp;", "&"}};
  an_buf b = {0};
  bool gap = false;
  for (int64_t i = 0; i < len; i++) {
    if (s[i] == '<') {
      char quote = 0;
      for (; i < len && (quote || s[i] != '>'); i++) if (quote ? s[i] == quote : s[i] == '"' || s[i] == '\'') quote = quote ? 0 : s[i];
      gap = true;
      continue;
    }
    if (strchr(" \n\t\r", s[i]) && s[i]) { gap = true; continue; }
    if (gap && b.len) an_put_c(&b, " ");
    gap = false;
    size_t k = 0;
    if (s[i] == '&') while (k < sizeof codes / sizeof *codes && (len - i < (int64_t)strlen(codes[k].code) || memcmp(s + i, codes[k].code, strlen(codes[k].code)))) k++;
    if (s[i] == '&' && k < sizeof codes / sizeof *codes) an_put_c(&b, codes[k].is), i += (int64_t)strlen(codes[k].code) - 1;
    else an_put(&b, s + i, 1);
  }
  return an_buf_text(&b);
}

static void an_table_cell_end(an_table *t) {
  if (!t->in_csv) return an_part_put(t->p, "</td>");
  an_part_done(t->p);
  an_buf *body = &an_web_now->body;
  an_str *seen = an_table_seen(body->data + t->mark, body->len - t->mark);
  an_web_put_cell(&t->csv, seen);
  an_release(seen);
  body->len = t->mark;
}

static void an_table_row_end(an_table *t) {
  if (t->in_csv) an_put_c(&t->csv, "\r\n"); else an_part_close(t->p, "</tr>\n");
}

// ---------- Below the rows ----------

static void an_table_page_link(an_table *t, int64_t page, bool on, const char *word, const char *rel) {
  if (!on) return an_part_format(t->p, "<span class=\"an-button\" aria-disabled=\"true\">%s</span> ", an_part_word(word));
  char number[24];
  snprintf(number, sizeof number, "%lld", (long long)page);
  an_part_format(t->p, "<a class=\"an-button\" rel=\"%s\"", rel);
  an_table_href(t, "page", number, false);
  an_part_format(t->p, ">%s</a> ", an_part_word(word));
}

static void an_table_end(an_table *t) {
  an_page *p = t->p;
  if (t->in_csv) {
    an_str *name = an_from_c(t->info->file);
    an_web_download_name(name);
    an_release(name);
    an_str *all = an_buf_text(&t->csv);
    t->csv = (an_buf){0};
    an_web_send_own(all, "text/csv; charset=utf-8");
    an_web_now->sends_file = true;
    an_part_close(p, "</section>\n");
    return;
  }
  if (!t->info->is_list) an_part_put(p, "</tbody></table>");
  if (!t->count) {
    an_part_put(p, "<p class=\"an-data-none\">");
    if (t->narrowed) an_table_put_word(p, "Nothing found"); else if (t->empty) an_part_safe(p, t->empty); else an_table_put_word(p, "Nothing here yet");
    an_part_put(p, "</p>");
  }
  an_part_put(p, "</div>\n");
  if (t->last > 1) {
    an_part_put(p, "<nav class=\"an-data-pages\" aria-label=\""), an_table_put_word(p, "Pages"), an_part_put(p, "\">");
    an_table_page_link(t, t->page - 1, t->page > 1, "Previous", "prev");
    an_part_format(p, "<span>%lld / %lld</span> ", (long long)t->page, (long long)t->last);
    an_table_page_link(t, t->page + 1, t->page < t->last, "Next", "next");
    an_part_put(p, "</nav>\n");
  }
  an_part_close(p, "</section>\n");
}

#pragma GCC diagnostic pop
#endif
