// Part of parser.c: ai.write, ai.read<Bill>, `ai models` and `action`. What they do is in runtime/ai.an and runtime/ai.h.
#include <stdlib.h>

static struct { const char *name; Loc loc; } *ai_uses; // use: smart
static int ai_use_count, ai_use_cap;
static Buf ai_models;       // what aiModels() in runtime/ai.an gives
static Loc ai_models_loc;
static int asks_seen;       // `ask` in the action that is read now, also deep inside
static bool in_action;

static void ai_start(void) {
  ai_uses = NULL;
  ai_use_count = ai_use_cap = asks_seen = 0;
  ai_models = (Buf){0};
  ai_models_loc = (Loc){0};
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
  bool read = is_word(name, "read"), choose = is_word(name, "choose");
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

static bool starts_ai_models(void) { return is_word(peek(), "ai") && is_word(peek_after(), "models") && tokens[now + 2].kind == '{'; }

// ai models { smart: claude("claude-opus-5-6")  limit 1 dollar per day }
static void parse_ai_models(void) {
  static const char *const help = "Write it like: ai models { smart: claude(\"claude-opus-5-6\") }", *const limit_help = "Write it like: limit 1 dollar per day";
  Loc start = peek()->loc;
  if (file) fatal_at(start, "Move it to the main file.", "`ai models` can only be in the file that is started");
  if (ai_models_loc.len) fatal_at(start, "Put all models in one.", "A program can have only one `ai models`");
  ai_models_loc = start;
  next(), next(), next();
  Buf models = {0};
  double limit = 0;
  int count = 0;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *name = expect_name("the name of a model");
    if (is_word(name, "limit") && !is(':')) {
      Token *number = next(), *unit = next();
      bool dollars = is_word(unit, "dollar") || is_word(unit, "dollars"), cents = is_word(unit, "cent") || is_word(unit, "cents");
      if (limit > 0) fatal_at(name->loc, NULL, "`limit` is written twice");
      if ((number->kind != T_INT && number->kind != T_FLOAT) || (!dollars && !cents)) fatal_at(number->loc, limit_help, "The limit is not correct");
      if (!take_word("per") || !take_word("day")) fatal_at(peek()->loc, limit_help, "The limit is for one day");
      limit = strtod(number->text, NULL) * (dollars ? 1 : 0.01);
      if (!(limit > 0) || limit > 100000) fatal_at(number->loc, limit_help, "The limit must be more than 0, and at most 100000 dollars");
      continue;
    }
    expect_token(':', "`:`", help);
    Token *service = expect_name("the service");
    bool claude = is_word(service, "claude");
    if (!claude && !is_word(service, "practice")) fatal_at(service->loc, "Now there are: claude(\"claude-opus-5-6\"), and practice() to try a program without a key.", "The service `%s` is not known", service->text);
    expect_token('(', "`(`", help);
    const char *model = "practice";
    if (claude) {
      Token *text = next();
      model = text->kind == T_STRING && text->part_count == 1 && text->parts[0].text ? text->parts[0].text : "";
      if (!strncmp(model, "sk-", 3)) fatal_at(text->loc, "Write it into the file .env: ANTHROPIC_API_KEY=... Here comes only the name of the model. Make a new key if others have seen this one.", "This is a key, and a key must never be in the code");
      if (!*model || strpbrk(model, " \n\t")) fatal_at(text->loc, help, "`claude` needs the name of the model, such as \"claude-opus-5-6\"");
    }
    expect_token(')', "`)`", help);
    if (strstr(text_format("\n%s", models.data ? models.data : ""), text_format("\n%s ", name->text))) fatal_at(name->loc, "Give it another name.", "There are two models called `%s`", name->text);
    buf_format(&models, "%s %s %s\n", name->text, service->text, model);
    count++;
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Write each model on its own line.", "Expected a new line, but found %s", describe(peek()));
  }
  next();
  if (!count) fatal_at(start, help, "`ai models` has no model");
  buf_format(&ai_models, "limit %.0f\n%s", (limit > 0 ? limit : 1) * 1e6, models.data);
}

// After all files are read
static void ai_finish(void) {
  for (int i = 0; i < ai_use_count; i++)
    if (!ai_models.data || !strstr(ai_models.data, text_format("\n%s ", ai_uses[i].name)))
      fatal_at(ai_uses[i].loc, text_format("Add it to `ai models { }`, like: %s: claude(\"claude-opus-5-6\")", ai_uses[i].name), "There is no model `%s`", ai_uses[i].name);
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

static bool starts_ask(void) { return in_action && is_word(peek(), "ask") && peek_after()->kind == T_STRING; }

static Node *parse_ask(void) {
  Loc loc = next()->loc;
  asks_seen++;
  return ask_node(loc, parse_value());
}

static bool is_ask(const Node *n) { return n->kind == N_EXPR && n->a && n->a->kind == N_TRY && n->a->a->kind == N_METHOD && n->a->a->a && n->a->a->a->kind == N_NAME && !strcmp(n->a->a->a->name, "an action"); }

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
