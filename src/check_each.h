// fn count(to: int): each int { yield 1 }: a function that gives values one by one. Part of check.c.
// It is not a value: it can only be called in the first line of a loop.

static Node *each_place; // the call in: for n in count(5) { }. It may give values one by one
static bool each_found;  // it does
static Node *each_most;  // the 5 of: for n in count(100).take(5) { }

static void start_each(void) {
  each_place = each_most = NULL;
  each_found = false;
}

// After a call that gives values one by one.
static Type *check_each_place(Node *n, Type *t) {
  if (n == each_place) each_found = true;
  if (each_found) return t; // also the `try` and `await` around it
  error_at(n->loc, "Use it in a loop: for value in ... { }", "This gives its values one by one, so it is not a value itself");
  return &type_error;
}

static bool is_take(const Node *n) {
  const Node *a = n->a;
  return n == each_place && n->kind == N_METHOD && !n->flag && !strcmp(n->name, "take") && (a->kind == N_CALL || a->kind == N_METHOD || a->kind == N_SUPER);
}

// In count(100).take(5) the call is the part before `.take`. A list has its own `take`, and does not come here.
static void start_take(Node *n) {
  const Fn *fn = n->a->kind == N_CALL ? find_fn_to_use(n->a->name) : NULL;
  each_place = n->a;
  if (awaited == n && fn && fn->result && fn->result->kind == TY_EACH) awaited = n->a;
}

static Type *check_take(Node *n, Type *t) {
  Node *most = NULL, *call = n->a;
  each_found = false;
  if (n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, "Write it like: for value in count(100).take(5) { }", "`take` needs the most values that you want");
  } else {
    most = n->args[0].value;
    check_needed(most, &type_int);
    require(most, &type_int);
  }
  each_found = true;
  *n = *call;
  each_most = most;
  return t;
}

// What a loop goes through.
static Type *check_loop_value(Node *n) {
  Node *outer = each_place, *outer_most = each_most, *place = n->a;
  bool outer_found = each_found;
  while (place->kind == N_TRY || place->kind == N_AWAIT) place = place->a;
  each_place = place;
  each_most = NULL;
  each_found = false;
  if (place->kind == N_CATCH) { // for n in read() catch []
    Node *call = place->a;
    while (call->kind == N_TRY || call->kind == N_AWAIT) call = call->a;
    Fn *fn = call->kind == N_CALL ? find_fn_to_use(call->name) : NULL;
    if (fn && fn->result && fn->result->kind == TY_EACH) {
      error_at(place->loc, "Put the loop in: try { for value in try ... { } } catch err { }", "`catch` cannot be used here, because an error can come after some of the values");
      n->a = new_node(N_NULL, place->loc);
      each_place = NULL;
      return n->a->type = &type_error;
    }
  }
  Type *t = check_needed(n->a, NULL);
  if (t->kind == TY_EACH) n->b = each_most;
  each_place = outer;
  each_most = outer_most;
  each_found = outer_found;
  return t;
}

static void check_yield(Node *n) {
  Type *gives = current ? current->result : NULL;
  if (!gives || gives->kind != TY_EACH) {
    Type *t = check_needed(n->a, NULL);
    if (has_error(t) || has_error(gives)) return;
    bool named = current && !current->is_short && !current->is_page && !current->is_api && !current->is_view && !current->is_test && strcmp(current->name, "main");
    error_at(n->loc, named ? text_format("Write its result like: fn %s(...): each %s { }", current->name, t->name) : "Move it to a function of its own, like: fn count(to: int): each int { yield 1 }", "`yield` can only be used in a function with `each` in its result");
    return;
  }
  current->has_yield = true;
  if (current == in_defer) error_at(n->loc, "Give the value before the function ends.", "`yield` cannot be used inside `defer`, because the function is already ending");
  if (current == in_transaction) error_at(n->loc, "Collect the values in a list, and use `yield` after the block.", "`yield` cannot be used inside `db.transaction`");
  check_needed(n->a, gives->item);
  require(n->a, gives->item);
}

static void needs_yield(const Fn *fn) {
  if (!fn->has_yield && !has_error(fn->result)) error_at(fn->loc, "Give each value with `yield`, like: yield value", "`%s` never gives a value", fn->name);
}
