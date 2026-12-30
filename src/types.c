// Types: making them, and which one can be used as another.
#include "asaan.h"
#include <string.h>

Type type_error = {.kind = TY_ERROR, .name = "?"}, type_nothing = {.kind = TY_NOTHING, .name = "nothing"},
     type_never = {.kind = TY_NEVER, .name = "never"}, type_null = {.kind = TY_NULL, .name = "null"},
     type_bool = {.kind = TY_BOOL, .name = "bool"}, type_int = {.kind = TY_INT, .name = "int"},
     type_float = {.kind = TY_FLOAT, .name = "float"}, type_decimal = {.kind = TY_DECIMAL, .name = "decimal"},
     type_time = {.kind = TY_TIME, .name = "time"},
     type_string = {.kind = TY_STRING, .name = "string"}, type_html = {.kind = TY_HTML, .name = "html"}, type_bytes = {.kind = TY_BYTES, .name = "bytes"},
     type_parts = {.kind = TY_FN, .name = "parts", .result = &type_nothing, .is_parts = true};

static Type **types;
static int type_count, type_cap;
#define TABLE_SIZE 4096
static struct Slot { Type *type; struct Slot *next; } *table[TABLE_SIZE];

void types_start(void) {
  types = NULL;
  type_count = type_cap = 0;
  memset(table, 0, sizeof table);
}

Type *each_type(int i) { return i < type_count ? types[i] : NULL; }

static Type *add_type(Type t, unsigned slot) {
  Type *type = mem(sizeof *type);
  struct Slot *first = mem(sizeof *first);
  *type = t;
  *first = (struct Slot){type, table[slot]};
  table[slot] = first;
  LIST_ADD(types, type_count, type_cap, type);
  return type;
}

static Type *find_or_add(Type want) {
  uint64_t h = (uint64_t)want.kind + (uintptr_t)want.item * 3 + (uintptr_t)want.key * 5 + (uintptr_t)want.result * 7;
  for (int i = 0; i < want.input_count; i++) h = h * 31 + (uintptr_t)want.inputs[i];
  unsigned slot = (unsigned)((h * 0x9E3779B97F4A7C15u) >> 40) % TABLE_SIZE;
  for (struct Slot *s = table[slot]; s; s = s->next) {
    Type *t = s->type;
    if (t->kind != want.kind || t->choices || t->item != want.item || t->key != want.key || t->result != want.result || t->fails != want.fails || t->is_async != want.is_async || t->small != want.small || t->input_count != want.input_count) continue;
    bool same = true;
    for (int k = 0; same && k < want.input_count; k++) same = t->inputs[k] == want.inputs[k];
    if (same) return t;
  }
  return add_type(want, slot);
}

Type *list_of(Type *item) { return find_or_add((Type){.kind = TY_LIST, .name = text_format("[%s]", item->name), .item = item}); }

// [uint16]: `kind` is a CType
Type *small_list(int kind, const char *name) {
  return find_or_add((Type){.kind = TY_LIST, .name = text_format("[%s]", name), .item = kind == C_FLOAT32 ? &type_float : &type_int, .small = kind});
}

Type *map_of(Type *key, Type *item) {
  return find_or_add((Type){.kind = TY_MAP, .name = text_format("{%s: %s}", key->name, item->name), .key = key, .item = item});
}

Type *set_of(Type *item) { return find_or_add((Type){.kind = TY_SET, .name = text_format("Set<%s>", item->name), .item = item}); }

Type *each_of(Type *item) { return find_or_add((Type){.kind = TY_EACH, .name = text_format("each %s", item->name), .item = item}); }

Type *optional_of(Type *item) {
  if (item->kind == TY_OPTIONAL || item->kind == TY_ERROR || item->kind == TY_NULL) return item;
  return find_or_add((Type){.kind = TY_OPTIONAL, .name = text_format(item->kind == TY_FN && !item->is_parts ? "(%s)?" : is_union(item) ? "%s | null" : "%s?", item->name), .item = item});
}

// Never looked up again: two types with the same rules are still two types.
Type *ruled_type(const char *name, Type *bare, const struct Rules *rules) { return add_type((Type){.kind = bare->kind, .name = name, .bare = bare, .rules = rules}, hash_text(name) % TABLE_SIZE); }

Type *without_rules(Type *t) { return !t ? t : t->rules ? t->bare : t->kind == TY_OPTIONAL && t->item->rules ? optional_of(t->item->bare) : t; }

#include "union.h"

static Type *any_fn_type(Type **inputs, int input_count, Type *result, bool fails, bool is_async) {
  Buf name = {0};
  buf_text(&name, is_async ? "async fn(" : "fn(");
  for (int i = 0; i < input_count; i++) buf_format(&name, "%s%s", i ? ", " : "", inputs[i]->name);
  buf_text(&name, ")");
  if (result->kind != TY_NOTHING) buf_format(&name, ": %s", result->name);
  if (fails) buf_text(&name, " fails");
  return find_or_add((Type){.kind = TY_FN, .name = name.data, .inputs = inputs, .input_count = input_count, .result = result, .fails = fails, .is_async = is_async});
}

Type *fn_type(Type **inputs, int input_count, Type *result, bool fails) { return any_fn_type(inputs, input_count, result, fails, false); }
Type *async_fn_type(Type **inputs, int input_count, Type *result, bool fails) { return any_fn_type(inputs, input_count, result, fails, true); }

Type *named_type(const char *name, Loc loc, int file) {
  unsigned slot = hash_text(name) % TABLE_SIZE;
  for (struct Slot *s = table[slot]; s; s = s->next)
    if (s->type->kind == TY_NAMED && s->type->file == file && !strcmp(s->type->name, name)) return s->type;
  return add_type((Type){.kind = TY_NAMED, .name = name, .loc = loc, .file = file}, slot);
}

// The types with < > are looked up by their parts, because their kind changes when their class is made.
Type *generic_type(const char *base, Loc loc, int file, Type **given, int count) {
  for (int i = 0; i < type_count; i++) {
    Type *t = types[i];
    if (!t->base || t->file != file || t->input_count != count || strcmp(t->base, base)) continue;
    bool same = true;
    for (int k = 0; same && k < count; k++) same = t->inputs[k] == given[k];
    if (same) return t;
  }
  Buf name = {0};
  buf_format(&name, "%s<", base);
  for (int i = 0; i < count; i++) buf_format(&name, "%s%s", i ? ", " : "", given[i]->name);
  buf_text(&name, ">");
  return add_type((Type){.kind = TY_GENERIC, .name = name.data, .base = base, .loc = loc, .file = file, .inputs = given, .input_count = count}, hash_text(base) % TABLE_SIZE);
}

bool has_param(const Type *t) {
  if (!t) return false;
  if (t->kind == TY_PARAM || has_param(t->item) || has_param(t->key) || has_param(t->result)) return true;
  for (int i = 0; i < t->input_count; i++) if (has_param(t->inputs[i])) return true;
  return false;
}

bool is_counted(const Type *t) { return t->kind == TY_OPTIONAL ? is_counted(t->item) : t->kind >= TY_STRING; }

bool is_same_class(const Class *c, const Class *wanted) {
  for (; c; c = c->parent) {
    if (c == wanted) return true;
    for (int i = 0; i < c->interface_count; i++)
      if (c->interfaces && c->interfaces[i] == wanted) return true;
  }
  return false;
}

// Can it be used as `to` without changing how it is stored?
static bool same_shape(const Type *from, const Type *to) {
  if (from == to || (from->rules && from->bare == to)) return true;
  if (to->kind == TY_OPTIONAL && is_counted(to)) return same_shape(from->kind == TY_OPTIONAL ? from->item : from, to->item);
  if (from->kind != to->kind) return false;
  switch (to->kind) {
    case TY_CLASS: return is_same_class(from->class, to->class);
    case TY_OPTIONAL: return from->item->rules && from->item->bare == to->item;
    // Safe, because lists and maps act like separate copies.
    case TY_LIST: return from->small == to->small && same_shape(from->item, to->item);
    case TY_MAP: return from->key == to->key && same_shape(from->item, to->item);
    case TY_FN:
      if (from->input_count != to->input_count || (from->fails && !to->fails) || (from->is_async && !to->is_async) || !same_shape(from->result, to->result)) return false;
      for (int i = 0; i < to->input_count; i++)
        if (!same_shape(to->inputs[i], from->inputs[i])) return false;
      return true;
    default: return false;
  }
}

bool has_error(const Type *t) {
  if (!t) return false;
  if (t->kind == TY_ERROR || has_error(t->item) || has_error(t->result)) return true;
  for (int i = 0; i < t->input_count; i++)
    if (has_error(t->inputs[i])) return true;
  return false;
}

bool fits_type(const Type *from, const Type *to) {
  if (has_error(from) || has_error(to) || same_shape(from, to)) return true;
  return to->kind == TY_OPTIONAL && (from->kind == TY_NULL || same_shape(from, to->item));
}

Type *shared_type(Type *a, Type *b) {
  if (a->kind == TY_ERROR || b->kind == TY_ERROR) return &type_error;
  if (fits_type(a, b)) return b;
  if (fits_type(b, a)) return a;
  if (goes_into(a, b)) return b;
  if (goes_into(b, a)) return a;
  if (a->kind == TY_NULL) return optional_of(b);
  if (b->kind == TY_NULL) return optional_of(a);
  if (a->kind == TY_OPTIONAL || b->kind == TY_OPTIONAL) {
    Type *t = shared_type(a->kind == TY_OPTIONAL ? a->item : a, b->kind == TY_OPTIONAL ? b->item : b);
    return t ? optional_of(t) : NULL;
  }
  if (a->kind == TY_CLASS && b->kind == TY_CLASS)
    for (Class *c = a->class->parent; c; c = c->parent)
      if (is_same_class(b->class, c)) return c->type;
  return NULL;
}

// Goes through everything a value can hold. False when `test` is false for any of it.
static bool every_part(Type *t, bool (*test)(const Type *)) {
  if (!test(t)) return false;
  if (t->visiting) return true;
  t->visiting = true;
  bool ok = !t->item || every_part(t->item, test);
  if (t->kind == TY_ENUM)
    for (int i = 0; ok && i < t->choices->choice_count; i++)
      for (int k = 0; ok && k < t->choices->choices[i].make.input_count; k++) ok = every_part(t->choices->choices[i].make.inputs[k].type, test);
  t->visiting = false;
  return ok;
}

static bool is_shown(const Type *t) { return t->kind != TY_CLASS && t->kind != TY_FN && t->kind != TY_HTML && t->kind != TY_BYTES; }
static bool is_compared(const Type *t) { return t->kind != TY_FN; }

bool can_show(Type *t) { return t->kind != TY_OPTIONAL && every_part(t, is_shown); }
bool can_compare(Type *t) { return every_part(t, is_compared); }
