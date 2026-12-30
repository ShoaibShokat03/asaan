// Part of parser.c: task monthReport "Makes the monthly report" (month: int) retry 3 allow role("admin") { step "Add up" { } }
//
// A task becomes: the address POST /tasks/monthReport with the steps, which only the queue can visit, so `allow`, `user` and the checks
// of inputs are those of every other api. An action, so that people can start it in a talk. A function behind monthReport.start(...).
// And a job, which runs one step and then adds the next one. The rest is in runtime/work.an.

typedef struct { Token *list; int count, cap; Loc loc; } WorkCode;

static bool starts_task(void) { return is_word(peek(), "task") && peek_after()->kind == T_NAME && tokens[now + 2].kind == T_STRING; }

// Adds the tokens of a short text. 'plain text', and @ for the next part
static void work_code(WorkCode *w, const char *text, const WorkPart *parts) {
  static const char *const keywords[] = {"let", "var", "fn", "if", "else", "in", "return", "true", "false", "null", "try", "catch", "async", "await"};
  for (const char *c = text; *c;) {
    if (*c == ' ') { c++; continue; }
    if (*c == '@') {
      for (int i = 0; i < parts->count; i++) LIST_ADD(w->list, w->count, w->cap, parts->from[i]);
      parts++, c++;
      continue;
    }
    size_t n = 1;
    int kind = (unsigned char)*c;
    const char *from = c;
    if (*c == '\'') {
      n = strcspn(++from, "'");
      kind = T_STRING, c = from + n + 1;
    } else {
      if (isalpha((unsigned char)*c)) { while (isalnum((unsigned char)c[n]) || c[n] == '_' || c[n] == '$') n++; kind = T_NAME; }
      else if (isdigit((unsigned char)*c)) { while (isdigit((unsigned char)c[n])) n++; kind = T_INT; }
      else if (*c == '\n') kind = T_NEWLINE;
      else if (*c == '!' && c[1] == '=') n = 2, kind = T_NE;
      else if (*c == '=' && c[1] == '>') n = 2, kind = T_ARROW;
      c += n;
    }
    Token t = talk_token(kind, text_copy(from, n), w->loc);
    for (size_t i = 0; kind == T_NAME && i < sizeof keywords / sizeof *keywords; i++) if (!strcmp(t.text, keywords[i])) t.kind = T_KEYWORD;
    LIST_ADD(w->list, w->count, w->cap, t);
  }
}

static WorkPart work_range(int from, int to) {
  Token *copy = mem(sizeof *copy * (size_t)(to - from + 1));
  memcpy(copy, tokens + from, sizeof *copy * (size_t)(to - from));
  return (WorkPart){copy, to - from};
}
static WorkPart work_text(const char *text, Loc loc) {
  Token *t = mem(sizeof *t);
  *t = talk_token(T_STRING, text, loc);
  return (WorkPart){t, 1};
}

// Puts the code in front of what comes next, so that it can be read like code of the program
static void work_read(const char *text, Loc loc, const WorkPart *parts) {
  WorkCode w = {.loc = loc};
  work_code(&w, text, parts);
  talk_insert(now, w.list, w.count);
}

static void work_add_fn(Fn *fn, bool exported) {
  Program *p = program;
  fn->is_exported = exported;
  LIST_ADD(p->fns, p->fn_count, p->fn_cap, fn);
}

// Before `ask`, a step may only read what the question needs. As in an action
static void work_check_ask(const Node *body, Loc loc) {
  int at = -1;
  for (int i = 0; i < body->item_count && at < 0; i++) if (is_ask(body->items[i])) at = i;
  if (asks_seen > 1) fatal_at(loc, "Ask one question about everything that this step will do, or make two steps.", "A step has only one `ask`");
  if (asks_seen && at < 0) fatal_at(loc, "Write `ask` directly in the step, and not inside `if` or a loop. Before it, read what the question needs.", "`ask` must always be reached");
  for (int i = 0; i < at; i++) {
    const Node *n = body->items[i];
    if (n->kind != N_LET && n->kind != N_IF && !(n->kind == N_EXPR && n->a && n->a->kind == N_IF)) fatal_at(n->loc, "Before `ask`, only read what the question needs, with `let` and `if`. Put this line after it, or in the step before.", "This would happen before the person says yes");
  }
}

// approve by role("boss") above 50000 tell askBoss
static bool parse_second(Second *s) {
  static const char *const help = "Write it like: approve by role(\"boss\"), or with a sum: approve by role(\"boss\") above 50000";
  if (!is_word(peek(), "approve")) return false;
  if (s->role) fatal_at(peek()->loc, NULL, "`approve` is written twice");
  s->loc = next()->loc;
  if (!take_word("by")) fatal_at(peek()->loc, help, "Expected `by` after `approve`, but found %s", describe(peek()));
  const Token *role = next();
  if (!is_word(role, "role") || !is('(')) fatal_at(role->loc, help, "`approve by` needs a role");
  next();
  const Token *name = next();
  s->role = talk_plain(name);
  if (!s->role || !*s->role) fatal_at(name->loc, help, "`role` needs the name of the role as plain text");
  expect_token(')', "`)`", help);
  s->loc = span(s->loc, name->loc);
  if (take_word("above")) {
    const Token *t = next();
    if ((t->kind != T_INT && t->kind != T_FLOAT) || strspn(t->text, "0123456789.") != strlen(t->text)) fatal_at(t->loc, help, "`above` needs a number");
    s->above = t->text;
  }
  return true;
}

static Node *parse_steps(Loc name) {
  static const char *const help = "Write it like: step \"Add up the money\" { let total = orders.sum((o) => o.price) }";
  Node *body = node(N_BLOCK, name);
  int cap = 0;
  next();
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = peek();
    if (t->kind == T_EOF) fatal_at(name, "Add the missing `}`.", "The `{` of this task is never closed");
    if (!is_word(t, "step")) fatal_at(t->loc, help, "A task has only steps in its { }, but here is %s", describe(t));
    next();
    const Token *title = next();
    const char *text = talk_plain(title);
    if (!text || !*text || strlen(text) > 100) fatal_at(title->loc, help, "A step needs a short text that says what it does");
    for (int i = 0; i < body->item_count; i++) if (!strcmp(body->items[i]->name, text)) fatal_at(title->loc, "Give it another name.", "This task has two steps `%s`", text);
    if (!is('{')) fatal_at(peek()->loc, help, "Expected `{` after the name of the step, but found %s", describe(peek()));
    Node *n = node(N_STEP, t->loc);
    n->name = text;
    n->op = body->item_count;
    in_action = true, asks_seen = 0;
    n->b = parse_block();
    in_action = false;
    work_check_ask(n->b, t->loc);
    n->flag = asks_seen > 0;
    LIST_ADD(body->items, body->item_count, cap, n);
  }
  next();
  if (!body->item_count) fatal_at(name, help, "A task needs at least one step");
  if (body->item_count > 100) fatal_at(name, "Put some of the work together, or make two tasks.", "A task can have at most 100 steps");
  return body;
}

#define WORK "Work$" // our class, also in a file with its own `Work`
static void work_import_one(const char *name, Loc loc) { talk_import(name, "work", loc); }
static void work_import(Loc loc) {
  static const char *const names[] = {"workStart", "workTimed", "workStep", "workGet"};
  for (int i = 0; i < 4; i++) talk_import(names[i], "work", loc);
  if (!makes_type(tokens, token_count, "Work")) talk_import("Work", "work", loc);
  for (int i = 0; i < program->import_count; i++) if (program->imports[i].file == file && !strcmp(program->imports[i].name, WORK)) return;
  int from = find_file(text_format("%swork%s", OWN_FOLDER, LANG_EXT), loc);
  LIST_ADD(program->imports, program->import_count, program->import_cap, ((Import){.name = WORK, .own = "Work", .loc = loc, .as_loc = loc, .file = file, .from = from}));
}

// Runs when the tokens of a file are new: a function before the task can have an input (work: Work)
static void find_tasks(void) {
  for (int i = 0; i + 2 < token_count; i++)
    if (is_word(&tokens[i], "task") && tokens[i + 1].kind == T_NAME && tokens[i + 2].kind == T_STRING && (!i || tokens[i - 1].kind == T_NEWLINE || is_word(&tokens[i - 1], "export"))) return work_import(tokens[i + 1].loc);
}

static Route *parse_task(bool exported) {
  static const char *const help = "Write it like: task monthReport \"Makes the monthly report\" (month: int) allow role(\"admin\") { step \"Collect the orders\" { } }";
  if (group) fatal_at(peek()->loc, "Move it out of the { } of the group.", "A task cannot be in a group");
  next();
  const Token *name = expect_name("the name of the task"), *about = next();
  Loc loc = name->loc;
  if (!talk_plain(about) || !*talk_plain(about)) fatal_at(about->loc, help, "A task needs a text that says what it does");
  if (strlen(name->text) > 100) fatal_at(loc, "Choose a shorter name.", "The name of this task is too long");
  if (!is('(')) expect_token('(', "`(`", help);
  int from = now;
  Fn inputs = {.name = name->text, .loc = loc, .is_api = true};
  parse_inputs(&inputs); // only for the names. It is read again below
  WorkPart in = work_range(from, now), allow = {0}, robot = work_text("", loc), title = work_text(talk_plain(about), about->loc);
  int retries = 0, seconds = 0;
  bool asks = true;
  Second second = {0};
  const char *tell = NULL, *robot_name = NULL, *when_row = NULL, *when_folder = NULL;
  Loc when = loc;
  if (is(':')) fatal_at(peek()->loc, "Save the result in the database in the last step.", "A task does not give a value back, because it can take days");
  for (;;) {
    const Token *t = peek();
    if (is_word(t, "retry")) {
      Fn fn = {0};
      if (retries) fatal_at(t->loc, NULL, "`retry` is written twice");
      parse_retry(&fn, help), retries = fn.retries;
    } else if (is_word(t, "every")) {
      if (seconds) fatal_at(t->loc, NULL, "`every` is written twice");
      next(), seconds = parse_seconds("Write it like: every \"1 day\"");
    } else if (is_word(t, "when")) {
      static const char *const how = "Write it like: when row Order, or: when file \"D:/bills/new\"";
      if (when_row || when_folder) fatal_at(t->loc, NULL, "`when` is written twice");
      next();
      const Token *kind = next(), *what = next();
      when = span(t->loc, what->loc);
      if (is_word(kind, "row") && what->kind == T_NAME) when_row = what->text;
      else if (is_word(kind, "file") && talk_plain(what) && *talk_plain(what)) when_folder = talk_plain(what);
      else fatal_at(kind->loc, how, "`when` needs a row of a table, or a folder for files");
    } else if (is_word(t, "as")) {
      next();
      const Token *who = next();
      if (!talk_plain(who) || !strchr(talk_plain(who), '@')) fatal_at(who->loc, "Write it like: as \"robot@shop.com\"", "`as` needs the email of a user of this program");
      robot = work_text(talk_plain(who), who->loc), robot_name = talk_plain(who);
    } else if (is_word(t, "tell")) {
      next();
      if (tell) fatal_at(t->loc, NULL, "`tell` is written twice");
      tell = expect_name("the name of a function, like: tell tellBoss")->text;
    } else if (is_word(t, "approve")) parse_second(&second);
    else if (is_word(t, "allow")) {
      if (allow.count) fatal_at(t->loc, NULL, "`allow` is written twice");
      int start = now;
      Fn fn = {.name = name->text, .is_api = true};
      parse_allow(&fn);
      if (fn.needs_token) fatal_at(fn.allow_loc, "Write: allow user, or: allow role(\"admin\")", "A task works for a person, so it cannot use `allow token`");
      allow = work_range(start, now);
    } else if (is_word(t, "without") && is_word(peek_after(), "asking")) next(), next(), asks = false;
    else if (is_word(t, "fails")) fatal_at(t->loc, "Remove `fails`.", "A task can always fail");
    else if (is_word(t, "limit")) fatal_at(t->loc, "Remove it. To limit who starts it, write an `api` or an `action` with `limit` that calls the `start` of this task.", "A task has no `limit`");
    else break;
  }
  if (!allow.count) fatal_at(loc, help, "Say who can start this task, with `allow`");
  if (!is('{')) expect_token('{', "`{`", help);
  if ((when_row || when_folder) && seconds) fatal_at(when, "Keep one of them, or make two tasks.", "A task has `every` or `when`, but not both");
  if ((when_row || when_folder) && inputs.input_count != 1) fatal_at(when, when_row ? "Write one input, the id of the new row: (id: int)" : "Write one input, the path of the new file: (path: string)", "`when` gives this task one input");
  if (seconds && inputs.input_count && !inputs.inputs[0].fallback) fatal_at(inputs.inputs[0].loc, "Remove the inputs, or remove `every`.", "A task with `every` starts by itself, so nobody gives it inputs");
  Node *steps = parse_steps(loc);
  if (second.role) {
    int asking = 0;
    for (int i = 0; i < steps->item_count; i++) for (int k = 0; steps->items[i]->flag && k < steps->items[i]->b->item_count; k++) {
      const Node *line = steps->items[i]->b->items[k];
      if (!is_ask(line)) continue;
      asking++;
      if (second.above && !asks_with_sum(line)) fatal_at(line->loc, "Write the sum behind the question, like: ask \"Pay {sum} to {name}?\" amount sum", "`above` needs a sum to look at in each question of this task");
    }
    if (!asking) fatal_at(second.loc, "Write `ask` in the step that needs the yes, like: ask \"Pay {sum} to {name}?\" amount sum", "Nothing in this task asks, so there is nothing to approve");
  }
  uses_web = program->uses_env = program->uses_db = uses_ai = uses_work = true;

  const char *n = name->text;
  work_read(text_format("api POST '/tasks/%s' @ fails @ { }", n), loc, (WorkPart[]){in, allow});
  Route *r = parse_route();
  r->fn->body = steps;
  r->task = n, r->about = talk_plain(about), r->retries = retries, r->is_timed = seconds || when_row || when_folder;
  r->second = second.role, r->second_above = second.above, r->second_loc = second.loc;
  r->when_row = when_row, r->when_file = when_folder, r->when_loc = when;
  r->robot = robot_name, r->robot_loc = robot.from->loc;
  add_route(r);

  Buf values = {0}; // "month=3" as JSON
  for (int i = 0; i < inputs.input_count; i++) buf_format(&values, "%s'%s' , json . text ( %s )", i ? " , " : "", inputs.inputs[i].name, inputs.inputs[i].name);
  work_read(text_format("async fn %s$start @ : " WORK " fails { return try await workStart ( '%s' , [ %s ] , @ ) }", n, n, values.data ? values.data : ""), loc, (WorkPart[]){in, robot});
  in_server_fn = true; // its inputs can have rules, such as `min 1`. workStart checks them
  Fn *start = parse_fn(true);
  in_server_fn = false;
  work_add_fn(start, exported);

  work_read(text_format("job %s ( id : int , step : int ) { try await workStep ( '%s' , id , step ) }", n, n), loc, NULL);
  Fn *job = parse_job();
  job->retries = 1000; // workStep decides when it is enough
  job->starts = start;
  work_add_fn(job, exported);

  if (seconds) {
    work_read(text_format("job %s$time ( ) { try await workTimed ( '%s' , @ ) }", n, n), loc, &robot);
    Fn *timed = parse_job();
    timed->seconds = seconds;
    work_add_fn(timed, false);
  }
  if (when_row) {
    work_import_one("workWhen", loc);
    work_read(text_format("job %s$when ( id : int ) retry 5 { try await workWhen ( '%s' , @ , '%s' , 'the row in %s with the id' , json . text ( id ) ) }", n, n, inputs.inputs[0].name, when_row), loc, &robot);
    work_add_fn(parse_job(), false);
  }
  if (when_folder) {
    WorkPart both[] = {work_text(when_folder, when), robot};
    work_import_one("workLook", loc);
    work_read(text_format("job %s$look ( ) { try await workLook ( '%s' , @ , @ , '%s' ) }", n, n, inputs.inputs[0].name), loc, both);
    Fn *look = parse_job();
    look->seconds = 5;
    work_add_fn(look, false);
  }
  if (tell) {
    work_read(text_format("job %s$tell ( id : int ) retry 5 { try await %s ( try await workGet ( id ) ) }", n, tell), loc, NULL);
    work_add_fn(parse_job(), false);
  }
  Buf given = {0};
  for (int i = 0; i < inputs.input_count; i++) buf_format(&given, "%s%s : %s", i ? " , " : "", inputs.inputs[i].name, inputs.inputs[i].name);
  work_read(text_format("action %s @ @ : " WORK " fails @ %s { return try await %s$start ( %s ) }", n, asks ? "" : "without asking", n, given.data ? given.data : ""), loc, (WorkPart[]){title, in, allow});
  add_route(parse_tool());
  return r;
}

// action pay "Pays a bill" (id: int) allow user approve by role("boss") above 50000 tell askBoss { ... }
// After the yes of the person, the action does nothing more itself. The same code is also a hidden task with one step, which asks
// the second person and then does it, with the rights of the first one.
static void second_task(Route *action, const Second *s, const ActionParts *parts) {
  Loc loc = action->path_loc;
  const char *n = text_format("%s$second", action->tool);
  WorkPart in = {parts->inputs, parts->input_count}, result = {parts->result, parts->result_count}, allow = {parts->allow, parts->allow_count}, body = {parts->body, parts->body_count};
  if (action->fn->needs_token) fatal_at(s->loc, "Write: allow user, or: allow role(\"clerk\")", "The second person must be somebody else than the first one, so `allow token` is not possible here");
  if (!action->fn->needs_user) fatal_at(s->loc, "Write: allow user, or: allow role(\"clerk\")", "The second person must be somebody else than the first one, so the first one must be signed in");
  uses_web = program->uses_env = program->uses_db = uses_ai = uses_work = true;

  // In the action, right after its question
  Buf values = {0};
  for (int i = 0; i < action->fn->input_count; i++) buf_format(&values, "%s'%s' , json . text ( %s )", i ? " , " : "", action->fn->inputs[i].name, action->fn->inputs[i].name);
  work_read(text_format("{ try await workSecond ( '%s' , [ %s ] ) \n } ", n, values.data ? values.data : ""), loc, NULL);
  Node *call = parse_block()->items[0], *block = action->fn->body;
  Node **items = mem(sizeof *items * (size_t)(block->item_count + 1));
  int at = 0;
  while (!is_ask(block->items[at])) at++;
  for (int i = 0; i <= block->item_count; i++) items[i] = i <= at ? block->items[i] : i == at + 1 ? call : block->items[i - 1];
  block->items = items, block->item_count++;

  work_read(text_format("api POST '/tasks/%s' @ @ fails @ { }", n), loc, (WorkPart[]){in, result, allow});
  Route *r = parse_route();
  work_read("@", loc, &body);
  Route same = {.loc = action->loc, .fn = r->fn};
  parse_action_body(&same, true);
  Node *step = node(N_STEP, loc), *steps = node(N_BLOCK, loc);
  step->name = action->about, step->b = r->fn->body, step->flag = step->is_live = true;
  steps->items = mem(sizeof *steps->items), steps->items[0] = step, steps->item_count = 1;
  r->fn->body = steps;
  r->task = n, r->about = action->about, r->is_second = true;
  r->second = s->role, r->second_above = s->above, r->second_loc = s->loc;
  add_route(r);
  work_read(text_format("job %s ( id : int , step : int ) { try await workStep ( '%s' , id , step ) }", n, n), loc, NULL);
  Fn *job = parse_job();
  job->retries = 1000;
  work_add_fn(job, false);
  if (s->tell) {
    work_read(text_format("job %s$tell ( id : int ) retry 5 { try await %s ( try await workGet ( id ) ) }", n, s->tell), loc, NULL);
    work_add_fn(parse_job(), false);
  }
  work_import(loc), work_import_one("workSecond", loc);
}
