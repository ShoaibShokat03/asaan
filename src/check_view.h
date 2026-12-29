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

// ---------- Panel("Orders", style: sale, class: "wide") ----------
// The view gets one more input, with the classes for its outer part.

#define LOOK "look_"

static int find_look(const Fn *fn) {
  for (int i = 0; i < fn->input_count; i++) if (fn->inputs[i].is_look) return i;
  return -1;
}

static bool give_look(Fn *fn);

// Gives the class to the one part in `block`, or to the one in each side of an `if`. False when there are more, or none.
static bool look_to(Fn *fn, Node *block) {
  Node *outer = NULL;
  for (int i = 0; block && i < block->item_count; i++) {
    Node *line = block->items[i]->kind == N_EXPR ? block->items[i]->a : block->items[i], *call = line->kind == N_CALL ? line : NULL;
    int part = call ? find_screen_part(call->name) : -1;
    bool shows = line->kind == N_IF || line->kind == N_FOR || line->kind == N_WHILE || line->kind == N_MATCH;
    shows |= call && (part >= 0 ? strcmp(call->name, "language") != 0 : !strcmp(call->name, "raw") || find_place_input(fn, call->name) >= 0 || (find_fn(call->name) && find_fn(call->name)->is_view));
    if (!shows) continue;
    if (outer) return false;
    outer = line;
  }
  if (!outer) return false;
  if (outer->kind == N_IF) return look_to(fn, outer->b) && (!outer->c || (outer->c->kind == N_IF ? look_to(fn, &(Node){.kind = N_BLOCK, .items = &outer->c, .item_count = 1}) : look_to(fn, outer->c)));
  Node *call = outer;
  if (call->kind != N_CALL || find_place_input(fn, call->name) >= 0) return false;
  Fn *view = find_fn(call->name);
  int part = view && view->is_view ? -1 : find_screen_part(call->name);
  if (part < 0 && !(view && view->is_view)) return false;
  if (part < 0 && !give_look(view)) return false;
  int count = part < 0 ? view->outer_count : 1, *all = mem(sizeof *all * (size_t)(fn->outer_count + count));
  if (fn->outer_count) memcpy(all, fn->outer_parts, sizeof *all * (size_t)fn->outer_count);
  memcpy(all + fn->outer_count, part < 0 ? view->outer_parts : &part, sizeof *all * (size_t)count);
  fn->outer_parts = all, fn->outer_count += count;
  Node *name = new_node(N_NAME, call->loc);
  name->name = LOOK;
  add_arg(call, LOOK, call->loc, name);
  return true;
}

static bool give_look(Fn *fn) {
  if (find_look(fn) >= 0) return fn->outer_count > 0;
  Input *all = mem(sizeof *all * (size_t)(fn->input_count + 1));
  if (fn->input_count) memcpy(all, fn->inputs, sizeof *all * (size_t)fn->input_count);
  Default *none = mem(sizeof *none);
  *none = (Default){.type = &type_string, .loc = fn->loc, .name = LOOK, .id = program->default_count, .value = new_node(N_STRING, fn->loc)};
  LIST_ADD(program->defaults, program->default_count, program->default_cap, none);
  all[fn->input_count++] = (Input){.name = LOOK, .loc = fn->loc, .type = &type_string, .fallback = none, .is_look = true};
  fn->inputs = all;
  if (look_to(fn, fn->body)) return true;
  fn->outer_count = 0;
  return false;
}

static bool has_own_look(const Fn *fn) {
  for (int i = 0; i < fn->input_count; i++) if (!strcmp(fn->inputs[i].name, "style") || !strcmp(fn->inputs[i].name, "class")) return true;
  return false;
}

// Before anything is checked: which views need that input?
static void find_looks(const Program *p) {
  for (int i = 0; i < p->looked_count && !p->window_count; i++) {
    here = file_of(p->looked[i]->loc.pos);
    Fn *fn = find_fn(p->looked[i]->name);
    if (fn && fn->is_view && !has_own_look(fn)) give_look(fn);
  }
}

// Makes one text with classes from `style`, `class`, and LOOK of the view around it.
static void take_look(Node *n, const Fn *fn) {
  int kept = 0, first = -1;
  Node *classes = NULL;
  if (find_look(fn) < 0) return;
  for (int i = 0; i < n->arg_count; i++) {
    Arg arg = n->args[i];
    bool style = arg.name && !strcmp(arg.name, "style");
    if (!style && (!arg.name || (strcmp(arg.name, "class") && strcmp(arg.name, LOOK)))) {
      n->args[kept++] = arg;
      continue;
    }
    if (!fn->outer_count) {
      if (first < 0) error_at(arg.loc, text_format("Put everything in the view in one box: view %s(...) { box { ... } }", fn->name), "`%s` does not have one part around everything, so `%s` has no place", fn->name, style ? "style" : "class");
      first = i;
      continue;
    }
    first = i;
    Node *one = style ? passed_style(arg.value, fn->outer_parts, fn->outer_count) : arg.value;
    if (classes) {
      Node *both = new_node(N_STRING, arg.loc), *space = new_node(N_TEXT, arg.loc);
      space->name = " ";
      both->items = mem(sizeof *both->items * 3);
      both->items[0] = classes, both->items[1] = space, both->items[2] = one, both->item_count = 3;
      one = both;
    }
    classes = one;
  }
  n->arg_count = kept;
  if (classes) add_arg(n, LOOK, n->loc, classes);
}
