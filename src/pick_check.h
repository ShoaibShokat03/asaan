// Part of form_check.h: select(options: products, text: (p) => p.name, value: (p) => p.id, search: true).
// Each choice becomes one text with its parts, so the server and the browser get the same list. See an_pick in runtime/pick.h.

static Node *word_node(Loc loc, const char *text);
static void give_arg(Node *call, const char *name, Node *value);

#define PICK_SPLIT "\x1f"
static const char *const pick_parts[] = {"value", "off", "group", "detail", "picture", "text"}; // the same order as in runtime/pick.h

static bool is_line_fn(const Node *n) { return n->kind == N_LAMBDA && n->fn->is_line && n->fn->input_count == 1 && !n->fn->is_async && n->fn->body->items[0]->kind == N_EXPR; }

// The browser must ask the server, so there is no `state`, no event and no view here that could need it.
static bool for_browser(const Node *n) {
  if ((n->kind == N_LET && n->op) || n->kind == N_WATCH) return true;
  if (n->kind != N_CALL) return false;
  if (n->name && *n->name >= 'A' && *n->name <= 'Z') return true;
  for (int i = 0; i < n->arg_count; i++) {
    const char *a = n->args[i].name;
    if (a && (!strcmp(a, "bind") || (a[0] == 'o' && a[1] == 'n' && a[2] >= 'A' && a[2] <= 'Z'))) return true;
  }
  return false;
}

// items.map((p) => "{p.id}...{p.name}")
static Node *packed_list(Node *list, Node *const *fns, Loc loc) {
  const char *const row = "row_";
  Node *body = new_node(N_BLOCK, loc), *text = new_node(N_STRING, loc), *last = new_node(N_EXPR, loc), *map = new_node(N_METHOD, list->loc), *lambda = new_node(N_LAMBDA, loc);
  body->items = mem(sizeof *body->items * 14);
  text->items = mem(sizeof *text->items * 14);
  for (int i = 0; i < 6; i++) {
    const Node *f = fns[i] ? fns[i] : i ? NULL : fns[5]; // without `value`, it is the text
    if (i) text->items[text->item_count++] = word_node(loc, PICK_SPLIT);
    if (!f) continue;
    const Input *in = &f->fn->inputs[0];
    bool there = false;
    for (int k = 0; k < body->item_count; k++) there |= !strcmp(body->items[k]->name, in->name);
    if (!there) {
      Node *let = new_node(N_LET, in->loc), *name = new_node(N_NAME, in->loc);
      let->name = in->name;
      name->name = row;
      let->a = name;
      body->items[body->item_count++] = let;
    }
    Node *value = f->fn->body->items[0]->a;
    text->items[text->item_count++] = !i && f == fns[5] ? copy_node(value, NULL) : value;
  }
  last = new_node(N_RETURN, loc);
  last->a = text;
  body->items[body->item_count++] = last;
  Fn *fn = lambda->fn = mem(sizeof *fn);
  *fn = (Fn){.name = "", .loc = loc, .inputs = mem(sizeof(Input)), .input_count = 1, .body = body, .is_short = true};
  fn->inputs[0] = (Input){.name = row, .loc = loc};
  map->a = list;
  map->name = "map";
  give_arg(map, NULL, lambda);
  return map;
}

// text: (p) => p.name, for a `server fn`: the browser reads the field itself.
static const char *only_field(const Node *f) {
  const Node *v = f->fn->body->items[0]->a;
  return v->kind == N_FIELD && v->a->kind == N_NAME && !strcmp(v->a->name, f->fn->inputs[0].name) ? v->name : NULL;
}

static void pick_attribute(Buf *more, const char *name, const char *value) {
  buf_format(more, " %s=\"%s\"", name, value);
  uses_form = true;
}

// options: findProducts, with: server fn findProducts(word: string, page: int) [Product]
static Node *pick_from_server(Arg *options, Node *const *fns, Buf *more) {
  Fn *fn = find_fn_to_use(options->value->name);
  Type *t = fn->result, *item = t->kind == TY_LIST ? t->item : NULL;
  Loc loc = options->value->loc;
  static const char *const help = "Write it like: server fn findProducts(word: string, page: int): [Product] allow public { return db.all<Product>((p) => p.name.contains(word), page: page, size: 20) }";
  if (has_error(t)) return new_node(N_LIST, loc);
  if (!fn->is_server || !item) return error_at(loc, help, fn->is_server ? "`%s` must give a list" : "`options` needs a list, or a `server fn`. `%s` is a normal `fn`", fn->name), new_node(N_LIST, loc);
  Buf inputs = {0}, keys = {0};
  bool other = false;
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    bool word = !strcmp(in->name, "word"), page = !strcmp(in->name, "page");
    if ((word && in->type->kind != TY_STRING) || (page && in->type->kind != TY_INT)) error_at(loc, help, "`%s` of `%s` must be `%s`", in->name, fn->name, word ? "string" : "int");
    buf_format(&inputs, "%s%s", i ? " " : "", in->name);
    other |= !word && !page;
    if (!word && !page && form_now && form_now->route && !form_now->not_known) { // the country, for the list of cities
      bool there = false;
      for (int k = 0; k < form_now->route->fn->input_count; k++) there |= !strcmp(form_now->route->fn->inputs[k].name, in->name);
      if (!there) error_at(loc, "Its inputs can be `word`, `page`, and the names of other fields in this form.", "`%s` needs `%s`, and this form has no such field", fn->name, in->name);
    }
  }
  if (item->kind == TY_CLASS && !fns[5]) error_at(loc, "Write: text: (p) => p.name, value: (p) => p.id", "`select` does not know what to show of a `%s`", item->name);
  else if (item->kind != TY_CLASS && item->kind != TY_STRING) error_at(loc, help, "`%s` must give a list of objects or texts", fn->name);
  for (int i = 0; i < 6; i++) {
    if (!fns[i]) continue;
    const char *field = only_field(fns[i]);
    if (!field) error_at(fns[i]->loc, text_format("Make a field with this text in the list that `%s` gives, and write: %s: (p) => p.%s", fn->name, pick_parts[i], pick_parts[i]), "The browser reads this from the answer of `%s`, so it must be only a field", fn->name);
    else buf_format(&keys, "%s%s=%s", keys.len ? " " : "", pick_parts[i], field);
  }
  pick_attribute(more, "data-an-from", call_name(fn));
  pick_attribute(more, "data-an-inputs", inputs.len ? inputs.data : "");
  if (keys.len) pick_attribute(more, "data-an-keys", keys.data);
  const Fn *page = current;
  if (other || !page || !page->is_page || any_node(page->body, for_browser)) return new_node(N_LIST, loc);
  // The first ones are in the page already: then it works without JavaScript too.
  Node *call = new_node(N_CALL, loc), *wait = new_node(N_AWAIT, loc);
  call->name = options->value->name;
  for (int i = 0; i < fn->input_count; i++) {
    Node *one = !strcmp(fn->inputs[i].name, "word") ? form_text("", loc) : new_node(N_INT, loc);
    if (one->kind == N_INT) one->name = "1";
    give_arg(call, NULL, one);
  }
  wait->a = call;
  if (!fn->fails) return wait;
  Node *safe = new_node(N_CATCH, loc);
  safe->a = wait;
  safe->b = new_node(N_LIST, loc);
  return safe;
}

static void check_pick(Node *n, Buf *more) {
  if (strcmp(n->name, "select") || find_arg(n, "packed_")) return;
  Node *fns[6] = {0};
  bool any = false;
  for (int i = 0; i < 6; i++) {
    Arg *a = find_arg(n, pick_parts[i]);
    if (!a || (!i && a->value->kind != N_LAMBDA)) continue; // value: "Big" is the choice from the start
    if (!is_line_fn(a->value)) error_at(a->value->loc, text_format("Write it like: %s: (p) => p.%s", a->name, !i ? "id" : i == 5 ? "name" : a->name), "`%s` must be a short function that gets one choice", a->name);
    else fns[i] = a->value, any = true;
    remove_arg(n, a);
  }
  Arg *chosen = find_arg(n, "chosen");
  if (chosen) {
    if (find_arg(n, "value")) error_at(chosen->loc, "Remove one of them.", "`chosen` and `value` are the same here");
    chosen->name = "value";
    if (chosen->value->kind != N_STRING) {
      Node *text = new_node(N_STRING, chosen->value->loc);
      text->items = mem(sizeof *text->items);
      text->items[text->item_count++] = chosen->value;
      chosen->value = text;
    }
  }
  static const char *const own[] = {"search", "many", "add"};
  for (int i = 0; i < 3; i++) if (find_arg(n, own[i])) uses_form = true;
  Arg *options = find_arg(n, "options");
  if (!options) return;
  bool fn = options->value->kind == N_NAME && !find_var(options->value->name) && find_fn_to_use(options->value->name);
  if (!any && !fn) return;
  if (any && !fns[5]) {
    error_at(n->loc, "Add it: text: (p) => p.name", "`select` needs `text` to know what it shows for each choice");
    return;
  }
  Node *list = options->value;
  if (fn) {
    list = pick_from_server(options, fns, more);
    if (list->kind == N_LIST) { options->value = list; return; }
  }
  options = find_arg(n, "options");
  options->value = any ? packed_list(list, fns, list->loc) : list;
  if (any) add_flag(n, "packed_");
}
