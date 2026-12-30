// Part of check.c: goTo("/shop", page: 2, tag: ["red"], flash: "Saved").

static bool is_text_input(const Type *t);
static bool can_come_from_json(Type *t, Loc loc);

#define GO_TO_USAGE "Use it like: goTo(\"/shop\", page: 2). It can also have: permanent: true, and flash: \"Saved\""


// The page or `api GET` that a fixed address leads to. NULL: only the running program knows it.
static const Route *route_of_address(const Node *to, bool *fixed, bool *has_query) {
  Buf path = {0};
  *fixed = *has_query = false;
  if (to->kind != N_STRING) return NULL;
  for (int i = 0; i < to->item_count; i++) {
    const Node *part = to->items[i];
    if (part->kind != N_TEXT) { buf_text(&path, "\1"); continue; } // a value fits only in {id}
    size_t len = strcspn(part->name, "?#");
    buf_add(&path, part->name, len);
    if (!part->name[len]) continue;
    for (int k = i; k < to->item_count; k++) *has_query |= to->items[k]->kind == N_TEXT && strchr(to->items[k]->name, '?');
    break;
  }
  if (!path.len || path.data[0] != '/') return NULL;
  *fixed = true;
  const Route *best = NULL;
  for (int i = 0; i < program->route_count; i++) {
    const Route *r = program->routes[i];
    if (r->special || r->is_call || r->is_socket || strcmp(r->method, "GET")) continue;
    const char *a = r->path, *b = path.data;
    int inputs = 0;
    bool same = true;
    while (same && *a && *b) {
      size_t x = strcspn(a, "/"), y = strcspn(b, "/");
      bool input = *a == '{';
      inputs += input;
      same = input ? y > 0 : x == y && !memcmp(a, b, x);
      a += x, b += y;
      if (same && *a == '/' && *b == '/') a++, b++; else break;
    }
    if (!same || *a || *b) continue;
    if (!inputs) return r;
    if (!best) best = r;
  }
  return best;
}

static const Input *input_of_route(const Route *r, const char *name) {
  for (int i = 0; i < r->fn->input_count; i++) if (!r->fn->inputs[i].is_flash && !strcmp(r->fn->inputs[i].name, name)) return &r->fn->inputs[i];
  return NULL;
}

static bool may_be_left_out(const Input *in) { return in->fallback || in->type->kind == TY_OPTIONAL || in->type->kind == TY_LIST; }

static void check_flash(Node *n, const Arg *a, const Route *r) {
  const Input *in = NULL;
  for (int i = 0; r && i < r->fn->input_count; i++) if (r->fn->inputs[i].is_flash) in = &r->fn->inputs[i];
  if (in_event()) {
    check_value(a->value, NULL);
    error_at(a->loc, "Use it in the `api` that saves, after a form: goTo(\"/\", flash: \"Saved\")", "`flash` stays on the server, so a function in the browser cannot use it");
    return;
  }
  Type *t = check_needed(a->value, in ? in->type : NULL);
  uses_flash = true;
  if (has_error(t)) return;
  if (in) return (void)require(a->value, in->type);
  bool text = t->kind == TY_STRING;
  if (r && !text) error_at(a->loc, text_format("Add it to the page: page \"%s\" (flash name: %s) ...", r->path, t->kind == TY_OPTIONAL ? t->name : text_format("%s?", t->name)), "%s \"%s\" has no `flash` input, so it cannot use this `%s`", r->fn->is_page ? "The page" : "The api", r->path, t->name);
  else if (not_for_json(t)) error_at(a->value->loc, "Use text, values, lists, maps and objects of your classes.", "`flash` cannot keep a `%s`", not_for_json(t)->name);
  if (text) screen_need("alert"); // a text is shown by itself
  (void)n;
}

// Gives false for a call that is written in a wrong way.
static bool check_go_to(Node *n) {
  if (!n->arg_count || n->args[0].name) return check_args_only(n), false;
  Node *to = n->args[0].value;
  check_needed(to, &type_string);
  require(to, &type_string);
  bool fixed, has_query, named = false;
  const Route *r = route_of_address(to, &fixed, &has_query);
  for (int i = 1; i < n->arg_count; i++) {
    Arg *a = &n->args[i];
    if (!a->name) return check_args_only(n), false;
    for (int k = 1; k < i; k++) if (!strcmp(n->args[k].name, a->name)) error_at(a->loc, "Remove one of them. For more values, write a list: tag: [\"red\", \"blue\"]", "`%s` is given twice", a->name);
    if (!strcmp(a->name, "permanent")) { check_as(a->value, &type_bool); continue; }
    if (!strcmp(a->name, "newTab")) {
      check_as(a->value, &type_bool);
      if (a->value->kind != N_BOOL || !a->value->flag) error_at(a->value->loc, "Write: newTab: true", "`newTab` can only be true");
      else if (!in_event()) error_at(a->loc, "Use it in an event, like: button(\"Help\", onClick: () => goTo(\"/help\", newTab: true))", "Only the browser can open a new tab");
      continue;
    }
    if (!strcmp(a->name, "flash")) { check_flash(n, a, r); continue; }
    named = true;
    const Input *in = r ? input_of_route(r, a->name) : NULL;
    if (fixed && !r) {
      check_value(a->value, NULL);
      if (i == 1 || !strcmp(n->args[i - 1].name, "permanent") || !strcmp(n->args[i - 1].name, "flash")) error_at(to->loc, "Write the address of a page of this program.", "There is no page with this address, so it cannot get `%s`", a->name);
      continue;
    }
    if (r && !in) {
      const char *help = "It has no inputs.";
      Buf all = {0};
      for (int k = 0; k < r->fn->input_count; k++) if (!r->fn->inputs[k].is_flash) buf_format(&all, "%s%s", all.len ? ", " : "It has: ", r->fn->inputs[k].name);
      if (all.len) buf_text(&all, "."), help = all.data;
      check_value(a->value, NULL);
      error_at(a->loc, help, "\"%s\" has no input called `%s`", r->path, a->name);
      continue;
    }
    if (in && strstr(r->path, text_format("{%s}", a->name))) {
      check_value(a->value, NULL);
      error_at(a->loc, text_format("Write it in the address: goTo(\"%s\")", r->path), "`%s` is a part of the address of this page", a->name);
      continue;
    }
    Type *want = !in ? NULL : may_be_left_out(in) && in->type->kind != TY_OPTIONAL ? optional_of(in->type) : in->type;
    Type *t = check_needed(a->value, want), *one = plain(t);
    if (has_error(t)) continue;
    if (want) { require(a->value, want); continue; }
    if (one->kind == TY_LIST) one = one->item;
    if (!is_text_input(one)) error_at(a->value->loc, "Send its id, like: id: order.id. Or keep it on the server for one visit: flash: order", "A `%s` cannot be written in an address", t->name);
  }
  for (int i = 0; named && r && !has_query && i < r->fn->input_count; i++) {
    const Input *in = &r->fn->inputs[i];
    if (in->is_flash || may_be_left_out(in) || strstr(r->path, text_format("{%s}", in->name))) continue;
    bool given = false;
    for (int k = 1; k < n->arg_count; k++) given |= !strcmp(n->args[k].name, in->name);
    if (!given) error_at(n->loc, text_format("Add it: %s: ...", in->name), "\"%s\" also needs `%s`", r->path, in->name);
  }
  return true;
}

// page "/thanks" (flash order: Order?)
static void check_flash_input(const Route *r, const Input *in) {
  Type *t = in->type;
  for (int i = 0; &r->fn->inputs[i] != in; i++) if (r->fn->inputs[i].is_flash) return error_at(in->loc, "Put both into one class.", "A page can have only one `flash` input");
  if (has_error(t)) return;
  const Type *bad = not_for_json(t);
  if (in->rules || in->fallback) error_at(in->loc, text_format("Write: flash %s: %s", in->name, t->kind == TY_OPTIONAL ? t->name : text_format("%s?", t->name)), "A `flash` input has only a name and a type");
  else if (t->kind != TY_OPTIONAL) error_at(in->loc, text_format("Write: flash %s: %s?", in->name, t->name), "`%s` is only there once, so most visits do not have it", in->name);
  else if (bad) error_at(in->loc, "Use text, values, lists, maps and objects of your classes.", "`flash` cannot keep a `%s`", bad->name);
  else can_come_from_json(t, in->loc);
}
