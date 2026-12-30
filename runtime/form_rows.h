// rows("items") { }, showWhen(...) { } and step(...) { }: a part of parts.h. The names in a sent form are items.0.name, items.1.name.
// The last row that is written has the number # and is off. form.js makes new rows from it.

typedef struct {
  const an_str *name;
  an_list *of; // values: order.items
  int64_t at, count, most;
  an_str *full, *value, *add;
  bool back; // the visitor comes back with a mistake, so `of` does not count
} an_rows_part;

static void an_rows_clean(an_rows_part *r) {
  if (r->full) an_release(r->full);
  if (r->value) an_release(r->value);
  r->full = r->value = NULL;
}

// items.12.name: gives 12, or -1.
static int64_t an_rows_number(const an_str *full, const an_str *name) {
  if (full->len < name->len + 3 || memcmp(full->data, name->data, (size_t)name->len) || full->data[name->len] != '.') return -1;
  int64_t n = 0, i = name->len + 1, start = i;
  for (; i < full->len && full->data[i] >= '0' && full->data[i] <= '9' && i - start < 6; i++) n = n * 10 + (full->data[i] - '0');
  return i > start && i < full->len && full->data[i] == '.' ? n : -1;
}

static an_rows_part *an_rows_now(an_page *p) { return (an_rows_part *)p->rows; }

static void an_part_rows(an_page *p, const char *look, const an_str *name, const an_str *label, int64_t min, int64_t max, const an_str *add, const an_list *of) {
  an_rows_part *r = an_grow(NULL, 1, sizeof *r);
  const an_web_form_note *back = an_form_back();
  *r = (an_rows_part){.name = an_keep((an_str *)name), .most = max < 1 ? 1 : max > 1000 ? 1000 : max, .add = add ? an_keep((an_str *)add) : an_from_c(an_part_word("Add"))};
  if (min < 0) min = 0;
  p->rows = r;
  if (back && !an_form_worked(back)) {
    r->back = true;
    for (int i = 0; i < back->sent.count; i++) {
      int64_t n = an_rows_number(back->sent.items[i].name, name);
      if (n >= r->count) r->count = n + 1;
      if (an_is_name(back->sent.items[i].name, "-more") && an_same(back->sent.items[i].value, name)) r->count++;
    }
  } else if (of) r->of = (an_list *)of, r->of->head.count += r->of->head.count >= 0, r->count = of->len;
  if (r->count > r->most && !r->of) r->count = r->most;
  if (r->count < min) r->count = min;
  an_ui_start(p, "div", "an-rows", look);
  an_ui_attribute(p, "data-an-list", name);
  an_part_format(p, " data-an-least=\"%lld\" data-an-most=\"%lld\" role=\"group\"", (long long)min, (long long)r->most);
  if (label) an_ui_attribute(p, "aria-label", label);
  an_part_put(p, "><button class=\"an-hidden\" type=\"submit\" tabindex=\"-1\" aria-hidden=\"true\"></button>"); // Enter in a field presses the first button
  if (label) an_part_text_in(p, "span", "an-label", label);
  an_part_done(p);
  an_web_now->has_form_part = true;
}

static bool an_rows_next(an_page *p, int64_t at) {
  an_rows_part *r = an_rows_now(p);
  if (at > r->count) return false;
  r->at = at;
  an_part_put(p, at == r->count ? "<fieldset class=\"an-rows-one\" hidden disabled>" : "<fieldset class=\"an-rows-one\">");
  an_part_done(p);
  return true;
}

static void an_rows_next_end(an_page *p) {
  an_rows_part *r = an_rows_now(p);
  char number[24] = "#";
  if (r->at < r->count) snprintf(number, sizeof number, "%lld", (long long)r->at);
  an_part_put(p, "<button class=\"an-button an-plain an-rows-out\" type=\"submit\" name=\"-out\" formnovalidate value=\"");
  an_part_safe(p, r->name);
  an_part_format(p, ".%s\">%s</button></fieldset>\n", number, an_part_word("Remove"));
  an_part_done(p);
  an_rows_clean(r);
}

static void an_part_rows_end(an_page *p) {
  an_rows_part *r = an_rows_now(p);
  an_part_format(p, "<button class=\"an-button an-plain an-rows-more\" type=\"submit\" name=\"-more\" formnovalidate%s", r->count >= r->most ? " disabled" : "");
  an_ui_attribute(p, "value", r->name);
  an_part_put(p, ">"), an_part_safe(p, r->add);
  an_part_close(p, "</button></div>\n");
  an_release((an_str *)r->name), an_release(r->add);
  if (r->of) an_drop(r->of);
  free(r);
  p->rows = NULL;
}

// The name of a field in this row. It lives until the next one.
static const an_str *an_rows_name(an_page *p, const char *field) {
  an_rows_part *r = an_rows_now(p);
  an_buf b = {0};
  char number[24] = ".#.";
  if (r->at < r->count) snprintf(number, sizeof number, ".%lld.", (long long)r->at);
  an_put(&b, r->name->data, r->name->len), an_put_c(&b, number), an_put_c(&b, field);
  if (r->full) an_release(r->full);
  return r->full = an_buf_text(&b);
}

static const void *an_rows_place(const an_page *p, const char *field, const an_type **type) {
  const an_rows_part *r = p->rows;
  if (r->back || !r->of || r->at >= r->of->len) return NULL;
  const char *object = ((char **)(void *)r->of->data)[r->at];
  const an_type *t = r->of->head.type->item;
  for (int i = 0; object && i < t->field_count; i++) {
    if (strcmp(t->fields[i].name, field)) continue;
    *type = t->fields[i].type;
    return an_is_null(*type, object + t->fields[i].offset) ? NULL : an_inside(*type, object + t->fields[i].offset);
  }
  return NULL;
}

static const an_str *an_rows_value(an_page *p, const char *field) {
  an_rows_part *r = an_rows_now(p);
  const an_type *t = NULL;
  const void *place = an_rows_place(p, field, &t);
  if (r->value) an_release(r->value);
  r->value = NULL;
  if (!place) return NULL;
  if (t->kind == AN_TIME) { // what a field for a day takes
    an_str *s = an_text_time(*(const int64_t *)place);
    char day[11];
    snprintf(day, sizeof day, "%.10s", s->data);
    an_release(s);
    return r->value = an_from_c(day);
  }
  return r->value = t->kind == AN_TEXT ? an_keep(*(an_str *const *)place) : an_text_of(t, place);
}

static bool an_rows_yes(an_page *p, const char *field) {
  const an_type *t = NULL;
  const void *place = an_rows_place(p, field, &t);
  return place && t->kind == AN_BOOL && *(const bool *)place;
}

// ---------- showWhen and step. Without JavaScript all is shown ----------

static void an_part_showWhen(an_page *p, const char *look, const an_str *field, const an_str *is) {
  an_ui_start(p, "fieldset", "an-when", look);
  an_ui_attribute(p, "data-an-when", field);
  if (is) an_ui_attribute(p, "data-an-is", is);
  an_part_put(p, ">");
  an_part_done(p);
  an_web_now->has_form_part = true;
}
static void an_part_showWhen_end(an_page *p) { an_part_close(p, "</fieldset>\n"); }

static void an_part_step(an_page *p, const char *look, const an_str *title, const an_str *text) {
  an_ui_start(p, "section", "an-step", look);
  an_part_put(p, ">");
  an_part_text_in(p, "h2", "an-heading", title);
  if (text) an_part_text_in(p, "p", "an-text", text);
  an_part_done(p);
  an_web_now->has_form_part = true;
}
static void an_part_step_end(an_page *p) { an_part_close(p, "</section>\n"); }
