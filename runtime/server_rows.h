// A visitor sent something that a table does not take: a text that is too long, or an email that is already used.
// Included by web.h. A visit without inputs cannot have such a mistake, so there it stays a mistake of the program.
#ifndef AN_SERVER_ROWS_H
#define AN_SERVER_ROWS_H

// The input that this field comes from, by its name, or NULL.
static const char *an_web_input_of(const an_web_call *c, const char *field) {
  char name[200];
  for (int i = 0; i < c->route->input_count; i++) {
    an_data_name(c->route->inputs[i].name, name, sizeof name);
    if (!strcmp(name, field)) return c->route->inputs[i].name;
  }
  return NULL;
}

// `what` is the end of a sentence, as in an_web_wrong.
static void an_web_row_wrong(an_web_call *c, an_buf *all, const char *field, const char *what) {
  char b[400];
  const char *input = an_web_input_of(c, field);
  snprintf(b, sizeof b, "`%.100s` %s", input ? input : field, what);
  if (all->len) an_put_c(all, ". ");
  an_put_c(all, b);
  if (input) snprintf(b, sizeof b, "This %s", what);
  an_http_pairs_add(&c->row_mistakes, an_from_c(input ? input : ""), an_from_c(b));
}

// The visitor hears the message. The program sees the kind, as with any other table: `err.kind == "duplicate"`.
static void an_web_row_fail(an_web_call *c, an_buf *all, const char *kind, int line) {
  c->row_message = an_new_text(all->len);
  memcpy(c->row_message->data, all->data, (size_t)all->len);
  c->row_line = line;
  free(all->data);
  an_fail(c->row_message, true, line);
  an_failure_about = kind;
}

static an_web_call *an_web_row_visit(void) {
  an_web_call *c = an_web_now;
  if (!c || !c->route || c->route->special || !c->route->input_count) return NULL;
  an_http_pairs_free(&c->row_mistakes);
  return c;
}

// Before an insert: false when a text is longer than the `max` of its field, or has a zero character. All such fields are in the answer.
static bool an_web_row_fits(const an_db_table *t, int count, const int *fields, const an_db_value *values, int line) {
  an_web_call *c = an_web_row_visit();
  an_buf all = {0};
  for (int i = 0; c && i < count; i++) {
    const an_db_field *f = &t->fields[fields[i]];
    char b[100];
    if (values[i].type != AN_DB_TEXT || f->type != AN_DB_TEXT) continue;
    if (memchr(values[i].s->data, 0, (size_t)values[i].s->len)) snprintf(b, sizeof b, "has a character that cannot be saved");
    else if (f->max && an_db_letters(values[i].s) > f->max) snprintf(b, sizeof b, "must have at most %lld letter%s", (long long)f->max, f->max == 1 ? "" : "s");
    else continue;
    an_web_row_wrong(c, &all, f->name, b);
  }
  if (!all.len) return true;
  an_web_row_fail(c, &all, "refused", line);
  return false;
}

// After an insert: true when a `unique` value was already used, and the visitor will hear it.
static bool an_web_row_used(const an_db_table *t, int count, const int *fields, const an_db_error *e, int line) {
  an_web_call *c = e->kind == AN_DB_UNIQUE ? an_web_row_visit() : NULL;
  if (!c) return false;
  an_buf all = {0};
  int found = 0;
  for (int i = 0; i < count; i++) found += t->fields[fields[i]].unique;
  if (!found) return false;
  if (found > 1) an_put_c(&all, "One of these is already used: ");
  for (int i = 0, k = 0; i < count; i++) {
    const an_db_field *f = &t->fields[fields[i]];
    if (!f->unique) continue;
    if (found == 1) { an_web_row_wrong(c, &all, f->name, "is already used"); break; }
    const char *input = an_web_input_of(c, f->name);
    an_put_c(&all, k++ ? ", `" : "`");
    an_put_c(&all, input ? input : f->name);
    an_put_c(&all, "`");
  }
  if (found > 1) { // the databases do not say which one
    an_str *text = an_new_text(all.len);
    memcpy(text->data, all.data, (size_t)all.len);
    an_http_pairs_add(&c->row_mistakes, an_from_c(""), text);
  }
  an_web_row_fail(c, &all, "duplicate", line);
  return true;
}
#endif
