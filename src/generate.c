// Writes C code for a checked program.
//
// Every value is computed into its own C variable, one step at a time. This keeps the
// order of work exact, and makes it clear who must release each counted value.
//
// Who owns a value:
// - A name (`let` or `var`) owns one count. C releases it by itself when the name goes away.
// - A temporary value that owns a count is in the `held` list, until it is released or handed
//   over to a new owner. `return`, `break`, `fail` and others release everything in the list
//   that they leave behind.
// - A borrowed value owns nothing. It is safe because something else keeps it alive.
#include "asaan.h"
#include <string.h>

typedef enum {
  PLAIN,  // not counted, or it always exists
  HELD,   // in the `held` list
  STABLE, // borrowed, and safe to use until the current scope ends
  LOOSE   // borrowed, and only safe until other code of the program runs
} Owner;

typedef struct {
  const char *c; // C variable or constant
  Owner owner;
} Value;

typedef struct {
  const char *c;
  bool is_text;
} Held;

typedef struct {
  bool has_label;
  int id, held_start;
} Loop;

// Where to go when something fails inside the left side of a `catch`.
typedef struct {
  int id, held_start;
} Catcher;

static Program *program;
static Buf *out;
static Buf constants, definitions;
static int next_id;
static Held *held;
static int held_count, held_cap;
static Loop loop;
static Catcher *catcher;
static const Fn *current;     // NULL in a default value
static const Type *result_type;
static Type **used_types;     // each has a C variable that describes it
static int used_count, used_cap;
typedef struct { Class *class; Fn *fn; } Dispatch;
static Dispatch *dispatches; // functions of a class that are picked when the program runs
static int dispatch_count, dispatch_cap;

static void block(Node *n);
static void statement(Node *n);
static Value value(Node *n);
static Value look(Node *n);

#define EMIT(...) buf_format(out, __VA_ARGS__)

static const Type *plain(const Type *t) { return t->kind == TY_OPTIONAL ? t->item : t; }

static const char *short_type(const Type *t) {
  switch (t->kind) {
    case TY_INT: return "int";
    case TY_FLOAT: return "float";
    case TY_DECIMAL: return "dec";
    default: return "bool";
  }
}

static const char *c_type(const Type *t) {
  if (t->kind == TY_OPTIONAL && !is_counted(t)) return text_format("an_maybe_%s", short_type(t->item));
  switch (plain(t)->kind) {
    case TY_NOTHING: return "void";
    case TY_BOOL: return "bool";
    case TY_INT: return "int64_t";
    case TY_FLOAT: return "double";
    case TY_DECIMAL: return "an_dec";
    case TY_STRING: case TY_HTML: return "an_str *";
    case TY_LIST: return "an_list *";
    case TY_MAP: return "an_map *";
    default: return "an_head *";
  }
}

static bool is_text(const Type *t) { return plain(t)->kind == TY_STRING || plain(t)->kind == TY_HTML; }

static const char *new_name(void) { return text_format("t%d", next_id++); }
static const char *var_name(const Var *v) { return text_format("v%d_%s", v->id, v->name); }

static const char *fn_name(const Fn *fn) {
  if (fn->is_short) return text_format("l%d", fn->id);
  if (fn->is_page || fn->is_api) return text_format("route%d", fn->id);
  if (fn->class) return text_format("m%d_%s", fn->class->id, fn->name);
  return text_format("f_%s", fn->name);
}

static const char *type_ref(Type *t) {
  if (!t->id) {
    LIST_ADD(used_types, used_count, used_cap, t);
    t->id = used_count;
  }
  return text_format("(&ty%d)", t->id);
}

// ---------- Who owns what ----------

static Value hold(const char *c, const Type *t) {
  if (!is_counted(t)) return (Value){c, PLAIN};
  LIST_ADD(held, held_count, held_cap, ((Held){c, is_text(t)}));
  return (Value){c, HELD};
}

// Takes a value off the held list without releasing it.
static void hand_over(Value v) {
  if (v.owner != HELD) return;
  int i = held_count - 1;
  while (strcmp(held[i].c, v.c)) i--;
  for (held_count--; i < held_count; i++) held[i] = held[i + 1];
}

static void release(Held h) { EMIT("%s(%s);\n", h.is_text ? "an_release" : "an_drop", h.c); }

static void done_with(Value v, const Type *t) {
  if (v.owner != HELD) return;
  hand_over(v);
  release((Held){v.c, is_text(t)});
}

static void release_down_to(int start) {
  for (int i = held_count - 1; i >= start; i--) release(held[i]);
}

static const char *share(const char *c, const Type *t) { return text_format("%s(%s)", is_text(t) ? "an_keep" : "an_share", c); }

// Gives a value that the caller owns, and that is no longer held.
static const char *take(Value v, const Type *t) {
  hand_over(v);
  if (v.owner != STABLE && v.owner != LOOSE) return v.c;
  const char *name = new_name();
  EMIT("%s %s = %s;\n", c_type(t), name, share(v.c, t));
  return name;
}

static void declare(const Var *var, const char *c) {
  const char *end = !is_counted(var->type) ? "" : is_text(var->type) ? " AN_TEXT_NAME" : " AN_NAME";
  EMIT("%s %s%s = %s;\n", c_type(var->type), var_name(var), end, c);
}

// ---------- Leaving ----------

static void leave_with_nothing(void) {
  release_down_to(0);
  if (result_type->kind == TY_NOTHING) EMIT("return;\n");
  else EMIT("return (%s){0};\n", c_type(result_type));
}

// After a call that can fail.
static void check_failure(void) {
  EMIT("if (__builtin_expect(an_failure != NULL, 0)) {\n");
  if (catcher) {
    release_down_to(catcher->held_start);
    EMIT("goto catch%d;\n", catcher->id);
  } else {
    leave_with_nothing();
  }
  EMIT("}\n");
}

// ---------- Constants ----------

static void c_string(Buf *b, const char *s) {
  buf_text(b, "\"");
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c < 32 || c > 126 || c == '"' || c == '\\' || c == '?') buf_format(b, "\\%03o", c);
    else buf_add(b, s, 1);
  }
  buf_text(b, "\"");
}

static Value constant_text(const char *s) {
  int id = next_id++;
  buf_format(&constants, "static an_str s%d = {-1, %zu, ", id, strlen(s));
  c_string(&constants, s);
  buf_text(&constants, "};\n");
  return (Value){text_format("(&s%d)", id), PLAIN};
}

// Reads the digits of a decimal, scaled by 10^12. False when it does not fit.
bool parse_decimal(const char *digits, unsigned __int128 *result) {
  const unsigned __int128 limit = ~(unsigned __int128)0 >> 1;
  unsigned __int128 n = 0;
  int after = -1;
  for (; *digits; digits++) {
    if (*digits == '.') { after = 0; continue; }
    unsigned d = (unsigned)(*digits - '0');
    if (after == 12) {
      if (d) return false;
      continue;
    }
    if (n > (limit - d) / 10) return false;
    n = n * 10 + d;
    if (after >= 0) after++;
  }
  for (int i = after < 0 ? 0 : after; i < 12; i++) {
    if (n > limit / 10) return false;
    n *= 10;
  }
  *result = n;
  return true;
}

static const char *number(const Node *n) {
  if (n->type->kind == TY_INT) return text_format("INT64_C(%s)", n->name + strspn(n->name, "0") - (strspn(n->name, "0") == strlen(n->name)));
  if (n->type->kind == TY_FLOAT) return text_format("%s%s", n->name, n->kind == N_INT ? ".0" : "");
  unsigned __int128 d = 0;
  parse_decimal(n->name, &d);
  return text_format("AN_DEC(0x%llxu, 0x%llxu)", (unsigned long long)(d >> 64), (unsigned long long)d);
}

static const char *null_of(const Type *t) { return is_counted(t) ? "NULL" : text_format("((%s){0})", c_type(t)); }
static const char *has_value(const char *c, const Type *t) { return text_format(is_counted(t) ? "%s != NULL" : "%s.has", c); }
static const char *inside(const char *c, const Type *t) { return is_counted(t) ? c : text_format("%s.v", c); }

// Turns a C value of type `from` into type `to`.
static const char *convert(const char *c, const Type *from, const Type *to) {
  if (from->kind == TY_NULL) return null_of(to);
  if (to->kind == TY_OPTIONAL && from->kind != TY_OPTIONAL && !is_counted(to)) return text_format("((%s){true, %s})", c_type(to), c);
  return c;
}

static Value to_text(Value v, Type *t) {
  if (t->kind == TY_STRING || t->kind == TY_HTML) return v;
  const char *name = new_name();
  if (t->kind == TY_BOOL || t->kind == TY_INT || t->kind == TY_FLOAT || t->kind == TY_DECIMAL) EMIT("an_str *%s = an_text_%s(%s);\n", name, short_type(t), v.c);
  else EMIT("an_str *%s = an_text_of(%s, (%s[]){%s});\n", name, type_ref(t), c_type(t), v.c);
  done_with(v, t);
  return hold(name, &type_string);
}

static Value text(Node *n) {
  if (n->item_count == 1 && n->items[0]->kind == N_TEXT) return constant_text(n->items[0]->name);
  Value *parts = mem(sizeof *parts * (size_t)n->item_count);
  for (int i = 0; i < n->item_count; i++)
    parts[i] = n->items[i]->kind == N_TEXT ? constant_text(n->items[i]->name) : to_text(value(n->items[i]), n->items[i]->type);
  if (n->item_count == 1) return parts[0];
  const char *name = new_name();
  EMIT("an_str *%s = an_join(%d, (an_str *[]){", name, n->item_count);
  for (int i = 0; i < n->item_count; i++) EMIT("%s%s", i ? ", " : "", parts[i].c);
  EMIT("});\n");
  for (int i = n->item_count - 1; i >= 0; i--) done_with(parts[i], &type_string);
  return hold(name, &type_string);
}

// ---------- Calculating and comparing ----------

static const char *c_operator(int op) {
  switch (op) {
    case T_EQ: return "==";
    case T_NE: return "!=";
    case T_LE: return "<=";
    case T_GE: return ">=";
    case '<': return "<";
    default: return ">";
  }
}

static bool is_comparison(const Node *n) { return n->kind == N_BINARY && (strchr("<>", n->op < 128 ? n->op : '=') || (n->op >= T_EQ && n->op <= T_GE)); }

static bool is_null(const Node *n) { return n->kind == N_NULL || (n->kind == N_CONVERT && n->a->kind == N_NULL); }

static void comparison(const Node *n, const char *name, Value a, Value b) {
  Type *t = n->a->type;
  const char *no = n->op == T_NE ? "!" : "";
  if (is_null(n->a) || is_null(n->b)) EMIT("bool %s = %s(%s);\n", name, n->op == T_EQ ? "!" : "", has_value(is_null(n->a) ? b.c : a.c, t));
  else if (t->kind == TY_STRING || t->kind == TY_HTML) EMIT("bool %s = %san_same(%s, %s);\n", name, no, a.c, b.c);
  else if (t->kind == TY_LIST || t->kind == TY_MAP || t->kind == TY_ENUM || t->kind == TY_OPTIONAL)
    EMIT("bool %s = %san_equal(%s, (%s[]){%s}, (%s[]){%s});\n", name, no, type_ref(t), c_type(t), a.c, c_type(t), b.c);
  else EMIT("bool %s = %s %s %s;\n", name, a.c, c_operator(n->op), b.c);
}

static Value binary(Node *n) {
  if (n->op == T_AND || n->op == T_OR) {
    const char *name = new_name();
    Value a = value(n->a);
    EMIT("bool %s = %s;\nif (%s%s) {\n", name, a.c, n->op == T_OR ? "!" : "", name);
    Value b = value(n->b);
    EMIT("%s = %s;\n}\n", name, b.c);
    return (Value){name, PLAIN};
  }
  Value a = value(n->a), b = value(n->b);
  const char *name = new_name();
  if (is_comparison(n)) {
    comparison(n, name, a, b);
    done_with(b, n->b->type);
    done_with(a, n->a->type);
    return (Value){name, PLAIN};
  }
  const Type *t = n->a->type;
  const char *op = n->op == '+' ? "add" : n->op == '-' ? "sub" : n->op == '*' ? "mul" : n->op == '%' ? "rest" : "divide";
  if (n->op == '/' && t->kind == TY_INT) t = &type_float;
  EMIT("%s %s = an_%s_%s(%s, %s, %d);\n", c_type(n->type), name, op, short_type(t), a.c, b.c, line_of(n->loc.pos));
  return (Value){name, PLAIN};
}

// ---------- Values that depend on something ----------

// Runs a block and puts the value of its last line into `target`.
static void value_block(Node *n, const char *target) {
  int start = held_count;
  EMIT("{\n");
  for (int i = 0; i < n->item_count; i++) {
    Node *line = n->items[i];
    if (i == n->item_count - 1 && line->kind == N_EXPR && n->type->kind != TY_NEVER) {
      Value v = value(line->a);
      EMIT("%s = %s;\n", target, take(v, line->a->type));
    } else {
      statement(line);
    }
  }
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
}

static Value if_value(Node *n) {
  Value condition = value(n->a);
  const char *name = new_name();
  EMIT("%s %s;\nif (%s) ", c_type(n->type), name, condition.c);
  value_block(n->b, name);
  EMIT("else ");
  value_block(n->c, name);
  return hold(name, n->type);
}

static const char *choice_type(const Enum *e, int choice) { return text_format("e%d_%s", e->type->id, e->choices[choice].name); }

// `target` is NULL when no value is needed.
static void match(Node *n, const char *target) {
  Value v = value(n->a);
  const Enum *e = n->a->type->choices;
  type_ref(e->type);
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    // The checker made sure that every choice is here, so the last one needs no test.
    if (i < n->arm_count - 1) EMIT("if (((an_enum *)%s)->choice == %d) {\n", v.c, arm->choice);
    else EMIT("{\n");
    for (int k = 0; k < arm->name_count; k++) {
      Var *var = arm->vars[k];
      if (var) EMIT("%s %s = ((%s *)%s)->f_%s;\n", c_type(var->type), var_name(var), choice_type(e, arm->choice), v.c, e->choices[arm->choice].make.inputs[k].name);
    }
    if (target) value_block(arm->body, target); else block(arm->body);
    EMIT("}%s\n", i < n->arm_count - 1 ? " else" : "");
  }
  done_with(v, n->a->type);
}

// a ?? b
static Value default_value(Node *n) {
  Type *t = n->a->type;
  const char *a = take(value(n->a), t), *first = new_name(), *name = new_name();
  EMIT("%s %s = %s;\n%s %s;\n", c_type(t), first, a, c_type(n->type), name);
  EMIT("if (%s) %s = %s;\nelse {\n", has_value(first, t), name, n->type->kind == TY_OPTIONAL ? first : inside(first, t));
  int start = held_count;
  const char *b = take(value(n->b), n->b->type);
  EMIT("%s = %s;\n", name, b);
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
  return hold(name, n->type);
}

// a?.name
static Value safe_value(Node *n) {
  Type *t = n->a->type;
  Value base = value(n->a);
  const char *name = new_name();
  bool gives = n->type->kind != TY_NOTHING;
  if (gives) EMIT("%s %s = %s;\n", c_type(n->type), name, null_of(n->type));
  EMIT("if (%s) {\n", has_value(base.c, t));
  int start = held_count;
  n->c->name = inside(base.c, t);
  Value v = value(n->b);
  if (gives) {
    const char *c = take(v, n->b->type);
    EMIT("%s = %s;\n", name, convert(c, n->b->type, n->type));
  } else {
    done_with(v, n->b->type);
  }
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
  done_with(base, t);
  return gives ? hold(name, n->type) : (Value){"", PLAIN};
}

static Value catch_value(Node *n) {
  Catcher here = {next_id++, held_count}, *outer = catcher;
  bool gives = n->type->kind != TY_NOTHING;
  const char *name = new_name();
  if (gives) EMIT("%s %s;\n", c_type(n->type), name);
  EMIT("{\n");
  catcher = &here;
  Value v = value(n->a);
  catcher = outer;
  if (gives) EMIT("%s = %s;\n", name, take(v, n->a->type));
  else done_with(v, n->a->type);
  EMIT("}\ngoto done%d;\ncatch%d:;\n{\n", here.id, here.id);
  int start = held_count;
  if (n->flag) {
    const char *object = new_name(), *type = text_format("c%d", error_class.id);
    EMIT("an_head *%s = an_new(%s, sizeof(%s));\n", object, type_ref(error_class.type), type);
    EMIT("((%s *)%s)->f_kind = an_failure_kind();\n((%s *)%s)->f_message = an_take_failure();\n", type, object, type, object);
    declare(n->var, object);
    block(n->b);
  } else {
    EMIT("an_release(an_take_failure());\n");
    const char *other = take(value(n->b), n->b->type);
    EMIT("%s = %s;\n", name, other);
  }
  release_down_to(start);
  held_count = start;
  EMIT("}\ndone%d:;\n", here.id);
  return gives ? hold(name, n->type) : (Value){"", PLAIN};
}

// ---------- Places: what `=` and list.add(...) can change ----------
// First everything needed to find the place is worked out, then the new value, and only then
// the place itself. The new value may change the same list, so the place cannot be kept.

typedef struct Place Place;
struct Place {
  Node *n;
  Value v; // the object, the position or the key
  Place *base;
};

static Place *find_place(Node *n) {
  Place *p = mem(sizeof *p);
  p->n = n;
  if (n->kind == N_FIELD) p->v = value(n->a);
  if (n->kind == N_INDEX) {
    p->base = find_place(n->a);
    p->v = value(n->b);
  }
  return p;
}

static const char *field_place(const char *object, const Class *c, const char *name) {
  const Field *f = NULL;
  for (int i = 0; !f; i++)
    if (!strcmp(c->fields[i]->name, name)) f = c->fields[i];
  return text_format("((c%d *)%s)->f_%s", f->class->id, object, name);
}

static const char *use_place(Place *p) {
  if (p->n->kind == N_NAME) return var_name(p->n->var);
  if (p->n->kind == N_FIELD) return field_place(p->v.c, p->n->a->type->class, p->n->name);
  const char *list = use_place(p->base);
  EMIT("an_own_list(&%s);\nan_check_position(%s, %s, %d);\n", list, list, p->v.c, line_of(p->n->loc.pos));
  return text_format("((%s *)%s->data)[%s]", c_type(p->n->a->type->item), list, p->v.c);
}

static void end_place(Place *p) {
  if (p->n->kind == N_INDEX) {
    done_with(p->v, p->n->b->type);
    end_place(p->base);
  } else if (p->n->kind == N_FIELD) {
    done_with(p->v, p->n->a->type);
  }
}

static const char *key_of(const char *c, const Type *t) { return text_format("(an_key){.%s = %s}", t->kind == TY_STRING ? "s" : t->kind == TY_ENUM ? "h" : "i", c); }

static void set(Node *n) {
  Node *target = n->b;
  Place *p = find_place(target);
  if (n->c) { // x += 1
    const char *old = new_name(), *place = use_place(p);
    bool narrow = target->kind == N_NAME && target->var->type->kind == TY_OPTIONAL;
    EMIT("%s %s = %s%s;\n", c_type(n->c->type), old, place, narrow ? ".v" : "");
    n->c->name = old;
  }
  Type *t = n->a->type;
  const char *c = take(value(n->a), t);
  if (target->kind == N_INDEX && target->a->type->kind == TY_MAP) {
    const char *key = take(p->v, target->b->type), *place = use_place(p->base);
    EMIT("an_map_set(&%s, %s, (%s[]){%s});\n", place, key_of(key, target->b->type), c_type(t), c);
    end_place(p->base);
    return;
  }
  const char *place = use_place(p);
  if (is_counted(t)) {
    const char *old = new_name();
    EMIT("%s %s = %s;\n%s = %s;\n", c_type(t), old, place, place, c);
    release((Held){old, is_text(t)});
  } else {
    EMIT("%s = %s;\n", place, c);
  }
  end_place(p);
}

// ---------- Reading ----------

// Can this be worked out without running other code of the program?
static bool is_simple(const Node *n) {
  switch (n->kind) {
    case N_INT: case N_FLOAT: case N_BOOL: case N_TEXT: case N_NAME: case N_TEMP: return true;
    case N_NEGATE: case N_NOT: case N_FIELD: case N_CONVERT: return is_simple(n->a);
    case N_BINARY: return is_simple(n->a) && is_simple(n->b);
    case N_METHOD: return n->arg_count == 0 && !n->fn && n->a && is_simple(n->a);
    default: return false;
  }
}

// Reads a part of something that `from` keeps alive.
static Value read_part(const char *place, const Type *t, Value from, const Type *from_type, bool never_changes, bool loose) {
  const char *name = new_name();
  if (!is_counted(t)) {
    EMIT("%s %s = %s;\n", c_type(t), name, place);
    done_with(from, from_type);
    return (Value){name, PLAIN};
  }
  bool borrow = (from.owner == STABLE && never_changes) || (loose && from.owner != HELD);
  EMIT("%s %s = %s;\n", c_type(t), name, borrow ? place : share(place, t));
  if (borrow) return (Value){name, from.owner == STABLE && never_changes ? STABLE : LOOSE};
  done_with(from, from_type);
  return hold(name, t);
}

static Value read_field(Node *n, bool loose) {
  Value object = look(n->a);
  const Class *c = n->a->type->class;
  bool is_var = false;
  for (int i = 0; i < c->field_count; i++)
    if (!strcmp(c->fields[i]->name, n->name)) is_var = c->fields[i]->is_var;
  return read_part(field_place(object.c, c, n->name), n->type, object, n->a->type, !is_var, loose);
}

static Value map_get(Value map, Type *map_type, Node *key_node, const Type *result) {
  Value key = value(key_node);
  const char *place = new_name(), *name = new_name();
  Type *item = map_type->item;
  EMIT("%s *%s = an_map_get(%s, %s);\n", c_type(item), place, map.c, key_of(key.c, key_node->type));
  const char *found = is_counted(item) ? share(text_format("*%s", place), item) : convert(text_format("*%s", place), item, result);
  EMIT("%s %s = %s ? %s : %s;\n", c_type(result), name, place, found, null_of(result));
  done_with(key, key_node->type);
  done_with(map, map_type);
  return hold(name, result);
}

static Value read_index(Node *n, bool loose) {
  bool simple = is_simple(n->b);
  Value from = simple ? look(n->a) : value(n->a);
  if (n->a->type->kind == TY_MAP) return map_get(from, n->a->type, n->b, n->type);
  Value i = value(n->b);
  EMIT("an_check_position(%s, %s, %d);\n", from.c, i.c, line_of(n->loc.pos));
  return read_part(text_format("((%s *)%s->data)[%s]", c_type(n->type), from.c, i.c), n->type, from, n->a->type, true, loose);
}

static Value read_name(Node *n, bool loose) {
  const Var *var = n->var;
  const char *c = var_name(var);
  bool changes = var->kind == VAR_VAR && var->owner == current;
  if (var->type->kind == TY_OPTIONAL && n->type->kind != TY_OPTIONAL) c = inside(c, var->type);
  if (!is_counted(n->type)) {
    if (!changes) return (Value){c, PLAIN};
    // Copied, because the variable could change before the copy is used.
    const char *name = new_name();
    EMIT("%s %s = %s;\n", c_type(n->type), name, c);
    return (Value){name, PLAIN};
  }
  if (!changes) return (Value){c, STABLE};
  if (loose) return (Value){c, LOOSE};
  const char *name = new_name();
  EMIT("%s %s = %s;\n", c_type(n->type), name, share(c, n->type));
  return hold(name, n->type);
}

// Like `value`, but the result may be LOOSE. Only for use right away.
static Value look(Node *n) {
  if (n->kind == N_NAME) return read_name(n, true);
  if (n->kind == N_FIELD) return read_field(n, true);
  if (n->kind == N_INDEX) return read_index(n, true);
  return value(n);
}

// ---------- Calls ----------

static void expect(Node *arg, int line) {
  if (!is_comparison(arg)) {
    Value v = value(arg);
    EMIT("an_expect(%s, %d);\n", v.c, line);
    return;
  }
  Value a = value(arg->a), b = value(arg->b);
  const char *name = new_name();
  comparison(arg, name, a, b);
  EMIT("if (!%s) {\n", name);
  int start = held_count;
  // The texts own nothing of a and b, which are released after this block.
  Value left = to_text((Value){a.c, STABLE}, arg->a->type), right = to_text((Value){b.c, STABLE}, arg->b->type);
  EMIT("an_expect_failed(%d, \"%s\", %s, %s);\n", line, c_operator(arg->op), left.c, right.c);
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
  done_with(b, arg->b->type);
  done_with(a, arg->a->type);
}

static Value default_of(const Default *d) {
  const char *name = new_name();
  EMIT("%s %s = d%d();\n", c_type(d->type), name, d->id);
  return hold(name, d->type);
}

// Works out the inputs, in the order they are written.
static Value *inputs_of(Node *n, const Fn *fn) {
  Value *inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
  for (int i = 0; i < n->arg_count; i++) inputs[n->args[i].input] = value(n->args[i].value);
  for (int i = 0; i < fn->input_count; i++)
    if (!inputs[i].c) inputs[i] = default_of(fn->inputs[i].fallback);
  return inputs;
}

// Releases what a call used, checks for failure, and gives its result.
static Value after_call(Node *n, const char *name, const Type *result, Value *inputs, const Fn *fn, Value self, const Type *self_type) {
  for (int i = fn ? fn->input_count - 1 : -1; i >= 0; i--) done_with(inputs[i], fn->inputs[i].type);
  done_with(self, self_type);
  if (n->fails) check_failure();
  return result->kind == TY_NOTHING ? (Value){"", PLAIN} : hold(name, result);
}

static Value call_fn(Node *n, const char *function, const Fn *fn, Value self, const Type *self_type) {
  Value *inputs = inputs_of(n, fn);
  const char *name = new_name();
  if (fn->result->kind != TY_NOTHING) EMIT("%s %s = ", c_type(fn->result), name);
  EMIT("%s(%s", function, self.c ? self.c : "");
  for (int i = 0; i < fn->input_count; i++) EMIT("%s%s", i || self.c ? ", " : "", inputs[i].c);
  EMIT(");\n");
  return after_call(n, name, fn->result, inputs, fn, self, self_type);
}

// The C name of a function of a class. When a child replaces it, or it belongs to an
// interface, the class of the object decides which one runs.
static const char *method_name(Class *c, Fn *fn) {
  bool replaced = c->is_interface;
  for (int i = 0; !replaced && i < program->class_count; i++) {
    const Class *child = program->classes[i];
    replaced = child->parent && is_same_class(child, c) && find_method(child, fn->name) != fn;
  }
  if (!replaced) return fn_name(fn);
  int i = 0;
  while (i < dispatch_count && (dispatches[i].class != c || dispatches[i].fn != fn)) i++;
  if (i == dispatch_count) LIST_ADD(dispatches, dispatch_count, dispatch_cap, ((Dispatch){c, fn}));
  return text_format("p%d", i);
}

static const char *function_cast(const Type *t) {
  Buf b = {0};
  buf_format(&b, "(%s (*)(an_head *", c_type(t->result));
  for (int i = 0; i < t->input_count; i++) buf_format(&b, ", %s", c_type(t->inputs[i]));
  buf_text(&b, "))");
  return b.data;
}

static Value call_value(Node *n) {
  const Type *t = n->a->type;
  Value f = value(n->a), *inputs = mem(sizeof *inputs * (size_t)(n->arg_count + 1));
  for (int i = 0; i < n->arg_count; i++) inputs[i] = value(n->args[i].value);
  const char *name = new_name();
  if (t->result->kind != TY_NOTHING) EMIT("%s %s = ", c_type(t->result), name);
  EMIT("(%s((an_fn *)%s)->code)(%s", function_cast(t), f.c, f.c);
  for (int i = 0; i < n->arg_count; i++) EMIT(", %s", inputs[i].c);
  EMIT(");\n");
  for (int i = n->arg_count - 1; i >= 0; i--) done_with(inputs[i], t->inputs[i]);
  return after_call(n, name, t->result, NULL, NULL, f, t);
}

static Value page_part(Node *n) {
  static const char *const names[] = {"title", "heading", "text", "link", "raw", "go_to"};
  Value a = value(n->args[0].value), b = {"", PLAIN};
  if (n->builtin == B_LINK) b = value(n->args[1].value);
  EMIT("an_web_%s(%s", names[n->builtin - B_TITLE], a.c);
  if (n->builtin == B_LINK) EMIT(", %s", b.c);
  if (n->builtin == B_GO_TO) EMIT(", %d", line_of(n->loc.pos));
  EMIT(");\n");
  done_with(b, &type_string);
  done_with(a, &type_string);
  return (Value){"", PLAIN};
}

static Value call_builtin(Node *n) {
  int line = line_of(n->loc.pos);
  Node *first = n->args[0].value;
  if (n->builtin >= B_TITLE) return page_part(n);
  const char *name = new_name();
  switch (n->builtin) {
    case B_PRINT: {
      Value v = to_text(value(first), first->type);
      EMIT("an_print(%s);\n", v.c);
      done_with(v, &type_string);
      return (Value){"", PLAIN};
    }
    case B_EXPECT: expect(first, line); return (Value){"", PLAIN};
    case B_DIV: {
      Value a = value(first), b = value(n->args[1].value);
      EMIT("int64_t %s = an_div(%s, %s, %d);\n", name, a.c, b.c, line);
      return (Value){name, PLAIN};
    }
    default: {
      Value v = value(first);
      if (first->type == n->type) return v;
      EMIT("%s %s = an_%s_to_%s(%s, %d);\n", c_type(n->type), name, short_type(first->type), short_type(n->type), v.c, line);
      return (Value){name, PLAIN};
    }
  }
}

// The plain pieces of text around `count` values, as a C array. There is one more piece.
static const char *pieces_of(const Node *n, int count) {
  const char **pieces = mem(sizeof *pieces * (size_t)(count + 1));
  for (int i = 0, k = 0; i < n->item_count; i++)
    if (n->items[i]->kind == N_TEXT) pieces[k] = n->items[i]->name; else k++;
  Buf b = {0};
  buf_text(&b, "(an_str *[]){");
  for (int i = 0; i <= count; i++) buf_format(&b, "%s%s", i ? ", " : "", constant_text(pieces[i] ? pieces[i] : "").c);
  buf_text(&b, "}");
  return b.data;
}

static int count_values(const Node *n) {
  int count = 0;
  for (int i = 0; i < n->item_count; i++) count += n->items[i]->kind != N_TEXT;
  return count;
}

static Value html(Node *n) {
  int count = count_values(n);
  if (!count) return constant_text(n->items[0]->name);
  Value *values = mem(sizeof *values * (size_t)count);
  for (int i = 0, k = 0; i < n->item_count; i++) {
    Node *item = n->items[i];
    if (item->kind == N_TEXT) continue;
    Value v = value(item);
    if (item->type->kind == TY_LIST) { // a list of html is put together
      const char *all = new_name();
      EMIT("an_str *%s = an_list_join(%s, %s);\n", all, v.c, constant_text("").c);
      done_with(v, item->type);
      v = hold(all, &type_html);
    } else {
      v = to_text(v, item->type);
    }
    values[k++] = v;
  }
  const char *name = new_name(), *pieces = pieces_of(n, count);
  EMIT("an_str *%s = an_html(%d, %s, \"%s\", (an_str *[]){", name, count, pieces, n->name);
  for (int i = 0; i < count; i++) EMIT("%s%s", i ? ", " : "", values[i].c);
  EMIT("});\n");
  for (int i = count - 1; i >= 0; i--) done_with(values[i], &type_html);
  return hold(name, &type_html);
}

// ---------- Database ----------

static void put_db_value(Buf *b, const char *c, Type *t) {
  buf_format(b, "%san_sql_value(%s, (%s[]){%s})", b->len ? ", " : "", type_ref(t), c_type(t), c);
}

static Value insert(Node *n) {
  const Class *c = n->declared->class;
  Value *values = mem(sizeof *values * (size_t)c->field_count);
  for (int i = 0; i < n->arg_count; i++) values[n->args[i].input] = value(n->args[i].value);
  Buf places = {0}, list = {0};
  int count = 0;
  for (int i = 0; i < c->field_count; i++) {
    if (!values[i].c && c->fields[i]->fallback && i != n->table->auto_field) values[i] = default_of(c->fields[i]->fallback);
    if (!values[i].c) continue; // the database fills it in: a new number, or null
    buf_format(&places, "%s%d", count++ ? ", " : "", i);
    put_db_value(&list, values[i].c, c->fields[i]->type);
  }
  const char *name = new_name();
  EMIT("an_head *%s = an_data_insert(%s, &table%d, %d, ", name, type_ref(n->declared), n->table->id, count);
  if (count) EMIT("(int[]){%s}, (an_db_value[]){%s}", places.data, list.data);
  else EMIT("NULL, NULL");
  EMIT(", %d);\n", line_of(n->loc.pos));
  for (int i = c->field_count - 1; i >= 0; i--)
    if (values[i].c) done_with(values[i], c->fields[i]->type);
  check_failure();
  return hold(name, n->type);
}

static Value call_db(Node *n) {
  if (n->op == DB_INSERT) return insert(n);
  Node *sql = n->args[0].value;
  int count = count_values(sql);
  Value *values = mem(sizeof *values * (size_t)(count + 1));
  Type **types = mem(sizeof *types * (size_t)(count + 1));
  for (int i = 0, k = 0; i < sql->item_count; i++)
    if (sql->items[i]->kind != N_TEXT) types[k] = sql->items[i]->type, values[k++] = value(sql->items[i]);
  Buf list = {0};
  for (int i = 0; i < count; i++) put_db_value(&list, values[i].c, types[i]);
  const char *query = new_name(), *name = new_name(), *pieces = pieces_of(sql, count);
  EMIT("an_query %s = {%d, %s, ", query, count, pieces);
  if (count) EMIT("(an_db_value[]){%s}, 0};\n", list.data); else EMIT("NULL, 0};\n");
  int line = line_of(n->loc.pos);
  if (n->op == DB_RUN) EMIT("an_data_run(&%s, %d);\n", query, line);
  else if (n->op == DB_ALL) EMIT("an_list *%s = an_data_all(%s, &%s, %d);\n", name, type_ref(n->type), query, line);
  else EMIT("an_head *%s = an_data_one(%s, &%s, %d);\n", name, type_ref(n->declared), query, line);
  for (int i = count - 1; i >= 0; i--) done_with(values[i], types[i]);
  check_failure();
  return n->op == DB_RUN ? (Value){"", PLAIN} : hold(name, n->type);
}

static Value new_object(Node *n) {
  const Class *c = n->class;
  const char *name = new_name();
  Value *inputs = inputs_of(n, &c->make);
  // Fields that are private and have a value are not inputs.
  Value *fields = mem(sizeof *fields * (size_t)(c->field_count + 1));
  for (int i = 0, input = 0; i < c->field_count; i++)
    fields[i] = c->fields[i]->is_private && c->fields[i]->fallback ? default_of(c->fields[i]->fallback) : inputs[input++];
  EMIT("an_head *%s = an_new(%s, sizeof(c%d));\n", name, type_ref(c->type), c->id);
  for (int i = c->field_count - 1; i >= 0; i--) {
    const char *v = take(fields[i], c->fields[i]->type);
    EMIT("((c%d *)%s)->f_%s = %s;\n", c->fields[i]->class->id, name, c->fields[i]->name, v);
  }
  return hold(name, c->type);
}

static Value new_choice(Node *n) {
  const Enum *e = n->type->choices;
  type_ref(n->type);
  const char *type = choice_type(e, n->op), *name = new_name();
  if (!n->fn->input_count) return (Value){text_format("((an_head *)&%s_only)", type), PLAIN};
  Value *inputs = inputs_of(n, n->fn);
  EMIT("an_head *%s = an_new(%s, sizeof(%s));\n((an_enum *)%s)->choice = %d;\n", name, type_ref(n->type), type, name, n->op);
  for (int i = n->fn->input_count - 1; i >= 0; i--) {
    const char *v = take(inputs[i], n->fn->inputs[i].type);
    EMIT("((%s *)%s)->f_%s = %s;\n", type, name, n->fn->inputs[i].name, v);
  }
  return hold(name, n->type);
}

static Value new_function(Node *n) {
  const Fn *fn = n->fn;
  const char *name = new_name();
  EMIT("an_head *%s = an_new(&k%d, sizeof(l%d_data));\n((an_fn *)%s)->code = l%d;\n", name, fn->id, fn->id, name, fn->id);
  for (int i = 0; i < fn->capture_count; i++) {
    const char *v = var_name(fn->captures[i]);
    EMIT("((l%d_data *)%s)->%s = %s;\n", fn->id, name, v, is_counted(fn->captures[i]->type) ? share(v, fn->captures[i]->type) : v);
  }
  return hold(name, n->type);
}

static Value new_list(Node *n) {
  Value *items = mem(sizeof *items * (size_t)(n->item_count + 1));
  const char **taken = mem(sizeof *taken * (size_t)(n->item_count + 1)), *name = new_name();
  Type *item = n->type->item;
  for (int i = 0; i < n->item_count; i++) items[i] = value(n->items[i]);
  for (int i = n->item_count - 1; i >= 0; i--) taken[i] = take(items[i], item);
  if (n->item_count) {
    EMIT("an_list *%s = an_list_of(%s, %d, (%s[]){", name, type_ref(n->type), n->item_count, c_type(item));
    for (int i = 0; i < n->item_count; i++) EMIT("%s%s", i ? ", " : "", taken[i]);
    EMIT("});\n");
  } else {
    EMIT("an_list *%s = an_new_list(%s, 0);\n", name, type_ref(n->type));
  }
  return hold(name, n->type);
}

static Value new_map(Node *n) {
  const char *name = new_name();
  Type *item = n->type->item;
  EMIT("an_map *%s = an_new_map(%s);\n", name, type_ref(n->type));
  Value map = hold(name, n->type);
  for (int i = 0; i < n->item_count; i += 2) {
    Value key = value(n->items[i]), v = value(n->items[i + 1]);
    const char *taken = take(v, item), *k = take(key, n->type->key);
    EMIT("an_map_set(&%s, %s, (%s[]){%s});\n", name, key_of(k, n->type->key), c_type(item), taken);
  }
  return map;
}

// ---------- Functions of text, lists and maps ----------

// map, filter and sort by a function: a loop that calls it for each item.
static Value each_item(Node *n) {
  Node *arg = n->args[0].value;
  Type *list_type = n->a->type, *item = list_type->item;
  const Type *f = arg->type;
  Value list = value(n->a), function = value(arg);
  Type *new_type = n->method == M_FILTER ? list_type : list_of(f->result);
  const char *name = new_name(), *x = new_name(), *y = new_name();
  int i = next_id++;
  EMIT("an_list *%s = an_new_list(%s, %s->len);\n", name, type_ref(new_type), list.c);
  Value made = hold(name, new_type);
  EMIT("for (int64_t i%d = 0; i%d < %s->len; i%d++) {\n%s %s = ((%s *)%s->data)[i%d];\n", i, i, list.c, i, c_type(item), x, c_type(item), list.c, i);
  EMIT("%s %s = (%s((an_fn *)%s)->code)(%s, %s);\n", c_type(f->result), y, function_cast(f), function.c, function.c, x);
  if (n->method == M_FILTER) EMIT("if (%s) ((%s *)%s->data)[%s->len++] = %s;\n}\n", y, c_type(item), name, name, is_counted(item) ? share(x, item) : x);
  else EMIT("((%s *)%s->data)[%s->len++] = %s;\n}\n", c_type(f->result), name, name, y);
  if (n->method == M_SORT) {
    const char *sorted = new_name();
    EMIT("an_list *%s = an_list_sort(%s, %s);\n", sorted, list.c, name);
    done_with(made, new_type);
    made = hold(sorted, list_type);
  }
  done_with(function, f);
  done_with(list, list_type);
  return made;
}

// list.add(...) and others that change what they are called on.
static Value change(Node *n) {
  Type *t = n->a->type;
  Place *p = find_place(n->a);
  Node *first = n->args[0].value;
  Value a = value(first);
  if (n->method == M_ADD) {
    const char *item = take(a, first->type), *place = use_place(p);
    EMIT("an_list_add(&%s, (%s[]){%s});\n", place, c_type(t->item), item);
  } else if (n->method == M_LIST_REMOVE) {
    const char *place = use_place(p);
    EMIT("an_list_remove(&%s, %s, %d);\n", place, a.c, line_of(n->loc.pos));
  } else if (n->method == M_MAP_REMOVE) {
    const char *place = use_place(p);
    EMIT("an_map_remove(&%s, %s);\n", place, key_of(a.c, first->type));
    done_with(a, first->type);
  } else {
    Value b = value(n->args[1].value);
    const char *item = take(b, t->item), *key = take(a, t->key), *place = use_place(p);
    EMIT("an_map_set(&%s, %s, (%s[]){%s});\n", place, key_of(key, t->key), c_type(t->item), item);
  }
  end_place(p);
  return (Value){"", PLAIN};
}

static Value builtin_method(Node *n) {
  int line = line_of(n->loc.pos);
  if (n->method == M_ADD || n->method == M_LIST_REMOVE || n->method == M_SET || n->method == M_MAP_REMOVE) return change(n);
  if (n->method == M_EACH || n->method == M_FILTER || (n->method == M_SORT && n->arg_count)) return each_item(n);
  if (n->method == M_PARSE) {
    Value v = value(n->args[0].value);
    const char *name = new_name();
    EMIT("%s %s = an_parse_%s(%s, %d);\n", c_type(n->type), name, short_type(n->type), v.c, line);
    done_with(v, &type_string);
    check_failure();
    return (Value){name, PLAIN};
  }
  bool simple = true;
  for (int i = 0; i < n->arg_count; i++) simple = simple && is_simple(n->args[i].value);
  Type *t = n->a->type;
  Value self = simple ? look(n->a) : value(n->a);
  if (n->method == M_MAP_GET) return map_get(self, t, n->args[0].value, n->type);
  Value args[2] = {{"", PLAIN}, {"", PLAIN}};
  for (int i = 0; i < n->arg_count; i++) args[i] = value(n->args[i].value);
  const char *a = args[0].c, *s = self.c, *c;
  switch (n->method) {
    case M_TEXT_LENGTH: c = text_format("an_text_length(%s)", s); break;
    case M_TRIM: c = text_format("an_trim(%s)", s); break;
    case M_TEXT_CONTAINS: c = text_format("an_contains(%s, %s)", s, a); break;
    case M_SPLIT: c = text_format("an_split(%s, %s, %s)", type_ref(n->type), s, a); break;
    case M_REPLACE: c = text_format("an_replace(%s, %s, %s)", s, a, args[1].c); break;
    case M_UPPER: case M_LOWER: c = text_format("an_change_case(%s, %s)", s, n->method == M_UPPER ? "true" : "false"); break;
    case M_STARTS_WITH: c = text_format("an_starts_with(%s, %s)", s, a); break;
    case M_ENDS_WITH: c = text_format("an_ends_with(%s, %s)", s, a); break;
    case M_LIST_LENGTH: case M_MAP_LENGTH: c = text_format("%s->len", s); break;
    case M_LIST_GET: {
      const char *place = text_format("((%s *)%s->data)[%s]", c_type(t->item), s, a);
      c = text_format("%s >= 0 && %s < %s->len ? %s : %s", a, a, s, is_counted(t->item) ? share(place, t->item) : convert(place, t->item, n->type), null_of(n->type));
      break;
    }
    case M_LIST_CONTAINS: c = text_format("an_list_contains(%s, (%s[]){%s})", s, c_type(t->item), a); break;
    case M_SORT: c = text_format("an_list_sort(%s, %s)", s, s); break;
    case M_JOIN: c = text_format("an_list_join(%s, %s)", s, a); break;
    case M_HAS: c = text_format("an_find_key(%s, %s) >= 0", s, key_of(a, t->key)); break;
    default: c = text_format("an_map_keys(%s, %s)", type_ref(n->type), s); break;
  }
  const char *name = new_name();
  EMIT("%s %s = %s;\n", c_type(n->type), name, c);
  for (int i = n->arg_count - 1; i >= 0; i--) done_with(args[i], n->args[i].value->type);
  done_with(self, t);
  return hold(name, n->type);
}

static Value value(Node *n) {
  const char *name;
  switch (n->kind) {
    case N_INT: case N_FLOAT: return (Value){number(n), PLAIN};
    case N_BOOL: return (Value){n->flag ? "true" : "false", PLAIN};
    case N_NULL: return (Value){"NULL", PLAIN};
    case N_TEXT: return constant_text(n->name);
    case N_STRING: return text(n);
    case N_TEMP: return (Value){n->name, is_counted(n->type) ? STABLE : PLAIN};
    case N_NAME: return read_name(n, false);
    case N_FIELD: return n->method ? builtin_method(n) : read_field(n, false);
    case N_INDEX: return read_index(n, false);
    case N_HTML: return html(n);
    case N_DB: return call_db(n);
    case N_LIST: return new_list(n);
    case N_MAP: return new_map(n);
    case N_CALL: return n->builtin ? call_builtin(n) : call_fn(n, fn_name(n->fn), n->fn, (Value){NULL, PLAIN}, &type_nothing);
    case N_CALL_VALUE: return call_value(n);
    case N_NEW: return new_object(n);
    case N_CHOICE: return new_choice(n);
    case N_LAMBDA: return new_function(n);
    case N_FN_VALUE: return (Value){text_format("((an_head *)&g_%s)", n->fn->name), PLAIN};
    case N_SUPER: return call_fn(n, fn_name(n->fn), n->fn, (Value){var_name(n->var), STABLE}, n->var->type);
    case N_METHOD: {
      if (!n->fn) return builtin_method(n);
      Value self = value(n->a);
      return call_fn(n, method_name(n->class, n->fn), n->fn, self, n->a->type);
    }
    case N_CONVERT: {
      if (is_null(n)) return (Value){null_of(n->type), PLAIN};
      Value v = value(n->a);
      return (Value){convert(v.c, n->a->type, n->type), v.owner};
    }
    case N_DEFAULT: return default_value(n);
    case N_SAFE: return safe_value(n);
    case N_TRY: return value(n->a);
    case N_CATCH: return catch_value(n);
    case N_MATCH:
      name = new_name();
      EMIT("%s %s;\n", c_type(n->type), name);
      match(n, name);
      return hold(name, n->type);
    case N_NOT: {
      Value v = value(n->a);
      name = new_name();
      EMIT("bool %s = !%s;\n", name, v.c);
      return (Value){name, PLAIN};
    }
    case N_NEGATE: {
      if (n->type->kind == TY_INT && n->a->kind == N_INT && !strcmp(n->a->name, "9223372036854775808")) return (Value){"INT64_MIN", PLAIN};
      Value v = value(n->a);
      name = new_name();
      if (n->type->kind == TY_FLOAT) EMIT("double %s = -%s;\n", name, v.c);
      else EMIT("%s %s = an_sub_%s(0, %s, %d);\n", c_type(n->type), name, short_type(n->type), v.c, line_of(n->loc.pos));
      return (Value){name, PLAIN};
    }
    case N_BINARY: return binary(n);
    default: return if_value(n);
  }
}

// ---------- Statements ----------

static void for_each(Node *n) {
  Loop outer = loop;
  int id = next_id++;
  Type *t = n->a->type;
  EMIT("{\n");
  // The loop has its own count of the list, so it does not see later changes to it.
  Value v = value(n->a);
  loop = (Loop){true, id, held_count};
  if (t->kind == TY_LIST) {
    Var *item = n->var2 ? n->var2 : n->var;
    EMIT("for (int64_t i%d = 0; i%d < %s->len; i%d++) {\n", id, id, v.c, id);
    EMIT("%s %s = ((%s *)%s->data)[i%d];\n", c_type(item->type), var_name(item), c_type(t->item), v.c, id);
    if (n->var2) EMIT("int64_t %s = i%d;\n", var_name(n->var), id);
  } else {
    EMIT("for (int64_t i%d = 0; i%d < %s->used; i%d++) {\nif (!%s->hashes[i%d]) continue;\n", id, id, v.c, id, v.c, id);
    EMIT("%s %s = %s->keys[i%d].%s;\n", c_type(t->key), var_name(n->var), v.c, id, t->key->kind == TY_STRING ? "s" : t->key->kind == TY_ENUM ? "h" : "i");
    EMIT("%s %s = ((%s *)%s->values)[i%d];\n", c_type(t->item), var_name(n->var2), c_type(t->item), v.c, id);
  }
  block(n->c);
  EMIT("next%d:;\n}\n", id);
  done_with(v, t);
  EMIT("}\n");
  loop = outer;
}

static void statement(Node *n) {
  switch (n->kind) {
    case N_LET: {
      const char *c = take(value(n->a), n->a->type);
      declare(n->var, c);
      break;
    }
    case N_SET: set(n); break;
    case N_EXPR:
      if (n->a->kind == N_IF) {
        Value condition = value(n->a->a);
        EMIT("if (%s) ", condition.c);
        block(n->a->b);
        if (n->a->c) {
          EMIT("else ");
          block(n->a->c);
        }
      } else if (n->a->kind == N_MATCH) {
        match(n->a, NULL);
      } else {
        done_with(value(n->a), n->a->type);
      }
      break;
    case N_WHILE: {
      Loop outer = loop;
      loop = (Loop){false, 0, held_count};
      EMIT("for (;;) {\n");
      Value condition = value(n->a);
      EMIT("if (!%s) break;\n", condition.c);
      block(n->b);
      EMIT("}\n");
      loop = outer;
      break;
    }
    case N_FOR: {
      if (n->op != FOR_RANGE) {
        for_each(n);
        break;
      }
      Loop outer = loop;
      int id = next_id++;
      loop = (Loop){true, id, held_count};
      EMIT("{\n");
      Value from = value(n->a), to = value(n->b);
      EMIT("int64_t end%d = %s;\n", id, to.c);
      EMIT("int64_t i%d = %s;\n", id, from.c);
      EMIT("if (i%d <= end%d) for (;; i%d++) {\n", id, id, id);
      EMIT("int64_t %s = i%d;\n(void)%s;\n", var_name(n->var), id, var_name(n->var));
      block(n->c);
      // Stops before going past the end, so the count can never overflow.
      EMIT("next%d:;\nif (i%d == end%d) break;\n}\n}\n", id, id, id);
      loop = outer;
      break;
    }
    case N_BREAK:
      release_down_to(loop.held_start);
      EMIT("break;\n");
      break;
    case N_CONTINUE:
      release_down_to(loop.held_start);
      if (loop.has_label) EMIT("goto next%d;\n", loop.id);
      else EMIT("continue;\n");
      break;
    case N_FAIL: {
      const char *message = take(value(n->a), &type_string);
      EMIT("an_fail(%s, %s, %d);\n", message, n->flag ? "true" : "false", line_of(n->loc.pos));
      leave_with_nothing();
      break;
    }
    case N_RETURN:
      if (n->a) {
        const char *c = take(value(n->a), n->a->type);
        release_down_to(0);
        EMIT("return %s;\n", c);
      } else {
        leave_with_nothing();
      }
      break;
    default: break;
  }
}

static void block(Node *n) {
  int start = held_count;
  EMIT("{\n");
  for (int i = 0; i < n->item_count; i++) statement(n->items[i]);
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
}

// ---------- Functions ----------

static void fn_start(const Fn *fn) {
  EMIT("static %s %s(", c_type(fn->result), fn_name(fn));
  bool first = !fn->class && !fn->is_short;
  if (!first) EMIT("an_head *%s", fn->is_short ? "self" : var_name(fn->this_var));
  for (int i = 0; i < fn->input_count; i++) EMIT("%s%s %s", i || !first ? ", " : "", c_type(fn->inputs[i].type), var_name(fn->inputs[i].var));
  EMIT("%s)", fn->input_count || !first ? "" : "void");
}

static void start_code(const Fn *fn, const Type *result) {
  current = fn;
  result_type = result;
  held_count = 0;
  catcher = NULL;
}

static void function(const Fn *fn) {
  start_code(fn, fn->result);
  EMIT("\n");
  fn_start(fn);
  EMIT(" {\n");
  for (int i = 0; i < fn->capture_count; i++) {
    const Var *var = fn->captures[i];
    EMIT("%s %s = ((l%d_data *)self)->%s;\n", c_type(var->type), var_name(var), fn->id, var_name(var));
  }
  block(fn->body);
  if (fn->result->kind != TY_NOTHING) EMIT("__builtin_unreachable();\n");
  EMIT("}\n");
}

// Reads the inputs of one visit, runs the code of the api or page, and sends the answer.
static void visit(const Route *r, int id) {
  Fn *fn = r->fn;
  if (fn->input_count) {
    EMIT("\nstatic const an_web_input visit%d_inputs[] = {", id);
    for (int i = 0; i < fn->input_count; i++) EMIT("\n  {\"%s\", %s},", fn->inputs[i].name, type_ref(fn->inputs[i].type));
    EMIT("\n};\n");
  }
  start_code(NULL, &type_nothing);
  EMIT("\nstatic void visit%d(an_web_call *call) {\n(void)call;\n", id);
  for (int i = 0; i < fn->input_count; i++) {
    const Input *input = &fn->inputs[i];
    const char *name = var_name(input->var), *end = !is_counted(input->type) ? "" : is_text(input->type) ? " AN_TEXT_NAME" : " AN_NAME";
    EMIT("%s %s%s = {0};\n", c_type(input->type), name, end);
    bool may_miss = input->fallback || input->type->kind == TY_OPTIONAL;
    if (may_miss) EMIT("if (an_web_has(call, %d)) {\n", i);
    EMIT("if (!an_web_read(call, %d, &%s)) return;\n", i, name);
    if (may_miss && input->fallback) EMIT("} else {\n%s = d%d();\n}\n", name, input->fallback->id);
    else if (may_miss) EMIT("}\n");
  }
  bool gives = fn->result->kind != TY_NOTHING;
  if (gives) EMIT("%s answer%s = ", c_type(fn->result), !is_counted(fn->result) ? "" : is_text(fn->result) ? " AN_TEXT_NAME" : " AN_NAME");
  EMIT("%s(", fn_name(fn));
  for (int i = 0; i < fn->input_count; i++) EMIT("%s%s", i ? ", " : "", var_name(fn->inputs[i].var));
  EMIT(");\n");
  if (fn->is_api) {
    EMIT("if (an_failure) return;\n");
    if (gives) EMIT("an_web_answer(call, %s, &answer);\n", type_ref(fn->result));
    else EMIT("an_web_answer(call, NULL, NULL);\n");
  }
  EMIT("}\n");
}

static void route_list(void) {
  EMIT("\nstatic const an_web_route routes[] = {");
  for (int i = 0; i < program->route_count; i++) {
    const Route *r = program->routes[i];
    EMIT("\n  {\"%s\", ", r->method);
    c_string(out, r->path);
    EMIT(", %s, %d, ", r->fn->is_page ? "true" : "false", r->fn->input_count);
    if (r->fn->input_count) EMIT("visit%d_inputs", i); else EMIT("NULL");
    EMIT(", visit%d},", i);
  }
  EMIT("\n};\n");
}

static void describe_table(const Table *t) {
  static const char *const types[] = {[TY_BOOL] = "AN_DB_BOOL", [TY_INT] = "AN_DB_INT", [TY_FLOAT] = "AN_DB_FLOAT", [TY_DECIMAL] = "AN_DB_DECIMAL", [TY_STRING] = "AN_DB_TEXT"};
  EMIT("static const an_db_table table%d = {\"%s\", %d, (const an_db_field[]){", t->id, t->name, t->field_count);
  for (int i = 0; i < t->field_count; i++) {
    const TableField *f = &t->fields[i];
    const Type *type = t->class->fields[i]->type;
    EMIT("\n  {.name = \"%s\", .type = %s", column_name(f->name), types[plain(type)->kind]);
    if (f->is_auto) EMIT(", .automatic = true");
    if (f->is_unique) EMIT(", .unique = true");
    if (type->kind == TY_OPTIONAL) EMIT(", .nullable = true");
    if (f->max) EMIT(", .max = %d", f->max);
    if (f->references) {
      const Table *other = NULL;
      for (int k = 0; k < program->table_count; k++)
        if (!strcmp(program->tables[k]->name, f->references)) other = program->tables[k];
      EMIT(", .references = \"%s\", .references_field = \"%s\"", f->references, column_name(other->fields[other->auto_field].name));
    }
    EMIT("},");
  }
  EMIT("\n}};\n");
}

static void start_program(bool is_test) {
  EMIT("\nint main(void) {\nan_start(");
  c_string(out, source.path);
  EMIT(");\n");
  if (program->uses_db) EMIT("an_data_start(%s, %d, %s);\n", program->table_count ? "tables" : "NULL", program->table_count, is_test ? "true" : "false");
}

// The function that an object of this class runs.
static void dispatch(int i) {
  Class *c = dispatches[i].class;
  const Fn *fn = dispatches[i].fn;
  EMIT("\nstatic %s p%d(an_head *self", c_type(fn->result), i);
  for (int k = 0; k < fn->input_count; k++) EMIT(", %s a%d", c_type(fn->inputs[k].type), k);
  EMIT(") {\nswitch (self->type->id) {\n");
  for (int k = 0; k < program->class_count; k++) {
    const Class *child = program->classes[k];
    if (child->is_interface || !is_same_class(child, c)) continue;
    EMIT("case %d: %s%s(self", child->id, fn->result->kind == TY_NOTHING ? "" : "return ", fn_name(find_method(child, fn->name)));
    for (int j = 0; j < fn->input_count; j++) EMIT(", a%d", j);
    EMIT(");%s\n", fn->result->kind == TY_NOTHING ? " return;" : "");
  }
  EMIT("}\n__builtin_unreachable();\n}\n");
}

// ---------- Types ----------

// Classes that are connected by `extends` or `implements` belong to one family. A name of one
// class may hold an object of another in the same family.
static Class *family(Class *c) {
  while (c->family) c = c->family;
  return c;
}

static void join_families(Class *a, Class *b) {
  a = family(a);
  b = family(b);
  if (a != b) a->family = b;
}

static bool is_same_kind_of(const Type *a, const Type *b) {
  a = plain(a);
  b = plain(b);
  if (a == b) return true;
  if (a->kind != b->kind) return false;
  if (a->kind == TY_CLASS) return family(a->class) == family(b->class);
  if (a->kind == TY_LIST || a->kind == TY_MAP) return is_same_kind_of(a->item, b->item);
  return a->kind == TY_FN;
}

static int walk_number;

// Can something inside a value of type `t` be a value of type `target`?
static bool leads_to(const Type *t, const Type *target) {
  static int functions_walk;
  t = plain(t);
#define LOOK(part) do { if (is_counted(part) && (is_same_kind_of(part, target) || leads_to(part, target))) return true; } while (0)
  switch (t->kind) {
    case TY_LIST: case TY_MAP: LOOK(t->item); return false;
    case TY_CLASS: {
      Class *all = family(t->class);
      if (all->walk == walk_number) return false;
      all->walk = walk_number;
      for (Class *c = all->members; c; c = c->next_member)
        for (int i = 0; i < c->field_count; i++) LOOK(c->fields[i]->type);
      return false;
    }
    case TY_ENUM:
      if (t->choices->walk == walk_number) return false;
      t->choices->walk = walk_number;
      for (int i = 0; i < t->choices->choice_count; i++)
        for (int k = 0; k < t->choices->choices[i].make.input_count; k++) LOOK(t->choices->choices[i].make.inputs[k].type);
      return false;
    case TY_FN: // it can remember anything that any short function remembers
      if (functions_walk == walk_number) return false;
      functions_walk = walk_number;
      for (int i = 0; i < program->lambda_count; i++)
        for (int k = 0; k < program->lambdas[i]->capture_count; k++) LOOK(program->lambdas[i]->captures[k]->type);
      return false;
    default: return false;
  }
}

static bool loops(const Type *t) {
  walk_number++;
  return leads_to(t, t);
}

static void field_list(const char *name, const char *owner, const Class *c, const Input *inputs, int count) {
  if (!count) return;
  Buf b = {0};
  buf_format(&b, "static const an_field %s[] = {", name);
  for (int i = 0; i < count; i++) {
    const char *field = c ? c->fields[i]->name : inputs[i].name;
    const char *in = c ? text_format("c%d", c->fields[i]->class->id) : owner;
    buf_format(&b, "\n  {\"%s\", %s, offsetof(%s, f_%s)%s},", field, type_ref(c ? c->fields[i]->type : inputs[i].type), in, field, c && c->fields[i]->is_private ? ", true" : "");
  }
  buf_text(&b, "\n};\n");
  buf_add(&definitions, b.data, b.len);
}

// Writes what the runtime needs to know about a type.
static void describe_type(Type *t, Buf *structs) {
  static const char *const kinds[] = {[TY_BOOL] = "AN_BOOL", [TY_INT] = "AN_INT", [TY_FLOAT] = "AN_FLOAT", [TY_DECIMAL] = "AN_DECIMAL", [TY_STRING] = "AN_TEXT", [TY_HTML] = "AN_TEXT", [TY_LIST] = "AN_LIST", [TY_MAP] = "AN_MAP", [TY_CLASS] = "AN_OBJECT", [TY_ENUM] = "AN_ENUM", [TY_FN] = "AN_FN"};
  int id = t->id;
  Type *in = t->kind == TY_OPTIONAL ? t->item : t;
  Buf b = {0};
  buf_format(&b, "static const an_type ty%d = {.name = ", id);
  c_string(&b, in->name);
  buf_format(&b, ", .kind = %s, .maybe = %s, .size = sizeof(%s)", kinds[in->kind], t == in ? "false" : "true", c_type(t));
  if (is_counted(in) && loops(in)) buf_text(&b, ", .loops = true");
  if (in->key) buf_format(&b, ", .key = %s", type_ref(in->key));
  if (in->item) buf_format(&b, ", .item = %s", type_ref(in->item));
  if (in->kind == TY_CLASS) {
    const Class *c = in->class;
    field_list(text_format("ty%d_fields", id), NULL, c, NULL, c->field_count);
    buf_format(&b, ", .id = %d", c->id);
    if (c->field_count) buf_format(&b, ", .field_count = %d, .fields = ty%d_fields", c->field_count, id);
  }
  if (in->kind == TY_ENUM) {
    const Enum *e = in->choices;
    type_ref(in); // the names of the structs use its number
    Buf list = {0};
    buf_format(&list, "static const an_choice ty%d_choices[] = {", id);
    for (int i = 0; i < e->choice_count; i++) {
      const Fn *make = &e->choices[i].make;
      const char *type = choice_type(e, i);
      if (t == in) {
        buf_text(structs, "typedef struct {\n  an_enum head;\n");
        for (int k = 0; k < make->input_count; k++) buf_format(structs, "  %s f_%s;\n", c_type(make->inputs[k].type), make->inputs[k].name);
        buf_format(structs, "} %s;\n", type);
        if (!make->input_count) buf_format(structs, "static %s %s_only = {{{.count = -1, .type = &ty%d}, %d}};\n", type, type, id, i);
      }
      const char *fields = text_format("ty%d_fields%d", id, i);
      field_list(fields, type, NULL, make->inputs, make->input_count);
      buf_format(&list, "\n  {\"%s\", %d, %s},", e->choices[i].name, make->input_count, make->input_count ? fields : "NULL");
    }
    buf_text(&list, "\n};\n");
    buf_add(&definitions, list.data, list.len);
    buf_format(&b, ", .choices = ty%d_choices", id);
  }
  buf_text(&b, "};\n");
  buf_add(&definitions, b.data, b.len);
}

static void class_struct(Buf *b, Class *c) {
  if (c->is_interface || c->written) return;
  c->written = true;
  if (c->parent) class_struct(b, c->parent);
  if (c->parent) buf_format(b, "typedef struct {\n  c%d parent;\n", c->parent->id);
  else buf_text(b, "typedef struct {\n  an_head head;\n");
  for (int i = 0; i < c->field_count; i++)
    if (c->fields[i]->class == c) buf_format(b, "  %s f_%s;\n", c_type(c->fields[i]->type), c->fields[i]->name);
  buf_format(b, "} c%d;\n", c->id);
}

// What a short function remembers.
static void capture_struct(Buf *b, const Fn *fn) {
  static Type functions = {.kind = TY_FN};
  buf_text(b, "typedef struct {\n  an_fn head;\n");
  for (int i = 0; i < fn->capture_count; i++) buf_format(b, "  %s %s;\n", c_type(fn->captures[i]->type), var_name(fn->captures[i]));
  buf_format(b, "} l%d_data;\n", fn->id);
  if (fn->capture_count) {
    buf_format(b, "static const an_field k%d_fields[] = {", fn->id);
    for (int i = 0; i < fn->capture_count; i++) {
      const char *name = var_name(fn->captures[i]);
      buf_format(b, "\n  {\"%s\", %s, offsetof(l%d_data, %s)},", fn->captures[i]->name, type_ref(fn->captures[i]->type), fn->id, name);
    }
    buf_text(b, "\n};\n");
  }
  buf_format(b, "static const an_type k%d = {.name = \"fn\", .kind = AN_FN, .size = sizeof(void *), .loops = %s", fn->id, loops(&functions) ? "true" : "false");
  if (fn->capture_count) buf_format(b, ", .field_count = %d, .fields = k%d_fields", fn->capture_count, fn->id);
  buf_text(b, "};\n");
}

// Lets a normal function be used as a value.
static void function_value(const Fn *fn) {
  EMIT("\nstatic %s w_%s(an_head *self", c_type(fn->result), fn->name);
  for (int i = 0; i < fn->input_count; i++) EMIT(", %s a%d", c_type(fn->inputs[i].type), i);
  EMIT(") {\n(void)self;\n%sf_%s(", fn->result->kind == TY_NOTHING ? "" : "return ", fn->name);
  for (int i = 0; i < fn->input_count; i++) EMIT("%sa%d", i ? ", " : "", i);
  EMIT(");\n}\nstatic an_fn g_%s = {{.count = -1, .type = &an_plain_fn}, w_%s};\n", fn->name, fn->name);
}

static void number_classes(void) {
  Program *p = program;
  error_class.id = 1;
  error_class.family = NULL;
  error_class.members = &error_class;
  error_class.next_member = NULL;
  for (int i = 0; i < p->class_count; i++) {
    Class *c = p->classes[i];
    c->id = i + 2;
    if (c->parent) join_families(c, c->parent);
    for (int k = 0; k < c->interface_count; k++) join_families(c, c->interfaces[k]);
  }
  for (int i = 0; i < p->class_count; i++) {
    Class *c = p->classes[i], *head = family(c);
    c->next_member = head->members;
    head->members = c;
  }
}

void generate(Program *p, Mode mode, Buf *result) {
  Buf body = {0}, starts = {0}, structs = {0}, choices = {0}, tables = {0}, values = {0};
  Type *const basic[] = {&type_bool, &type_int, &type_float, &type_decimal, &type_string, &type_html};
  program = p;
  constants = definitions = (Buf){0};
  next_id = held_count = held_cap = used_count = used_cap = dispatch_count = dispatch_cap = 0;
  held = NULL;
  used_types = NULL;
  dispatches = NULL;
  for (size_t i = 0; i < sizeof basic / sizeof *basic; i++) basic[i]->id = 0;
  number_classes();
  for (int i = 0; i < p->lambda_count; i++) p->lambdas[i]->id = i;

  out = &starts;
  for (int i = 0; i < p->fn_count; i++) fn_start(p->fns[i]), EMIT(";\n");
  for (int i = 0; i < p->class_count; i++)
    for (int k = 0; k < p->classes[i]->method_count; k++)
      if (p->classes[i]->methods[k]->body) fn_start(p->classes[i]->methods[k]), EMIT(";\n");
  for (int i = 0; i < p->lambda_count; i++) fn_start(p->lambdas[i]), EMIT(";\n");
  for (int i = 0; i < p->route_count; i++) fn_start(p->routes[i]->fn), EMIT(";\n");
  for (int i = 0; i < p->default_count; i++) EMIT("static %s d%d(void);\n", c_type(p->defaults[i]->type), p->defaults[i]->id);
  out = &values;
  for (int i = 0; i < p->fn_count; i++)
    if (p->fns[i]->used_as_value) function_value(p->fns[i]);

  out = &body;
  for (int i = 0; i < p->fn_count; i++) function(p->fns[i]);
  for (int i = 0; i < p->class_count; i++)
    for (int k = 0; k < p->classes[i]->method_count; k++)
      if (p->classes[i]->methods[k]->body) function(p->classes[i]->methods[k]);
  for (int i = 0; i < p->lambda_count; i++) function(p->lambdas[i]);
  for (int i = 0; i < p->route_count; i++) function(p->routes[i]->fn), visit(p->routes[i], i);
  if (p->route_count) route_list();
  for (int i = 0; i < p->default_count; i++) {
    Default *d = p->defaults[i];
    start_code(NULL, d->type);
    EMIT("\nstatic %s d%d(void) {\n", c_type(d->type), d->id);
    const char *c = take(value(d->value), d->type);
    release_down_to(0);
    EMIT("return %s;\n}\n", c);
  }
  if (mode == MODE_TEST) {
    for (int i = 0; i < p->test_count; i++) {
      start_code(p->tests[i], &type_nothing);
      EMIT("\nstatic void test%d(void) ", i);
      block(p->tests[i]->body);
    }
    start_program(true);
    for (int i = 0; i < p->test_count; i++) {
      EMIT("an_run_test(");
      c_string(out, p->tests[i]->name);
      EMIT(", test%d);\n", i);
    }
    if (p->uses_db) EMIT("an_data_end();\n");
    EMIT("return an_finish_tests();\n}\n");
  } else {
    start_program(false);
    for (int i = 0; i < p->fn_count; i++)
      if (!strcmp(p->fns[i]->name, "main")) EMIT("f_main();\n");
    EMIT("an_end_main();\n");
    if (p->route_count) EMIT("an_web_serve(routes, %d);\n", p->route_count);
    if (p->uses_db) EMIT("an_data_end();\n");
    EMIT("return an_finish();\n}\n");
  }
  for (int i = 0; i < dispatch_count; i++) {
    const Fn *fn = dispatches[i].fn;
    buf_format(&starts, "static %s p%d(an_head *", c_type(fn->result), i);
    for (int k = 0; k < fn->input_count; k++) buf_format(&starts, ", %s", c_type(fn->inputs[k].type));
    buf_text(&starts, ");\n");
    dispatch(i);
  }

  out = &tables;
  for (int i = 0; i < p->table_count; i++) describe_table(p->tables[i]);
  if (p->table_count) {
    EMIT("static const an_db_table *const tables[] = {");
    for (int i = 0; i < p->table_count; i++) EMIT("%s&table%d", i ? ", " : "", i);
    EMIT("};\n");
  }
  out = &body;

  class_struct(&structs, &error_class);
  for (int i = 0; i < p->class_count; i++) class_struct(&structs, p->classes[i]);
  Buf captures = {0};
  for (int i = 0; i < p->lambda_count; i++) capture_struct(&captures, p->lambdas[i]);
  // Describing one type can lead to others, so the count grows on the way.
  for (int i = 0; i < used_count; i++) describe_type(used_types[i], &choices);

  for (int i = 0; i < used_count; i++) buf_format(result, "static const an_type ty%d;\n", i + 1);
  const Buf *const parts[] = {&constants, &structs, &choices, &captures, &definitions, &tables, &starts, &values, &body};
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++)
    if (parts[i]->len) buf_add(result, parts[i]->data, parts[i]->len);
  out = NULL;
}
