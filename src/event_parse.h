// event OrderPaid(order: Order), and on OrderPaid { }. Part of parser.c.
//
// An event is a function that the compiler writes: it calls each `on`, or puts it in the queue as a job.

static bool starts_event(void) { return is_word(peek(), "event") && peek_after()->kind == T_NAME && tokens[now + 2].kind == '('; }

static bool starts_on(void) {
  const Token *t = peek(), *after = &tokens[now + 2];
  return is_word(t, "on") && peek_after()->kind == T_NAME && (after->kind == '{' || is_word(after, "now") || is_word(after, "retry"));
}

static Event *parse_event(void) {
  static const char *const help = "Write it like: event OrderPaid(order: Order)";
  next();
  Token *name = expect_name("the name of an event");
  Event *e = mem(sizeof *e);
  Fn *fn = e->fn = mem(sizeof *fn);
  fn->name = name->text;
  fn->loc = name->loc;
  fn->result = &type_nothing;
  fn->event = e;
  fn->body = node(N_BLOCK, name->loc);
  parse_inputs(fn);
  if (is('{')) fatal_at(peek()->loc, text_format("%s. What happens then goes in: on %s { }", help, fn->name), "An event has no { }");
  if (is(':')) fatal_at(peek()->loc, help, "An event gives nothing back");
  if (is_word(peek(), "allow")) fatal_at(peek()->loc, "Remove `allow`. The page or api where it happens decides who may do that.", "Visitors cannot start an event themselves");
  return e;
}

// on OrderPaid retry 3 { }, or on OrderPaid now { }
static Fn *parse_on(void) {
  Program *p = program;
  Fn *fn = mem(sizeof *fn);
  fn->loc = next()->loc;
  Token *name = expect_name("the name of an event");
  fn->on_event = name->text;
  fn->name = text_format("on %s", name->text);
  fn->loc.len = name->loc.pos + name->loc.len - fn->loc.pos;
  fn->result = &type_nothing;
  fn->is_async = fn->fails = true;
  bool at_once = take_word("now");
  if (is_word(peek(), "retry")) {
    if (at_once) fatal_at(peek()->loc, "Remove `now` or `retry`.", "`now` runs once, before the program goes on");
    parse_retry(fn, "Write it like: on OrderPaid retry 3 { }");
  }
  if (!is('{')) expect_token('{', "`{`", "Write it like: on OrderPaid { }, or: on OrderPaid now { }");
  fn->body = parse_block();
  if (!at_once) fn->queue = ++p->job_count, uses_web = p->uses_env = p->uses_db = true;
  return fn;
}

static Event *find_event(int in, const char *name) {
  for (int i = 0; i < program->event_count; i++) if (file_of(program->events[i]->fn->loc.pos) == in && !strcmp(program->events[i]->fn->name, name)) return program->events[i];
  for (int i = 0; i < program->import_count; i++) {
    const Import *from = &program->imports[i];
    if (from->file != in || strcmp(from->name, name)) continue;
    for (int k = 0; k < program->event_count; k++) if (file_of(program->events[k]->fn->loc.pos) == from->from && !strcmp(program->events[k]->fn->name, from->own)) return program->events[k];
  }
  return NULL;
}

// The first thing that is called: a name that stays the same when other lines or other `on` are added.
static const char *first_call(const Node *n) {
  if (!n) return NULL;
  if (n->kind == N_CALL) return n->name;
  if (n->kind == N_METHOD) return n->a && n->a->kind == N_NAME ? text_format("%s.%s", n->a->name, n->name) : n->name;
  const char *found = NULL;
  const Node *const parts[] = {n->a, n->b, n->c};
  for (int i = 0; i < 3 && !found; i++) found = first_call(parts[i]);
  for (int i = 0; i < n->item_count && !found; i++) found = first_call(n->items[i]);
  return found;
}

// Each event calls its `on`, with its own inputs.
static void join_events(void) {
  Program *p = program;
  int count = p->fn_count, made = 0;
  for (int i = 0; i < count; i++) {
    Fn *fn = p->fns[i];
    if (!fn->on_event) continue;
    Event *e = find_event(file_of(fn->loc.pos), fn->on_event);
    if (!e) fatal_at(fn->loc, text_format("Write: event %s(...), and in another file: export event %s(...), with an import here.", fn->on_event, fn->on_event), "There is no event called `%s`", fn->on_event);
    const Fn *event = e->fn;
    const char *does = first_call(fn->body);
    fn->id = ++made;
    fn->name = does ? text_format("on %s: %s", event->name, does) : text_format("on %s", event->name);
    int same = 1;
    for (int k = 0; k < e->count; k++) same += !strncmp(e->on[k]->name, fn->name, strlen(fn->name)) && strchr("#", e->on[k]->name[strlen(fn->name)]);
    if (same > 1) fn->name = text_format("%s#%d", fn->name, same);
    fn->inputs = mem(sizeof *fn->inputs * (size_t)(event->input_count + 1));
    fn->input_count = event->input_count;
    Node *call = node(N_CALL, event->loc), *line = node(N_EXPR, event->loc);
    call->name = fn->name;
    call->fn = fn;
    call->args = mem(sizeof *call->args * (size_t)(event->input_count + 1));
    call->arg_count = event->input_count;
    for (int k = 0; k < event->input_count; k++) {
      fn->inputs[k] = (Input){.name = event->inputs[k].name, .loc = event->inputs[k].loc, .type = event->inputs[k].type};
      call->args[k].value = node(N_NAME, event->loc);
      call->args[k].value->name = event->inputs[k].name;
    }
    line->a = call;
    LIST_ADD(event->body->items, event->body->item_count, e->cap, line);
    LIST_ADD(e->on, e->count, e->on_cap, fn);
  }
}
