// Part of parser.c: ai.write, ai.read<Bill>, `ai.models(...)` and `action`. `ai.config(...)` is in talk_parse.h. What they do is in runtime/ai.an and runtime/ai.h.
#include <stdlib.h>

static struct { const char *name; Loc loc; } *ai_uses; // use: smart
static int ai_use_count, ai_use_cap;
static Buf ai_models;       // what aiModels() in runtime/ai.an gives
static Loc ai_models_loc;
static struct { Loc loc, model_loc; int count; long long limit, shares[2]; Loc shares_loc; const char *model; } ai_one; // the `model:` and `limit:` of `ai.config`, for a program without `ai.models`
static int asks_seen;       // `ask` in the action that is read now, also deep inside
static bool in_action;
static void agent_run(int i); // see agent_parse.h

static void ai_start(void) {
  ai_uses = NULL;
  ai_use_count = ai_use_cap = asks_seen = 0;
  ai_models = (Buf){0};
  ai_models_loc = (Loc){0};
  memset(&ai_one, 0, sizeof ai_one);
  in_action = false;
}

static void ai_remove(int i, int count) {
  memmove(&tokens[i], &tokens[i + count], sizeof *tokens * (size_t)(token_count - i - count));
  token_count -= count;
}

// The token i is `Ai`, before a dot. ai.read<Bill>(...) becomes aiRead<Bill>(...), because a function of a class has no own types.
// In the brackets, `most: 50 words` becomes 50, and `use: smart` a text.
static void simplify_ai(int i) {
  Token *name = &tokens[i + 2];
  if (is_word(name, "start") && tokens[i + 3].kind == '(') name->text = "config"; // the word of 0.9.5, which still works
  bool read = is_word(name, "read"), choose = is_word(name, "choose");
  if (is_word(name, "run") && tokens[i + 3].kind == '(') return agent_run(i);
  if (is_word(name, "config") || is_word(name, "models")) { // settings of the whole program
    int level = 0;
    for (int k = 0; k < i; k++) level += tokens[k].kind == '{' ? 1 : tokens[k].kind == '}' ? -1 : 0;
    if (level > 0) fatal_at(name->loc, "Write it in the main file, outside all functions and pages.", "`ai.%s` is a setting of the whole program", name->text);
    if (i && tokens[i - 1].kind != T_NEWLINE) fatal_at(name->loc, "Write it on its own line, without `let` and without anything before it.", "`ai.%s` gives no value", name->text);
  }
  if (!read && !choose && !is_word(name, "write") && !is_word(name, "practice")) return;
  if (read || choose) {
    static const char *const helps[] = {"Write it like: let mood = try await ai.choose<Mood>(message)", "Write it like: let bill = try await ai.read<Bill>(photo)"};
    if (tokens[i + 3].kind != '<') fatal_at(name->loc, helps[read], "`ai.%s` needs the type of the answer between `<` and `>`", name->text);
    tokens[i].text = read ? "aiRead" : "aiChoose";
    tokens[i].loc = span(tokens[i].loc, name->loc);
    ai_remove(i + 1, 2);
  }
  int level = 0;
  for (int k = i + 1; k + 1 < token_count; k++) {
    Token *t = &tokens[k];
    if (t->kind == '(') level++;
    else if (t->kind == ')' && --level <= 0) return;
    if (level != 1 || t[0].kind != T_NAME || t[1].kind != ':') continue;
    if (is_word(t, "most") && t[2].kind == T_INT && (is_word(&t[3], "words") || is_word(&t[3], "word"))) ai_remove(k + 3, 1);
    else if (is_word(t, "use") && t[2].kind == T_NAME && (t[3].kind == ',' || t[3].kind == ')')) {
      LIST_ADD(ai_uses, ai_use_count, ai_use_cap, ((__typeof__(*ai_uses)){t[2].text, t[2].loc}));
      StrPart *part = mem(sizeof *part);
      part->text = t[2].text;
      t[2].kind = T_STRING, t[2].parts = part, t[2].part_count = 1;
    }
  }
}

static Fn *parse_every(void);
typedef struct { const Token *from; int count; } WorkPart; // what stands for @ in the text of work_read
static void work_read(const char *text, Loc loc, const WorkPart *parts);
static WorkPart work_text(const char *text, Loc loc);
static void talk_import(const char *name, const char *from_file, Loc loc);

// ai.models( or ai.config( outside all functions. `Ai`: this file has nothing own with the name `ai`
static bool starts_ai_call(const char *name) { return is_word(peek(), "Ai") && peek_after()->kind == '.' && is_word(&tokens[now + 2], name) && tokens[now + 3].kind == '('; }

// "20 cents per day". Gives millionths of a dollar
static long long parse_ai_money(const char *name) {
  const char *help = text_format("Write it like: %s: \"20 cents per day\", or: %s: \"2 dollars per day\"", name, name);
  const Token *t = next();
  const char *text = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
  if (!text) fatal_at(t->loc, help, "`%s` needs a plain text", name);
  double limit = 0;
  char unit[12] = "", per[12] = "", day[12] = "", more[2] = "";
  while (*text == ' ') text++;
  int n = isdigit((unsigned char)*text) ? sscanf(text, "%lf %11s %11s %11s %1s", &limit, unit, per, day, more) : 0;
  bool dollars = !strcmp(unit, "dollar") || !strcmp(unit, "dollars"), cents = !strcmp(unit, "cent") || !strcmp(unit, "cents");
  if (n < 2 || (!dollars && !cents)) fatal_at(t->loc, help, "The limit is not correct");
  if (n > 3 && !strcmp(per, "per") && !strcmp(day, "user")) fatal_at(t->loc, "Write it like: userLimit: \"20 cents per day\"", "The limit for one person has its own name");
  if (n != 4 || strcmp(per, "per") || strcmp(day, "day")) fatal_at(t->loc, help, "The limit is for one day");
  limit *= dollars ? 1e6 : 1e4;
  if (!(limit > 0) || limit > 1e11) fatal_at(t->loc, help, "The limit must be more than 0, and at most 100000 dollars");
  return (long long)limit;
}

static bool ai_next_setting(void);
static bool starts_ai_service(void) { return is(T_NAME) && peek_after()->kind == '('; }

// After one setting. False at the end of the brackets
static bool ai_next_setting(void) {
  skip_newlines();
  if (is(T_NAME) && peek_after()->kind == ':') fatal_at(peek()->loc, "Write a `,` at the end of the line before it.", "There is no `,` before `%s`", peek()->text);
  if (!take(',')) return false;
  skip_newlines();
  return !is(')');
}

static const struct { const char *name, *help, *key; } ai_services[] = { // what each one can do: runtime/service.an
  {"claude", "Write it like: claude(\"claude-opus-5-6\")", "ANTHROPIC_API_KEY"},
  {"openai", "Write it like: openai(\"gpt-5\", price: \"1.25 in, 10 out\")", "OPENAI_API_KEY"},
  {"gemini", "Write it like: gemini(\"gemini-2.5-flash\", price: \"0.30 in, 2.50 out\")", "GEMINI_API_KEY"},
  {"local", "Write it like: local(\"llama3.2\")", "-"},
  {"service", "Write it like: service(\"model-name\", address: \"https://ai.example.com/v1\", key: env(\"MY_AI_KEY\"), price: \"1 in, 2 out\")", "-"},
  {"practice", "Write it like: practice()", "-"},
};

static const char *ai_plain(const char *name, const char *help) {
  const Token *t = next();
  const char *text = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
  if (!text || !*text || strpbrk(text, " \r\n\t")) fatal_at(t->loc, help, "`%s` needs a plain text without spaces", name);
  return text;
}

// openai("gpt-5", price: "1.25 in, 10 out"): the dollars for a million tokens. Gives "openai gpt-5 1.25 10 OPENAI_API_KEY -", and "claude claude-opus-5-6"
static const char *parse_ai_service(void) {
  const Token *service = expect_name("the service");
  size_t k = 0, count = sizeof ai_services / sizeof *ai_services;
  while (k < count && !is_word(service, ai_services[k].name)) k++;
  if (k == count) fatal_at(service->loc, "There are: claude(...), openai(...), gemini(...), local(...) for a model on your own computer, service(...) for every other one, and practice() to try a program without a key.", "The service `%s` is not known", service->text);
  const char *help = ai_services[k].help;
  bool claude = k == 0, local = k == 3, any = k == 4;
  Loc open = peek()->loc;
  expect_token('(', "`(`", help);
  if (k == 5) return expect_token(')', "`)`", help), "practice practice";
  skip_newlines();
  if (!is(T_STRING)) fatal_at(peek()->loc, help, "`%s` needs the name of the model", service->text);
  const Token *text = peek();
  const char *model = text->part_count == 1 && text->parts[0].text ? text->parts[0].text : "";
  if (!strncmp(model, "sk-", 3) || !strncmp(model, "AIza", 4)) fatal_at(text->loc, text_format("Write it into the file .env: %s=... Here comes only the name of the model. Make a new key if others have seen this one.", any || local ? "MY_AI_KEY" : ai_services[k].key), "This is a key, and a key must never be in the code");
  model = ai_plain(service->text, help);
  const char *key = ai_services[k].key, *address = "-";
  Loc address_loc = {0};
  double into = 0, out = 0;
  bool priced = false;
  for (bool more = ai_next_setting(); more; more = ai_next_setting()) {
    const Token *word = next();
    if (word->kind != T_NAME || next()->kind != ':') fatal_at(word->loc, help, "Write each setting of `%s` with its name", service->text);
    skip_newlines();
    if (is_word(word, "price") && !claude && !local) {
      const Token *t = next();
      const char *price = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
      int end = 0;
      if (!price || sscanf(price, "%lf in , %lf out %n", &into, &out, &end) != 2 || !end || price[end] || !(into >= 0 && into <= 10000) || !(out >= 0 && out <= 10000))
        fatal_at(t->loc, text_format("%s. These are the dollars for a million tokens: what goes in, and what comes out.", help), "The price is not correct");
      priced = true;
    } else if (is_word(word, "address") && (local || any)) {
      address_loc = peek()->loc;
      address = ai_plain("address", help);
      if (strncmp(address, "http://", 7) && strncmp(address, "https://", 8)) fatal_at(address_loc, help, "The address must begin with https:// or http://");
      if (strstr(address, "/chat/completions")) fatal_at(address_loc, "Leave out `/chat/completions` at the end: Asaan adds it.", "This address is too long");
    } else if (is_word(word, "key") && any) {
      if (is(T_STRING)) fatal_at(peek()->loc, "Put it in the file .env, and write: key: env(\"MY_AI_KEY\")", "A key may not be written in the code");
      if (!is_word(peek(), "env") || peek_after()->kind != '(') fatal_at(peek()->loc, help, "Say in which setting of .env the key is");
      next(), next();
      key = ai_plain("env", help);
      expect_token(')', "`)`", help);
    } else fatal_at(word->loc, claude ? "Asaan knows the prices of Claude, so only the name of the model is needed." : local ? "It has only `address`. A model on your own computer costs nothing and needs no key." : help, "`%s` has nothing called `%s`", service->text, word->text);
  }
  expect_close(')', "`)`", open);
  if (claude) return text_format("claude %s", model);
  if (any && !address_loc.len) fatal_at(service->loc, help, "`service` needs the `address` of the service");
  if (any && *key != '-' && !strncmp(address, "http://", 7) && strncmp(address, "http://localhost", 16) && strncmp(address, "http://127.0.0.1", 16)) fatal_at(address_loc, "Write https:// in the address.", "Without https, others could read the key on its way");
  if (!local && !priced) fatal_at(service->loc, text_format("%s. These are the dollars for a million tokens, and the service has them on its website.", help), "`%s` needs its `price`, because `limit` counts with it", service->text);
  return text_format("%s %s %g %g %s %s", service->text, model, into, out, key, address);
}

// companyLimit: "20 dollars per day", departmentLimit: "5 dollars per day". They count for all that the AI does in the program
static bool parse_ai_share(const Token *name) {
  int i = is_word(name, "companyLimit") ? 0 : is_word(name, "departmentLimit") ? 1 : -1;
  if (i < 0) return false;
  if (ai_one.shares[i]) fatal_at(name->loc, NULL, "`%s` is written twice", name->text);
  ai_one.shares[i] = parse_ai_money(name->text), ai_one.shares_loc = name->loc;
  return true;
}
static const char *ai_limits(long long limit) { return text_format("limit %lld company %lld department %lld\n", limit ? limit : 1000000LL, ai_one.shares[0], ai_one.shares[1]); }

// ai.models(smart: claude("claude-opus-5-6"), quick: claude("claude-haiku-5-5"), limit: "3 dollars per day")
static void parse_ai_models(void) {
  static const char *const help = "Write it like: ai.models(smart: claude(\"claude-opus-5-6\"), quick: claude(\"claude-haiku-5-5\"))";
  Loc start = span(peek()->loc, tokens[now + 2].loc);
  if (file) fatal_at(start, "Move it to the main file.", "`ai.models` can only be in the file that is started");
  if (ai_models_loc.len) fatal_at(start, "Put all models in one.", "A program can have only one `ai.models`");
  ai_models_loc = start;
  next(), next(), next();
  Loc open = next()->loc;
  Buf models = {0};
  long long limit = 0;
  skip_newlines();
  for (bool more = !is(')'); more; more = ai_next_setting()) {
    if (!is(T_NAME) || peek_after()->kind != ':') fatal_at(peek()->loc, help, "Give each model a name");
    const Token *name = next();
    next();
    skip_newlines();
    if (is_word(name, "limit") && !starts_ai_service()) {
      if (limit) fatal_at(name->loc, NULL, "`limit` is written twice");
      limit = parse_ai_money("limit");
      continue;
    }
    if (!starts_ai_service() && parse_ai_share(name)) continue;
    if (strstr(text_format("\n%s", models.data ? models.data : ""), text_format("\n%s ", name->text))) fatal_at(name->loc, "Give it another name.", "There are two models called `%s`", name->text);
    buf_format(&models, "%s %s\n", name->text, parse_ai_service());
  }
  expect_close(')', "`)`", open);
  if (!models.len) fatal_at(start, help, "`ai.models` has no model");
  if (!strncmp(models.data, "backup ", 7) && !strchr(models.data, '\n')[1]) fatal_at(start, "Add the model that it stands in for, like: ai.models(smart: claude(\"claude-opus-5-6\"), backup: openai(\"gpt-5\", price: \"1.25 in, 10 out\"))", "`backup` needs another model that it helps");
  buf_format(&ai_models, "%s%s", ai_limits(limit), models.data);
}

// ai.log(to: "https://logs.example.com/in", key: env("LOG_KEY"), keep: "2 years", talks: "90 days"). It becomes an `every 1 minute`, see logs.an
static int parse_ai_days(const char *name) {
  const char *help = text_format("Write it like: %s: \"90 days\", or: %s: \"2 years\"", name, name);
  const Token *t = next();
  const char *text = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
  int count = 0;
  char unit[10] = "", more[2] = "";
  int n = text ? sscanf(text, "%d %9s %1s", &count, unit, more) : 0;
  size_t len = strlen(unit);
  if (len && unit[len - 1] == 's') unit[len - 1] = 0;
  int days = !strcmp(unit, "day") ? 1 : !strcmp(unit, "month") ? 30 : !strcmp(unit, "year") ? 365 : 0;
  if (n != 2 || !days || count < 1 || count > 9999) fatal_at(t->loc, help, "`%s` needs a time in days, months or years", name);
  return count * days;
}

static void parse_ai_log(void) {
  static const char *const help = "Write it like: ai.log(to: \"https://logs.example.com/in\", key: env(\"LOG_KEY\"), keep: \"2 years\")";
  Loc loc = span(peek()->loc, tokens[now + 2].loc);
  if (file) fatal_at(loc, "Move it to the main file.", "`ai.log` can only be in the file that is started");
  if (program->has_ai_log) fatal_at(loc, "Put all settings into one.", "There are two `ai.log`");
  program->has_ai_log = true;
  next(), next(), next();
  Loc open = next()->loc;
  static const char *const names[] = {"to", "key", "keep", "talks"};
  WorkPart parts[2] = {work_text("", loc), work_text("", loc)};
  int keep = 0;
  unsigned seen = 0;
  skip_newlines();
  for (bool more = !is(')'); more; more = ai_next_setting()) {
    const Token *word = next();
    int k = 0;
    while (k < 4 && !is_word(word, names[k])) k++;
    if (k == 4 || next()->kind != ':') fatal_at(word->loc, help, "`ai.log` has only: to, key, keep and talks");
    if (seen & 1u << k) fatal_at(word->loc, "Keep only one of them.", "`%s` is written twice", word->text);
    seen |= 1u << k;
    skip_newlines();
    if (k == 1 && is(T_STRING)) fatal_at(peek()->loc, "Put it in the file .env, and write: key: env(\"LOG_KEY\")", "A key may not be written in the code");
    if (k == 2) keep = parse_ai_days("keep");
    if (k == 3) program->talk_days = parse_ai_days("talks");
    if (k > 1) continue;
    int from = now;
    for (int deep = 0; !is(T_EOF) && !is(T_NEWLINE) && (deep || (!is(',') && !is(')'))); next()) deep += is('(') ? 1 : is(')') ? -1 : 0;
    if (from == now) fatal_at(peek()->loc, help, "`%s` has no value", word->text);
    parts[k] = (WorkPart){&tokens[from], now - from};
  }
  expect_close(')', "`)`", open);
  if (!seen) fatal_at(loc, help, "`ai.log` has no settings");
  if ((seen & 3) == 1) fatal_at(loc, help, "`to` needs a `key` too, so that only your program can write there");
  if ((seen & 3) == 2) fatal_at(loc, help, "Say where the lines go, with `to`");
  uses_ai = true;
  if (!(seen & 7)) return;
  work_read(text_format("every 1 minute { try await logWork ( @ , @ , %d ) } ", keep), loc, parts);
  talk_import("logWork", "logs", loc);
  LIST_ADD(program->timed, program->timed_count, program->timed_cap, parse_every());
}

// After all files are read
static void ai_finish(void) {
  if (ai_one.model && ai_models.data) fatal_at(ai_one.model_loc, "Put this model there too, and write only its name here, like: model: smart", "This program has `ai.models`, so all its models stand there");
  if (ai_one.model && ai_one.count > 1) fatal_at(ai_one.model_loc, "Write them once: ai.models(smart: claude(\"claude-opus-5-6\")). Then: model: smart", "With more than one `ai.config`, the models stand in `ai.models`");
  program->ai_shares[0] = ai_one.shares[0], program->ai_shares[1] = ai_one.shares[1], program->ai_shares_loc = ai_one.shares_loc;
  if (ai_one.count > 1) ai_one.limit = 0;
  if (ai_one.count && !ai_models.data && (ai_one.model || ai_one.limit || ai_one.shares[0] || ai_one.shares[1])) // one number to think about: it counts for ai.write too
    buf_format(&ai_models, "%s%s%s%s", ai_limits(ai_one.limit), ai_one.model ? "main " : "", ai_one.model ? ai_one.model : "", ai_one.model ? "\n" : "");
  for (int i = 0; i < ai_use_count; i++)
    if (!ai_models.data || !strstr(ai_models.data, text_format("\n%s ", ai_uses[i].name)))
      fatal_at(ai_uses[i].loc, text_format("Add it to `ai.models`, like: ai.models(%s: claude(\"claude-opus-5-6\"))", ai_uses[i].name), "There is no model `%s`", ai_uses[i].name);
  if (!ai_models.data) return;
  for (int i = 0; i < program->fn_count; i++) {
    Fn *fn = program->fns[i];
    if (!strcmp(fn->name, "aiModels") && !strcmp(files[file_of(fn->loc.pos)].name, OWN_FOLDER "ai" LANG_EXT)) fn->body->items[0]->a->items[0]->name = ai_models.data;
  }
}

// ---------- action order "Orders a tea" (id: int, count: int min 1) fails allow user { ask "Order it?" } ----------

static Node *ask_node(Loc loc, Node *text) { // ("an action") can not be typed, so no other code gets here
  Node *n = node(N_METHOD, loc), *group = node(N_NAME, loc);
  group->name = "an action";
  n->a = group;
  n->name = "ask";
  n->loc2 = loc;
  n->args = mem(sizeof *n->args);
  n->args[0] = (Arg){.loc = text->loc, .value = text};
  n->arg_count = 1;
  Node *line = node(N_EXPR, loc), *fails = node(N_TRY, loc);
  fails->a = n;
  line->a = fails;
  return line;
}

static const char *const ask_word = "amount";
static bool starts_ask(void) { return in_action && is_word(peek(), "ask") && peek_after()->kind == T_STRING; }

static Node *parse_ask(void) {
  Loc loc = next()->loc;
  asks_seen++;
  Node *line = ask_node(loc, parse_value());
  if (!is_word(peek(), "amount")) return line; // ask "Buy it for {total}?" amount total
  next();
  Node *ask = line->a->a, *given = parse_value(), *sum = node(N_CALL, given->loc);
  sum->name = "decimal", sum->loc2 = given->loc; // so an int is fine too
  sum->args = mem(sizeof *sum->args), sum->args[0] = (Arg){.loc = given->loc, .value = given}, sum->arg_count = 1;
  Arg first = ask->args[0];
  ask->name = "askSum";
  ask->args = mem(2 * sizeof *ask->args);
  ask->args[0] = first, ask->args[1] = (Arg){.loc = sum->loc, .value = sum};
  ask->arg_count = 2;
  return line;
}

static bool is_ask(const Node *n) { return n->kind == N_EXPR && n->a && n->a->kind == N_TRY && n->a->a->kind == N_METHOD && n->a->a->a && n->a->a->a->kind == N_NAME && !strcmp(n->a->a->a->name, "an action"); }

static bool asks_with_sum(const Node *n) { return !strcmp(n->a->a->name, "askSum"); }

static void parse_action_body(Route *r, bool asks) {
  Fn *fn = r->fn;
  in_action = true;
  asks_seen = 0;
  fn->body = parse_block();
  in_action = false;
  int at = -1;
  for (int i = 0; i < fn->body->item_count && at < 0; i++) if (is_ask(fn->body->items[i])) at = i;
  if (asks_seen > 1) fatal_at(r->loc, "Ask one question about everything that will happen.", "An action has only one `ask`");
  if (asks_seen && !asks) fatal_at(r->loc, "Remove `ask`, or remove `without asking`.", "This action says `without asking`, but it asks");
  if (r->second_above && (at < 0 || !asks_with_sum(fn->body->items[at]))) fatal_at(r->second_loc, "Write the sum behind the question, like: ask \"Pay {sum} to {name}?\" amount sum", "`above` needs a sum to look at");
  if (asks_seen && at < 0) fatal_at(r->loc, "Write `ask` directly in the action, and not inside `if` or a loop. Before it, read what the question needs.", "`ask` must always be reached");
  if (!asks) return;
  if (at < 0) { // the question is made from the sentence and the inputs
    Node *empty = node(N_STRING, fn->loc), *text = node(N_TEXT, fn->loc);
    text->name = "";
    empty->items = mem(sizeof *empty->items), empty->items[0] = text, empty->item_count = 1;
    Node **items = mem(sizeof *items * (size_t)(fn->body->item_count + 1));
    items[0] = ask_node(fn->loc, empty);
    for (int i = 0; i < fn->body->item_count; i++) items[i + 1] = fn->body->items[i];
    fn->body->items = items, fn->body->item_count++;
    return;
  }
  for (int i = 0; i < at; i++) {
    const Node *n = fn->body->items[i];
    if (n->kind != N_LET && n->kind != N_IF && !(n->kind == N_EXPR && n->a && n->a->kind == N_IF)) fatal_at(n->loc, "Before `ask`, only read what the question needs, with `let` and `if`. Put this line after it.", "This would happen before the person says yes");
  }
}
