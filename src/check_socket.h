// Part of check.c: sockets, and answers in pieces.

static const Fn *outer_fn(void);

// Is this `send` or `sendAll`, in a place that has them? A function or variable of the program with that name comes first.
static bool is_send(const Node *n) {
  const Fn *fn = outer_fn();
  bool one = !strcmp(n->name, "send");
  return (one || !strcmp(n->name, "sendAll")) && fn && (fn->gives_stream || fn->is_socket) && !find_var(n->name);
}

static Type *check_send(Node *n) {
  const Fn *fn = outer_fn();
  bool all = !strcmp(n->name, "sendAll"), right = n->arg_count == 1 && !n->args[0].name && !n->b;
  if (fn->gives_stream) {
    if (all) error_at(n->loc, "Write: await send(...)", "`sendAll` is only for a `socket`. An `api` has one visitor");
    else if (current != fn) error_at(n->loc, "Write it in the block of the `api` itself, one after the other.", "`send` cannot be used inside another function, because two pieces could mix");
    else takes_time(n, "send");
  }
  if (!right) {
    check_args_only(n);
    error_at(n->loc, text_format("Use it like: %s%s(\"Hello\")", fn->gives_stream ? "await " : "", n->name), "`%s` is not used correctly", n->name);
    return &type_nothing;
  }
  Node *text = n->args[0].value;
  Type *t = check_needed(text, fn->gives_stream ? &type_string : NULL);
  if (fn->gives_stream || plain(t)->kind == TY_STRING) require(text, &type_string);
  else if (!has_error(t)) { // everything else goes as JSON
    const Type *bad = not_for_json(t);
    if (bad || t->kind == TY_NULL || t->kind == TY_NOTHING) error_at(text->loc, bad ? json_help(bad, "Send text, or an object of a class.") : "Send text, or an object of a class.", "`%s` cannot be sent", t->name);
    Node *json = new_node(N_JSON, text->loc);
    json->args = mem(sizeof *json->args);
    json->args[0] = (Arg){.loc = text->loc, .value = text};
    json->arg_count = 1;
    json->type = &type_string;
    uses_json = true;
    text = json;
  }
  n->items = mem(sizeof *n->items);
  n->items[0] = text;
  n->item_count = 1;
  n->arg_count = 0;
  n->kind = N_SERVER;
  n->name = fn->gives_stream ? "stream_send" : all ? "socket_send_all" : "socket_send";
  return &type_nothing;
}

// status, cookie.set and others change the one answer of an `api`. A socket has none, and a stream has it already.
static bool has_no_answer(const Node *n, const char *what, const char *code) {
  static const char *const reads[] = {"cookie_get", "visitor_address", "visitor_header", "visitor_is_ai", "visitor_is_secure", "visitor_method", "visitor_path", "visitor_query", "visitor_url", "visitor_host", "visitor_language", "visitor_headers", "send_message"}, *const answers[] = {"send_text", "send_csv", "send_pdf", "send_file", "listen", "go_to"};
  const Fn *fn = outer_fn();
  bool found = false;
  if (!fn || (!fn->is_socket && !fn->gives_stream)) return false;
  for (size_t i = 0; i < sizeof reads / sizeof *reads && fn->is_socket; i++) found |= !strcmp(reads[i], code) || !strncmp(code, "request_", 8);
  for (size_t i = 0; i < sizeof answers / sizeof *answers && fn->gives_stream; i++) found |= !strcmp(answers[i], code);
  if (found == fn->is_socket) return false;
  if (fn->is_socket) error_at(n->loc, "Use send(...) or sendAll(...).", "`%s` cannot be used in a `socket`, because it only sends messages", what);
  else error_at(n->loc, "Send everything with: await send(...)", "`%s` cannot be used in an `api` that gives a `stream`", what);
  return true;
}

static void check_socket(const Fn *fn) {
  const Input *in = &fn->inputs[0];
  Type *t = in->type;
  const Type *bad = has_error(t) ? NULL : not_for_json(t);
  if (in->fallback || t->kind == TY_OPTIONAL) error_at(in->loc, "Remove the `?` or the default value.", "There is always a message, so it cannot be left out");
  else if (bad || (!has_error(t) && t->kind != TY_CLASS && t->kind != TY_LIST && t->kind != TY_MAP && t->kind != TY_ENUM && t->kind != TY_STRING))
    error_at(in->loc, is_union(bad) ? union_json_help(bad) : "Use `string`, or a class with the fields that you need.", "A socket cannot get `%s`", t->name);
  else if (!has_error(t)) {
    if (t->kind != TY_STRING) can_come_from_json(t, in->loc);
    check_rules(in);
  }
}
