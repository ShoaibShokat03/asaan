// Part of check.c: sockets, and answers in pieces.

static const Fn *outer_fn(void);

// Is this `send` or `sendAll`, in a place that has them? A function or variable of the program with that name comes first.
static bool is_send(const Node *n) {
  const Fn *fn = outer_fn();
  bool one = !strcmp(n->name, "send");
  return (one || !strcmp(n->name, "sendAll")) && fn && (fn->gives_stream || fn->is_socket) && !find_var(n->name);
}

static bool in_socket_part(void) {
  const Fn *fn = outer_fn();
  return fn && fn->is_socket;
}

// Text and bytes go as they are, everything else as JSON.
static Node *message_text(Node *text, bool *bytes) {
  Type *t = check_needed(text, NULL);
  if (t->kind == TY_BYTES) return *bytes = true, text;
  if (plain(t)->kind == TY_STRING) return require(text, &type_string), text;
  if (has_error(t)) return text;
  const Type *bad = not_for_json(t);
  if (bad || t->kind == TY_NULL || t->kind == TY_NOTHING) error_at(text->loc, bad ? json_help(bad, "Send text, or an object of a class.") : "Send text, or an object of a class.", "`%s` cannot be sent", t->name);
  Node *json = new_node(N_JSON, text->loc);
  json->args = mem(sizeof *json->args);
  json->args[0] = (Arg){.loc = text->loc, .value = text};
  json->arg_count = 1;
  json->type = &type_string;
  uses_json = true;
  return json;
}

static Node *number_node(long value, Loc loc);
static Node *text_node(const char *text, Loc loc);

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
  bool bytes = false;
  if (fn->gives_stream) check_needed(text, &type_string), require(text, &type_string);
  else text = message_text(text, &bytes);
  Node *flag = new_node(N_BOOL, n->loc), *none = new_node(N_NULL, n->loc);
  flag->type = &type_bool, flag->flag = bytes, none->type = &type_null;
  n->items = mem(sizeof *n->items * 6);
  n->item_count = 0;
  if (all) n->items[0] = number_node(-1, n->loc), n->items[1] = number_node('a', n->loc), n->items[2] = text_node("", n->loc), n->item_count = 3;
  n->items[n->item_count++] = text;
  if (!fn->gives_stream) n->items[n->item_count++] = flag;
  if (all) n->items[n->item_count++] = none;
  n->arg_count = 0;
  n->kind = N_SERVER;
  n->name = fn->gives_stream ? "stream_send" : all ? "socket_send_to" : "socket_send";
  return &type_nothing;
}

// status, cookie.set and others change the one answer of an `api`. A socket has none, and a stream has it already.
// What `before` and `after` cannot do, and what only they can do.
static bool step_cannot(const Node *n, const Fn *fn, const char *what, const char *code) {
  static const char *const answers[] = {"send_text", "send_csv", "send_pdf", "send_file", "send_zip", "go_to", "status", "set_language"};
  int step = fn ? fn->step : 0;
  bool found = false;
  for (size_t i = 0; i < sizeof answers / sizeof *answers; i++) found |= !strcmp(answers[i], code);
  if (step != STEP_BEFORE && !strcmp(code, "request_give")) error_at(n->loc, "Write it like: before \"/shop/*\" (request) { request.give(\"shop\", \"12\") }. The page reads it with: request.given(\"shop\")", "`request.give` can only be used in `before`");
  else if (step != STEP_AFTER && !strcmp(code, "request_status")) error_at(n->loc, "Write it like: after (request) { log.info(\"Answer\", status: request.status()) }", "`request.status` can only be used in `after`");
  else if (step == STEP_AFTER && found) error_at(n->loc, "Do it in `before`, or in the page.", "`%s` cannot be used in `after`, because the answer is ready", what);
  else if (step && !strcmp(code, "listen")) error_at(n->loc, "Use it in an `api`.", "`%s` cannot be used in `%s`", what, fn->name);
  else if (step && !strncmp(code, "request_file", 12)) error_at(n->loc, "Read the file in the `api` that gets it.", "`%s` cannot be used in `%s`", what, fn->name);
  else return false;
  return true;
}

static bool has_no_answer(const Node *n, const char *what, const char *code) {
  static const char *const reads[] = {"cookie_get", "visitor_address", "visitor_header", "visitor_is_ai", "visitor_is_secure", "visitor_is_phone", "visitor_browser", "visitor_system", "visitor_came_from", "visitor_method", "visitor_path", "visitor_query", "visitor_url", "visitor_host", "visitor_language", "visitor_headers", "send_message"}, *const answers[] = {"send_text", "send_csv", "send_pdf", "send_file", "listen", "go_to"};
  const Fn *fn = outer_fn();
  bool found = false;
  if (step_cannot(n, fn, what, code)) return true;
  if (!fn || (!fn->is_socket && !fn->gives_stream)) return false;
  for (size_t i = 0; i < sizeof reads / sizeof *reads && fn->is_socket; i++) found |= !strcmp(reads[i], code) || !strncmp(code, "request_", 8);
  for (size_t i = 0; i < sizeof answers / sizeof *answers && fn->gives_stream; i++) found |= !strcmp(answers[i], code);
  if (found == fn->is_socket) return false;
  if (fn->is_socket) error_at(n->loc, "Use send(...) or sendAll(...).", "`%s` cannot be used in a `socket`, because it only sends messages", what);
  else error_at(n->loc, "Send everything with: await send(...)", "`%s` cannot be used in an `api` that gives a `stream`", what);
  return true;
}

static void check_route_input(const Route *r, const Input *in, bool in_path);

static void check_socket(const Route *r) {
  const Fn *fn = r->fn;
  for (int i = 1; i < fn->input_count; i++) { // these are in the address
    const Input *also = &fn->inputs[i];
    if (also->is_flash) error_at(also->loc, "Remove `flash`.", "A socket cannot have a `flash` input");
    else check_route_input(r, also, false);
  }
  Fn *parts[] = {r->open, r->close};
  for (int k = 0; k < 2; k++) { // each part has its own names for them
    if (!parts[k] || fn->input_count < 2) continue;
    parts[k]->input_count = fn->input_count - 1;
    parts[k]->inputs = mem(sizeof *fn->inputs * (size_t)fn->input_count);
    memcpy(parts[k]->inputs, fn->inputs + 1, sizeof *fn->inputs * (size_t)(fn->input_count - 1));
  }
  const Input *in = &fn->inputs[0];
  Type *t = in->type;
  const Type *bad = has_error(t) ? NULL : not_for_json(t);
  if (in->fallback || t->kind == TY_OPTIONAL) error_at(in->loc, "Remove the `?` or the default value.", "There is always a message, so it cannot be left out");
  else if ((bad && t->kind != TY_BYTES) || (!has_error(t) && t->kind != TY_CLASS && t->kind != TY_LIST && t->kind != TY_MAP && t->kind != TY_ENUM && t->kind != TY_STRING && t->kind != TY_BYTES))
    error_at(in->loc, is_union(bad) ? union_json_help(bad) : "Use `string`, or a class with the fields that you need.", "A socket cannot get `%s`", t->name);
  else if (!has_error(t)) {
    if (t->kind != TY_STRING && t->kind != TY_BYTES && can_come_from_json(t, in->loc)) not_sent_company(t, in->loc);
    check_rules(in);
  }
}
