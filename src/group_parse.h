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
  if (!fn->input_count) fatal_at(inputs, "Write it like: (message: string). More inputs come once, from the address: (message: string, room: string)", "A socket needs an input for the message");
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

static bool starts_group(void) {
  const Token *after = peek_after();
  return is_word(peek(), "group") && (after->kind == T_STRING || is_word(after, "allow") || (group && (after->kind == '{' || is_word(after, "limit") || is_word(after, "from"))));
}

// `before (x)` alone can also call a function of the program.
static bool starts_step(void) {
  const Token *t = peek();
  if (!is_word(t, "before") && !is_word(t, "after")) return false;
  int after = peek_after()->kind;
  if (after == T_STRING || after == '{') return true;
  if (after != '(') return false;
  int end = now + 2;
  while (tokens[end].kind != ')' && tokens[end].kind != T_NEWLINE && tokens[end].kind != T_EOF) end++;
  return tokens[end].kind == ')' && tokens[end + 1].kind == '{';
}

// before "/admin/*" (request) { }, or in a group: before (request) { }
static void parse_step(void) {
  Token *word = next();
  const char *example = text_format(group ? "Write it like: %s (request) { }" : "Write it like: %s \"/admin/*\" (request) { }, or for all addresses: %s (request) { }", word->text, word->text);
  Step *s = mem(sizeof *s);
  Fn *fn = s->fn = mem(sizeof *fn);
  s->group = group;
  fn->loc = word->loc;
  fn->name = word->text;
  fn->result = &type_nothing;
  fn->is_api = fn->fails = true;
  fn->step = is_word(word, "before") ? STEP_BEFORE : STEP_AFTER;
  s->path = !group ? "/*" : *group->path && group->has_path ? text_format("%s/*", group->path) : NULL;
  if (is(T_STRING)) {
    Loc loc = peek()->loc;
    if (group) fatal_at(loc, "Remove the address.", "In a group, `%s` is for everything in the group", word->text);
    s->path = parse_path();
    const char *star = strchr(s->path, '*');
    if (star && (star[1] || star[-1] != '/')) fatal_at(loc, "Write it like: \"/admin/*\". That is /admin, and every address that starts with /admin/", "`*` can only be the last part of the address");
  }
  if (!is('(')) expect_token('(', "`(`", example);
  next();
  if (!is_word(peek(), "request") || peek_after()->kind != ')') fatal_at(peek()->loc, example, "`%s` has one input, and it is always called `request`", word->text);
  next(), next();
  if (is_word(peek(), "allow")) fatal_at(peek()->loc, "Remove it. Each page and api has its own `allow`, and it always counts.", "`%s` has no `allow`", word->text);
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Remove `fails`.", "`%s` can always fail", word->text);
  if (!is('{')) expect_token('{', "`{`", example);
  fn->body = parse_block();
  uses_web = program->uses_env = true;
  LIST_ADD(program->steps, program->step_count, program->step_cap, s);
}

static int path_parts(const Step *s) {
  int count = 0;
  for (const char *p = s->path; p && *p; p++) count += *p == '/' && p[1] && p[1] != '*';
  for (const char *p = s->path ? "" : s->group->path; *p; p++) count += *p == '/' && p[1];
  return count;
}

// The one with the shortest address runs first, so the outer one before the inner one. Else as they are written.
static void sort_steps(void) {
  Program *p = program;
  for (int i = 1; i < p->step_count; i++) {
    Step *s = p->steps[i];
    int k = i, parts = path_parts(s), depth_of = s->group ? s->group->depth : 0;
    for (; k; k--) {
      const Step *other = p->steps[k - 1];
      int others = path_parts(other), deep = other->group ? other->group->depth : 0;
      if (others < parts || (others == parts && deep <= depth_of)) break;
      p->steps[k] = p->steps[k - 1];
    }
    p->steps[k] = s;
  }
}

// Can this step run for a visit of this route? The running program looks at the real address.
bool step_covers(const Step *s, const Route *r) {
  if (r->special) return false;
  if (!s->path) {
    const Group *g = r->group;
    while (g && g != s->group) g = g->outer;
    return g != NULL;
  }
  const char *a = s->path, *b = r->is_call ? "/_an/call" : r->path;
  for (;; a += strcspn(a, "/"), b += strcspn(b, "/")) {
    if (!strcmp(a, "/*")) return true;
    if (!*a || !*b) return *a == *b;
    a++, b++;
    size_t x = strcspn(a, "/"), y = strcspn(b, "/");
    if (*a != '{' && *b != '{' && (x != y || memcmp(a, b, x))) return false;
  }
}

// Who can use an inner group: the same people, or fewer of them.
static void parse_inner_allow(Group *g) {
  const Fn *outer = &g->outer->allow;
  Fn *own = &g->allow;
  if (!is_word(peek(), "allow")) { *own = *outer; return; }
  Loc loc = peek()->loc;
  Group *around = group;
  group = NULL; // else parse_allow takes the one of the group
  parse_allow(own);
  group = around;
  bool same = own->needs_token == outer->needs_token && (!outer->role || (own->role && !strcmp(own->role, outer->role)));
  if (outer->needs_user && !(own->needs_user && same)) fatal_at(loc, "An inner group can only be for fewer people: `allow user` inside `allow public`, or `allow role(\"admin\")` inside `allow user`. Else put it outside this group.", "This opens what the group around it closes");
}

// Puts its path in front of everything inside, and its `allow`, `limit` and `from` on it.
static void parse_group(void) {
  Program *p = program;
  Group *outer = group, *here = mem(sizeof *here);
  here->outer = outer;
  here->depth = outer ? outer->depth + 1 : 1;
  here->path = outer ? outer->path : "";
  Loc word = next()->loc;
  if (is(T_STRING)) {
    Loc path_loc = peek()->loc;
    const char *path = parse_path();
    size_t len = strlen(path);
    if (len > 1 && path[len - 1] == '/') fatal_at(path_loc, "Remove the last `/`. The paths inside start with one.", "The path of a group cannot end with `/`");
    if (strchr(path, '*')) fatal_at(path_loc, "Write it like: group \"/admin\" allow role(\"admin\") { page \"/\" () { } }", "The path of a group cannot have a `*`");
    if (len > 1) here->path = text_format("%s%s", here->path, path), here->has_path = true;
  }
  if (outer) parse_inner_allow(here); else parse_allow(&here->allow);
  here->allow.loc = word;
  Route rules = {.fn = &here->allow};
  parse_route_options(&rules);
  here->from = rules.from;
  here->limit = rules.limit, here->limit_seconds = rules.limit_seconds;
  if (here->limit) here->limit_number = ++p->group_limits;
  Loc start = peek()->loc;
  if (!is('{')) expect_token('{', "`{`", "Write it like: group \"/admin\" allow role(\"admin\") { page \"/\" () { } }");
  next();
  go_deeper();
  group = here;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = peek();
    int after = peek_after()->kind;
    if (is(T_EOF)) fatal_at(start, "Add } where the group ends.", "This `{` has no matching `}`");
    if (is_word(t, "page") && after == T_INT) fatal_at(t->loc, "Put it outside the group.", "`page %s` is for the whole website", tokens[now + 1].text);
    if (is_static_page() || (is_word(t, "page") && (after == T_STRING || after == T_NAME)) || (is_word(t, "api") && (after == T_NAME || after == T_STRING))) LIST_ADD(p->routes, p->route_count, p->route_cap, parse_route());
    else if (is_word(t, "socket") && after == T_STRING) LIST_ADD(p->routes, p->route_count, p->route_cap, parse_socket());
    else if (starts_group()) parse_group();
    else if (starts_step()) parse_step();
    else fatal_at(t->loc, "Put it outside the group.", "A group can only have `page`, `api`, `socket`, `before`, `after` and other groups in it");
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) fatal_at(peek()->loc, "Put the next part on a new line.", "Unexpected %s", describe(peek()));
  }
  next();
  depth--;
  group = outer;
}
