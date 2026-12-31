// Part of parser.c: files from visitors, and work at fixed times.

// only ".jpg .png", or: only any
static const char *file_ends(void) {
  static const char *const help = "Write it like: only \".jpg .png\", or: only any";
  Token *t = peek();
  if (take_word("any")) return "*";
  const char *s = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
  if (!s || !*s) fatal_at(t->loc, help, "Expected the kinds of files, but found %s", describe(t));
  for (const char *c = s; *c; c++) {
    bool start = c == s || c[-1] == ' ', letter = (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9');
    bool end = !c[1] || c[1] == ' ';
    if (start ? *c != '.' || end : !letter && *c != ' ') fatal_at(t->loc, help, "These are not the ends of file names, in small letters with one space between them");
  }
  next();
  return s;
}

// 1 hour, or "1 hour". Gives the number of seconds.
static int parse_seconds(const char *help) {
  static const struct { const char *name; int seconds; } times[] = {{"second", 1}, {"minute", 60}, {"hour", 3600}, {"day", 86400}};
  Token *t = next();
  const char *number = t->text, *unit;
  Loc unit_loc = t->loc;
  if (t->kind == T_STRING) {
    number = t->part_count == 1 && t->parts[0].text ? t->parts[0].text : "";
    unit = strchr(number, ' ');
    if (!unit || strspn(number, "0123456789") != (size_t)(unit - number)) fatal_at(t->loc, help, "This is not a time");
    number = text_copy(number, (size_t)(unit++ - number));
  } else {
    if (t->kind != T_INT) fatal_at(t->loc, help, "Expected a time, but found %s", describe(t));
    Token *word = peek();
    unit = word->kind == T_NAME ? word->text : "";
    unit_loc = word->loc;
    if (word->kind != T_NAME) fatal_at(unit_loc, help, "Expected seconds, minutes, hours or days, but found %s", describe(word));
    next();
  }
  int seconds = 0;
  for (size_t i = 0; i < sizeof times / sizeof *times; i++) {
    size_t len = strlen(times[i].name);
    if (!strncmp(unit, times[i].name, len) && (!unit[len] || !strcmp(unit + len, "s"))) seconds = times[i].seconds;
  }
  if (!seconds) fatal_at(unit_loc, help, "Expected seconds, minutes, hours or days, but found `%s`", unit);
  int count = !*number || strlen(number) > 5 ? 0 : atoi(number);
  if (count < 1 || (long long)count * seconds > 366 * 86400) fatal_at(t->loc, help, "The time must be from 1 second to 366 days");
  return count * seconds;
}

// every 1 hour { }
static Fn *parse_every(void) {
  Fn *fn = mem(sizeof *fn);
  fn->loc = next()->loc;
  fn->name = "every";
  fn->result = &type_nothing;
  fn->is_async = fn->fails = true; // what fails is written to the window of the program
  fn->seconds = parse_seconds("Write it like: every 1 hour { }, or: every 30 minutes { }");
  if (is_word(peek(), "on") && is_word(peek_after(), "phone")) {
    next(), next();
    if (fn->seconds < 900) fatal_at(fn->loc, "Write 15 minutes or more. While the app is open, use a `timer` in the screen.", "A phone starts such work at most every 15 minutes");
    if (program->phone_job_count == 5) fatal_at(fn->loc, "Put them together. Each one costs battery.", "An app can have at most 5 of these");
    fn->on_phone = true;
    fn->body = parse_block();
    return fn;
  }
  int from = peek()->loc.pos;
  fn->body = parse_block();
  fn->mark = text_mark(from, tokens[now - 1].loc.pos + tokens[now - 1].loc.len, (unsigned long long)fn->seconds);
  uses_web = program->uses_env = true;
  return fn;
}

static void parse_retry(Fn *fn, const char *help) {
  Token *t = next(), *number = next();
  if (fn->retries) fatal_at(t->loc, NULL, "`retry` is written twice");
  if (number->kind != T_INT || strlen(number->text) > 2 || !(fn->retries = atoi(number->text)) || fn->retries > 20) fatal_at(number->loc, help, "`retry` needs a number from 1 to 20");
}

// job sendWelcome(email: string) retry 3 { }, or job cleanUp() every "1 day" { }
static Fn *parse_job(void) {
  static const char *const help = "Write it like: job sendWelcome(email: string) retry 3 { }";
  next();
  Token *name = expect_name("the name of a job");
  Fn *fn = mem(sizeof *fn);
  fn->name = name->text;
  fn->loc = name->loc;
  fn->result = &type_nothing;
  fn->is_async = fn->fails = true;
  fn->queue = ++program->job_count;
  if (!is('(')) expect_token('(', "`(`", help);
  parse_inputs(fn);
  if (is(':')) fatal_at(peek()->loc, "Save the result in the database.", "A job does not give a value back, because nobody waits for it");
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Remove `fails`.", "A job can always fail");
  if (is_word(peek(), "allow")) fatal_at(peek()->loc, "Remove `allow`. The page or api that adds the job decides who may do that.", "Visitors cannot start a job themselves");
  for (;;) {
    Token *t = peek();
    if (is_word(t, "retry")) parse_retry(fn, help);
    else if (take_word("every")) {
      if (fn->seconds) fatal_at(t->loc, NULL, "`every` is written twice");
      fn->seconds = parse_seconds("Write it like: job cleanUp() every \"1 day\" { }");
    } else break;
  }
  if (fn->seconds && fn->input_count) fatal_at(fn->inputs[0].loc, "Remove the inputs, or remove `every`.", "A job with `every` starts by itself, so nobody gives it inputs");
  fn->body = parse_block();
  uses_web = program->uses_env = program->uses_db = true;
  return fn;
}

typedef struct { const char *role, *above, *tell; Loc loc; } Second; // see work_parse.h
typedef struct { Token *inputs, *result, *allow, *body; int input_count, result_count, allow_count, body_count; } ActionParts;
static bool parse_second(Second *s);
static void second_task(Route *r, const Second *s, const ActionParts *parts);
static void take_second(Route *r, Second *s) {
  r->second = s->role, r->second_above = s->above, r->second_loc = s->loc;
  if (take_word("tell")) s->tell = expect_name("the name of a function, like: tell askBoss")->text;
}
static Token *copy_tokens(int from, int to, int *count) {
  Token *copy = mem(sizeof *copy * (size_t)(to - from + 1));
  memcpy(copy, tokens + from, sizeof *copy * (size_t)(to - from));
  return *count = to - from, copy;
}

// tool findNotes "Finds notes by a word" (word: string): [Note] allow token { }
// action order "Orders a tea" (id: int, count: int min 1) allow user { ask "Order {count}?" }: the person says yes first
static Route *parse_tool(void) {
  bool action = is_word(peek(), "action"), asks = action;
  const char *const help = action ? "Write it like: action order \"Orders a tea\" (id: int, count: int min 1) allow user { }" : "Write it like: tool findNotes \"Finds notes by a word\" (word: string): [Note] allow token { }";
  Route *r = mem(sizeof *r);
  Fn *fn = r->fn = mem(sizeof *fn);
  r->loc = fn->loc = next()->loc;
  Token *name = expect_name(action ? "the name of the action" : "the name of the tool"), *about = next();
  r->method = "POST";
  r->path_loc = name->loc;
  r->tool = name->text;
  r->path = text_format(action ? "/actions/%s" : "/mcp/%s", name->text);
  if (about->kind != T_STRING || about->part_count != 1 || !about->parts[0].text || !*about->parts[0].text) fatal_at(about->loc, help, "%s needs a text that says what it does, so that an AI knows when to use it", action ? "An action" : "A tool");
  r->about = about->parts[0].text;
  fn->name = text_format(action ? "action %s" : "tool %s", name->text);
  fn->is_api = true;
  fn->result = &type_nothing;
  if (!is('(')) expect_token('(', "`(`", help);
  ActionParts parts = {0};
  Second second = {0};
  int from = now;
  parse_inputs(fn);
  parts.inputs = copy_tokens(from, now, &parts.input_count), from = now;
  parse_answer_type(r);
  parts.result = copy_tokens(from, now, &parts.result_count);
  if (fn->gives_stream) fatal_at(r->loc, "Give a list, or a text.", "%s gives its whole answer at once", action ? "An action" : "A tool");
  fn->fails = take_word("fails");
  from = now;
  parse_allow(fn);
  parts.allow = copy_tokens(from, now, &parts.allow_count);
  if (action && parse_second(&second)) take_second(r, &second);
  parse_route_options(r);
  if (action && !second.role && parse_second(&second)) take_second(r, &second);
  if (!action && is_word(peek(), "approve")) fatal_at(peek()->loc, "Only an `action` changes something, so only an `action` or a `task` can wait for a second person.", "A tool only reads, so nobody has to approve it");
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, help, "`fails` comes before `allow`");
  if (take_word("show")) {
    r->show_loc = peek()->loc;
    r->show = expect_name("the name of a view")->text;
    parse_route_options(r);
  }
  if (action && is_word(peek(), "without") && is_word(peek_after(), "asking")) next(), next(), asks = false;
  if (second.role && !asks) fatal_at(second.loc, "Remove `without asking`.", "An action that a second person must approve always asks the first person too");
  if (action && second.role) {
    int end = now, deep = 0;
    do deep += tokens[end].kind == '{' ? 1 : tokens[end].kind == '}' ? -1 : 0; while (tokens[end++].kind != T_EOF && deep);
    parts.body = copy_tokens(now, end, &parts.body_count);
  }
  r->is_action = action, r->asks = asks;
  if (action) fn->fails = uses_ai = true, parse_action_body(r, asks); // it can always fail: the person can say no
  else fn->body = parse_block();
  if (second.role) second_task(r, &second, &parts);
  uses_web = true;
  return r;
}

// webhook "/payment" (event: Payment) from stripe secret env("PAYMENT_SECRET") { }
static Route *parse_webhook(void) {
  static const char *const help = "Write it like: webhook \"/payment\" (event: Payment) secret env(\"PAYMENT_SECRET\") { }";
  Route *r = mem(sizeof *r);
  Fn *fn = r->fn = mem(sizeof *fn);
  r->loc = fn->loc = next()->loc;
  r->method = "POST";
  r->is_hook = true;
  r->path_loc = peek()->loc;
  r->path = parse_path();
  if (strchr(r->path, '{')) fatal_at(r->path_loc, "Write one webhook for each address.", "The path of a webhook cannot have inputs");
  fn->name = text_format("webhook %s", r->path);
  fn->result = &type_nothing;
  if (!is('(')) expect_token('(', "`(`", help);
  parse_inputs(fn);
  fn->is_api = fn->fails = true;
  if (is(':')) fatal_at(peek()->loc, "Remove the type. The sender only needs to know that the message has arrived.", "A webhook does not give a value back");
  for (;;) {
    Token *t = peek();
    if (is_word(t, "secret") && !r->hook_secret) {
      next();
      Token *call = peek();
      if (call->kind == T_STRING) fatal_at(call->loc, "Put it in the file .env, and write: secret env(\"PAYMENT_SECRET\")", "A secret may not be written in the code");
      if (!take_word("env")) fatal_at(call->loc, help, "Expected `env`, but found %s", describe(call));
      expect_token('(', "`(`", help);
      Token *name = peek();
      if (name->kind != T_STRING || name->part_count != 1 || !name->parts[0].text) fatal_at(name->loc, help, "Expected the name of the setting as plain text, but found %s", describe(name));
      next();
      expect_token(')', "`)`", help);
      r->hook_secret = name->parts[0].text;
    } else if (is_word(t, "from") && !r->hook_from) {
      static const char *const from = "Write: from stripe, from github, or the header with the signature: from \"X-Shop-Signature\"";
      next();
      Token *who = next();
      if (is_word(who, "stripe") || is_word(who, "github")) r->hook_from = who->text;
      else {
        const char *name = who->kind == T_STRING && who->part_count == 1 ? who->parts[0].text : NULL;
        if (!name) fatal_at(who->loc, from, "This sender is not known");
        for (const char *c = name; *c; c++)
          if (!(*c >= 'a' && *c <= 'z') && !(*c >= 'A' && *c <= 'Z') && !(*c >= '0' && *c <= '9') && *c != '-' && *c != '_') fatal_at(who->loc, from, "This is not the name of a header");
        r->hook_from = text_format("\"%s", name); // a name of a header starts with a quote here
      }
    } else if (is_word(t, "limit") && !r->limit) parse_limit(r);
    else if (is_word(t, "allow")) fatal_at(t->loc, "Remove `allow`.", "The signature decides who can use a webhook");
    else if (is_word(t, "fails")) fatal_at(t->loc, "Remove `fails`.", "A webhook can always fail. The sender then tries again");
    else break;
  }
  if (!r->hook_secret) fatal_at(peek()->loc, "Write it before the `{`, like: secret env(\"PAYMENT_SECRET\"). The sender shows you the secret.", "A webhook needs a secret, or everybody could send false messages");
  fn->body = parse_block();
  program->hook_count++;
  uses_web = program->uses_env = program->uses_db = true;
  return r;
}
