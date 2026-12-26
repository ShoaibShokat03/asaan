// The other half of generate_each.h: the loop, and `yield`. Part of generate.c.

static void give_back(const char *c);

// The rest of the function is left from inside the block of a loop: the loop ends first, and then its function does.
static void leave_from_body(void) { if (each_body) EMIT("at->left = true;\n"); }

static void yield(Node *n) {
  Value v = value(n->a);
  const char *ended = new_name(), *at = each_body ? "at->" : "";
  if (each_body) each_body->yields = true;
  EMIT("int %s = %sgive(%sto, %s);\n", ended, at, at, v.c);
  done_with(v, n->a->type);
  EMIT("if (%s) {\n", ended);
  leave_from_body();
  leave_with_nothing();
  EMIT("}\n");
}

static void each_loop(Node *n) {
  const int id = next_id++, outer_call = each_call;
  const Type *item = n->var->type, *result = result_type;
  bool gives = result->kind != TY_NOTHING;
  EachBody here = {.loop = n, .outer = each_body};
  Buf text = {0}, *outer_out = out;
  // The block is a function of its own, so it holds nothing yet.
  Held *outer_held = held;
  int outer_count = held_count, outer_cap = held_cap, outer_leaving = leaving, outer_start = leaving_start, outer_result = leaving_result;
  Catcher *outer_catcher = catcher, *outer_block = transaction;
  Loop outer_loop = loop;
  held = NULL;
  held_count = held_cap = leaving = 0;
  catcher = transaction = NULL;
  loop = (Loop){true, id, 0, true};
  each_body = &here;
  out = &text;
  EMIT("an_tick(%d);\n", place_of(n->loc.pos));
  int debug_base = debug.base, debug_count = debug.count;
  debug_enter("loop", place_of(n->loc.pos));
  debug_name(n->var);
  block(n->c);
  debug.base = debug_base;
  debug.count = debug_count;
  EMIT("next%d: __attribute__((unused));\n", id);
  if (n->b) EMIT("if (++at->taken >= at->most) return 1;\n");
  EMIT("return 0;\n}\n");
  out = outer_out;
  each_body = here.outer;
  loop = outer_loop;
  catcher = outer_catcher;
  transaction = outer_block;
  leaving = outer_leaving;
  leaving_start = outer_start;
  leaving_result = outer_result;
  held = outer_held;
  held_count = outer_count;
  held_cap = outer_cap;

  Buf *b = &bodies;
  buf_text(b, "\ntypedef struct {\n  bool left;\n");
  if (n->b) buf_text(b, "  int64_t taken, most;\n");
  if (gives) buf_format(b, "  %s given;\n", c_type(result));
  if (here.yields) buf_format(b, "  int (*give)(void *, %s);\n  void *to;\n", c_type(current->result->item));
  for (int i = 0; i < here.count; i++) buf_format(b, "  %s *%s;\n", c_type(here.vars[i]->type), own_var_name(here.vars[i]));
  buf_format(b, "} each%d_data;\nstatic int each%d(void *data, %s %s) {\neach%d_data *at = data;\n(void)at;\n", id, id, c_type(item), own_var_name(n->var), id);
  for (int i = 0; i < here.count; i++) buf_format(b, "%s *%s = at->%s;\n", c_type(here.vars[i]->type), own_var_name(here.vars[i]), own_var_name(here.vars[i]));
  buf_add(b, text.data, text.len);

  int start = held_count;
  EMIT("{\neach%d_data at%d = {0};\n", id, id);
  for (int i = 0; i < here.count; i++) EMIT("at%d.%s = &%s;\n", id, own_var_name(here.vars[i]), var_name(here.vars[i]));
  if (here.yields) {
    const char *at = each_body ? "at->" : "";
    if (each_body) each_body->yields = true;
    EMIT("at%d.give = %sgive;\nat%d.to = %sto;\n", id, at, id, at);
  }
  if (n->b) {
    Value most = value(n->b);
    EMIT("at%d.most = %s;\nif (at%d.most > 0) {\n", id, most.c, id);
  }
  Node *call = n->a;
  while (call->kind == N_TRY) call = call->a;
  each_call = id;
  bool fails = call->fails;
  call->fails = false; // looked at below, after `return` and `yield` in the block
  value(call);
  call->fails = fails;
  each_call = outer_call;
  release_down_to(start);
  held_count = start;
  if (n->b) EMIT("}\n");
  EMIT("if (at%d.left) {\n", id);
  if (gives) give_back(text_format("at%d.given", id));
  else leave_from_body(), leave_with_nothing();
  EMIT("}\n");
  check_failure();
  EMIT("}\n");
}
