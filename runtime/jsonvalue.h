// The type `Json` of a program: any JSON, read with json.read(text). Each value is only a part of the
// text, which was checked as a whole before, so asking for a name or an item never fails.
#ifndef AN_JSONVALUE_H
#define AN_JSONVALUE_H
#include "json.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct { // the same as the class that the compiler writes
  an_head head;
  an_str *text; // NULL: there is nothing here
  int64_t from, len;
} an_json_part;

// Is in the an_type of `Json`, so that this type can be recognized. Never called.
static bool an_json_mark(void *object, int field) { return (void)object, (void)field, false; }

static an_head *an_json_part_new(const an_type *type, an_str *text, const char *from, const char *end) {
  an_json_part *p = an_new(type, sizeof *p);
  if (from) p->text = an_keep(text), p->from = from - text->data, p->len = end - from;
  return &p->head;
}

// ---------- Walking through text that is known to be correct ----------

static const char *an_json_gap(const char *s, const char *end) {
  while (s < end && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) s++;
  return s;
}

static const char *an_json_after_text(const char *s, const char *end) { // `s` is on the opening quote
  for (s++; s < end && *s != '"'; s++) s += *s == '\\';
  return s < end ? s + 1 : end;
}

static const char *an_json_after(const char *s, const char *end) {
  if (s < end && *s == '"') return an_json_after_text(s, end);
  if (s < end && (*s == '{' || *s == '[')) {
    for (int depth = 0; s < end;) {
      if (*s == '"') {
        s = an_json_after_text(s, end);
        continue;
      }
      depth += (*s == '{' || *s == '[') - (*s == '}' || *s == ']');
      s++;
      if (!depth) break;
    }
    return s;
  }
  while (s < end && !strchr(",]} \t\r\n", *s)) s++;
  return s;
}

typedef struct { const char *at, *end, *name, *name_end, *value, *value_end; } an_json_walk;

// `open`: { or [. Goes to nothing at once when the value is of another kind.
static an_json_walk an_json_walk_start(const an_json_part *p, char open) {
  an_json_walk w = {0};
  if (p->text && p->len && p->text->data[p->from] == open) w.at = p->text->data + p->from + 1, w.end = p->text->data + p->from + p->len;
  return w;
}

static bool an_json_walk_next(an_json_walk *w, bool names) {
  if (!w->at) return false;
  const char *s = an_json_gap(w->at, w->end);
  if (s < w->end && *s == ',') s = an_json_gap(s + 1, w->end);
  if (s >= w->end || *s == ']' || *s == '}') return false;
  if (names) {
    w->name = s;
    w->name_end = an_json_after_text(s, w->end);
    s = an_json_gap(w->name_end, w->end);
    s = an_json_gap(s + (s < w->end), w->end); // after the `:`
  }
  w->value = s;
  w->at = w->value_end = an_json_after(s, w->end);
  return true;
}

static an_str *an_json_plain(const char *from, const char *end) { // the text between quotes, without its \ codes
  an_json_reader r = {.start = from, .at = from, .end = end};
  an_str *text = NULL;
  return an_json_read_text(&r, &text) ? text : an_from_c("");
}

static bool an_json_name_is(const an_json_walk *w, const an_str *name) {
  int64_t len = w->name_end - w->name - 2;
  if (!memchr(w->name, '\\', (size_t)(len + 1))) return len == name->len && !memcmp(w->name + 1, name->data, (size_t)len);
  an_str *plain = an_json_plain(w->name, w->name_end);
  bool same = an_same(plain, name);
  an_release(plain);
  return same;
}

// ---------- What a program can ask ----------

// json.read(text)
static an_head *an_json_value(const an_type *type, an_str *text, int line) {
  an_json tree;
  an_json_error e;
  if (!an_json_parse(text, NULL, &tree, &e)) {
    char b[400];
    snprintf(b, sizeof b, "The JSON is not correct in line %d, column %d: %s", e.line, e.column, e.reason);
    an_fail_as("badInput", an_from_c(b), line);
    return NULL;
  }
  an_json_free(&tree);
  const char *end = text->data + text->len, *from = an_json_gap(text->data, end);
  return an_json_part_new(type, text, from, an_json_after(from, end));
}

// data["name"]
static an_head *an_json_named(const an_head *data, const an_str *name) {
  const an_json_part *p = (const an_json_part *)data;
  an_json_walk w = an_json_walk_start(p, '{');
  while (an_json_walk_next(&w, true))
    if (an_json_name_is(&w, name)) return an_json_part_new(data->type, p->text, w.value, w.value_end);
  return an_json_part_new(data->type, NULL, NULL, NULL);
}

// data[0]
static an_head *an_json_item(const an_head *data, int64_t place) {
  const an_json_part *p = (const an_json_part *)data;
  an_json_walk w = an_json_walk_start(p, '[');
  for (; place >= 0 && an_json_walk_next(&w, false); place--)
    if (!place) return an_json_part_new(data->type, p->text, w.value, w.value_end);
  return an_json_part_new(data->type, NULL, NULL, NULL);
}

static an_list *an_json_items(const an_head *data, const an_type *type) {
  const an_json_part *p = (const an_json_part *)data;
  an_list *all = an_new_list(type, 0);
  an_json_walk w = an_json_walk_start(p, '[');
  while (an_json_walk_next(&w, false)) {
    an_head *item = an_json_part_new(data->type, p->text, w.value, w.value_end);
    an_list_add(&all, &item);
  }
  return all;
}

static an_list *an_json_names(const an_head *data, const an_type *type) {
  an_list *all = an_new_list(type, 0);
  an_json_walk w = an_json_walk_start((const an_json_part *)data, '{');
  while (an_json_walk_next(&w, true)) {
    an_str *name = an_json_plain(w.name, w.name_end);
    an_list_add(&all, &name);
  }
  return all;
}

static bool an_json_here(const an_head *data) { return ((const an_json_part *)data)->text != NULL; }
static bool an_json_is_list(const an_head *data) {
  const an_json_part *p = (const an_json_part *)data;
  return p->text && p->text->data[p->from] == '[';
}
static bool an_json_is_null(const an_head *data) {
  const an_json_part *p = (const an_json_part *)data;
  return p->text && p->text->data[p->from] == 'n';
}

// Reads one plain value. False for lists, objects, null and nothing.
static bool an_json_leaf(const an_head *data, an_json *out) {
  const an_json_part *p = (const an_json_part *)data;
  an_json_error e;
  if (!p->text || strchr("[{n", p->text->data[p->from])) return false;
  return an_json_parse_bytes(p->text->data + p->from, p->len, NULL, out, &e);
}

#define AN_JSON_AS(name, result, read) \
  static result an_json_as_##name(const an_head *data) { \
    an_json v; \
    result out = {0}; \
    if (!an_json_leaf(data, &v)) return out; \
    out.has = read(&v, &out.v); \
    an_json_free(&v); \
    return out; \
  }
AN_JSON_AS(int, an_maybe_int, an_json_to_int)
AN_JSON_AS(float, an_maybe_float, an_json_to_float)
AN_JSON_AS(bool, an_maybe_bool, an_json_to_bool)
AN_JSON_AS(decimal, an_maybe_dec, an_json_to_dec)

static an_str *an_json_as_text(const an_head *data) {
  const an_json_part *p = (const an_json_part *)data;
  const char *from = p->text ? p->text->data + p->from : "";
  return *from == '"' ? an_json_plain(from, from + p->len) : NULL;
}

// Written again without the spaces, and with the same safe text as all other JSON. Nothing becomes null.
static void an_json_put_part(an_json_out *o, const an_head *data) {
  const an_json_part *p = (const an_json_part *)data;
  if (!p->text) {
    an_json_put_null(o);
    return;
  }
  an_json_before(o);
  const char *s = p->text->data + p->from, *end = s + p->len;
  while ((s = an_json_gap(s, end)) < end) {
    const char *from = s;
    if (*s == '"') {
      s = an_json_after_text(s, end);
      an_str *text = an_json_plain(from, s);
      an_json_quoted(o, text->data, text->len);
      an_release(text);
      continue;
    }
    while (s < end && !strchr("\" \t\r\n", *s)) s++;
    an_grow_add(&o->bytes, from, s - from);
  }
}

#pragma GCC diagnostic pop
#endif
