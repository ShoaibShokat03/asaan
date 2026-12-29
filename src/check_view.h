// Your own parts of the screen, while checking. Part of check.c.
// view Panel(title: string, content: parts, buttons: parts?) { box { heading(title)  content()  buttons() } }
// Panel("Orders") { text("3 new")  buttons { button("Show all") } }
// What is in a place becomes a short function, which the view calls. So it sees the names of the page around it.

static bool is_places(const Type *t) { return t && (t->is_parts || (t->kind == TY_OPTIONAL && t->item->is_parts)); }

static int find_place_input(const Fn *fn, const char *name) { // NULL: the first one
  for (int i = 0; i < fn->input_count; i++) if (is_places(fn->inputs[i].type) && (!name || !strcmp(fn->inputs[i].name, name))) return i;
  return -1;
}

static void add_arg(Node *n, const char *name, Loc loc, Node *value) {
  Arg *all = mem(sizeof *all * (size_t)(n->arg_count + 1));
  if (n->arg_count) memcpy(all, n->args, sizeof *all * (size_t)n->arg_count);
  all[n->arg_count++] = (Arg){.name = name, .loc = loc, .value = value};
  n->args = all;
}

static void fill_place(Node *n, const char *name, Node *block) {
  Node *f = new_node(N_LAMBDA, block->loc);
  f->fn = mem(sizeof *f->fn);
  *f->fn = (Fn){.name = "", .loc = block->loc, .is_short = true, .is_view = true, .is_place = true, .body = block};
  add_arg(n, name, (Loc){block->loc.pos, 1}, f);
}

// Puts what is in the { } of `n` into the inputs of the view: `buttons { }` in its own place, and the rest in the first place.
static void take_places(Node *n, const Fn *fn) {
  int first = find_place_input(fn, NULL);
  for (int i = 0; i < n->arg_count; i++) {
    if (!n->args[i].name || find_place_input(fn, n->args[i].name) < 0) continue;
    fatal_at(n->args[i].loc, text_format("Write it like: %s(...) { %s { text(\"Hello\") } }", fn->name, n->args[i].name), "`%s` gets its parts in { }, not in ( )", n->args[i].name);
  }
  if (n->b && first < 0) error_at(n->b->loc, text_format("Give the view a place for them: view %s(content: parts) { box { content() } }", fn->name), "`%s` has no place for the parts in { }", fn->name);
  if (n->b && first >= 0) {
    Node *rest = new_node(N_BLOCK, n->b->loc);
    int cap = 0, own = 0;
    for (int i = 0; i < n->b->item_count; i++) {
      Node *line = n->b->items[i], *call = line->kind == N_EXPR && line->a->kind == N_CALL && line->a->b && !line->a->arg_count ? line->a : NULL;
      int at = call ? find_place_input(fn, call->name) : -1;
      if (at < 0) {
        LIST_ADD(rest->items, rest->item_count, cap, line);
        continue;
      }
      own += at == first;
      bool twice = false;
      for (int k = 0; k < n->arg_count; k++) twice |= n->args[k].name && !strcmp(n->args[k].name, call->name);
      if (twice) {
        error_at(call->loc, "Put everything for it in one { }.", "`%s { }` is here twice", call->name);
        continue;
      }
      fill_place(n, fn->inputs[at].name, call->b);
    }
    if (own && rest->item_count) error_at(rest->items[0]->loc, text_format("Put it in `%s { }`, or leave the word `%s` out.", fn->inputs[first].name, fn->inputs[first].name), "This is outside `%s { }`, which is already here", fn->inputs[first].name);
    else if (!own && (rest->item_count || !n->arg_count || fn->inputs[first].type->is_parts)) fill_place(n, fn->inputs[first].name, rest);
  }
  n->b = NULL;
}

// The places that were not given.
static void empty_places(Node *n, const Fn *fn, const bool *given) {
  int first = find_place_input(fn, NULL);
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    if (given[i] || !is_places(in->type)) continue;
    if (i == first && in->type->is_parts) error_at(n->loc, text_format("Write it like: %s(...) { text(\"Hello\") }", fn->name), "`%s` needs { } with what is inside", fn->name);
    else if (in->type->is_parts) error_at(n->loc, text_format("Write it inside its { }, like: %s { text(\"Hello\") }. Or let it stay empty in the view: %s: parts?", in->name, in->name), "`%s` needs `%s { }`", fn->name, in->name);
    Node *none = new_node(N_NULL, n->loc);
    add_arg(n, in->name, n->loc, none);
    n->args[n->arg_count - 1].input = i;
    check_needed(none, in->type);
  }
}

// What is in one place. Its errors and names are those of the page around it.
static void check_place_block(Node *n, const Node *view, Type *want) {
  static Node part_block = {.kind = N_BLOCK};
  Node *outer = current_loop;
  screen_enter(view);
  in_place_loop = outer ? &part_block : NULL;
  n->type = check_lambda(n, plain(want));
  if (part_block.flag) {
    part_block.flag = false;
    error_at(view->loc, "Use `if` around the parts that you want to leave out.", "`break` and `continue` cannot leave the { } of `%s`", view->name);
  }
  screen_leave();
}

// content(), inside the view.
static Type *check_content(Node *n, Var *var) {
  if (n->arg_count || n->b) error_at(n->loc, text_format("Write only: %s()", n->name), "`%s` takes nothing. The page that uses the view says what is in it", n->name);
  if (!is_in(true)) error_at(n->loc, text_format("Write it between the other parts of the view, like: box { %s() }", n->name), "`%s()` shows parts, so it cannot be used here", n->name);
  not_in_try(n);
  use_var(var);
  var->used = true;
  n->builtin = B_CONTENT;
  n->var = var;
  n->b = NULL, n->arg_count = 0;
  return &type_nothing;
}
