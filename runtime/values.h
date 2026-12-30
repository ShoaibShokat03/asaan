// Turns any value of a program into JSON, and JSON into a value of a type.
#ifndef AN_VALUES_H
#define AN_VALUES_H
#include "runtime.h"
#include "json.h"
#include "jsonvalue.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

static bool an_read_exact; // names in JSON that a class does not have are mistakes. For what visitors send
#define an_visiting (an_now && an_now->visit) // the code of an api or page is running for a visitor
// Not 0: this JSON is for the JavaScript of a page. That cannot hold every number exactly, and it
// changes the order of some maps, so then a decimal is text and a map is a list of pairs.
static int an_browser_line_outside;
#define an_browser_line (*(an_now ? &an_now->browser_line : &an_browser_line_outside)) // each visit has its own

static size_t an_object_size(const an_type *t) {
  size_t size = sizeof(an_head);
  for (int i = 0; i < t->field_count; i++) {
    size_t end = t->fields[i].offset + t->fields[i].type->size;
    if (end > size) size = end;
  }
  return (size + 15) & ~(size_t)15;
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
  an_wide_number wide;
  place = an_wide(t, an_inside(t, place), &wide);
  const void *p = t->kind >= AN_TEXT ? *(void *const *)place : NULL;
  bool ok = true;
  switch (t->kind) {
    case AN_BOOL: an_json_put_bool(o, *(const bool *)place); break;
    case AN_INT: {
      int64_t n = *(const int64_t *)place;
      if (an_browser_line && (n > 9007199254740991 || n < -9007199254740991)) an_stop(an_browser_line, "This `int` is too big for the browser. The biggest one there is 9007199254740991");
      an_json_put_int(o, n);
      break;
    }
    case AN_FLOAT: an_json_put_float(o, *(const double *)place); break;
    case AN_DECIMAL: {
      if (!an_browser_line) {
        an_json_put_dec(o, *(const an_dec *)place);
        break;
      }
      an_str *s = an_text_dec(*(const an_dec *)place);
      an_json_put_text(o, s);
      an_release(s);
      break;
    }
    case AN_TIME: {
      char text[AN_TIME_TEXT];
      an_time_write(*(const int64_t *)place, text);
      an_web_put_name(o, text);
      break;
    }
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
      if (t->is_set) {
        an_json_open(o, '[');
        for (int64_t i = 0; ok && i < m->used; i++) if (m->hashes[i]) ok = an_web_json(o, t->key, &m->keys[i], depth + 1);
        an_json_close(o, ']');
        break;
      }
      if (an_browser_line) {
        an_json_open(o, '[');
        for (int64_t i = 0; ok && i < m->used; i++) {
          if (!m->hashes[i]) continue;
          an_json_open(o, '[');
          ok = an_web_json(o, t->key, &m->keys[i], depth + 1) && an_web_json(o, t->item, m->values + (size_t)i * t->item->size, depth + 1);
          an_json_close(o, ']');
        }
        an_json_close(o, ']');
        break;
      }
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
      if (t->is_union) { // only the value. For our own JavaScript: [number of the type, value]
        if (an_browser_line) {
          an_json_open(o, '[');
          an_json_put_int(o, e->choice);
        }
        ok = an_web_json(o, c->fields[0].type, (const char *)e + c->fields[0].offset, depth + 1);
        if (an_browser_line) an_json_close(o, ']');
        break;
      }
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
      if (t->missing == an_json_mark) {
        an_json_put_part(o, p);
        break;
      }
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

// json.text(value)
// `ok`: every part could be written.
static an_str *an_json_ended(an_json_out *o, bool ok, int line) {
  const char *reason;
  an_str *text = an_json_done(o, &reason);
  if (ok && text) return text;
  if (text) an_release(text);
  an_stop(line, ok ? reason : "This value leads back to itself, or it is too deep, so it cannot become JSON");
}

static an_str *an_value_to_json(const an_type *t, const void *place, int line) {
  an_json_out o = {0};
  bool ok = an_web_json(&o, t, place, 0);
  return an_json_ended(&o, ok, line);
}

// ---------- A value from JSON ----------

// Where the reader is, for messages such as: `items[2].price` must be a number, but it is text
typedef struct an_step {
  const struct an_step *before;
  const char *name; // or NULL for a place in a list
  int64_t len, position;
} an_step;

static void an_put_step(an_buf *b, const an_step *s) {
  char number[32];
  if (s->before) an_put_step(b, s->before);
  if (!s->name) {
    snprintf(number, sizeof number, "[%lld]", (long long)s->position);
    an_put_c(b, number);
    return;
  }
  if (b->len > 1) an_put_c(b, ".");
  int64_t n = s->len > 60 ? 60 : s->len; // the names in a map come from outside
  while (n && !an_utf8_ok(s->name, n)) n--;
  for (int64_t i = 0; i < n; i++) an_put(b, (unsigned char)s->name[i] < 32 || s->name[i] == 127 ? " " : s->name + i, 1);
}

// Always false. `is` can be NULL.
static bool an_read_failed(const an_step *step, const char *problem, const char *is, int line) {
  an_buf b = {0};
  if (step) {
    an_put_c(&b, "`");
    an_put_step(&b, step);
    an_put_c(&b, "`");
  } else an_put_c(&b, "The JSON");
  an_put_c(&b, problem);
  if (is) {
    an_put_c(&b, ", but it is ");
    an_put_c(&b, is);
  }
  an_fail_as("badInput", an_buf_text(&b), line);
  return false;
}

static bool an_read_value(const an_type *t, const an_json *v, void *place, const an_step *step, int line);

static bool an_read_fields(void *object, const an_field *fields, int count, const an_type *t, const an_json *v, const an_step *step, int line) {
  for (int i = 0; i < count; i++) {
    const an_field *f = &fields[i];
    int64_t len = (int64_t)strlen(f->name);
    const an_json *part = f->is_private ? NULL : an_json_find(v, f->name, len);
    an_step here = {step, f->name, len, 0};
    if (part) {
      if (!an_read_value(f->type, part, (char *)object + f->offset, &here, line)) return false;
    } else if (!(t && t->missing && t->missing(object, i)) && !f->type->maybe) {
      return an_read_failed(&here, " is missing", NULL, line);
    }
  }
  for (int i = 0; an_read_exact && i < v->count; i++) {
    const an_str *name = v->fields[i].name;
    bool known = false;
    for (int k = 0; k < count && !known; k++) known = !fields[k].is_private && (int64_t)strlen(fields[k].name) == name->len && !memcmp(fields[k].name, name->data, (size_t)name->len);
    an_step here = {step, name->data, name->len, 0};
    if (!known) return an_read_failed(&here, " is not known here", NULL, line);
  }
  return true;
}

static void *an_read_object(const an_type *t, const an_json *v, const an_step *step, int line) {
  void *object = an_new(t, an_object_size(t));
  if (an_read_fields(object, t->fields, t->field_count, t, v, step, line)) return object;
  an_drop(object);
  return NULL;
}

static bool an_is_name(const an_str *s, const char *name) { return (int64_t)strlen(name) == s->len && !memcmp(name, s->data, (size_t)s->len); }

static bool an_read_key(const an_type *t, const an_str *name, an_key *key) {
  char b[160];
  key->i = 0;
  if (t->rules && t->kind == AN_TEXT && !an_rules_ok(t->rules, t, &name, b, sizeof b)) return false;
  if (t->kind == AN_TEXT) return key->s = an_keep((an_str *)name), true;
  if (t->kind == AN_INT) {
    key->i = an_parse_int(name, 0);
    if (!an_failure) return an_rules_ok(t->rules, t, &key->i, b, sizeof b);
    an_release(an_take_failure());
    return false;
  }
  if (t->kind == AN_BOOL) return key->i = an_is_name(name, "true"), key->i || an_is_name(name, "false");
  for (int i = 0; t->kind == AN_ENUM && i < t->field_count; i++)
    if (an_is_name(name, t->choices[i].name)) return key->h = t->choices[i].only, key->h != NULL;
  return false;
}

// A set is a list in JSON.
static void *an_read_set(const an_type *t, const an_json *v, const an_step *step, int line) {
  an_map *m = an_new_map(t);
  for (int i = 0; i < v->count; i++) {
    an_step here = {step, NULL, 0, i};
    an_key key = {0};
    if (!an_read_value(t->key, &v->items[i], &key, &here, line)) return an_drop(m), NULL;
    an_map_set(&m, key, (bool[]){true});
  }
  return m;
}

static void *an_read_map(const an_type *t, const an_json *v, const an_step *step, int line) {
  an_map *m = an_new_map(t);
  for (int i = 0; an_browser_line && i < v->count; i++) { // pairs
    const an_json *pair = &v->items[i];
    an_step here = {step, NULL, 0, i};
    _Alignas(16) char item[32] = {0};
    an_key key = {0};
    bool ok = pair->kind == AN_JSON_LIST && pair->count == 2;
    if (!ok) an_read_failed(&here, " must be a pair", NULL, line);
    if (!ok || !an_read_value(t->item, &pair->items[1], item, &here, line)) return an_drop(m), NULL;
    if (!an_read_value(t->key, &pair->items[0], &key, &here, line)) {
      if (t->item->kind == AN_TEXT) { if (*(an_str **)item) an_release(*(an_str **)item); }
      else if (t->item->kind > AN_TEXT && *(void **)item) an_drop(*(void **)item);
      return an_drop(m), NULL;
    }
    an_map_set(&m, key, item);
  }
  if (an_browser_line) return m;
  for (int i = 0; i < v->count; i++) {
    const an_json_field *f = &v->fields[i];
    an_step here = {step, f->name->data, f->name->len, 0};
    _Alignas(16) char item[32] = {0}; // big enough for a `decimal?`
    an_key key;
    if (!an_read_value(t->item, &f->value, item, &here, line)) return an_drop(m), NULL;
    if (!an_read_key(t->key, f->name, &key)) {
      if (t->item->kind == AN_TEXT) an_release(*(an_str **)item);
      else if (t->item->kind > AN_TEXT) an_drop(*(void **)item);
      an_read_failed(&here, " is not a correct name here", NULL, line);
      return an_drop(m), NULL;
    }
    an_map_set(&m, key, item);
  }
  return m;
}

// int | string: the checker made sure that no two of the types look the same in JSON.
static void *an_read_union(const an_type *t, const an_json *v, const an_step *step, int line) {
  int at = -1;
  if (an_browser_line) {
    int64_t number = -1;
    if (v->kind == AN_JSON_LIST && v->count == 2 && an_json_to_int(&v->items[0], &number) && number >= 0 && number < t->field_count) at = (int)number, v = &v->items[1];
  }
  for (int i = 0; !an_browser_line && at < 0 && i < t->field_count; i++) {
    const an_type *one = t->choices[i].fields[0].type;
    bool fits = false;
    switch (one->kind) {
      case AN_BOOL: fits = v->kind == AN_JSON_BOOL; break;
      case AN_INT: case AN_FLOAT: fits = v->kind == AN_JSON_INT || v->kind == AN_JSON_FLOAT; break;
      case AN_DECIMAL: fits = v->kind == AN_JSON_INT || v->kind == AN_JSON_FLOAT || v->kind == AN_JSON_TEXT; break;
      case AN_TEXT: fits = v->kind == AN_JSON_TEXT; break;
      case AN_LIST: fits = v->kind == AN_JSON_LIST; break;
      case AN_OBJECT: fits = v->kind == AN_JSON_OBJECT; break;
      case AN_ENUM:
        for (int k = 0; k < one->field_count; k++) fits |= v->kind == (one->choices[k].field_count ? AN_JSON_OBJECT : AN_JSON_TEXT);
        break;
      default: break;
    }
    if (fits) at = i;
  }
  if (at < 0) {
    char problem[200];
    snprintf(problem, sizeof problem, " must be `%.150s`", t->name);
    an_read_failed(step, problem, an_json_kind_name(v), line);
    return NULL;
  }
  const an_choice *c = &t->choices[at];
  an_enum *e = an_new(t, c->size);
  e->choice = at;
  if (an_read_value(c->fields[0].type, v, (char *)e + c->fields[0].offset, step, line)) return e;
  an_drop(e);
  return NULL;
}

// A choice without data is its name. One with data is {"name": {"input": value}}.
static void *an_read_choice(const an_type *t, const an_json *v, const an_step *step, int line) {
  bool plain = v->kind == AN_JSON_TEXT;
  const an_str *name = plain ? v->text : v->kind == AN_JSON_OBJECT && v->count == 1 ? v->fields[0].name : NULL;
  for (int i = 0; name && i < t->field_count; i++) {
    const an_choice *c = &t->choices[i];
    if (!an_is_name(name, c->name)) continue;
    if (plain && !c->field_count) return c->only;
    if (plain || !c->field_count || v->fields[0].value.kind != AN_JSON_OBJECT) break;
    an_enum *e = an_new(t, c->size);
    e->choice = i;
    an_step inside = {step, c->name, (int64_t)strlen(c->name), 0};
    if (an_read_fields(e, c->fields, c->field_count, NULL, &v->fields[0].value, &inside, line)) return e;
    an_drop(e);
    return NULL;
  }
  char problem[200];
  snprintf(problem, sizeof problem, " must be a choice of `%.150s`", t->name);
  an_read_failed(step, problem, NULL, line);
  return NULL;
}

// `place` is empty, and gets a value that the caller owns. False after an_fail.
static bool an_read_ruled(const an_type *t, const void *place, const an_step *step, int line) {
  char b[160] = " ";
  return !t->rules || an_rules_ok(t->rules, t, place, b + 1, sizeof b - 1) || an_read_failed(step, b, NULL, line);
}

static bool an_read_value(const an_type *t, const an_json *v, void *place, const an_step *step, int line) {
  static const char *const wanted[] = {" must be true or false", " must be a whole number", " must be a number", " must be a number", " must be a time such as 2026-12-31T09:30:00Z", " must be text", " must be a list", " must be an object", " must be an object"};
  if (v->kind == AN_JSON_NULL && t->maybe) return true;
  if (t->small) {
    an_type usual = {.name = t->name, .kind = t->kind, .size = 8};
    an_wide_number wide = {0};
    char problem[60];
    if (!an_read_value(&usual, v, &wide, step, line)) return false;
    snprintf(problem, sizeof problem, " must fit in `%s`", t->name);
    return an_narrow(t, &wide, place) || an_read_failed(step, problem, NULL, line);
  }
  void *inside = (void *)an_inside(t, place), *made = NULL;
  bool ok = false;
  switch (t->kind) {
    case AN_BOOL: ok = an_json_to_bool(v, inside); break;
    case AN_INT: ok = an_json_to_int(v, inside); break;
    case AN_FLOAT: ok = an_json_to_float(v, inside); break;
    case AN_DECIMAL:
      if (!an_browser_line || v->kind != AN_JSON_TEXT) ok = an_json_to_dec(v, inside);
      else {
        *(an_dec *)inside = an_parse_dec(v->text, line);
        if (an_failure) return false;
        ok = true;
      }
      break;
    case AN_TIME: ok = v->kind == AN_JSON_TEXT && an_time_read(v->text->data, v->text->len, inside); break;
    case AN_TEXT:
      if (!an_json_to_text(v, inside)) return an_read_failed(step, wanted[AN_TEXT], an_json_kind_name(v), line);
      if (an_read_ruled(t, place, step, line)) return true;
      an_release(*(an_str **)inside);
      return *(an_str **)inside = NULL, false;
    case AN_LIST: {
      if (v->kind != AN_JSON_LIST) break;
      an_list *l = made = an_new_list(t, v->count);
      size_t size = t->item->size;
      if (v->count) memset(l->data, 0, (size_t)v->count * size);
      for (int i = 0; i < v->count; i++) {
        an_step here = {step, NULL, 0, i};
        if (!an_read_value(t->item, &v->items[i], (char *)l->data + (size_t)i * size, &here, line)) return an_drop(l), false;
        l->len++;
      }
      break;
    }
    case AN_MAP: case AN_OBJECT:
      if (v->kind != (t->is_set || (t->kind == AN_MAP && an_browser_line) ? AN_JSON_LIST : AN_JSON_OBJECT)) break;
      made = t->is_set ? an_read_set(t, v, step, line) : t->kind == AN_MAP ? an_read_map(t, v, step, line) : an_read_object(t, v, step, line);
      if (!made) return false;
      break;
    case AN_ENUM:
      made = t->is_union ? an_read_union(t, v, step, line) : an_read_choice(t, v, step, line);
      if (!made) return false;
      break;
    default: break;
  }
  if (made) return *(void **)place = made, true;
  if (ok) {
    if (t->maybe) *(bool *)place = true;
    return an_read_ruled(t, place, step, line);
  }
  bool number = v->kind == AN_JSON_INT || v->kind == AN_JSON_FLOAT, wants = t->kind >= AN_INT && t->kind <= AN_DECIMAL;
  return an_read_failed(step, wanted[t->is_set ? AN_LIST : t->kind], number && wants ? "a number that does not fit" : an_json_kind_name(v), line);
}

// json.parse<T>(text)
static void an_value_from_json(const an_type *t, const an_str *text, void *place, int line) {
  an_json tree;
  an_json_error e;
  if (!an_json_parse(text, NULL, &tree, &e)) {
    char b[400];
    snprintf(b, sizeof b, "The JSON is not correct in line %d, column %d: %s", e.line, e.column, e.reason);
    an_fail_as("badInput", an_from_c(b), line);
    return;
  }
  an_read_value(t, &tree, place, NULL, line);
  an_json_free(&tree);
}

#pragma GCC diagnostic pop
#endif
