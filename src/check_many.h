// Inputs like `...numbers: int`, and functions that give several values: (int, int). Part of check.c.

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

static const char *many_help(const Node *n) {
  static const char *const examples = "a, b, c, d, e";
  int count = n->type->class->field_count;
  return text_format("Give each value a name: let (%.*s) = %s. To keep them together, make a class.", count * 3 - 2, examples, source_of(n));
}

// Several values can only be used where they are asked for. Those places say so with `want`.
static Type *check_many_here(const Node *n, Type *t, const Type *want) {
  if (!is_many(plain(t))) return t;
  if (t->kind == TY_OPTIONAL) error_at(n->loc, "Check first that the object is not `null`: if user != null { ... }", "`?.` cannot be used with a function that gives several values");
  else if (!is_many(want)) error_at(n->loc, many_help(&(Node){.loc = n->loc, .type = t}), "This gives %d values, so it cannot be used as one value", t->class->field_count);
  else return t;
  return &type_error;
}

// The value of: return (1, 9)
static Type *check_many(Node *n, Type *want) {
  bool right = is_many(want) && want != &any_many;
  if (right && n->arg_count == want->class->field_count) {
    for (int i = 0; i < n->arg_count; i++) {
      Type *t = want->class->fields[i]->type;
      check_needed(n->args[i].value, t);
      require(n->args[i].value, t);
      n->args[i].input = i;
    }
    n->kind = N_NEW;
    n->class = want->class;
    return want;
  }
  for (int i = 0; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
  if (right) error_at(n->loc, text_format("The function says that it gives `%s`.", want->name), "This must be %d values, but it is %d", want->class->field_count, n->arg_count);
  else if (want == &any_many) error_at(n->loc, "Write a line for each name, like: let a = 1", "`let ( )` takes the values that a function gives");
  else error_at(n->loc, "Write the types after the inputs: fn minMax(): (int, int) { return (1, 9) }. To keep values together in other places, make a class.", "Several values in ( ) can only be given back by a `fn` that says so");
  return &type_error;
}

static bool gives_many(const Type *t) { return t && t->kind == TY_FN && is_many(t->result); }

// `let f = minMax` would hide that it gives several values.
static Type *check_many_fn(const Node *n, Type *t) {
  if (!gives_many(t)) return t;
  error_at(n->loc, text_format("Call it where you need it, like: let (a, b) = %s(...)", n->name), "`%s` gives several values, so it can only be called, not used as a value", n->name);
  return &type_error;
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
