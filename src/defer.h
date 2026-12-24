// defer file.close(), or defer { ... }: runs when the function ends. Part of check.c.

static void check_defer(Node *n) {
  bool direct = false;
  for (int i = 0; current && i < current->body->item_count; i++) direct |= current->body->items[i] == n;
  if (current && (current->is_page || current->is_view)) error_at(n->loc, "Put the work in a function, and use `defer` there.", "`defer` cannot be used directly in a `page` or `view`");
  else if (!direct || current == in_transaction) error_at(n->loc, "Move it out of the { }, to the first level of the function. Or put that part in a function of its own.", "`defer` can only be used directly in the block of a function");
  const Fn *outer = in_defer;
  Safe *before = safe_names, *kept = NULL;
  Handler outer_handler = handler;
  bool seen = fail_seen;
  // The code runs later, when a `var` can have another value.
  for (Safe *s = safe_names; s; s = s->next) {
    if (s->var->kind == VAR_VAR) continue;
    Safe *copy = mem(sizeof *copy);
    *copy = (Safe){s->var, s->as, kept};
    kept = copy;
  }
  safe_names = kept;
  in_defer = current;
  handler = NOT_HANDLED;
  check_block(n->b);
  handler = outer_handler;
  fail_seen = seen;
  in_defer = outer;
  safe_names = before;
}
