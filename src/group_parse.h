// Part of parser.c: socket "/chat" (message: string) allow user { }, and group "/admin" allow role("admin") { }

// A visitor who does not go away for a while, with code for when they come, send something and leave.
static Route *parse_socket(void) {
  static const char *const help = "Write it like: socket \"/chat\" (message: string) allow user { message { sendAll(message) } }";
  Route *r = mem(sizeof *r);
  Fn *fn = r->fn = mem(sizeof *fn);
  r->loc = fn->loc = next()->loc;
  r->method = "SOCKET"; // so that a page can have the same address
  r->is_socket = true;
  r->path_loc = peek()->loc;
  r->path = in_group(parse_path());
  if (strchr(r->path, '{')) fatal_at(r->path_loc, "Send what is needed in a message.", "The path of a socket cannot have inputs");
  fn->name = text_format("socket %s", r->path);
  fn->result = &type_nothing;
  fn->is_api = fn->is_socket = fn->fails = true;
  if (!is('(')) expect_token('(', "`(`", help);
  Loc inputs = peek()->loc;
  parse_inputs(fn);
  if (fn->input_count != 1) fatal_at(fn->input_count ? fn->inputs[1].loc : inputs, "For more than one value, make a class and write: (message: ChatMessage). Visitors then send JSON.", "A socket has one input: the message");
  if (is(':')) fatal_at(peek()->loc, "Remove the type. Answer with send(...).", "A socket does not give a value back");
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Remove `fails`.", "A socket can always fail. Its connection then ends");
  parse_allow(fn);
  parse_route_options(r);
  Loc start = peek()->loc;
  if (!is('{')) expect_token('{', "`{`", help);
  next();
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = peek();
    bool open = is_word(t, "open"), close = is_word(t, "close"), message = is_word(t, "message");
    if (is(T_EOF)) fatal_at(start, "Add } where this part ends.", "This `{` has no matching `}`");
    if ((!open && !close && !message) || peek_after()->kind != '{') fatal_at(t->loc, "A socket has these parts: open { }, message { } and close { }. Put the code in one of them.", "Unexpected %s", describe(t));
    if (open ? r->open != NULL : close ? r->close != NULL : fn->body != NULL) fatal_at(t->loc, "Put the code of both together.", "`%s` is written twice", t->text);
    next();
    Node *body = parse_block();
    if (message) { fn->body = body; fn->socket_part = "message"; continue; }
    Fn *part = mem(sizeof *part);
    *part = *fn;
    part->loc = t->loc;
    part->socket_part = open ? "open" : "close";
    part->inputs = NULL;
    part->input_count = 0;
    part->body = body;
    if (open) r->open = part; else r->close = part;
  }
  next();
  if (!fn->body) fatal_at(r->loc, "Add: message { }", "This socket does nothing with its messages");
  uses_web = program->uses_env = true;
  return r;
}

// An older program can have a class that is called `stream`. Then that is what the api gives.
static void stream_is_class(Program *p) {
  bool found = false;
  for (int i = 0; i < p->class_count; i++) found |= !strcmp(p->classes[i]->name, "stream");
  for (int i = 0; i < p->enum_count; i++) found |= !strcmp(p->enums[i]->name, "stream");
  for (int i = 0; found && i < p->route_count; i++) {
    Fn *fn = p->routes[i]->fn;
    if (!fn->gives_stream) continue;
    fn->gives_stream = false;
    fn->result = named_type("stream", fn->loc, file_of(fn->loc.pos));
  }
}

// Puts its path in front of everything inside, and its `allow` on it.
static void parse_group(void) {
  Program *p = program;
  Group *outer = group, here = {0};
  Fn allow = {0};
  next();
  Loc path_loc = peek()->loc;
  const char *path = parse_path();
  size_t len = strlen(path);
  if (len > 1 && path[len - 1] == '/') fatal_at(path_loc, "Remove the last `/`. The paths inside start with one.", "The path of a group cannot end with `/`");
  parse_allow(&allow);
  if (is_word(peek(), "limit") || is_word(peek(), "from")) fatal_at(peek()->loc, "Write it after the ( ) of each `page` or `api` that needs it.", "`%s` cannot be used for a whole group", peek()->text);
  here = (Group){.path = text_format("%s%s", outer ? outer->path : "", len > 1 ? path : ""), .allow = allow};
  Loc start = peek()->loc;
  if (!is('{')) expect_token('{', "`{`", "Write it like: group \"/admin\" allow role(\"admin\") { page \"/\" () { } }");
  next();
  go_deeper();
  group = &here;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = peek();
    int after = peek_after()->kind;
    if (is(T_EOF)) fatal_at(start, "Add } where the group ends.", "This `{` has no matching `}`");
    if (is_word(t, "page") && after == T_INT) fatal_at(t->loc, "Put it outside the group.", "`page %s` is for the whole website", tokens[now + 1].text);
    if ((is_word(t, "page") && (after == T_STRING || after == T_NAME)) || (is_word(t, "api") && (after == T_NAME || after == T_STRING))) LIST_ADD(p->routes, p->route_count, p->route_cap, parse_route());
    else if (is_word(t, "socket") && after == T_STRING) LIST_ADD(p->routes, p->route_count, p->route_cap, parse_socket());
    else if (is_word(t, "group") && after == T_STRING) parse_group();
    else fatal_at(t->loc, "Put it outside the group.", "A group can only have `page`, `api`, `socket` and other groups in it");
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) fatal_at(peek()->loc, "Put the next part on a new line.", "Unexpected %s", describe(peek()));
  }
  next();
  depth--;
  group = outer;
}
