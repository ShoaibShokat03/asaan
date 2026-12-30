// int | string: a type for one of several kinds of values. Part of check.c.
// types.c makes the type (see union.h). A value goes in by itself, in `require`. It comes out with `match` and `is`.

// `int` or `string`
static const char *member_names(const Type *all, bool or_null) {
  Buf b = {0};
  int last = all->input_count - !or_null;
  for (int i = 0; i < all->input_count; i++) buf_format(&b, "%s`%s`", !i ? "" : i == last ? " or " : ", ", all->inputs[i]->name);
  if (or_null) buf_text(&b, " or `null`");
  return b.data;
}

static const char *take_out_help(const Node *n, const Type *member) {
  if (n->kind == N_NAME) return text_format("Check it first: if %s is %s { ... }. Or use `match`, with a line for each type.", n->name, member->name);
  return text_format("Save it with `let` and check it: if value is %s { ... }. Or use `match`, with a line for each type.", member->name);
}

// `n` is used as if it had one type.
static void needs_one_type(const Node *n) {
  const Type *all = plain(n->type);
  error_at(n->loc, take_out_help(n, all->inputs[0]), "This can be %s, so it cannot be used like this", member_names(all, n->type->kind == TY_OPTIONAL));
}

// For `require`: does `n` have several types where one is needed? Then the error is given here.
static bool need_one_type(const Node *n, Type *want) {
  Type *is = n->type, *simple = plain(want);
  if (is_union(plain(is)) && union_place(plain(is), simple) >= 0) {
    error_at(n->loc, take_out_help(n, simple), "This must be `%s`, but it can be %s", want->name, member_names(plain(is), is->kind == TY_OPTIONAL));
    return true;
  }
  bool lists = (simple->kind == TY_LIST && plain(is)->kind == TY_LIST) || (simple->kind == TY_MAP && plain(is)->kind == TY_MAP && is->key == simple->key);
  if (lists && is_union(plain(simple->item)) && goes_into(plain(is)->item, simple->item)) {
    error_at(n->loc, simple->kind == TY_LIST ? text_format("Make a list of the wider type, and add the items: let all: %s = []", simple->name) : text_format("Make a map of the wider type, and add the values: let all: %s = {}", simple->name), "This must be `%s`, but it is `%s`", want->name, is->name);
    return true;
  }
  return false;
}

static bool is_written_number(Node *n);
static bool has_point(Node *n);

// A written number or list takes the type that fits it best. For all other values it is the whole union.
static Type *type_for_value(Node *n, Type *all) {
  static const TypeKind whole_order[] = {TY_INT, TY_DECIMAL, TY_FLOAT}, point_order[] = {TY_FLOAT, TY_DECIMAL, TY_INT};
  bool number = n->kind == N_INT || n->kind == N_FLOAT || n->kind == N_NEGATE || n->kind == N_BINARY || is_written_number(n);
  if (!number && n->kind != N_LIST) return all;
  for (int k = 0; k < (number ? 3 : 1); k++)
    for (int i = 0; i < all->input_count; i++)
      if (all->inputs[i]->kind == (!number ? TY_LIST : has_point(n) ? point_order[k] : whole_order[k])) return all->inputs[i];
  return NULL;
}

// ---------- The type itself ----------

static bool can_be_member(const Type *t) {
  return t->kind == TY_BOOL || is_number(t) || t->kind == TY_STRING || t->kind == TY_BYTES || t->kind == TY_ENUM || t->kind == TY_CLASS || t->kind == TY_LIST;
}

// Are the types right, and can they be told apart? A wrong union becomes the error type, so it has one message.
static void check_union(Type *t, Loc loc) {
  if (!is_union(t)) return;
  const char *help = NULL, *message = NULL;
  for (int i = 0; i < t->input_count && !message; i++) {
    Type *a = t->inputs[i];
    if (has_error(a)) { t->kind = TY_ERROR; return; }
    if (!can_be_member(a)) {
      help = "The types can be int, float, decimal, bool, string, bytes, enums, classes, and lists of those.";
      message = text_format("`%s` cannot be one of the types in `%s`", a->name, t->name);
    }
    for (int k = 0; k < i && !message; k++) {
      const Type *b = t->inputs[k];
      if (a->kind == TY_LIST && b->kind == TY_LIST) {
        help = "Make one list that holds both, like: [int | string]";
        message = text_format("`%s` has two lists, and an empty list could be both", t->name);
      } else if (a->kind == TY_CLASS && b->kind == TY_CLASS && (is_same_class(a->class, b->class) || is_same_class(b->class, a->class))) {
        const Type *wide = is_same_class(a->class, b->class) ? b : a, *narrow = wide == b ? a : b;
        help = text_format("Write only `%s`. To see if it is `%s`, use `is`.", wide->name, narrow->name);
        message = text_format("Every `%s` is also `%s`, so they cannot be told apart", narrow->name, wide->name);
      }
    }
  }
  if (!message) return;
  error_at(loc, help, "%s", message);
  t->kind = TY_ERROR;
}

// ---------- id is int ----------

static Type *check_is_member(Node *n, Type *all) {
  Type *wanted = n->declared;
  for (int i = 0; i < all->input_count; i++)
    if (all->inputs[i] == wanted) return n->op = i, n->flag = true, &type_bool;
  int place = union_place(all, wanted);
  if (is_union(wanted)) error_at(n->loc2, "Write each type, like: x is int || x is string", "`is` looks for one type, but `%s` is more than one", wanted->name);
  else error_at(n->loc2, place >= 0 ? text_format("First check: is %s", all->inputs[place]->name) : NULL, "This can be %s, but not `%s`", member_names(all, false), wanted->name);
  return &type_bool;
}

// In: if id is int { } else if id is string { }. After the first test there is only one type left.
static bool is_known_member(Node *n, const Type *t) {
  const Var *var = n->a->kind == N_NAME ? n->a->var : NULL;
  if (!var || !is_union(plain(var->type)) || t->kind == TY_OPTIONAL) return false;
  if (n->declared != t && (n->declared->kind == TY_CLASS && t->kind == TY_CLASS)) return false;
  if (n->declared != t) error_at(n->loc, NULL, "This is `%s` here, so it is never `%s`", t->name, n->declared->name);
  *n = (Node){.kind = N_BOOL, .loc = n->loc, .flag = n->declared == t};
  return true;
}

// What is known after `id is int`.
static void learn_union(const Node *condition, bool result) {
  Var *var = condition->a->kind == N_NAME ? condition->a->var : NULL;
  const Type *all = plain(condition->a->type);
  if (!var || !is_union(all)) return;
  if (result) make_known(var, all->inputs[condition->op]);
  else if (all->input_count == 2 && condition->a->type->kind != TY_OPTIONAL) make_known(var, all->inputs[!condition->op]);
}

// ---------- JSON ----------

// JSON has text, numbers, true and false, lists and objects. Each type of the union needs one of its own.
static int json_forms(const Type *t) {
  if (t->kind == TY_STRING) return 1;
  if (t->kind == TY_DECIMAL) return 1 | 2; // written as text, and read from both
  if (is_number(t)) return 2;
  if (t->kind == TY_BOOL) return 4;
  if (t->kind == TY_LIST) return 8;
  if (t->kind == TY_CLASS) return t->class == &json_class ? 31 : 16;
  int forms = 0; // a choice is its name, or an object when it holds data
  for (int i = 0; t->kind == TY_ENUM && i < t->choices->choice_count; i++) forms |= t->choices->choices[i].make.input_count ? 16 : 1;
  return forms;
}

// The number of the first type that looks like one before it, or 0.
static int same_in_json(const Type *all, int *other) {
  for (int i = 1; i < all->input_count; i++)
    for (*other = 0; *other < i; ++*other) if (json_forms(all->inputs[i]) & json_forms(all->inputs[*other])) return i;
  return 0;
}

static bool apart_in_json(const Type *all) {
  int other;
  return !same_in_json(all, &other);
}

static const char *union_json_help(const Type *all) {
  int other, i = same_in_json(all, &other);
  return text_format("In JSON, `%s` and `%s` look the same, so nobody could tell which one it is. Use an enum that holds data.", all->inputs[other]->name, all->inputs[i]->name);
}

// ---------- fn show<T>(value: T | null | string) ----------

static void compare_types(const Type *wanted, Type *is, const Param *params, Type **given, int count);

// Finds the T of int | T: what is left of `is` without the types that are already there.
static void compare_union(const Type *wanted, Type *is, const Param *params, Type **given, int count) {
  Type *all = plain(is), **left = mem(sizeof *left * (size_t)(all->input_count + 1));
  int n = 0;
  for (int i = 0; i < (is_union(all) ? all->input_count : 1); i++) {
    Type *one = is_union(all) ? all->inputs[i] : all;
    bool taken = false;
    for (int k = 0; k < wanted->input_count; k++) {
      const Type *w = wanted->inputs[k];
      taken |= w == one || (w->kind == TY_LIST && one->kind == TY_LIST);
      if (w->kind == TY_LIST) compare_types(w, one, params, given, count);
    }
    if (!taken) left[n++] = one;
  }
  for (int i = 0; n && i < wanted->input_count; i++)
    if (wanted->inputs[i]->kind == TY_PARAM) return compare_types(wanted->inputs[i], union_of(left, n), params, given, count);
}
