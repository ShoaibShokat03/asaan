// Inputs like `...numbers: int`, and several values together: (int, int). Part of check.c.

// ---------- ...numbers: int ----------

static bool has_rest(const Fn *fn) { return fn->input_count && fn->inputs[fn->input_count - 1].is_rest; }

// sum(1, 2, ...more): the values for `...numbers` become one list. After this, the call is like any other.
static void pack_rest(Node *n, const Fn *fn) {
  int first = fn->input_count - 1, last = first;
  if (!has_rest(fn)) return;
  for (int i = 0; i < n->arg_count; i++) {
    if (n->args[i].is_packed) return;
    if (n->args[i].name && !strcmp(n->args[i].name, fn->inputs[first].name)) {
      error_at(n->args[i].loc, text_format("Write only the values, or for a list: ...%s", source_of(n->args[i].value)), "`...%s` cannot be given by its name", n->args[i].name);
      Node *spread = new_node(N_SPREAD, n->args[i].loc);
      spread->a = n->args[i].value;
      n->args[i].name = NULL;
      if (n->args[i].value->kind != N_SPREAD) n->args[i].value = spread;
    }
  }
  if (first > n->arg_count) first = n->arg_count;
  for (int i = 0; i < first; i++) if (n->args[i].name) first = i;
  for (last = first; last < n->arg_count && !n->args[last].name; last++) {}
  Node *list = new_node(N_LIST, n->loc);
  int cap = 0, count = 0;
  for (int i = first; i < last; i++) LIST_ADD(list->items, list->item_count, cap, n->args[i].value);
  if (first < last) {
    Loc end = n->args[last - 1].value->loc;
    list->loc = (Loc){n->args[first].loc.pos, end.pos + end.len - n->args[first].loc.pos};
  }
  list->flag = true; // not written with [ ]
  Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
  for (int i = 0; i < first; i++) args[count++] = n->args[i];
  args[count++] = (Arg){.loc = list->loc, .value = list, .is_packed = true};
  for (int i = last; i < n->arg_count; i++) args[count++] = n->args[i];
  n->args = args;
  n->arg_count = count;
}

// sum(list), where sum(...list) was meant
static void check_rest_items(Node *n, Type *item) {
  for (int i = 0; i < n->item_count; i++) {
    Node *a = n->items[i];
    if (a->kind == N_SPREAD) continue;
    Type *t = check_needed(a, item);
    if (t->kind == TY_LIST && fits_type(t->item, item) && !fits_type(t, item)) error_at(a->loc, text_format("To give all values of this list, write: ...%s", source_of(a)), "This must be `%s`, but it is `%s`", item->name, t->name);
    else require(a, item);
  }
}

// f(...items), where `f` takes a fixed number of inputs.
static void check_lost_spread(Node *n) {
  error_at(n->loc, "Give each value itself. Only an input like `...numbers: int` takes all values of a list.", "`...` cannot be used here");
  if (n->a) check_value(n->a, NULL);
}

// ---------- (int, int) ----------

// `let (a, b) = ` needs the values themselves, and not `null`.
static Type *check_many_here(const Node *n, Type *t, const Type *want) {
  if (want != &any_many || t->kind != TY_OPTIONAL || !is_many(t->item)) return t;
  error_at(n->loc, text_format("Check it first, like: if pair != null { let (a, b) = pair }"), "This may be `null`, so it cannot be taken apart");
  return &type_error;
}

// The value (1, 9). `want`: what it must be, or NULL
static Type *check_many(Node *n, Type *want) {
  Type *all_type = plain(want);
  bool right = is_many(all_type) && all_type != &any_many;
  if (right && n->arg_count != all_type->class->field_count) {
    for (int i = 0; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
    error_at(n->loc, text_format("It must be like `%s`.", all_type->name), "This must be %d values, but it is %d", all_type->class->field_count, n->arg_count);
    return &type_error;
  }
  if (!right && want == &any_many) {
    for (int i = 0; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
    error_at(n->loc, "Write a line for each name, like: let a = 1", "`let ( )` takes the values that a function gives");
    return &type_error;
  }
  Type **types = mem(sizeof *types * (size_t)n->arg_count);
  bool bad = false;
  for (int i = 0; i < n->arg_count; i++) {
    Type *t = right ? all_type->class->fields[i]->type : NULL;
    types[i] = check_needed(n->args[i].value, t);
    if (right) require(n->args[i].value, t);
    else if (types[i]->kind == TY_NULL) error_at(n->args[i].value->loc, "Say the types, like: let pair: (string, int?) = (\"a\", null)", "It is not clear what else this can be than `null`"), bad = true;
    bad |= has_error(types[i]);
    n->args[i].input = i;
  }
  if (bad) return &type_error;
  if (!right && n->arg_count > 5) return error_at(n->loc, "Make a class with a field for each value.", "There can be at most 5 values in ( ), but here are %d", n->arg_count), &type_error;
  if (!right) all_type = many_of(program, types, n->arg_count, n->loc);
  n->kind = N_NEW;
  n->class = all_type->class;
  return all_type;
}

// let (low, high) = minMax(list)
static void check_let_many(Node *n) {
  Type *t = check_needed(n->a, &any_many);
  bool good = is_many(t);
  int count = good ? t->class->field_count : 0;
  if (!good && !has_error(t))
    error_at(n->a->loc, t->kind == TY_CLASS ? "To take fields out of an object, write: let { name, age } = user" : t->kind == TY_LIST ? "Take each item by its place, like: let first = items[0]" : "Write one name, without ( ).", "This gives one value, so it cannot be taken apart with ( )");
  if (good && count != n->item_count) {
    error_at(n->loc, "Use `_` for a value that you do not need.", "This gives %d values, but there %s %d name%s", count, n->item_count == 1 ? "is" : "are", n->item_count, n->item_count == 1 ? "" : "s");
    good = false;
  }
  for (int i = 0; i < n->item_count; i++) {
    Node *name = n->items[i];
    if (!strcmp(name->name, "_")) continue;
    Type *type = good ? t->class->fields[i]->type : &type_error;
    name->var = declare(name->name, name->loc, type, n->flag ? VAR_VAR : VAR_LET);
  }
}
