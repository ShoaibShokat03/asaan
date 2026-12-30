// The rows of a form, when they come to the server: items.0.name=Tea&items.0.price=5. A part of form.h.

static bool an_form_is_rows(const an_type *t) { return t->kind == AN_LIST && t->item->kind == AN_OBJECT; }

static int64_t an_form_row(const an_str *full, const char *name, const char **field) {
  size_t len = strlen(name);
  if (full->len < (int64_t)len + 3 || memcmp(full->data, name, len) || full->data[len] != '.') return -1;
  int64_t n = 0, i = (int64_t)len + 1, start = i;
  for (; i < full->len && full->data[i] >= '0' && full->data[i] <= '9' && i - start < 6; i++) n = n * 10 + (full->data[i] - '0');
  if (i == start || i >= full->len || full->data[i] != '.') return -1;
  if (field) *field = full->data + i + 1;
  return n;
}

// Rows get the numbers 0, 1, 2 in the order in which they came. Without JavaScript, the buttons "Add" and "Remove" send the form too:
// then the visitor gets the page again, with one row more or less, and nothing is saved.
static void an_form_rows(an_web_call *c) {
  an_http_pairs *f = &c->form;
  const an_str *out = NULL;
  bool again = false;
  for (int i = 0; i < f->count; i++) {
    again |= an_is_name(f->items[i].name, "-more") || an_is_name(f->items[i].name, "-out");
    if (an_is_name(f->items[i].name, "-out")) out = f->items[i].value;
  }
  for (int k = 0; k < c->route->input_count; k++) {
    const an_web_input *in = &c->route->inputs[k];
    if (!an_form_is_rows(in->type)) continue;
    int64_t seen[1000];
    int count = 0;
    for (int i = 0; i < f->count; i++) {
      const char *field;
      int64_t n = an_form_row(f->items[i].name, in->name, &field);
      if (n < 0) continue;
      int64_t head = field - f->items[i].name->data - 1;
      bool gone = out && out->len == head && !memcmp(out->data, f->items[i].name->data, (size_t)head);
      int at = 0;
      while (at < count && seen[at] != n) at++;
      if (!gone && at == count && count < 1000) seen[count++] = n;
      an_buf b = {0};
      char number[32];
      snprintf(number, sizeof number, ".%d.", at);
      if (!gone && at < count) an_put_c(&b, in->name), an_put_c(&b, number), an_put(&b, field, f->items[i].name->len - head - 1);
      else an_put_c(&b, "-"); // nobody asks for this name
      an_release(f->items[i].name);
      f->items[i].name = an_buf_text(&b);
    }
  }
  if (!again) return;
  an_http_pairs_add(&c->mistakes, an_from_c("-rows"), an_from_c("Open the form again"));
  c->status = 400;
  snprintf(c->problem, sizeof c->problem, "Open the form again");
}

// Fills one list of objects. A row with nothing in it is left out.
static bool an_form_read_rows(an_web_call *c, const an_web_input *in, void *place) {
  const an_type *t = in->type, *item = t->item;
  const an_http_pairs *f = &c->form;
  an_list *l = an_new_list(t, 0);
  *(an_list **)place = l;
  int64_t rows = 0;
  bool ok = true;
  char b[200];
  for (int i = 0; i < f->count; i++) {
    int64_t n = an_form_row(f->items[i].name, in->name, NULL);
    if (n >= rows) rows = n + 1;
  }
  for (int64_t row = 0; row < rows && row < 1000; row++) {
    bool any = false;
    const char *field;
    for (int i = 0; i < f->count; i++) any |= an_form_row(f->items[i].name, in->name, &field) == row && f->items[i].value->len;
    if (!any) continue;
    char *object = an_new(item, an_object_size(item));
    for (int k = 0; k < item->field_count; k++) {
      const an_field *want = &item->fields[k];
      if (want->is_private) { if (item->missing) item->missing(object, k); continue; }
      const an_type *ft = want->type;
      char name[200];
      int at = 0;
      snprintf(name, sizeof name, "%.80s.%lld.%.80s", in->name, (long long)row, want->name);
      const an_str *s = an_web_next_value(f, name, &at);
      void *inside = object + want->offset;
      if (!s || (!s->len && (ft->kind != AN_TEXT || ft->maybe))) {
        if ((item->missing && item->missing(object, k)) || ft->maybe || ft->kind == AN_BOOL) continue;
        an_web_wrong(c, name, "is missing"), ok = false;
        continue;
      }
      bool plain = ft->kind <= AN_TEXT || (ft->kind == AN_ENUM && !ft->is_union);
      if (!plain || !an_web_read_one(ft, s, (void *)an_inside(ft, inside))) {
        memset(inside, 0, ft->size);
        an_web_wrong(c, name, plain ? an_web_wanted(ft, b, sizeof b) : "must be sent as JSON"), ok = false;
        continue;
      }
      if (ft->maybe && ft->kind < AN_TEXT) *(bool *)inside = true;
      if (!an_rules_ok(ft->rules, ft, inside, b, sizeof b)) an_web_wrong(c, name, b), ok = false;
    }
    if (ok) an_list_add(&l, &object), *(an_list **)place = l; else an_drop(object);
  }
  return ok && an_web_rules_ok(c, in, place);
}
