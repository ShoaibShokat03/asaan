// Checks names and types, and records what each part of the program means.
#include "asaan.h"
#include "html.h"
#include <string.h>

typedef enum { NOT_HANDLED, BY_TRY, BY_CATCH } Handler;

static Program *program;
static Fn *current; // NULL while checking a default value
static Class *current_class;
static Node *current_loop;
static Var **names;
static int name_count, name_cap, next_id;
static Handler handler; // what happens when the call being checked fails
static bool fail_seen;  // something inside the `try` or `catch` can fail
static Default *current_default; // the default value that is being checked
static Node *awaited; // the call that `await` was written for
static Node loop_header;         // stands for a loop while its first line is checked

Class error_class;
static Field error_message = {.name = "message", .type = &type_string, .class = &error_class};
static Field error_kind = {.name = "kind", .type = &type_string, .class = &error_class};
static Field *error_fields[] = {&error_message, &error_kind};

static const struct { const char *name; Builtin builtin; } builtins[] = {
  {"print", B_PRINT}, {"div", B_DIV}, {"int", B_TO_INT}, {"float", B_TO_FLOAT}, {"decimal", B_TO_DECIMAL}, {"expect", B_EXPECT},
};

static const struct {
  TypeKind on;
  const char *name;
  Method method;
  int least, most; // inputs. -1: used without ( )
  bool changes;
  const char *usage;
} methods[] = {
  {TY_STRING, "length", M_TEXT_LENGTH, -1, -1, false, "text.length"},
  {TY_STRING, "trim", M_TRIM, 0, 0, false, "text.trim()"},
  {TY_STRING, "contains", M_TEXT_CONTAINS, 1, 1, false, "text.contains(part)"},
  {TY_STRING, "split", M_SPLIT, 1, 1, false, "text.split(\",\")"},
  {TY_STRING, "replace", M_REPLACE, 2, 2, false, "text.replace(old, new)"},
  {TY_STRING, "upper", M_UPPER, 0, 0, false, "text.upper()"},
  {TY_STRING, "lower", M_LOWER, 0, 0, false, "text.lower()"},
  {TY_STRING, "startsWith", M_STARTS_WITH, 1, 1, false, "text.startsWith(part)"},
  {TY_STRING, "endsWith", M_ENDS_WITH, 1, 1, false, "text.endsWith(part)"},
  {TY_LIST, "length", M_LIST_LENGTH, -1, -1, false, "list.length"},
  {TY_LIST, "add", M_ADD, 1, 1, true, "list.add(item)"},
  {TY_LIST, "remove", M_LIST_REMOVE, 1, 1, true, "list.remove(position)"},
  {TY_LIST, "get", M_LIST_GET, 1, 1, false, "list.get(position)"},
  {TY_LIST, "map", M_EACH, 1, 1, false, "list.map((item) => item * 2)"},
  {TY_LIST, "filter", M_FILTER, 1, 1, false, "list.filter((item) => item > 2)"},
  {TY_LIST, "contains", M_LIST_CONTAINS, 1, 1, false, "list.contains(item)"},
  {TY_LIST, "sort", M_SORT, 0, 1, false, "list.sort(), or: list.sort((item) => item.name)"},
  {TY_LIST, "join", M_JOIN, 1, 1, false, "list.join(\", \")"},
  {TY_MAP, "length", M_MAP_LENGTH, -1, -1, false, "map.length"},
  {TY_MAP, "get", M_MAP_GET, 1, 1, false, "map.get(key)"},
  {TY_MAP, "set", M_SET, 2, 2, true, "map.set(key, value)"},
  {TY_MAP, "remove", M_MAP_REMOVE, 1, 1, true, "map.remove(key)"},
  {TY_MAP, "has", M_HAS, 1, 1, false, "map.has(key)"},
  {TY_MAP, "keys", M_KEYS, 0, 0, false, "map.keys()"},
};
#define METHOD_COUNT (int)(sizeof methods / sizeof *methods)

static const struct { const char *name; Builtin builtin; const char *usage; } page_parts[] = {
  {"title", B_TITLE, "title(\"My page\")"}, {"heading", B_HEADING, "heading(\"Notes\")"}, {"text", B_TEXT, "text(\"Hello\")"},
  {"link", B_LINK, "link(\"Home\", to: \"/\")"}, {"raw", B_RAW, "raw(html\"<hr>\")"}, {"goTo", B_GO_TO, "goTo(\"/\")"},
};
#define PAGE_PART_COUNT (int)(sizeof page_parts / sizeof *page_parts)

static Type *check_value(Node *n, Type *want);
static void check_block(Node *block);
static void check_statement(Node *n);

static bool is_number(const Type *t) { return t->kind == TY_INT || t->kind == TY_FLOAT || t->kind == TY_DECIMAL; }

// The type without `?`.
static Type *plain(Type *t) { return t && t->kind == TY_OPTIONAL ? t->item : t; }

static Node *new_node(NodeKind kind, Loc loc) {
  Node *n = mem(sizeof *n);
  n->kind = kind;
  n->loc = loc;
  return n;
}

static Builtin find_builtin(const char *name) {
  for (size_t i = 0; i < sizeof builtins / sizeof *builtins; i++)
    if (!strcmp(builtins[i].name, name)) return builtins[i].builtin;
  return B_NONE;
}

// All functions, classes and enums, by name.
typedef struct Global Global;
struct Global {
  const char *name;
  Loc loc;
  Fn *fn;
  Class *class;
  Enum *choices;
  Global *next;
};
#define TABLE_SIZE 16384
static Global *globals[TABLE_SIZE];
static Var *variables[TABLE_SIZE];

static Global *find_global(const char *name) {
  for (Global *g = globals[hash_text(name) % TABLE_SIZE]; g; g = g->next)
    if (!strcmp(g->name, name)) return g;
  return NULL;
}

static Fn *find_fn(const char *name) { Global *g = find_global(name); return g ? g->fn : NULL; }
static Class *find_class(const char *name) { Global *g = find_global(name); return g ? g->class : NULL; }
static Enum *find_enum(const char *name) { Global *g = find_global(name); return g ? g->choices : NULL; }

static Field *find_field(const Class *c, const char *name) {
  for (int i = 0; i < c->field_count; i++)
    if (!strcmp(c->fields[i]->name, name)) return c->fields[i];
  return NULL;
}

Fn *find_method(const Class *c, const char *name) {
  for (; c; c = c->parent)
    for (int i = 0; i < c->method_count; i++)
      if (!strcmp(c->methods[i]->name, name)) return c->methods[i];
  return NULL;
}

// Is this a name from code outside all functions, used inside a function?
static bool is_loose_name(const char *name) {
  Fn *start = find_fn("main");
  if (!start || !start->is_loose || start == current) return false;
  for (int i = 0; i < start->body->item_count; i++)
    if (start->body->items[i]->kind == N_LET && !strcmp(start->body->items[i]->name, name)) return true;
  return false;
}

#define LOOSE_HELP "It is made outside all functions. Give it to this function as an input."

static Var *find_var(const char *name) {
  for (Var *v = variables[hash_text(name) % TABLE_SIZE]; v; v = v->next)
    if (!strcmp(v->name, name)) return v;
  return NULL;
}

// Forgets the names that were made after there were `count`.
static void end_names(int count) {
  while (name_count > count) {
    Var *v = names[--name_count];
    variables[v->place] = v->next;
  }
}

// ---------- "Did you mean" ----------

static int distance(const char *a, const char *b) {
  int la = (int)strlen(a), lb = (int)strlen(b), row[32];
  if (la > 30 || lb > 30) return 99;
  for (int j = 0; j <= lb; j++) row[j] = j;
  for (int i = 1; i <= la; i++) {
    int corner = row[0];
    row[0] = i;
    for (int j = 1; j <= lb; j++) {
      int change = corner + (a[i - 1] != b[j - 1]), best = row[j] < row[j - 1] ? row[j] + 1 : row[j - 1] + 1;
      corner = row[j];
      row[j] = change < best ? change : best;
    }
  }
  return row[lb];
}

static void closer(const char *name, const char *candidate, const char **best, int *best_distance) {
  int d = distance(name, candidate);
  if (d < *best_distance) *best = candidate, *best_distance = d;
}

static const char *did_you_mean(const char *name, bool function) {
  const char *best = NULL;
  int limit = strlen(name) <= 3 ? 2 : 3;
  if (function) {
    for (size_t i = 0; i < sizeof builtins / sizeof *builtins; i++) closer(name, builtins[i].name, &best, &limit);
    for (int i = 0; i < program->fn_count; i++) closer(name, program->fns[i]->name, &best, &limit);
    for (int i = 0; i < program->class_count; i++) closer(name, program->classes[i]->name, &best, &limit);
  } else {
    for (int i = 0; i < name_count; i++) closer(name, names[i]->name, &best, &limit);
    for (int i = 0; i < program->enum_count; i++) closer(name, program->enums[i]->name, &best, &limit);
  }
  return best ? text_format("Did you mean `%s`?", best) : NULL;
}

// The same, for what comes after a `.`
static const char *did_you_mean_member(const char *name, const Type *t) {
  const char *best = NULL;
  int limit = strlen(name) <= 3 ? 2 : 3;
  for (int i = 0; i < METHOD_COUNT; i++)
    if (methods[i].on == t->kind) closer(name, methods[i].name, &best, &limit);
  for (const Class *c = t->kind == TY_CLASS ? t->class : NULL; c; c = c->parent) {
    for (int i = 0; i < c->field_count; i++) closer(name, c->fields[i]->name, &best, &limit);
    for (int i = 0; i < c->method_count; i++) closer(name, c->methods[i]->name, &best, &limit);
  }
  return best ? text_format("Did you mean `%s`?", best) : NULL;
}

// ---------- Names ----------

static Var *declare(const char *name, Loc loc, Type *type, VarKind kind) {
  Var *old = find_var(name);
  if (old) error_at(loc, kind == VAR_LET || kind == VAR_VAR ? text_format("Choose another name. To change a `var`, write: %s = ...", name) : "Choose another name.",
                    "`%s` already exists. It was made on line %d", name, line_of(old->loc.pos));
  else if (find_builtin(name) || find_fn(name)) error_at(loc, "Choose another name.", "`%s` is already the name of a function", name);
  else if (find_class(name) || find_enum(name)) error_at(loc, "Choose another name.", "`%s` is already the name of %s", name, find_enum(name) ? "an enum" : "a class");
  Var *var = mem(sizeof *var);
  int place = (int)(hash_text(name) % TABLE_SIZE);
  *var = (Var){.name = name, .type = type, .kind = kind, .id = next_id++, .loc = loc, .owner = current, .next = variables[place], .place = place};
  variables[place] = var;
  LIST_ADD(names, name_count, name_cap, var);
  return var;
}

// Remembers that every short function between here and the variable needs it.
static void use_var(Var *var) {
  for (Fn *fn = current; fn && fn != var->owner; fn = fn->outer) {
    bool known = false;
    for (int i = 0; i < fn->capture_count; i++) known |= fn->captures[i] == var;
    if (!known) LIST_ADD(fn->captures, fn->capture_count, fn->capture_cap, var);
  }
}

// ---------- What is known to be not null ----------
// `if x != null` makes x safe. Setting x can make it unsafe again. When two ways through the
// program meet, a name is only safe when it was safe on both.

typedef struct Safe Safe;
struct Safe {
  Var *var;
  Safe *next;
};
static Safe *safe_names; // never changed in place, so it can be kept and put back

static bool is_safe(const Var *var) {
  if (var->type->kind == TY_OPTIONAL)
    for (Safe *s = safe_names; s; s = s->next)
      if (s->var == var) return true;
  return false;
}

static Safe *add_safe(Var *var, Safe *next) {
  Safe *s = mem(sizeof *s);
  *s = (Safe){var, next};
  return s;
}

static void make_safe(Var *var) {
  if (var->type->kind == TY_OPTIONAL && !is_safe(var)) safe_names = add_safe(var, safe_names);
}

static void make_unsafe(const Var *var) {
  if (!is_safe(var)) return;
  Safe *left = NULL;
  for (Safe *s = safe_names; s; s = s->next)
    if (s->var != var) left = add_safe(s->var, left);
  safe_names = left;
}

// Keeps only what is also safe in `other`.
static void safe_in_both(Safe *other) {
  if (safe_names == other) return;
  Safe *both = NULL;
  for (Safe *s = other; s; s = s->next) s->var->marked = true;
  for (Safe *s = safe_names; s; s = s->next)
    if (s->var->marked) both = add_safe(s->var, both);
  for (Safe *s = other; s; s = s->next) s->var->marked = false;
  safe_names = both;
}

// Setting a name anywhere inside `n` makes it unsafe.
static void forget_changed(Node *n) {
  if (!n || !safe_names) return;
  Var *var = n->kind == N_SET && n->b->kind == N_NAME ? find_var(n->b->name) : NULL;
  if (var) make_unsafe(var);
  forget_changed(n->a);
  forget_changed(n->b);
  forget_changed(n->c);
  for (int i = 0; i < n->item_count; i++) forget_changed(n->items[i]);
  for (int i = 0; i < n->arg_count; i++) forget_changed(n->args[i].value);
  for (int i = 0; i < n->arm_count; i++) forget_changed(n->arms[i].body);
}

static bool is_null(const Node *n) { return n->kind == N_NULL || (n->kind == N_CONVERT && n->a->kind == N_NULL); }

static void learn_part(Node *condition, bool result) {
  if (condition->kind == N_NOT) learn_part(condition->a, !result);
  if (condition->kind != N_BINARY) return;
  if (condition->op == (result ? T_AND : T_OR)) {
    learn_part(condition->a, result);
    learn_part(condition->b, result);
  } else if (condition->op == (result ? T_NE : T_EQ)) {
    Node *other = is_null(condition->b) ? condition->a : is_null(condition->a) ? condition->b : NULL;
    if (other && other->kind == N_NAME && other->var) make_safe(other->var);
  }
}

static void learn(Node *condition, bool result) {
  learn_part(condition, result);
  forget_changed(condition);
}

// ---------- Values ----------

static const char *source_of(const Node *n) {
  if (n->loc.len > 30 || memchr(source.text + n->loc.pos, '\n', (size_t)n->loc.len)) return "value";
  return text_copy(source.text + n->loc.pos, (size_t)n->loc.len);
}

static const char *null_help(const Node *n) {
  if (n->kind == N_NAME) return text_format("Check it first: if %s != null { ... }. Or give another value: %s ?? ...", n->name, n->name);
  return "Save it with `let` and check it: if value != null { ... }. Or give another value with `??`.";
}

static void may_be_null(const Node *n) {
  if (n->type->kind == TY_NULL) error_at(n->loc, NULL, "This is always `null`");
  else error_at(n->loc, null_help(n), "This may be `null`, so it cannot be used like this");
}

// Makes sure `n` can be used as `want`, and changes its type when needed.
static void require(Node *n, Type *want) {
  Type *is = n->type;
  if (is == want || has_error(is) || has_error(want)) return;
  if (fits_type(is, want)) {
    Node *inner = mem(sizeof *inner);
    *inner = *n;
    *n = (Node){.kind = N_CONVERT, .loc = inner->loc, .type = want, .a = inner};
    return;
  }
  const char *help = NULL;
  if (is->kind == TY_NULL) {
    error_at(n->loc, text_format("Only a type with `?` can be null, like `%s?`.", want->name), "This must be `%s`, so it cannot be `null`", want->name);
    return;
  }
  if (is->kind == TY_OPTIONAL && fits_type(is->item, want)) {
    error_at(n->loc, null_help(n), "This must be `%s`, but it may be `null`", want->name);
    return;
  }
  Type *simple = plain(want);
  if (simple->kind == TY_INT && n->kind == N_BINARY && n->op == '/') help = "`/` can give a part after the point. For whole numbers, use div(a, b).";
  else if (is_number(simple) && is_number(is)) help = text_format("Convert it: %s(%s)", simple->name, source_of(n));
  else if (is_number(simple) && is->kind == TY_STRING) help = text_format("Read the number from the text: %s.parse(%s)", simple->name, source_of(n));
  else if (simple->kind == TY_HTML && (is_number(is) || is->kind == TY_STRING || is->kind == TY_BOOL)) help = text_format("Put it inside html: html\"{%s}\". This also makes it safe.", source_of(n));
  else if (simple->kind == TY_STRING && can_show(is) && is->kind != TY_NOTHING) help = text_format("Turn it into text: \"{%s}\"", source_of(n));
  else if (is->kind == TY_FN && n->kind == N_FN_VALUE) help = text_format("To call it, write: %s(...)", n->name);
  else if (simple->kind == TY_CLASS && simple->class->is_interface && is->kind == TY_CLASS) help = text_format("Write: class %s implements %s", is->name, simple->name);
  error_at(n->loc, help, "This must be `%s`, but it is `%s`", want->name, is->name);
}

// Checks something that must give a value.
static Type *check_needed(Node *n, Type *want) {
  Type *t = check_value(n, want);
  if (t->kind == TY_NOTHING) {
    error_at(n->loc, NULL, "This gives nothing back, so it cannot be used as a value");
    n->type = t = &type_error;
  }
  return t;
}

static bool leaves(const Node *n) {
  switch (n->kind) {
    case N_RETURN: case N_BREAK: case N_CONTINUE: case N_FAIL: return true;
    case N_EXPR: return (n->a->kind == N_IF || n->a->kind == N_MATCH) && leaves(n->a);
    case N_IF: return n->c && leaves(n->b) && leaves(n->c);
    case N_MATCH:
      for (int i = 0; i < n->arm_count; i++)
        if (!leaves(n->arms[i].body)) return false;
      return n->arm_count > 0;
    case N_WHILE: return n->a->kind == N_BOOL && n->a->flag && !n->flag;
    case N_BLOCK:
      for (int i = 0; i < n->item_count; i++)
        if (leaves(n->items[i])) return true;
      return false;
    default: return false;
  }
}

// The parts of an `if` or `match` are blocks.
static int part_count(const Node *n) { return n->kind == N_MATCH ? n->arm_count : n->c ? 2 : 1; }
static Node *part(const Node *n, int i) { return n->kind == N_MATCH ? n->arms[i].body : i ? n->c : n->b; }

// The value that a block gives, or NULL.
static Node *part_end(const Node *block) {
  const Node *last = block->item_count ? block->items[block->item_count - 1] : NULL;
  return last && last->kind == N_EXPR && !leaves(last) ? last->a : NULL;
}

// Numbers written in the code can take the type that is needed around them.
// 1: not a written number. 2: a whole number. 3: a number with a point.
static int written(Node *n) {
  if (n->written) return n->written;
  int a, b;
  Node *end;
  switch (n->kind) {
    case N_IF: case N_MATCH: // every part that gives a value must end with a written number
      a = 0;
      for (int i = 0; i < part_count(n) && a != 1; i++) {
        if (leaves(part(n, i))) continue;
        end = part_end(part(n, i));
        b = end ? written(end) : 1;
        a = b == 1 ? 1 : a > b ? a : b;
      }
      if (!a || (n->kind == N_IF && !n->c)) a = 1;
      break;
    case N_INT: a = 2; break;
    case N_FLOAT: a = 3; break;
    case N_NEGATE: a = written(n->a); break;
    case N_BINARY:
      // `%` is only for ints, so it cannot take another type.
      a = strchr("+-*/", n->op < 128 ? n->op : '=') ? written(n->a) : 1;
      b = a > 1 ? written(n->b) : 1;
      a = b == 1 ? 1 : a > b ? a : b;
      if (a == 2 && n->op == '/') a = 3;
      break;
    default: a = 1;
  }
  return n->written = (signed char)a;
}

static bool is_written_number(Node *n) { return written(n) > 1; }
static bool has_point(Node *n) { return written(n) == 3; }

// Gives another type to a written number that was already checked.
static void change_written(Node *n, Type *type) {
  switch (n->kind) {
    case N_INT: case N_FLOAT: check_value(n, type); return;
    case N_NEGATE: change_written(n->a, type); break;
    case N_BINARY:
      change_written(n->a, type);
      change_written(n->b, type);
      break;
    default:
      for (int i = 0; i < part_count(n); i++) {
        Node *block = part(n, i);
        if (leaves(block)) continue;
        change_written(part_end(block), type);
        block->items[block->item_count - 1]->type = block->type = type;
      }
  }
  n->type = type;
}

// The type that written numbers get when the code around them does not decide it.
static Type *written_type(Node *n, Type *want) {
  Type *simple = plain(want);
  if (!is_written_number(n) || (simple && (simple->kind == TY_FLOAT || simple->kind == TY_DECIMAL))) return want;
  return has_point(n) ? &type_float : &type_int;
}

// Turning a value into text.
static void require_text(Node *n) {
  Type *t = n->type;
  if (has_error(t) || can_show(t)) return;
  if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) {
    error_at(n->loc, "Choose what to show instead, like: name ?? \"nobody\"", "This may be `null`, so it cannot be shown as text");
  } else if (t->kind == TY_HTML) {
    error_at(n->loc, "Write html before the text: html\"...\". In a page, show it with raw(...).", "`html` cannot be used in plain text");
  } else if (t->kind == TY_FN) {
    error_at(n->loc, n->kind == N_FN_VALUE ? text_format("To call it, write: %s(...)", n->name) : NULL, "A function cannot be shown as text");
  } else {
    const char *field = NULL;
    for (int i = 0; t->kind == TY_CLASS && !field && i < t->class->field_count; i++)
      if (!t->class->fields[i]->is_private) field = t->class->fields[i]->name;
    error_at(n->loc, field ? text_format("Show one of its fields, like: %s.%s", n->kind == N_NAME ? n->name : "it", field) : NULL, "`%s` cannot be shown as text", t->name);
  }
}

static void check_pair(Node *n, Type *want) {
  if (n->op == '%') want = &type_int;
  bool a = is_written_number(n->a), b = is_written_number(n->b);
  if (a && b) {
    Type *simple = plain(want);
    Type *both = simple && (simple->kind == TY_FLOAT || simple->kind == TY_DECIMAL) ? simple : has_point(n->a) || has_point(n->b) ? &type_float : &type_int;
    check_needed(n->a, both);
    check_needed(n->b, both);
  } else if (a) {
    Type *t = check_needed(n->b, want);
    check_needed(n->a, t);
  } else {
    Type *t = check_needed(n->a, want);
    check_needed(n->b, b || !want ? t : want);
  }
}

static const char *op_text(int op) {
  switch (op) {
    case T_EQ: return "==";
    case T_NE: return "!=";
    case T_LE: return "<=";
    case T_GE: return ">=";
    case T_AND: return "&&";
    case T_OR: return "||";
    default: return text_format("%c", op);
  }
}

static void check_condition(Node *n) {
  check_needed(n, &type_bool);
  require(n, &type_bool);
}

static void check_equality(Node *n) {
  Node *a = n->a, *b = n->b;
  if (is_null(a) && is_null(b)) {
    error_at(n->loc, NULL, "This compares `null` with `null`");
    return;
  }
  if (is_null(a) || is_null(b)) {
    Node *other = is_null(a) ? b : a;
    // A name that is known to be safe may be checked again.
    if (other->kind == N_NAME && other->var) other->type = other->var->type;
    if (other->type->kind == TY_OPTIONAL) require(is_null(a) ? a : b, other->type);
    else if (!has_error(other->type)) error_at(n->loc, "Only a type with `?` can be null.", "This is `%s`, so it is never `null`", other->type->name);
    return;
  }
  Type *t = shared_type(a->type, b->type);
  if (!t) {
    const char *help = NULL;
    Type *x = plain(a->type), *y = plain(b->type);
    if (is_number(x) && is_number(y)) {
      bool change_a = x->kind == TY_INT || (x->kind == TY_FLOAT && y->kind == TY_DECIMAL);
      help = text_format("Convert one side: %s(%s)", (change_a ? y : x)->name, source_of(change_a ? a : b));
    }
    error_at(n->loc, help, "`%s` needs both sides to have the same type, but they are `%s` and `%s`", op_text(n->op), a->type->name, b->type->name);
    return;
  }
  if (!can_compare(t)) error_at(n->loc, NULL, "Functions cannot be compared");
  require(a, t);
  require(b, t);
}

static Type *check_binary(Node *n, Type *want) {
  if (n->op == T_AND || n->op == T_OR) {
    check_condition(n->a);
    Safe *before = safe_names;
    learn(n->a, n->op == T_AND);
    check_condition(n->b);
    safe_in_both(before);
    return &type_bool;
  }
  bool equality = n->op == T_EQ || n->op == T_NE;
  bool compares = equality || n->op == '<' || n->op == '>' || n->op == T_LE || n->op == T_GE;
  check_pair(n, compares ? NULL : want);
  if (equality) {
    check_equality(n);
    return &type_bool;
  }
  Type *a = n->a->type, *b = n->b->type, *failed = compares ? &type_bool : &type_error;
  if (has_error(a) || has_error(b)) return failed;
  if (n->op == '+' && (a->kind == TY_STRING || b->kind == TY_STRING)) {
    error_at(n->loc, "Join text by putting values inside it, like: \"{first} {last}\"", "`+` is only for numbers");
    return &type_string;
  }
  if (a->kind == TY_OPTIONAL || a->kind == TY_NULL || b->kind == TY_OPTIONAL || b->kind == TY_NULL) {
    may_be_null(a->kind == TY_OPTIONAL || a->kind == TY_NULL ? n->a : n->b);
    return failed;
  }
  if (a != b) {
    const char *help = NULL;
    if (is_number(a) && is_number(b)) {
      bool change_a = a->kind == TY_INT || (a->kind == TY_FLOAT && b->kind == TY_DECIMAL);
      help = text_format("Convert one side: %s(%s)", (change_a ? b : a)->name, source_of(change_a ? n->a : n->b));
    }
    error_at(n->loc, help, "`%s` needs both sides to have the same type, but they are `%s` and `%s`", op_text(n->op), a->name, b->name);
    return failed;
  }
  if (!is_number(a)) {
    error_at(n->loc, NULL, "`%s` is only for numbers, but this is `%s`", op_text(n->op), a->name);
    return failed;
  }
  if (n->op == '%' && a->kind != TY_INT) {
    error_at(n->loc, NULL, "`%%` is only for whole numbers, but this is `%s`", a->name);
    return &type_error;
  }
  if (compares) return &type_bool;
  return n->op == '/' && a->kind == TY_INT ? &type_float : a;
}

static Type *check_default(Node *n, Type *want) {
  Type *t = check_needed(n->a, want ? optional_of(want) : NULL);
  Safe *before = safe_names;
  if (t->kind != TY_OPTIONAL) {
    if (!has_error(t)) error_at(n->a->loc, "Remove the `??` part.", t->kind == TY_NULL ? "This is always `null`" : "This is never `null`, so `??` is not needed");
    check_needed(n->b, t);
    return t->kind == TY_NULL ? &type_error : t;
  }
  Type *other = check_needed(n->b, t->item);
  safe_in_both(before);
  Type *result = other->kind == TY_OPTIONAL || other->kind == TY_NULL ? shared_type(t, other) : shared_type(t->item, other);
  if (!result) {
    require(n->b, t->item);
    return &type_error;
  }
  require(n->a, optional_of(result));
  require(n->b, result);
  return result;
}

// Checks a block whose last line gives a value.
static Type *check_value_block(Node *block, Type *want, const char *word) {
  int start = name_count;
  Type *type = &type_never;
  block->flag = true;
  for (int i = 0; i < block->item_count; i++) {
    Node *n = block->items[i];
    if (i == block->item_count - 1 && n->kind == N_EXPR && !leaves(n)) {
      type = n->type = check_needed(n->a, want);
    } else {
      check_statement(n);
    }
  }
  end_names(start);
  if (type->kind == TY_NEVER && !leaves(block)) {
    error_at(block->loc, "End it with the value to use, like: if ready { 1 } else { 2 }", "This part of the `%s` gives no value", word);
    type = &type_error;
  }
  return block->type = type;
}

// Finds one type for all parts of an `if` or `match`, and turns every part into it.
static Type *join_blocks(Node *n, Node **blocks, int count, Type *want, const char *word) {
  Type *type = NULL;
  bool error = false, all_fit = want != NULL;
  if (!want) { // written numbers take the type of the other parts
    Type *other = NULL;
    for (int i = 0; i < count && !other; i++)
      if (is_number(plain(blocks[i]->type)) && !is_written_number(part_end(blocks[i]))) other = plain(blocks[i]->type);
    for (int i = 0; i < count && other; i++) {
      Node *end = part_end(blocks[i]);
      if (blocks[i]->type->kind == TY_NEVER || !end || !is_written_number(end) || end->type == other || has_error(end->type)) continue;
      if (other->kind == TY_INT && has_point(end)) continue;
      change_written(end, other);
      blocks[i]->type = blocks[i]->items[blocks[i]->item_count - 1]->type = other;
    }
  }
  for (int i = 0; i < count; i++) {
    Type *t = blocks[i]->type;
    if (t->kind == TY_NEVER) continue;
    error |= t->kind == TY_ERROR;
    if (want && !fits_type(t, want)) all_fit = false;
    Type *both = type ? shared_type(type, t) : t;
    if (!both) {
      error_at(n->loc, "All parts must give the same type.", "One part of this `%s` gives `%s` and the other gives `%s`", word, type->name, t->name);
      return &type_error;
    }
    type = both;
  }
  if (!type) {
    error_at(n->loc, NULL, "This `%s` never gives a value", word);
    return &type_error;
  }
  if (error) return &type_error;
  if (all_fit) type = want;
  for (int i = 0; i < count; i++)
    if (blocks[i]->type->kind != TY_NEVER) require(blocks[i]->items[blocks[i]->item_count - 1]->a, type), blocks[i]->type = type;
  return type;
}

static Type *hint(Type *want, Node *first) {
  Node *end = part_end(first);
  if (!want && end && is_written_number(end)) return NULL; // the other parts may decide its type
  return want ? want : first->type->kind == TY_NEVER || first->type->kind == TY_NULL ? NULL : first->type;
}

// Joins what is known after the two ways through an `if`.
static void meet(Safe *other, bool other_leaves, bool this_leaves) {
  if (other_leaves) return;
  if (this_leaves) safe_names = other; else safe_in_both(other);
}

static Type *check_if(Node *n, Type *want, bool as_value) {
  if (as_value) want = written_type(n, want);
  check_condition(n->a);
  Safe *before = safe_names;
  learn(n->a, true);
  if (as_value) check_value_block(n->b, want, "if"); else check_block(n->b);
  Safe *after = safe_names;
  safe_names = before;
  learn(n->a, false);
  if (as_value && !n->c) {
    error_at(n->loc, "Add an `else` part.", "This `if` is used as a value, so it needs an `else`");
    return &type_error;
  }
  if (as_value) check_value_block(n->c, hint(want, n->b), "if"); else if (n->c) check_block(n->c);
  meet(after, leaves(n->b), n->c && leaves(n->c));
  return as_value ? join_blocks(n, (Node *[]){n->b, n->c}, 2, want, "if") : &type_nothing;
}

static Type *check_match(Node *n, Type *want, bool as_value) {
  if (as_value) want = written_type(n, want);
  Type *t = check_needed(n->a, NULL);
  Enum *e = t->kind == TY_ENUM ? t->choices : NULL;
  if (t->kind == TY_OPTIONAL) may_be_null(n->a);
  else if (!e && !has_error(t)) error_at(n->a->loc, "Use `if` and `else if` for other values.", "`match` is for an enum, but this is `%s`", t->name);
  bool *seen = mem((size_t)(e ? e->choice_count : 0) + 1);
  Node **blocks = mem(sizeof *blocks * (size_t)(n->arm_count + 1));
  Safe *before = safe_names, *after = NULL;
  bool reached = false;
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    int start = name_count;
    Choice *choice = NULL;
    safe_names = before;
    arm->choice = -1;
    if (e) {
      const char *best = NULL;
      int limit = 3;
      for (int k = 0; k < e->choice_count; k++) {
        closer(arm->name, e->choices[k].name, &best, &limit);
        if (!strcmp(e->choices[k].name, arm->name)) choice = &e->choices[k], arm->choice = k;
      }
      if (!choice) error_at(arm->loc, best ? text_format("Did you mean `%s`?", best) : NULL, "`%s` has no choice called `%s`", e->name, arm->name);
      else if (seen[arm->choice]) error_at(arm->loc, NULL, "The choice `%s` is handled twice", arm->name);
      else seen[arm->choice] = true;
    }
    int count = choice ? choice->make.input_count : arm->name_count;
    if (choice && (arm->name_count != count || arm->has_names != (count > 0))) {
      Buf use = {0};
      buf_format(&use, "Write it like: %s%s", arm->name, count ? "(" : "");
      for (int k = 0; k < count; k++) buf_format(&use, "%s%s", k ? ", " : "", choice->make.inputs[k].name);
      buf_format(&use, "%s => ...", count ? ")" : "");
      error_at(arm->loc, use.data, "`%s` holds %d value%s, but %d %s written here", arm->name, count, count == 1 ? "" : "s", arm->name_count, arm->name_count == 1 ? "is" : "are");
    }
    arm->vars = mem(sizeof *arm->vars * (size_t)(arm->name_count + 1));
    for (int k = 0; k < arm->name_count; k++)
      if (strcmp(arm->names[k], "_")) arm->vars[k] = declare(arm->names[k], arm->name_locs[k], choice && k < count ? choice->make.inputs[k].type : &type_error, VAR_LET);
    if (as_value) check_value_block(arm->body, i ? hint(want, blocks[0]) : want, "match"); else check_block(arm->body);
    blocks[i] = arm->body;
    end_names(start);
    if (!leaves(arm->body)) {
      if (reached) safe_in_both(after);
      reached = true;
      after = safe_names;
    }
  }
  if (reached) safe_names = after;
  if (e) {
    Buf missing = {0};
    for (int k = 0; k < e->choice_count; k++)
      if (!seen[k]) buf_format(&missing, "%s`%s`", missing.len ? ", " : "", e->choices[k].name);
    if (missing.len) error_at(n->loc, "Add a line for each choice.", "This `match` does not handle %s", missing.data);
  }
  if (!as_value) return &type_nothing;
  if (!e || !n->arm_count) return &type_error;
  return join_blocks(n, blocks, n->arm_count, want, "match");
}

// Checks the items of a list, or every second item of a map, and gives their type.
static Type *check_items(Node **items, int count, int step, int first, Type *want) {
  Type *type = NULL;
  bool point = false;
  for (int i = first; i < count; i += step) point |= is_written_number(items[i]) && has_point(items[i]);
  if (want) {
    for (int i = first; i < count; i += step) check_needed(items[i], want), require(items[i], want);
    return want;
  }
  // Written numbers wait, because the other items may decide their type.
  for (int i = first; i < count; i += step) {
    if (is_written_number(items[i])) continue;
    Type *t = check_needed(items[i], type), *both = type ? shared_type(type, t) : t;
    if (!both) {
      error_at(items[i]->loc, text_format("The items before it are `%s`.", type->name), "All items must have the same type, but this is `%s`", t->name);
      return &type_error;
    }
    type = both;
  }
  if (!type || type->kind == TY_NULL) {
    bool has_null = type != NULL, any = false;
    for (int i = first; i < count; i += step) any |= is_written_number(items[i]);
    if (!any) return type;
    type = point ? &type_float : &type_int;
    if (has_null) type = optional_of(type);
  }
  for (int i = first; i < count; i += step) {
    if (is_written_number(items[i])) check_needed(items[i], type);
    require(items[i], type);
  }
  return type;
}

#define KEY_ERROR "The keys of a map must be `string`, `int`, `bool`, or an enum without data, not `%s`"

static bool can_be_key(const Type *t) {
  if (t->kind == TY_ENUM)
    for (int i = 0; i < t->choices->choice_count; i++)
      if (t->choices->choices[i].make.input_count) return false;
  return t->kind == TY_STRING || t->kind == TY_INT || t->kind == TY_BOOL || t->kind == TY_ENUM || t->kind == TY_ERROR;
}

static Type *check_list(Node *n, Type *want) {
  Type *item = want && want->kind == TY_LIST ? want->item : NULL;
  if (!item && !n->item_count) {
    if (!want || !has_error(want)) error_at(n->loc, "Write the type, like: var names: [string] = []", "An empty list does not say what it holds");
    return &type_error;
  }
  item = check_items(n->items, n->item_count, 1, 0, item);
  if (item->kind == TY_NULL) error_at(n->loc, "Write the type, like: let names: [string?] = [null]", "This list does not say what it holds");
  return item->kind == TY_NULL || item->kind == TY_ERROR ? &type_error : list_of(item);
}

static Type *check_map(Node *n, Type *want) {
  Type *key = want && want->kind == TY_MAP ? want->key : NULL, *item = key ? want->item : NULL;
  if (!item && !n->item_count) {
    if (!want || !has_error(want)) error_at(n->loc, "Write the type, like: var ages: {string: int} = {}", "An empty map does not say what it holds");
    return &type_error;
  }
  key = check_items(n->items, n->item_count, 2, 0, key);
  item = check_items(n->items, n->item_count, 2, 1, item);
  if (item->kind == TY_NULL) error_at(n->loc, "Write the type, like: let names: {string: string?} = ...", "This map does not say what it holds");
  if (key->kind == TY_ERROR || item->kind == TY_ERROR || item->kind == TY_NULL) return &type_error;
  if (!can_be_key(key)) {
    error_at(n->item_count ? n->items[0]->loc : n->loc, NULL, KEY_ERROR, key->name);
    return &type_error;
  }
  return map_of(key, item);
}

// ---------- Things that can fail ----------

static void can_fail(Node *n, const char *what) {
  n->fails = true;
  fail_seen = true;
  if (handler == NOT_HANDLED)
    error_at(n->loc, "Write `try` before it to pass the error on, or `catch` after it to handle it.", "%s can fail, and that is not handled here", what);
}

static void must_say_fails(Loc loc, const char *what) {
  if (!current) {
    error_at(loc, NULL, "%s cannot be used in a default value", what);
  } else if (current->open_fails) {
    current->fails = true;
  } else if (!current->fails && !current->is_test) {
    if (current->is_api) error_at(loc, "Write `fails` before `allow`.", "%s passes an error on, so this `api` must say `fails`", what);
    else if (current->is_loose) error_at(loc, "Handle the error with `catch`.", "Code outside functions cannot pass an error on");
    else if (current->is_short) error_at(loc, "Handle the error with `catch`.", "This short function is not allowed to fail");
    else error_at(loc, text_format("Write: fn %s(...)%s%s fails", current->name, current->result->kind == TY_NOTHING ? "" : ": ", current->result->kind == TY_NOTHING ? "" : current->result->name),
                  "%s passes an error on, so `%s` must say `fails`", what, current->name);
  }
}

// Async work must be waited for. Forgetting it is easy, so it is an error.
static void takes_time(Node *n, const char *what) {
  if (awaited == n) awaited = NULL;
  else error_at(n->loc, text_format("Write: await %s(...)%s", what, handler == BY_TRY ? ". With `try`, write: try await" : ""), "`%s` takes time, so it needs `await`", what);
}

static bool can_await(void) { return current && (current->is_async || current->is_test || current->is_loose || current->is_api || current->is_page || (!current->class && !strcmp(current->name, "main"))); }

static Type *check_await(Node *n, Type *want) {
  Node *outer = awaited, *inside = n->a;
  int errors = error_count;
  if (!can_await())
    error_at(n->loc, current && !current->is_short ? text_format("Write: async fn %s(...)", current->name) : NULL,
             current && current->is_short ? "`await` cannot be used in a short function yet" : "`await` can only be used in an `async fn`, `api`, `page` or `test`");
  if (inside->kind == N_TRY) error_at(n->loc, "Write: try await ...", "Write `try` first, and then `await`");
  awaited = inside->kind == N_TRY ? inside->a : inside;
  check_value(inside, want);
  if (awaited && error_count == errors)
    error_at(n->loc, "Remove the `await`.", "Nothing here takes time, so `await` is not needed");
  awaited = outer;
  *n = *inside;
  return n->type;
}

static Type *check_try(Node *n, Type *want) {
  Handler outer = handler;
  bool seen = fail_seen;
  int errors = error_count;
  if (handler == BY_CATCH) error_at(n->loc, "`catch` already handles everything on its left. Remove the `try`.", "Use `try` or `catch`, not both");
  must_say_fails(n->loc, "`try`");
  handler = BY_TRY;
  fail_seen = false;
  Type *t = check_value(n->a, want);
  if (!fail_seen && error_count == errors) error_at(n->loc, "Remove the `try`.", "Nothing here can fail");
  handler = outer;
  fail_seen |= seen;
  return t;
}

static Type *check_catch(Node *n, Type *want, bool as_value) {
  Handler outer = handler;
  bool seen = fail_seen;
  int errors = error_count;
  handler = BY_CATCH;
  fail_seen = false;
  Type *t = check_value(n->a, want);
  if (!fail_seen && error_count == errors) error_at(n->loc, "Remove the `catch` part.", "Nothing here can fail");
  handler = outer;
  fail_seen = seen;
  Safe *after = safe_names;
  forget_changed(n->a);
  if (n->flag) {
    int start = name_count;
    n->var = declare(n->name, n->loc2, error_class.type, VAR_LET);
    check_block(n->b);
    end_names(start);
    if (as_value && t->kind != TY_NOTHING && !leaves(n->b))
      error_at(n->b->loc, "Or give another value: ... catch 0", "A value is needed here, so this block must end with `return`, `fail`, `break` or `continue`");
    if (!as_value) t = &type_nothing;
    meet(after, false, leaves(n->b));
    return t;
  }
  if (t->kind == TY_NOTHING) {
    error_at(n->loc, "Write it like: ... catch err { ... }", "This gives nothing back, so there is no value to replace");
    check_value(n->b, NULL);
    return t;
  }
  Type *other = check_needed(n->b, want ? want : t), *both = shared_type(t, other);
  safe_in_both(after);
  if (!both) {
    require(n->b, t);
    return &type_error;
  }
  if (want && fits_type(both, want)) both = want;
  require(n->a, both);
  require(n->b, both);
  return both;
}

// ---------- Calls ----------

static void check_args_only(Node *n) {
  for (int i = 0; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
}

static bool is_in(bool page_only) {
  const Fn *fn = current;
  while (fn && fn->outer) fn = fn->outer;
  return fn && (fn->is_page || (fn->is_api && !page_only));
}

static Type *check_page_part(Node *n) {
  int count = n->builtin == B_LINK ? 2 : 1;
  bool right = n->arg_count == count && !n->args[0].name && (count == 1 || !n->args[1].name || !strcmp(n->args[1].name, "to"));
  for (int i = 0; i < n->arg_count; i++) {
    Type *want = n->builtin == B_RAW ? &type_html : &type_string;
    check_needed(n->args[i].value, want);
    if (right) require(n->args[i].value, want);
  }
  for (int i = 0; i < PAGE_PART_COUNT && !right; i++)
    if (page_parts[i].builtin == n->builtin) error_at(n->loc, text_format("Use it like: %s", page_parts[i].usage), "`%s` is not used correctly", n->name);
  return &type_nothing;
}

static Type *check_builtin(Node *n) {
  if (n->builtin > B_EXPECT) return check_page_part(n);
  static const char *const usage[] = {NULL, "print(value)", "div(a, b)", "int(number)", "float(number)", "decimal(number)", "expect(condition)"};
  int count = n->builtin == B_DIV ? 2 : 1;
  Type *result = n->builtin == B_DIV || n->builtin == B_TO_INT ? &type_int : n->builtin == B_TO_FLOAT ? &type_float : n->builtin == B_TO_DECIMAL ? &type_decimal : &type_nothing;
  bool named = false;
  for (int i = 0; i < n->arg_count; i++) named |= n->args[i].name != NULL;
  if (n->arg_count != count || named) {
    check_args_only(n);
    error_at(n->loc, text_format("Use it like: %s", usage[n->builtin]), "`%s` is not used correctly", n->name);
    return result;
  }
  Node *arg = n->args[0].value;
  switch (n->builtin) {
    case B_DIV:
      for (int i = 0; i < 2; i++) check_needed(n->args[i].value, &type_int), require(n->args[i].value, &type_int);
      break;
    case B_EXPECT:
      if (!current || !current->is_test) error_at(n->loc, "Write it like: test \"name\" { expect(1 + 1 == 2) }", "`expect` can only be used directly inside a test");
      check_condition(arg);
      break;
    case B_TO_INT: case B_TO_FLOAT: case B_TO_DECIMAL: {
      Type *t = check_needed(arg, n->builtin == B_TO_INT ? NULL : result);
      if (t->kind == TY_OPTIONAL) may_be_null(arg);
      else if (!has_error(t) && !is_number(t))
        error_at(arg->loc, t->kind == TY_STRING ? text_format("To read a number from text, write: %s.parse(%s)", n->name, source_of(arg)) : NULL, "`%s` converts numbers, but this is `%s`", n->name, t->name);
      break;
    }
    default:
      check_needed(arg, NULL);
      require_text(arg);
  }
  return result;
}

static void use_default(Default *d) {
  // Inside a short function it is only needed later, when that function is called.
  if (current_default && !current) LIST_ADD(current_default->uses, current_default->use_count, current_default->use_cap, d);
}

// Matches what is given with the inputs of a function, class or choice.
static void check_inputs(Node *n, Fn *fn) {
  bool *given = mem((size_t)fn->input_count + 1);
  bool too_many = false;
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    arg->input = -1;
    if (!arg->name) {
      if (i < fn->input_count) arg->input = i; else too_many = true;
    } else {
      for (int k = 0; k < fn->input_count; k++)
        if (!strcmp(fn->inputs[k].name, arg->name)) arg->input = k;
      if (arg->input < 0) error_at(arg->loc, NULL, "`%s` has no input called `%s`", fn->name, arg->name);
    }
    if (arg->input < 0) {
      check_value(arg->value, NULL);
      continue;
    }
    if (given[arg->input]) error_at(arg->loc, NULL, "The input `%s` is given twice", fn->inputs[arg->input].name);
    given[arg->input] = true;
    check_needed(arg->value, fn->inputs[arg->input].type);
    require(arg->value, fn->inputs[arg->input].type);
  }
  if (too_many) error_at(n->loc, NULL, "`%s` takes %d input%s, but %d were given", fn->name, fn->input_count, fn->input_count == 1 ? "" : "s", n->arg_count);
  for (int k = 0; k < fn->input_count; k++)
    if (!given[k] && fn->inputs[k].fallback) use_default(fn->inputs[k].fallback);
    else if (!given[k])
      error_at(n->loc, NULL, "`%s` needs the input `%s` (%s)", fn->name, fn->inputs[k].name, fn->inputs[k].type->name);
}

static Type *check_value_call(Node *n) {
  Type *t = n->a->type;
  if (t->kind != TY_FN) {
    check_args_only(n);
    if (t->kind == TY_OPTIONAL) may_be_null(n->a);
    else if (!has_error(t)) error_at(n->loc, NULL, "`%s` is not a function", source_of(n->a));
    return &type_error;
  }
  if (n->arg_count != t->input_count) error_at(n->loc, NULL, "This function takes %d input%s, but %d were given", t->input_count, t->input_count == 1 ? "" : "s", n->arg_count);
  for (int i = 0; i < n->arg_count; i++) {
    if (n->args[i].name) error_at(n->args[i].loc, "Give the values in order.", "Names cannot be used when calling a function value");
    check_needed(n->args[i].value, i < t->input_count ? t->inputs[i] : NULL);
    if (i < t->input_count) require(n->args[i].value, t->inputs[i]);
  }
  if (t->fails) can_fail(n, "This call");
  return t->result;
}

static Type *check_call(Node *n) {
  n->builtin = find_builtin(n->name);
  if (n->builtin) return check_builtin(n);
  Fn *fn = n->fn = find_fn(n->name);
  if (fn) {
    if (fn->is_async) takes_time(n, fn->name);
    check_inputs(n, fn);
    if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
    return fn->result;
  }
  Class *c = find_class(n->name);
  if (c) {
    n->kind = N_NEW;
    n->class = c;
    if (c->is_interface) {
      check_args_only(n);
      error_at(n->loc, "Make an object of a class that has this interface.", "`%s` is an interface, so it cannot be made", c->name);
      return c->type;
    }
    check_inputs(n, &c->make);
    for (int i = 0; i < c->field_count; i++)
      if (c->fields[i]->is_private && c->fields[i]->fallback) use_default(c->fields[i]->fallback);
    return c->type;
  }
  int part = PAGE_PART_COUNT;
  while (--part >= 0 && strcmp(page_parts[part].name, n->name)) {}
  bool is_go_to = part >= 0 && page_parts[part].builtin == B_GO_TO;
  if (part >= 0 && is_in(!is_go_to)) {
    n->builtin = page_parts[part].builtin;
    return check_page_part(n);
  }
  Var *var = find_var(n->name);
  if (var) {
    Node *name = new_node(N_NAME, (Loc){n->loc.pos, (int)strlen(n->name)});
    name->name = n->name;
    n->kind = N_CALL_VALUE;
    n->a = name;
    check_value(name, NULL);
    return check_value_call(n);
  }
  check_args_only(n);
  int stage = planned_stage(n->name);
  if (part >= 0) error_at(n->loc, NULL, is_go_to ? "`%s` can only be used inside an `api` or a `page`" : "`%s` can only be used inside a `page`", n->name);
  else if (!strcmp(n->name, "PublicError")) error_at(n->loc, "Write it like: fail PublicError(\"message\")", "`PublicError` can only be used with `fail`");
  else if (stage) error_at(n->loc, "See README.md for the stages.", "`%s` is planned for stage %d and is not built yet", n->name, stage);
  else if (find_enum(n->name)) error_at(n->loc, text_format("Pick one of its choices, like: %s.%s", n->name, find_enum(n->name)->choices[0].name), "`%s` is an enum, not a function", n->name);
  else if (current_class && find_method(current_class, n->name)) error_at(n->loc, text_format("Write: this.%s(...)", n->name), "There is no function called `%s`", n->name);
  else error_at(n->loc, did_you_mean(n->name, true), "There is no function called `%s`", n->name);
  return &type_error;
}

static Type *check_super(Node *n) {
  Fn *fn = current_class && current_class->parent ? find_method(current_class->parent, n->name) : NULL;
  Var *self = find_var("this");
  if (!fn || !self || fn->is_private) {
    check_args_only(n);
    if (!self) error_at(n->loc, NULL, "`super` can only be used inside a class");
    else if (!current_class->parent) error_at(n->loc, NULL, "`%s` has no parent, so `super` cannot be used", current_class->name);
    else if (!fn) error_at(n->loc, NULL, "The parent `%s` has no function called `%s`", current_class->parent->name, n->name);
    else error_at(n->loc, NULL, "`%s` is private in `%s`", n->name, fn->class->name);
    return &type_error;
  }
  use_var(self);
  n->fn = fn;
  n->var = self;
  if (fn->is_async) takes_time(n, text_format("super.%s", fn->name));
  check_inputs(n, fn);
  if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
  return fn->result;
}

// ---------- Text for the database and for pages ----------

#define DB_HELP "Write it like: try await db.all<Note>(sql\"select id, text from notes\")"

static bool is_simple_value(const Type *t) { return t->kind == TY_STRING || t->kind == TY_BOOL || is_number(t); }

// Values are sent to the database apart from the command, so they can never act as SQL.
// That only works outside quotes and comments.
static void check_sql(Node *n) {
  char in = 0; // inside ' " or `, or - for a line comment, * for a block comment
  bool ended = false, any = false;
  for (int i = 0; i < n->item_count; i++) {
    Node *part = n->items[i];
    if (part->kind != N_TEXT) {
      Type *t = check_needed(part, NULL);
      if (in == '-' || in == '*') error_at(part->loc, NULL, "A value cannot be inside a comment in SQL");
      else if (in) error_at(part->loc, "Remove the quotes around { }. For `like`, put the % in the value.", "A value in SQL must not have quotes around it");
      else if (ended) error_at(part->loc, "Remove what comes after `;`.", "Only one command can run at a time");
      else if (!has_error(t) && !is_simple_value(plain(t))) error_at(part->loc, "Use a bool, int, float, decimal or string.", "`%s` cannot be sent to the database", t->name);
      any = true;
      continue;
    }
    for (const char *p = part->name; *p; p++) {
      if (in) {
        if (in == '-') { if (*p == '\n') in = 0; }
        else if (in == '*') { if (*p == '*' && p[1] == '/') in = 0, p++; }
        else if (*p == in) in = 0;
      } else if (*p == '-' && p[1] == '-') in = '-', p++;
      else if (*p == '/' && p[1] == '*') in = '*', p++;
      else if (*p == ';') ended = true;
      else if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
        if (ended) {
          error_at(n->loc, "Remove what comes after `;`.", "Only one command can run at a time");
          return;
        }
        any = true;
        if (*p == '\'' || *p == '"' || *p == '`') in = *p;
      }
    }
  }
  if (in && in != '-') error_at(n->loc, NULL, in == '*' ? "This SQL has a comment that is not closed" : "This SQL has a quote that is not closed");
  else if (!any) error_at(n->loc, DB_HELP, "This SQL command is empty");
  uses_web = true;
}

static Type *check_html(Node *n) {
  Html html = {0};
  Buf places = {0};
  const char *problem = NULL, *help = NULL;
  uses_web = true;
  for (int i = 0; i < n->item_count; i++) {
    Node *part = n->items[i];
    if (part->kind == N_TEXT) {
      html_read(&html, part->name);
      continue;
    }
    Type *t = check_needed(part, NULL);
    if (problem) continue;
    char place = html_place(&html, &problem, &help);
    bool is_html = t->kind == TY_HTML || (t->kind == TY_LIST && t->item->kind == TY_HTML);
    if (!place) {
      problem = problem ? problem : "A value cannot go here";
      error_at(part->loc, help, "%s", problem);
      continue;
    }
    if (is_html && place != 't') error_at(part->loc, "Only plain values, such as a string, can go inside a tag.", "`html` can only go between tags");
    else if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) may_be_null(part);
    else if (!has_error(t) && !is_html && !is_simple_value(t)) error_at(part->loc, "Use a string, a number, a bool, `html` or a list of `html`.", "`%s` cannot be shown in html", t->name);
    buf_add(&places, is_html ? "h" : &place, 1);
  }
  if (!problem && !html_done(&html, &problem)) error_at(n->loc, NULL, "%s", problem ? problem : "This html is not complete");
  n->name = places.len ? places.data : "";
  return &type_html;
}

// ---------- Database ----------

// passwordHash becomes password_hash.
char *column_name(const char *field) {
  Buf b = {0};
  for (const char *p = field; *p; p++) {
    bool big = *p >= 'A' && *p <= 'Z';
    if (big && p > field) buf_add(&b, "_", 1);
    char c = big ? (char)(*p + 32) : *p;
    buf_add(&b, &c, 1);
  }
  return b.data;
}

// Can objects of this class be read from and written to the database?
static bool fits_database(Class *c, Loc loc) {
  if (c->is_interface) {
    error_at(loc, "Use a class.", "`%s` is an interface, so it cannot be used with the database", c->name);
    return false;
  }
  if (!c->field_count) error_at(loc, NULL, "`%s` has no fields", c->name);
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (has_error(f->type)) return false;
    if (f->is_private || !is_simple_value(plain(f->type))) {
      error_at(loc, f->is_private ? NULL : "Use fields of type bool, int, float, decimal or string.",
               f->is_private ? "`%s` cannot be used with the database, because its field `%s` is private" : "`%s` cannot be used with the database, because of the type of its field `%s`", c->name, f->name);
      return false;
    }
    for (int k = 0; k < i; k++)
      if (!strcmp(column_name(f->name), column_name(c->fields[k]->name))) {
        error_at(loc, NULL, "The fields `%s` and `%s` would have the same name in the database", c->fields[k]->name, f->name);
        return false;
      }
  }
  return c->field_count > 0;
}

static Table *find_table_of(const Class *c) {
  for (int i = 0; i < program->table_count; i++)
    if (program->tables[i]->class == c) return program->tables[i];
  return NULL;
}

static Type *check_insert(Node *n, Class *c) {
  Table *table = n->table = find_table_of(c);
  int *given = mem(sizeof *given * (size_t)(c->field_count + 1));
  if (!table) error_at(n->loc, text_format("Add a table: table notes of %s { id: auto }", c->name), "`%s` has no table", c->name);
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    arg->input = -1;
    for (int k = 0; arg->name && k < c->field_count; k++)
      if (!strcmp(c->fields[k]->name, arg->name)) arg->input = k;
    if (!arg->name) error_at(arg->loc, text_format("Write the name of the field, like: %s: ...", c->fields[c->field_count - 1]->name), "Every value for `db.insert` needs a name");
    else if (arg->input < 0) error_at(arg->loc, did_you_mean_member(arg->name, c->type), "`%s` has no field called `%s`", c->name, arg->name);
    else if (given[arg->input]++) error_at(arg->loc, NULL, "The field `%s` is given twice", arg->name);
    else if (table && arg->input == table->auto_field) error_at(arg->loc, "Remove it.", "The database chooses `%s` itself, because it is `auto`", arg->name);
    Type *want = arg->input < 0 ? NULL : c->fields[arg->input]->type;
    check_needed(arg->value, want);
    if (want) require(arg->value, want);
  }
  for (int k = 0; table && k < c->field_count; k++) {
    if (given[k] || k == table->auto_field) continue;
    if (c->fields[k]->fallback) use_default(c->fields[k]->fallback);
    else if (c->fields[k]->type->kind != TY_OPTIONAL) error_at(n->loc, NULL, "`db.insert` needs the field `%s` (%s)", c->fields[k]->name, c->fields[k]->type->name);
  }
  return c->type;
}

// db.all<Note>(sql"..."), db.one<Note>(sql"..."), db.run(sql"...") and db.insert<Note>(text: "...")
static Type *check_db(Node *n) {
  static const char *const calls[] = {NULL, "all", "one", "run", "insert"};
  int call = n->kind == N_METHOD && !n->flag ? DB_INSERT : DB_NONE;
  while (call && strcmp(calls[call], n->name)) call--;
  if (!call) {
    check_args_only(n);
    if (!strcmp(n->name, "transaction") || !strcmp(n->name, "sum")) error_at(n->loc, "See README.md for the stages.", "`db.%s` is planned for stage 4 and is not built yet", n->name);
    else error_at(n->loc2, "`db` has: all, one, run and insert.", "`db` has nothing called `%s`", n->name);
    return &type_error;
  }
  program->uses_db = uses_web = true;
  n->op = call;
  Type *t = n->declared;
  bool right = call == DB_RUN ? !t : t && t->kind == TY_CLASS;
  if (!right && !(t && has_error(t)))
    error_at(n->loc, call == DB_RUN ? "Write it like: try await db.run(sql\"delete from notes where id = {id}\")" : text_format("Write it like: db.%s<Note>(...)", n->name),
             call == DB_RUN ? "`db.run` gives nothing back, so it needs no type" : "`db.%s` needs the name of a class between `<` and `>`", n->name);
  if (right && t) right = fits_database(t->class, n->loc);
  if (!right) {
    n->kind = N_DB;
    for (int i = 0; i < n->arg_count; i++)
      if (n->args[i].value->kind == N_SQL) check_sql(n->args[i].value); else check_value(n->args[i].value, NULL);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  takes_time(n, t ? text_format("db.%s<%s>", n->name, t->name) : "db.run");
  n->kind = N_DB;
  n->a = NULL;
  Type *result = &type_nothing;
  if (call == DB_INSERT) {
    result = check_insert(n, t->class);
  } else if (n->arg_count != 1 || n->args[0].name || n->args[0].value->kind != N_SQL) {
    // Plain text is refused even when it is written in the code, so that nobody gets used to it.
    for (int i = 0; i < n->arg_count; i++)
      if (n->args[i].value->kind == N_SQL) check_sql(n->args[i].value); else check_value(n->args[i].value, NULL);
    error_at(n->arg_count == 1 ? n->args[0].value->loc : n->loc, "Write sql before the text: sql\"select ... where id = {id}\". Then values can never act as SQL.", "`db.%s` takes one sql\"...\", and never plain text", n->name);
  } else {
    check_sql(n->args[0].value);
  }
  can_fail(n, text_format("`db.%s`", n->name));
  return call == DB_ALL ? list_of(t) : call == DB_ONE ? optional_of(t) : result;
}

// ---------- After a `.` ----------

// Is this place allowed to change? It was already checked as a value.
static void require_change(Node *n) {
  switch (n->kind) {
    case N_NAME: {
      Var *var = n->var;
      if (!var) return;
      if (var->kind == VAR_VAR) {
        if (var->owner != current)
          error_at(n->loc, "It has its own copy of the value. Use a loop, or give the new value back with `return`.", "A short function cannot change `%s`, which is outside it", n->name);
        return;
      }
      const char *help = var->kind == VAR_LET ? text_format("Use `var` instead of `let` on line %d.", line_of(var->loc.pos)) : text_format("Copy it first: var copy = %s", n->name);
      error_at(n->loc, help, "`%s` cannot change", n->name);
      return;
    }
    case N_FIELD: {
      if (!n->a->type) { // the name of an enum or class, such as Kind.cash = 1
        if (!has_error(n->type)) error_at(n->loc, NULL, "`%s` cannot be set", n->name);
        return;
      }
      Field *f = n->a->type->kind == TY_CLASS ? find_field(n->a->type->class, n->name) : NULL;
      if (f && !f->is_var) error_at(n->loc2, f->class == &error_class ? NULL : text_format("Write `var %s` on line %d.", f->name, line_of(f->loc.pos)), "The field `%s` cannot change", f->name);
      else if (!f && !has_error(n->a->type)) error_at(n->loc, NULL, "`%s` cannot be set", n->name);
      return;
    }
    case N_INDEX:
      if (n->a->type->kind == TY_LIST || n->a->type->kind == TY_MAP) require_change(n->a);
      return;
    default:
      if (!has_error(n->type)) error_at(n->loc, "Save it in a `var` first, then change that.", "This is a temporary value, so changing it would do nothing");
  }
}

static Type *wanted_fn(Type *input, Type *result) {
  Type *t = mem(sizeof *t);
  *t = (Type){.kind = TY_FN, .name = "fn", .inputs = mem(sizeof(Type *)), .input_count = 1, .result = result};
  t->inputs[0] = input;
  return t;
}

// Checks a function that is given to map, filter or sort, and returns what it gives.
static Type *check_item_fn(Node *n, Type *item, Type *result, const char *usage) {
  Node *arg = n->args[0].value;
  Type *t = check_needed(arg, wanted_fn(item, result));
  if (has_error(t)) return &type_error;
  if (t->kind != TY_FN || (!result && t->result->kind == TY_NOTHING)) {
    error_at(arg->loc, text_format("Use it like: %s", usage), "`%s` needs a function%s", n->name, t->kind == TY_FN ? " that gives a value back" : "");
    return &type_error;
  }
  if (!result) result = t->result;
  Type **inputs = mem(sizeof *inputs);
  inputs[0] = item;
  require(arg, fn_type(inputs, 1, result, false));
  return result;
}

static void check_arg(Node *n, int i, Type *want) {
  check_needed(n->args[i].value, want);
  require(n->args[i].value, want);
}

static Type *check_builtin_member(Node *n, Type *t, Type *want) {
  int m = 0;
  while (m < METHOD_COUNT && (methods[m].on != t->kind || strcmp(methods[m].name, n->name))) m++;
  if (m == METHOD_COUNT) {
    check_args_only(n);
    error_at(n->loc2, did_you_mean_member(n->name, t), "`%s` has nothing called `%s`", t->name, n->name);
    return &type_error;
  }
  bool named = false;
  for (int i = 0; i < n->arg_count; i++) named |= n->args[i].name != NULL;
  bool is_call = n->kind == N_METHOD;
  if (named || is_call != (methods[m].least >= 0) || (is_call && (n->arg_count < methods[m].least || n->arg_count > methods[m].most))) {
    check_args_only(n);
    error_at(n->loc, text_format("Use it like: %s", methods[m].usage), "`%s` is not used correctly", n->name);
    return &type_error;
  }
  n->method = methods[m].method;
  if (methods[m].changes) require_change(n->a);
  switch (n->method) {
    case M_TEXT_LENGTH: case M_LIST_LENGTH: case M_MAP_LENGTH: return &type_int;
    case M_TRIM: case M_UPPER: case M_LOWER: return &type_string;
    case M_TEXT_CONTAINS: case M_STARTS_WITH: case M_ENDS_WITH: check_arg(n, 0, &type_string); return &type_bool;
    case M_SPLIT: check_arg(n, 0, &type_string); return list_of(&type_string);
    case M_REPLACE:
      check_arg(n, 0, &type_string);
      check_arg(n, 1, &type_string);
      return &type_string;
    case M_ADD: check_arg(n, 0, t->item); return &type_nothing;
    case M_LIST_REMOVE: check_arg(n, 0, &type_int); return &type_nothing;
    case M_LIST_GET: check_arg(n, 0, &type_int); return optional_of(t->item);
    case M_LIST_CONTAINS:
      check_arg(n, 0, t->item);
      if (!can_compare(t->item)) error_at(n->loc, NULL, "Functions cannot be compared");
      return &type_bool;
    case M_EACH: {
      Type *simple = plain(want), *result = check_item_fn(n, t->item, simple && simple->kind == TY_LIST ? simple->item : NULL, methods[m].usage);
      return result->kind == TY_ERROR ? result : list_of(result);
    }
    case M_FILTER: check_item_fn(n, t->item, &type_bool, methods[m].usage); return t;
    case M_SORT: {
      Type *key = n->arg_count ? check_item_fn(n, t->item, NULL, methods[m].usage) : t->item;
      if (!is_number(key) && key->kind != TY_STRING && !has_error(key))
        error_at(n->loc, "Say what to sort by, like: people.sort((person) => person.name)", "Only numbers and text can be put in order, but this is `%s`", key->name);
      return t;
    }
    case M_JOIN:
      if (t->item->kind != TY_STRING) error_at(n->loc, "Turn the items into text first: list.map((item) => \"{item}\").join(\", \")", "`join` is for a list of text, but this is `%s`", t->name);
      check_arg(n, 0, &type_string);
      return &type_string;
    case M_MAP_GET: check_arg(n, 0, t->key); return optional_of(t->item);
    case M_SET:
      check_arg(n, 0, t->key);
      check_arg(n, 1, t->item);
      return &type_nothing;
    case M_MAP_REMOVE: check_arg(n, 0, t->key); return &type_nothing;
    case M_HAS: check_arg(n, 0, t->key); return &type_bool;
    default: return list_of(t->key);
  }
}

static Type *check_class_member(Node *n, Class *c) {
  Field *f = find_field(c, n->name);
  Fn *fn = find_method(c, n->name);
  if (f) {
    if (f->is_private && f->class != current_class) error_at(n->loc2, NULL, "`%s` is private, so it can only be used inside `%s`", f->name, f->class->name);
    if (n->kind == N_FIELD) return f->type;
    Node *field = new_node(N_FIELD, (Loc){n->loc.pos, n->loc2.pos + n->loc2.len - n->loc.pos});
    field->name = n->name;
    field->loc2 = n->loc2;
    field->a = n->a;
    field->type = f->type;
    n->kind = N_CALL_VALUE;
    n->a = field;
    return check_value_call(n);
  }
  if (!fn) {
    check_args_only(n);
    error_at(n->loc2, did_you_mean_member(n->name, c->type), "`%s` has nothing called `%s`", c->name, n->name);
    return &type_error;
  }
  if (n->kind == N_FIELD) {
    error_at(n->loc, text_format("To call it, write: %s(...)", source_of(n)), "`%s` is a function, not a value", n->name);
    return &type_error;
  }
  if (fn->is_private && fn->class != current_class) error_at(n->loc2, NULL, "`%s` is private, so it can only be used inside `%s`", fn->name, fn->class->name);
  n->fn = fn;
  n->class = c;
  if (fn->is_async) takes_time(n, source_of(&(Node){.loc = {n->loc.pos, n->loc2.pos + n->loc2.len - n->loc.pos}}));
  check_inputs(n, fn);
  if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
  return fn->result;
}

// int.parse, Payment.cash and other names that are not values themselves.
static Type *check_named_member(Node *n) {
  const char *name = n->a->name;
  Type *number = !strcmp(name, "int") ? &type_int : !strcmp(name, "float") ? &type_float : !strcmp(name, "decimal") ? &type_decimal : NULL;
  Enum *e = find_enum(name);
  if (!strcmp(name, "db")) return check_db(n);
  if (number) {
    if (strcmp(n->name, "parse") || n->kind != N_METHOD || n->arg_count != 1 || n->args[0].name) {
      check_args_only(n);
      error_at(n->loc, text_format("To read a number from text, write: %s.parse(text)", name), "`%s.%s` is not used correctly", name, n->name);
      return number;
    }
    n->method = M_PARSE;
    n->a = NULL;
    check_arg(n, 0, &type_string);
    can_fail(n, text_format("`%s.parse`", name));
    return number;
  }
  if (e) {
    const char *best = NULL;
    int limit = 3, k = 0;
    for (; k < e->choice_count && strcmp(e->choices[k].name, n->name); k++) closer(n->name, e->choices[k].name, &best, &limit);
    if (k == e->choice_count) {
      check_args_only(n);
      error_at(n->loc2, best ? text_format("Did you mean `%s`?", best) : NULL, "`%s` has no choice called `%s`", name, n->name);
      return e->type;
    }
    Fn *make = &e->choices[k].make;
    if (n->kind == N_METHOD && !make->input_count) {
      check_args_only(n);
      error_at(n->loc, text_format("Write only: %s.%s", name, n->name), "`%s` holds no values", n->name);
      return e->type;
    }
    if (n->kind == N_FIELD && make->input_count) {
      error_at(n->loc, text_format("Write it like: %s.%s(%s: ...)", name, n->name, make->inputs[0].name), "`%s` needs its values", n->name);
      return e->type;
    }
    n->kind = N_CHOICE;
    n->a = NULL;
    n->op = k;
    n->fn = make;
    check_inputs(n, make);
    return e->type;
  }
  check_args_only(n);
  int stage = planned_stage(name);
  if (stage) error_at(n->a->loc, "See README.md for the stages.", "`%s` is planned for stage %d and is not built yet", name, stage);
  else error_at(n->a->loc, text_format("Make an object first, like: let item = %s(...)", name), "`%s` is a class, not an object", name);
  return &type_error;
}

static Type *check_member(Node *n, Type *want) {
  Node *a = n->a;
  if (a->kind == N_NAME && !find_var(a->name) && !n->flag &&
      (find_enum(a->name) || find_class(a->name) || !strcmp(a->name, "int") || !strcmp(a->name, "float") || !strcmp(a->name, "decimal") || (planned_stage(a->name) && !find_fn(a->name))))
    return check_named_member(n);
  Type *t = check_needed(a, NULL);
  if (n->flag && t->kind == TY_OPTIONAL) {
    // Checks `.name` on a value that stands for the part that is not null.
    Node *safe = new_node(N_TEMP, a->loc), *member = new_node(n->kind, n->loc);
    safe->type = t->item;
    *member = *n;
    member->flag = false;
    member->a = safe;
    if (awaited == n) awaited = member;
    *n = (Node){.kind = N_SAFE, .loc = n->loc, .a = a, .b = member, .c = safe};
    Safe *before = safe_names;
    t = member->type = check_member(member, want);
    safe_in_both(before);
    return t->kind == TY_NOTHING ? t : optional_of(t);
  }
  if (n->flag && !has_error(t) && t->kind != TY_NULL) error_at(n->loc, "Use `.` instead.", "This is never `null` here, so `?.` is not needed");
  if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) {
    may_be_null(a);
    t = &type_error;
  }
  if (t->kind == TY_CLASS) return check_class_member(n, t->class);
  if (t->kind == TY_STRING || t->kind == TY_LIST || t->kind == TY_MAP) return check_builtin_member(n, t, want);
  check_args_only(n);
  if (!has_error(t)) error_at(n->loc2, a->kind == N_FN_VALUE ? text_format("To call it, write: %s(...)", a->name) : NULL, "`%s` has nothing called `%s`", t->name, n->name);
  return &type_error;
}

static Type *check_index(Node *n) {
  Type *t = check_needed(n->a, NULL);
  Type *key = t->kind == TY_MAP ? t->key : t->kind == TY_LIST ? &type_int : NULL;
  check_needed(n->b, key);
  if (key) {
    require(n->b, key);
    return t->kind == TY_MAP ? optional_of(t->item) : t->item;
  }
  if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) may_be_null(n->a);
  else if (!has_error(t))
    error_at(n->loc, t->kind == TY_STRING ? "To get the letters, write: text.split(\"\")" : NULL, "`[ ]` is for lists and maps, but this is `%s`", t->name);
  return &type_error;
}

// ---------- Short functions ----------

static Type *check_lambda(Node *n, Type *want) {
  Fn *fn = n->fn;
  Type *w = want && want->kind == TY_FN ? want : NULL;
  if (w && w->input_count != fn->input_count) {
    error_at(n->loc, NULL, "This function should take %d input%s, but it takes %d", w->input_count, w->input_count == 1 ? "" : "s", fn->input_count);
    w = NULL;
  }
  Fn *outer = current;
  Node *outer_loop = current_loop;
  Handler outer_handler = handler;
  bool seen = fail_seen;
  int start = name_count;
  Safe *before = safe_names;
  fn->outer = outer;
  fn->result = w ? w->result : NULL;
  fn->open_fails = !w;
  fn->fails = w && w->fails;
  current = fn;
  current_loop = NULL;
  handler = NOT_HANDLED;
  LIST_ADD(program->lambdas, program->lambda_count, program->lambda_cap, fn);

  Type **inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
  for (int i = 0; i < fn->input_count; i++) {
    Input *input = &fn->inputs[i];
    if (!input->type && w) input->type = w->inputs[i];
    if (!input->type) {
      error_at(input->loc, text_format("Write it like: (%s: int) => ...", input->name), "The type of `%s` is not known here", input->name);
      input->type = &type_error;
    }
    inputs[i] = input->type;
    input->var = declare(input->name, input->loc, input->type, VAR_INPUT);
  }
  Node *line = fn->is_line ? fn->body->items[0] : NULL;
  if (line && line->kind == N_EXPR && (!fn->result || fn->result->kind != TY_NOTHING)) {
    Type *t = check_value(line->a, fn->result);
    if (!fn->result && t->kind == TY_NULL) {
      error_at(line->loc, NULL, "This function only gives `null`, so its type is not known");
      t = &type_error;
    }
    if (!fn->result) fn->result = t;
    if (t->kind != TY_NOTHING) line->kind = N_RETURN, require(line->a, fn->result);
    else if (fn->result->kind != TY_NOTHING) error_at(line->loc, NULL, "This function must give back a `%s`, but this gives nothing", fn->result->name);
  } else {
    check_block(fn->body);
    if (!fn->result) fn->result = &type_nothing;
    if (fn->result->kind != TY_NOTHING && !has_error(fn->result) && !leaves(fn->body))
      error_at(n->loc, "Make sure every path ends with `return`.", "This function must give back a `%s`, but it can end without `return`", fn->result->name);
  }
  end_names(start);
  safe_names = before;
  current = outer;
  current_loop = outer_loop;
  handler = outer_handler;
  fail_seen = seen;
  return fn_type(inputs, fn->input_count, fn->result, fn->fails);
}

static Type *check_name(Node *n) {
  Var *var = n->var = find_var(n->name);
  if (var) {
    use_var(var);
    return is_safe(var) ? var->type->item : var->type;
  }
  Fn *fn = find_fn(n->name);
  if (fn) {
    n->kind = N_FN_VALUE;
    n->fn = fn;
    fn->used_as_value = true;
    if (fn->is_async) error_at(n->loc, text_format("To call it, write: await %s(...)", fn->name), "An `async fn` cannot be used as a value yet");
    Type **inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
    for (int i = 0; i < fn->input_count; i++) inputs[i] = fn->inputs[i].type;
    return fn_type(inputs, fn->input_count, fn->result, fn->fails);
  }
  int stage = planned_stage(n->name);
  Enum *e = find_enum(n->name);
  if (find_builtin(n->name)) error_at(n->loc, text_format("To call it, write: %s(...)", n->name), "`%s` is a function, not a value", n->name);
  else if (!strcmp(n->name, "this")) error_at(n->loc, NULL, "`this` can only be used inside a class");
  else if (find_class(n->name)) error_at(n->loc, text_format("To make an object, write: %s(...)", n->name), "`%s` is a class, not a value", n->name);
  else if (e) error_at(n->loc, text_format("Pick one of its choices, like: %s.%s", n->name, e->choices[0].name), "`%s` is an enum, not a value", n->name);
  else if (!strcmp(n->name, "db")) error_at(n->loc, DB_HELP, "`db` is not a value");
  else if (stage) error_at(n->loc, "See README.md for the stages.", "`%s` is planned for stage %d and is not built yet", n->name, stage);
  else if (current_class && find_field(current_class, n->name)) error_at(n->loc, text_format("Write: this.%s", n->name), "`%s` does not exist here", n->name);
  else error_at(n->loc, is_loose_name(n->name) ? LOOSE_HELP : did_you_mean(n->name, false), "`%s` does not exist here", n->name);
  return &type_error;
}

static Type *check_value(Node *n, Type *want) {
  Type *t = &type_error, *simple = plain(want);
  unsigned __int128 digits;
  switch (n->kind) {
    case N_INT:
      t = simple && is_number(simple) ? simple : &type_int;
      // -9223372036854775808 is handled together with its minus sign below.
      if (t->kind == TY_INT && (!parse_decimal(n->name, &digits) || digits / 1000000000000u > INT64_MAX))
        error_at(n->loc, "The largest int is 9223372036854775807.", "This number is too big for `int`");
      if (t->kind == TY_DECIMAL && !parse_decimal(n->name, &digits)) error_at(n->loc, NULL, "This number is too big for `decimal`");
      break;
    case N_FLOAT:
      t = simple && simple->kind == TY_DECIMAL ? simple : &type_float;
      if (t->kind == TY_DECIMAL && !parse_decimal(n->name, &digits))
        error_at(n->loc, "A decimal keeps up to 12 digits after the point.", "This number does not fit in `decimal`");
      break;
    case N_BOOL: t = &type_bool; break;
    case N_NULL: t = &type_null; break;
    case N_TEXT: t = &type_string; break;
    case N_TEMP: t = n->type; break;
    case N_STRING:
      for (int i = 0; i < n->item_count; i++) check_needed(n->items[i], NULL), require_text(n->items[i]);
      t = &type_string;
      break;
    case N_AWAIT: t = check_await(n, want); break;
    case N_HTML: t = check_html(n); break;
    case N_SQL:
      check_sql(n);
      error_at(n->loc, DB_HELP, "`sql` can only be used inside a call of `db`");
      break;
    case N_LIST: t = check_list(n, simple); break;
    case N_MAP: t = check_map(n, simple); break;
    case N_NAME: t = check_name(n); break;
    case N_CALL: t = check_call(n); break;
    case N_CALL_VALUE:
      check_needed(n->a, NULL);
      t = check_value_call(n);
      break;
    case N_SUPER: t = check_super(n); break;
    case N_FIELD: case N_METHOD: t = check_member(n, want); break;
    case N_INDEX: t = check_index(n); break;
    case N_LAMBDA: t = check_lambda(n, simple); break;
    case N_TRY: t = check_try(n, want); break;
    case N_CATCH: t = check_catch(n, want, true); break;
    case N_NOT:
      check_condition(n->a);
      t = &type_bool;
      break;
    case N_NEGATE:
      if (n->a->kind == N_INT && !strcmp(n->a->name, "9223372036854775808") && (!simple || !is_number(simple) || simple->kind == TY_INT)) {
        n->a->type = t = &type_int;
        break;
      }
      t = check_needed(n->a, simple);
      if (!has_error(t) && !is_number(t)) {
        if (t->kind == TY_OPTIONAL) may_be_null(n->a);
        else error_at(n->loc, NULL, "`-` is only for numbers, but this is `%s`", t->name);
        t = &type_error;
      }
      break;
    case N_BINARY: t = check_binary(n, simple); break;
    case N_DEFAULT: t = check_default(n, simple); break;
    case N_IF: t = check_if(n, want, true); break;
    case N_MATCH: t = check_match(n, want, true); break;
    default: break;
  }
  return n->type = t;
}

// ---------- Statements ----------

static void check_set(Node *n) {
  Node *place = n->b;
  Type *type;
  if (place->kind == N_NAME) {
    Var *var = place->var = find_var(place->name);
    if (!var) {
      const char *help = did_you_mean(place->name, false);
      if (current_class && find_field(current_class, place->name)) help = text_format("Write: this.%s = ...", place->name);
      else if (is_loose_name(place->name)) help = LOOSE_HELP;
      error_at(place->loc, help ? help : text_format("To make it, write: var %s = ...", place->name), "`%s` does not exist here", place->name);
      check_value(n->a, NULL);
      return;
    }
    use_var(var);
    type = place->type = n->op == '=' ? var->type : is_safe(var) ? var->type->item : var->type;
    require_change(place);
  } else {
    if (place->kind == N_FIELD && place->flag) error_at(place->loc, "Check it first: if user != null { ... }", "`?.` cannot be used on the left of `=`");
    type = check_value(place, NULL);
    if (place->kind == N_FIELD || place->kind == N_INDEX) require_change(place);
    else if (!has_error(type)) error_at(place->loc, NULL, "This cannot be set");
    if (place->kind == N_INDEX && place->a->type->kind == TY_MAP) {
      type = place->a->type->item;
      if (n->op != '=') error_at(place->loc, "Write it like: counts[key] = (counts[key] ?? 0) + 1", "This key may not be in the map yet");
    }
  }
  if (n->op != '=') { // x += 1 means x = x + 1
    static const char signs[] = "+-*/";
    Node *old = new_node(N_TEMP, place->loc), *sum = new_node(N_BINARY, n->loc);
    old->type = type;
    sum->op = signs[n->op - T_ADD_SET];
    sum->a = old;
    sum->b = n->a;
    n->a = sum;
    n->c = old;
    n->op = '=';
    if (place->kind == N_NAME) type = place->var->type;
  }
  Type *is = check_needed(n->a, type);
  require(n->a, type);
  if (place->kind == N_NAME) {
    make_unsafe(place->var);
    if (is->kind != TY_OPTIONAL && is->kind != TY_NULL && !has_error(is)) make_safe(place->var);
  }
}

static void check_loop(Node *n) {
  int start = name_count;
  Node *outer = current_loop;
  current_loop = &loop_header;
  if (n->kind == N_FOR) {
    if (n->op == FOR_RANGE) {
      check_needed(n->a, &type_int);
      check_needed(n->b, &type_int);
      require(n->a, &type_int);
      require(n->b, &type_int);
      n->var = declare(n->name, n->loc, &type_int, VAR_LOOP);
    } else {
      Type *t = check_needed(n->a, NULL), *first = &type_error, *second = &type_error;
      if (t->kind == TY_MAP) {
        n->op = FOR_MAP;
        first = t->key;
        second = t->item;
        if (!n->name2) error_at(n->loc, "Write it like: for key, value in map { }", "A loop over a map needs two names");
      } else if (t->kind == TY_LIST) {
        first = n->name2 ? &type_int : t->item;
        second = t->item;
      } else if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) {
        may_be_null(n->a);
      } else if (!has_error(t)) {
        error_at(n->a->loc, t->kind == TY_STRING ? "For each letter, write: for letter in text.split(\"\") { }" : t->kind == TY_INT ? "To count, write: for i in 1..10 { }" : NULL,
                 "`for` goes through a list or a map, but this is `%s`", t->name);
      }
      n->var = declare(n->name, n->loc, first, VAR_LOOP);
      if (n->name2) n->var2 = declare(n->name2, n->loc2, second, VAR_LOOP);
    }
  }
  // The loop may run again after its own changes.
  forget_changed(n);
  Safe *before = safe_names;
  if (n->kind == N_WHILE) {
    check_condition(n->a);
    learn(n->a, true);
  }
  current_loop = n;
  check_block(n->kind == N_WHILE ? n->b : n->c);
  current_loop = outer;
  safe_names = before;
  if (n->kind == N_WHILE && !n->flag) learn(n->a, false);
  end_names(start);
}

// Does this do something, so that its value may be left unused?
static bool does_something(const Node *n) {
  switch (n->kind) {
    case N_CALL: return n->builtin == B_NONE || n->builtin == B_PRINT || n->builtin >= B_EXPECT;
    case N_CALL_VALUE: case N_SUPER: return true;
    case N_DB: return n->op == DB_RUN || n->op == DB_INSERT;
    case N_METHOD: return n->fn || n->type->kind == TY_NOTHING;
    case N_TRY: case N_CATCH: return does_something(n->a);
    case N_SAFE: return does_something(n->b);
    default: return false;
  }
}

static void check_expression(Node *n) {
  Node *a = n->a;
  if (a->kind == N_IF) a->type = check_if(a, NULL, false);
  else if (a->kind == N_MATCH) a->type = check_match(a, NULL, false);
  else {
    if (a->kind == N_CATCH) a->type = check_catch(a, NULL, false); else check_value(a, NULL);
    if (does_something(a) || has_error(a->type)) return;
    const Node *inside = a;
    while (inside->kind == N_TRY || inside->kind == N_CATCH) inside = inside->a;
    const char *help = a->kind == N_BINARY && a->op == T_EQ ? "To set a value, use one `=`." : "Save it with `let`, or remove it.";
    if (inside->method == M_SORT) help = "`sort` gives a new list. Save it, like: names = names.sort()";
    error_at(n->loc, help, "This value is not used");
  }
}

static void check_return(Node *n) {
  if (!current) {
    error_at(n->loc, NULL, "`return` cannot be used in a default value");
    if (n->a) check_value(n->a, NULL);
    return;
  }
  const char *what = current->is_test ? "test" : "function";
  if (n->a && !current->result) { // the first `return` of a short function decides its type
    Type *t = check_needed(n->a, NULL);
    if (t->kind == TY_NULL) error_at(n->a->loc, NULL, "This function only gives `null`, so its type is not known"), t = &type_error;
    current->result = t;
  } else if (n->a) {
    Type *t = check_needed(n->a, current->result);
    if (current->is_page && !has_error(t)) error_at(n->a->loc, "Write only `return` to end the page.", "A page does not give a value back");
    else if (current->is_api && current->result->kind == TY_NOTHING && !has_error(t))
      error_at(n->a->loc, text_format("Add the result type after the inputs: (...): %s", t->name), "This `api` does not give a value back");
    else if (current->result->kind == TY_NOTHING && !has_error(t))
      error_at(n->a->loc, current->is_test || current->is_short ? NULL : text_format("Add the result type: fn %s(...): %s", current->name, t->name), "This %s does not give a value back", what);
    else if (current->result->kind != TY_NOTHING) require(n->a, current->result);
  } else if (!current->result) {
    current->result = &type_nothing;
  } else if (current->result->kind != TY_NOTHING) {
    error_at(n->loc, NULL, "This `return` needs a `%s` value", current->result->name);
  }
}

static void check_statement(Node *n) {
  switch (n->kind) {
    case N_LET: {
      Type *t = check_needed(n->a, n->declared);
      bool safe = t->kind != TY_OPTIONAL && t->kind != TY_NULL && !has_error(t);
      if (n->declared) require(n->a, n->declared), t = n->declared;
      if (t->kind == TY_NULL) {
        error_at(n->a->loc, text_format("Write the type, like: %s %s: string? = null", n->flag ? "var" : "let", n->name), "`null` alone does not say what `%s` can hold", n->name);
        t = &type_error;
      }
      n->var = declare(n->name, n->loc, t, n->flag ? VAR_VAR : VAR_LET);
      if (safe) make_safe(n->var);
      break;
    }
    case N_SET: check_set(n); break;
    case N_EXPR: check_expression(n); break;
    case N_WHILE: case N_FOR: check_loop(n); break;
    case N_BREAK: case N_CONTINUE:
      if (!current_loop) error_at(n->loc, NULL, "`%s` can only be used inside a loop", n->kind == N_BREAK ? "break" : "continue");
      else if (current_loop == &loop_header) error_at(n->loc, "Move it inside the { } of the loop.", "`%s` cannot be used in the first line of a loop", n->kind == N_BREAK ? "break" : "continue");
      else if (n->kind == N_BREAK) current_loop->flag = true;
      break;
    case N_RETURN: check_return(n); break;
    case N_FAIL:
      if (n->a->kind == N_CALL && !strcmp(n->a->name, "PublicError") && n->a->arg_count == 1 && !n->a->args[0].name) {
        n->flag = true;
        n->a = n->a->args[0].value;
      }
      check_needed(n->a, &type_string);
      require(n->a, &type_string);
      must_say_fails(n->loc, "`fail`");
      break;
    default: break;
  }
}

static void check_block(Node *block) {
  int start = name_count;
  for (int i = 0; i < block->item_count; i++) check_statement(block->items[i]);
  end_names(start);
}

static void check_fn(Fn *fn) {
  current = fn;
  current_class = fn->class;
  safe_names = NULL;
  if (fn->class) fn->this_var = declare("this", fn->loc, fn->class->type, VAR_INPUT);
  for (int i = 0; i < fn->input_count; i++) fn->inputs[i].var = declare(fn->inputs[i].name, fn->inputs[i].loc, fn->inputs[i].type, VAR_INPUT);
  check_block(fn->body);
  if (fn->result->kind != TY_NOTHING && !leaves(fn->body))
    error_at(fn->loc, "Make sure every path ends with `return`.", "`%s` must give back a `%s`, but it can end without `return`", fn->name, fn->result->name);
  current = NULL;
  current_class = NULL;
  end_names(0);
}

static void check_default_value(Default *d) {
  current_default = d;
  check_needed(d->value, d->type);
  require(d->value, d->type);
  current_default = NULL;
  end_names(0);
}

// A default value that needs itself would never be ready.
static void check_default_order(Default *d) {
  d->order = 1;
  for (int i = 0; i < d->use_count; i++) {
    if (d->uses[i]->order == 0) check_default_order(d->uses[i]);
    else if (d->uses[i]->order == 1) error_at(d->loc, "Give the value yourself in one of the calls.", "The default value of `%s` needs itself, so it can never be worked out", d->name);
  }
  d->order = 2;
}

static void check_input_names(const Fn *fn) {
  for (int i = 0; i < fn->input_count; i++)
    for (int k = 0; k < i; k++)
      if (!strcmp(fn->inputs[i].name, fn->inputs[k].name)) {
        error_at(fn->inputs[i].loc, "Choose another name.", "There are two inputs called `%s`", fn->inputs[i].name);
        break;
      }
}

// ---------- Classes and enums ----------

static Class *find_class_named(Name name, bool is_interface) {
  Class *c = strcmp(name.name, "Error") ? find_class(name.name) : &error_class;
  if (!c || c == &error_class) {
    if (c) error_at(name.loc, NULL, "`Error` cannot be a parent");
    else error_at(name.loc, NULL, "There is no %s called `%s`", is_interface ? "interface" : "class", name.name);
    return NULL;
  }
  if (c->is_interface == is_interface) return c;
  if (is_interface) error_at(name.loc, text_format("Write: extends %s", name.name), "`%s` is a class, not an interface", name.name);
  else error_at(name.loc, text_format("Write: implements %s", name.name), "`%s` is an interface, not a class", name.name);
  return NULL;
}

// What is different between two functions that must match? NULL when nothing is.
static const char *difference(const Fn *fn, const Fn *wanted) {
  if (fn->input_count != wanted->input_count) return text_format("it must take %d input%s", wanted->input_count, wanted->input_count == 1 ? "" : "s");
  for (int i = 0; i < fn->input_count; i++) {
    if (fn->inputs[i].type != wanted->inputs[i].type) return text_format("the input `%s` must be `%s`", fn->inputs[i].name, wanted->inputs[i].type->name);
    if (strcmp(fn->inputs[i].name, wanted->inputs[i].name)) return text_format("the input `%s` must be called `%s`", fn->inputs[i].name, wanted->inputs[i].name);
  }
  bool same = fn->result == wanted->result || (is_counted(fn->result) && is_counted(wanted->result) && fits_type(fn->result, wanted->result));
  if (!same) return wanted->result->kind == TY_NOTHING ? "it must give nothing back" : text_format("it must give back `%s`", wanted->result->name);
  if (fn->is_async != wanted->is_async) return wanted->is_async ? "it must be an `async fn`" : "it must not be `async`";
  if (fn->fails && !wanted->fails) return "it must not say `fails`";
  return NULL;
}

static void check_class(Class *c) {
  if (c->order == 2) return;
  c->order = 1;
  if (c->parent_name.name) c->parent = find_class_named(c->parent_name, false);
  if (c->parent) {
    if (c->parent->order == 1) {
      error_at(c->parent_name.loc, NULL, "`%s` cannot extend itself", c->name);
      c->parent = NULL;
    } else {
      check_class(c->parent);
    }
  }
  Field **own = c->fields, **all = NULL;
  int own_count = c->field_count, count = 0, cap = 0, input_cap = 0;
  for (int i = 0; c->parent && i < c->parent->field_count; i++) LIST_ADD(all, count, cap, c->parent->fields[i]);
  for (int i = 0; i < own_count; i++) {
    for (int k = 0; k < count; k++)
      if (!strcmp(all[k]->name, own[i]->name)) {
        error_at(own[i]->loc, "Choose another name.", "The field `%s` already exists%s%s", own[i]->name, all[k]->class == c ? "" : " in ", all[k]->class == c ? "" : all[k]->class->name);
        break;
      }
    LIST_ADD(all, count, cap, own[i]);
  }
  c->fields = all;
  c->field_count = count;
  for (int i = 0; i < count; i++) {
    Field *f = all[i];
    if (f->is_private && f->fallback) continue; // set by the class itself
    LIST_ADD(c->make.inputs, c->make.input_count, input_cap, ((Input){.name = f->name, .loc = f->loc, .type = f->type, .fallback = f->fallback}));
  }
  c->interfaces = mem(sizeof *c->interfaces * (size_t)(c->interface_count + 1));
  int found = 0;
  for (int i = 0; i < c->interface_count; i++) {
    Class *interface = find_class_named(c->interface_names[i], true);
    if (interface) c->interface_names[found] = c->interface_names[i], c->interfaces[found++] = interface;
  }
  c->interface_count = found;
  for (int i = 0; i < c->method_count; i++) {
    Fn *fn = c->methods[i], *old = c->parent ? find_method(c->parent, fn->name) : NULL;
    for (int k = 0; k < i; k++)
      if (!strcmp(c->methods[k]->name, fn->name)) {
        error_at(fn->loc, "Choose another name.", "The function `%s` already exists on line %d", fn->name, line_of(c->methods[k]->loc.pos));
        break;
      }
    if (find_field(c, fn->name)) error_at(fn->loc, "Choose another name.", "`%s` is already the name of a field", fn->name);
    if (old && old->is_private) error_at(fn->loc, "Choose another name.", "`%s` is already a private function of `%s`", fn->name, old->class->name);
    else if (old && !fn->is_override) error_at(fn->loc, text_format("To replace it, write: override fn %s", fn->name), "The parent `%s` already has a function called `%s`", old->class->name, fn->name);
    else if (!old && fn->is_override) error_at(fn->loc, "Remove `override`.", c->parent ? "The parent has no function called `%s`" : "`%s` has nothing to override, because this class has no parent", fn->name);
    else if (old && fn->is_private) error_at(fn->loc, NULL, "`%s` replaces a function that is not private, so it cannot be private", fn->name);
    else if (old && difference(fn, old)) error_at(fn->loc, NULL, "`%s` does not match the one in `%s`: %s", fn->name, old->class->name, difference(fn, old));
  }
  for (int i = 0; i < own_count; i++)
    if (c->parent && find_method(c->parent, own[i]->name)) error_at(own[i]->loc, "Choose another name.", "`%s` is already the name of a function in the parent", own[i]->name);
  c->order = 2;
}

static void check_interfaces(Class *c) {
  for (int i = 0; i < c->interface_count; i++)
    for (int k = 0; k < c->interfaces[i]->method_count; k++) {
      Fn *wanted = c->interfaces[i]->methods[k], *fn = find_method(c, wanted->name);
      if (!fn) error_at(c->interface_names[i].loc, text_format("Add: fn %s", source_of(&(Node){.loc = wanted->loc})), "`%s` needs the function `%s`, because `%s` lists it", c->name, wanted->name, c->interfaces[i]->name);
      else if (fn->is_private) error_at(fn->loc, NULL, "`%s` is listed in `%s`, so it cannot be private", fn->name, c->interfaces[i]->name);
      else if (difference(fn, wanted)) error_at(fn->loc, NULL, "`%s` does not match the one in `%s`: %s", fn->name, c->interfaces[i]->name, difference(fn, wanted));
    }
}

static void add_global(Global g) {
  static const char *const taken[] = {"int", "float", "decimal", "bool", "string", "bytes", "Error", "PublicError", "html"};
  bool is_taken = find_builtin(g.name) != B_NONE;
  for (size_t i = 0; i < sizeof taken / sizeof *taken; i++) is_taken |= !g.fn && !strcmp(taken[i], g.name);
  Global *old = find_global(g.name);
  if (is_taken) error_at(g.loc, "Choose another name.", "`%s` is already part of the language", g.name);
  else if (old) error_at(g.loc, "Choose another name.", "%s `%s` already exists on line %d", old->fn ? "The function" : old->class ? "The class" : "The enum", g.name, line_of(old->loc.pos));
  if (is_taken || old) return;
  unsigned place = hash_text(g.name) % TABLE_SIZE;
  Global *copy = mem(sizeof *copy);
  *copy = g;
  copy->next = globals[place];
  globals[place] = copy;
}

// ---------- Tables, apis and pages ----------

static void check_table(Table *t) {
  Class *c = find_class(t->class_name.name);
  if (!c) {
    error_at(t->class_name.loc, NULL, "There is no class called `%s`", t->class_name.name);
    return;
  }
  for (int i = 0; i < program->table_count && program->tables[i] != t; i++) {
    if (!strcmp(program->tables[i]->name, t->name)) error_at(t->loc, "Choose another name.", "The table `%s` already exists on line %d", t->name, line_of(program->tables[i]->loc.pos));
    if (program->tables[i]->class == c) error_at(t->class_name.loc, "Make another class for the second table.", "`%s` already has the table `%s`", c->name, program->tables[i]->name);
  }
  if (strlen(t->name) > 63 || !strncmp(t->name, "sqlite_", 7)) error_at(t->loc, "Choose another name.", "A table name can have at most 63 letters, and cannot start with `sqlite_`");
  if (!fits_database(c, t->class_name.loc)) return;
  t->class = c;
  t->auto_field = -1;
  TableField *fields = mem(sizeof *fields * (size_t)c->field_count);
  for (int i = 0; i < c->field_count; i++) fields[i].name = c->fields[i]->name;
  for (int i = 0; i < t->field_count; i++) {
    TableField *f = &t->fields[i];
    int k = 0;
    while (k < c->field_count && strcmp(c->fields[k]->name, f->name)) k++;
    if (k == c->field_count) {
      error_at(f->loc, did_you_mean_member(f->name, c->type), "`%s` has no field called `%s`", c->name, f->name);
      continue;
    }
    Type *type = c->fields[k]->type;
    bool is_text = plain(type)->kind == TY_STRING;
    if (fields[k].loc.len) error_at(f->loc, "Put everything on one line, like: email: unique, max 255", "The field `%s` is written twice", f->name);
    fields[k] = *f;
    if (f->is_auto) {
      if (type != &type_int || f->references) error_at(f->loc, NULL, "The `auto` field `%s` must be a plain `int`", f->name);
      if (t->auto_field >= 0) error_at(f->loc, NULL, "A table can have only one `auto` field");
      t->auto_field = k;
    }
    if (f->max && !is_text) error_at(f->max_loc, NULL, "`max` is only for `string`, but `%s` is `%s`", f->name, type->name);
    if (f->is_unique && is_text && (!f->max || f->max > 768)) error_at(f->loc, text_format("Write it like: %s: unique, max 255", f->name), "A `unique` string needs a `max` of 768 or less");
    if (f->references && plain(type)->kind != TY_INT) error_at(f->loc, NULL, "`%s` points to another table, so it must be `int`", f->name);
  }
  t->fields = fields;
  t->field_count = c->field_count;
  if (t->auto_field < 0) error_at(t->loc, "Add a line like: id: auto", "The table `%s` needs one `auto` field", t->name);
}

static void check_tables(void) {
  for (int i = 0; i < program->table_count; i++) check_table(program->tables[i]);
  for (int i = 0; i < program->table_count; i++) {
    Table *t = program->tables[i];
    for (int k = 0; t->class && k < t->field_count; k++) {
      bool found = !t->fields[k].references;
      for (int j = 0; j < program->table_count; j++) found |= !found && !strcmp(program->tables[j]->name, t->fields[k].references);
      if (!found) error_at(t->fields[k].references_loc, NULL, "There is no table called `%s`", t->fields[k].references);
    }
  }
}

// Can this be sent as JSON? Gives the type that cannot, or NULL.
static const Type *not_for_json(Type *t) {
  const Type *bad = NULL;
  if (t->kind == TY_FN || t->kind == TY_HTML || (t->kind == TY_CLASS && t->class->is_interface)) return t;
  if (t->visiting) return NULL;
  t->visiting = true;
  if (t->item) bad = not_for_json(t->item);
  for (int i = 0; t->kind == TY_CLASS && !bad && i < t->class->field_count; i++) bad = not_for_json(t->class->fields[i]->type);
  for (int i = 0; t->kind == TY_ENUM && !bad && i < t->choices->choice_count; i++)
    for (int k = 0; !bad && k < t->choices->choices[i].make.input_count; k++) bad = not_for_json(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return bad;
}

// Are two paths the same, apart from the names of their inputs?
static bool same_path(const char *a, const char *b) {
  for (; *a && *b; a++, b++) {
    if (*a != *b) return false;
    if (*a == '{') {
      while (*a != '}') a++;
      while (*b != '}') b++;
    }
  }
  return *a == *b;
}

static void check_route(Route *r) {
  Fn *fn = r->fn;
  check_input_names(fn);
  bool *in_path = mem((size_t)fn->input_count + 1);
  for (const char *p = strchr(r->path, '{'); p; p = strchr(p + 1, '{')) {
    const char *name = text_copy(p + 1, strcspn(p + 1, "}"));
    int k = 0;
    while (k < fn->input_count && strcmp(fn->inputs[k].name, name)) k++;
    if (k == fn->input_count) error_at(r->path_loc, text_format("Add it to the inputs, like: (%s: int)", name), "`{%s}` in the path is not an input", name);
    else if (in_path[k]) error_at(r->path_loc, NULL, "`{%s}` is in the path twice", name);
    else if (fn->inputs[k].type->kind == TY_OPTIONAL || fn->inputs[k].fallback)
      error_at(fn->inputs[k].loc, "Remove the `?` or the default value.", "`%s` is always in the path, so it cannot be left out", name);
    in_path[k] = true;
  }
  for (int i = 0; i < fn->input_count; i++) {
    Type *t = fn->inputs[i].type;
    if (!has_error(t) && !is_simple_value(plain(t)))
      error_at(fn->inputs[i].loc, "For now, use bool, int, float, decimal or string.", "An input of type `%s` is planned for stage 4 and is not built yet", t->name);
  }
  const Type *bad = fn->is_api && !has_error(fn->result) ? not_for_json(fn->result) : NULL;
  if (bad) error_at(r->loc, "An `api` can answer with values, lists, maps, classes and enums.", "This `api` cannot answer with `%s`", bad->name);
  for (int i = 0; program->routes[i] != r; i++)
    if (!strcmp(program->routes[i]->method, r->method) && same_path(program->routes[i]->path, r->path)) {
      error_at(r->path_loc, "Change the path of one of them.", "%s %s already exists on line %d", r->method, r->path, line_of(program->routes[i]->loc.pos));
      break;
    }
}

static void check_routes(void) {
  for (int i = 0; i < program->route_count; i++) check_route(program->routes[i]);
}

// Connects each type name with its class or enum.
static void check_type_names(void) {
  Program *p = program;
  error_class = (Class){.name = "Error", .fields = error_fields, .field_count = 2, .order = 2};
  error_class.type = named_type("Error", (Loc){0, 1});
  error_class.type->kind = TY_CLASS;
  error_class.type->class = &error_class;
  for (int i = 0; i < p->fn_count; i++) add_global((Global){.name = p->fns[i]->name, .loc = p->fns[i]->loc, .fn = p->fns[i]});
  for (int i = 0; i < p->class_count; i++) {
    add_global((Global){.name = p->classes[i]->name, .loc = p->classes[i]->loc, .class = p->classes[i]});
    Type *t = p->classes[i]->type;
    if (t->kind == TY_NAMED) t->kind = TY_CLASS, t->class = p->classes[i];
  }
  for (int i = 0; i < p->enum_count; i++) {
    add_global((Global){.name = p->enums[i]->name, .loc = p->enums[i]->loc, .choices = p->enums[i]});
    Type *t = p->enums[i]->type;
    if (t->kind == TY_NAMED) t->kind = TY_ENUM, t->choices = p->enums[i];
  }
  for (int i = 0; each_type(i); i++) {
    Type *t = each_type(i);
    if (t->kind != TY_NAMED) continue;
    int stage = planned_stage(t->name), limit = 3;
    const char *best = NULL, *const basic[] = {"int", "float", "decimal", "bool", "string"};
    for (size_t k = 0; k < sizeof basic / sizeof *basic; k++) closer(t->name, basic[k], &best, &limit);
    for (int k = 0; k < p->class_count; k++) closer(t->name, p->classes[k]->name, &best, &limit);
    for (int k = 0; k < p->enum_count; k++) closer(t->name, p->enums[k]->name, &best, &limit);
    if (stage) error_at(t->loc, "See README.md for the stages.", "`%s` is planned for stage %d and is not built yet", t->name, stage);
    else error_at(t->loc, best ? text_format("Did you mean `%s`?", best) : "Types are int, float, decimal, bool, string, a list like [int], a map like {string: int}, and your own classes.", "`%s` is not a type", t->name);
    t->kind = TY_ERROR;
  }
  for (int i = 0; each_type(i); i++) {
    Type *t = each_type(i);
    if (t->kind == TY_MAP && !can_be_key(t->key)) error_at(t->loc, NULL, KEY_ERROR, t->key->name);
  }
}

void check(Program *p, Mode mode) {
  program = p;
  current = NULL;
  current_class = NULL;
  current_loop = NULL;
  handler = NOT_HANDLED;
  fail_seen = false;
  names = NULL;
  name_count = name_cap = next_id = 0;
  awaited = NULL;
  safe_names = NULL;
  current_default = NULL;
  memset(globals, 0, sizeof globals);
  memset(variables, 0, sizeof variables);
  check_type_names();
  for (int i = 0; i < p->class_count; i++) check_class(p->classes[i]);
  for (int i = 0; i < p->class_count; i++) check_interfaces(p->classes[i]);
  for (int i = 0; i < p->enum_count; i++)
    for (int k = 0; k < p->enums[i]->choice_count; k++) {
      Choice *choice = &p->enums[i]->choices[k];
      for (int j = 0; j < k; j++)
        if (!strcmp(p->enums[i]->choices[j].name, choice->name)) error_at(choice->loc, "Choose another name.", "`%s` already has a choice called `%s`", p->enums[i]->name, choice->name);
      check_input_names(&choice->make);
    }
  for (int i = 0; i < p->class_count; i++)
    for (int k = 0; k < p->classes[i]->method_count; k++) check_input_names(p->classes[i]->methods[k]);
  for (int i = 0; i < p->fn_count; i++) check_input_names(p->fns[i]);
  check_tables();
  check_routes();
  for (int i = 0; i < p->default_count; i++) check_default_value(p->defaults[i]);
  for (int i = 0; i < p->default_count; i++)
    if (!p->defaults[i]->order) check_default_order(p->defaults[i]);
  for (int i = 0; i < p->class_count; i++)
    for (int k = 0; k < p->classes[i]->method_count; k++)
      if (p->classes[i]->methods[k]->body) check_fn(p->classes[i]->methods[k]);
  for (int i = 0; i < p->fn_count; i++) check_fn(p->fns[i]);
  for (int i = 0; i < p->route_count; i++) check_fn(p->routes[i]->fn);
  for (int i = 0; i < p->test_count; i++) check_fn(p->tests[i]);

  Fn *start = find_fn("main");
  if (start && (start->input_count || start->result->kind != TY_NOTHING))
    error_at(start->loc, "Write it like: fn main() { }", "`main` takes no inputs and gives nothing back");
  if (!start && !p->route_count && mode == MODE_PROGRAM && !error_count)
    error_at((Loc){0, 1}, "Add some code, like: print(\"Hello\")", "This program has nothing to run");
}
