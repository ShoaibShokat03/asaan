// Part of parser.c: ai.agent("Buyer", goal: "Keep the stock of each tea above 20", use: [findStock, buy], steps: 10, limit: "1 dollar per day", allow: role("admin"))
//
// It becomes a task with one step, which calls agentTurn(...) in runtime/agent.an again and again. So the row, the queue, the yes, the
// list and all rights are those of `task`. ai.run("Buyer") starts it, like monthReport.start().

typedef struct { const char *name, *task, *use, *goal; Loc loc; Node *tools, *team; Name *members; int member_count; Route *route; } Agent; // team: of an `ai.team`, see `give` in agent.an
static Agent *agents;
static int agent_count, agent_cap;
static Name *agent_runs; // the names in ai.run
static int agent_run_count, agent_run_cap;

static void agent_parse_start(void) { agents = NULL, agent_runs = NULL, agent_count = agent_cap = agent_run_count = agent_run_cap = 0; }

static const char *agent_task(const char *name) { // "Tea Buyer" is agent_tea_buyer
  char *slug = text_copy(talk_slug(name), strlen(talk_slug(name)));
  for (char *c = slug; *c; c++) if (*c == '-') *c = '_';
  return text_format("agent_%s", slug);
}

static void agent_import(const char *name, Loc loc) { // from the main file
  if (!file) return;
  for (int i = 0; i < program->import_count; i++) if (program->imports[i].file == file && !strcmp(program->imports[i].name, name)) return;
  LIST_ADD(program->imports, program->import_count, program->import_cap, ((Import){.name = name, .own = name, .loc = loc, .as_loc = loc, .file = file, .from = 0}));
}

// In the main file, when its tokens are new: a function before the agent can have an input (work: Work)
static void find_agents(void) {
  if (file) return;
  for (int i = 0; i + 4 < token_count; i++)
    if (is_word(&tokens[i], "Ai") && tokens[i + 1].kind == '.' && (is_word(&tokens[i + 2], "agent") || is_word(&tokens[i + 2], "team")) && tokens[i + 3].kind == '(' && (!i || tokens[i - 1].kind == T_NEWLINE)) return work_import(tokens[i].loc);
}

// The token i is `Ai`. ai.run("Buyer", "Look at mint first") becomes agent_buyer$start("Look at mint first"), also inside a text
static void agent_run(int i) {
  int at = i + 4;
  while (tokens[at].kind == T_NEWLINE) at++;
  const char *name = talk_plain(&tokens[at]);
  Loc loc = span(tokens[i].loc, tokens[i + 2].loc);
  if (!name) fatal_at(tokens[at].loc, "Write it like: let work = try await ai.run(\"Buyer\")", "`ai.run` needs the name of an `ai.agent` as plain text");
  LIST_ADD(agent_runs, agent_run_count, agent_run_cap, ((Name){.name = name, .loc = tokens[at].loc}));
  const char *start = text_format("%s$start", agent_task(name));
  ai_remove(at, tokens[at + 1].kind == ',' ? 2 : 1);
  tokens[i].text = start, tokens[i].loc = loc;
  ai_remove(i + 1, 2);
  agent_import(start, loc);
}

static void parse_agent(bool team) {
  static const char *const team_help = "Write it like: ai.team(\"Shop team\", goal: \"Plan the week\", members: [\"Seller\", \"Buyer\"], steps: 10, limit: \"2 dollars per day\", allow: role(\"admin\"))";
  static const char *const agent_help = "Write it like: ai.agent(\"Buyer\", goal: \"Keep the stock of each tea above 20\", use: [findStock, buy], steps: 10, limit: \"1 dollar per day\", allow: role(\"admin\"))";
  const char *help = team ? team_help : agent_help, *called = team ? "ai.team" : "ai.agent";
  Name *members = NULL;
  int member_count = 0, member_cap = 0;
  bool together = true, has_members = false, has_together = false;
  enum { GOAL, RULES, USE, STEPS, LIMIT, ALLOW, EVERY, WHEN, AS, TELL, ABOVE, MODEL, SETTINGS };
  static const char *const words[] = {"goal", "rules", "use", "steps", "limit", "allow", "every", "when", "as", "tell", "askAbove", "model"};
  Loc loc = span(peek()->loc, tokens[now + 2].loc);
  if (file) fatal_at(loc, "Move it to the main file.", "`%s` can only be in the file that is started", called);
  next(), next(), next();
  Loc open = next()->loc;
  skip_newlines();
  const Token *title = next();
  const char *name = talk_plain(title);
  if (!name || !*name || strlen(name) > 60) fatal_at(title->loc, help, "%s needs a name as plain text, with at most 60 letters", team ? "A team" : "An agent");
  const char *task = agent_task(name);
  for (int i = 0; i < agent_count; i++) if (!strcmp(agents[i].task, task)) fatal_at(title->loc, "Give it another name.", "There are two agents `%s`", name);
  if (strpbrk(name, "\t\n")) fatal_at(title->loc, help, "The name must be one line");
  Token goal = {0}, rules = talk_token(T_STRING, "", loc);
  const char *use = NULL, *knows = NULL, *model = "", *above = "0";
  long long money = 0, steps = 0;
  unsigned seen = 0;
  WorkPart parts[SETTINGS] = {0};
  for (bool more = ai_next_setting(); more; more = ai_next_setting()) {
    const Token *word = peek();
    if (word->kind != T_NAME || peek_after()->kind != ':') fatal_at(word->loc, help, "Write each setting of `%s` with its name", called);
    next(), next();
    skip_newlines();
    if (is_word(word, "knows")) {
      if (knows) fatal_at(word->loc, "Put all folders into one list.", "`knows` is written twice");
      knows = parse_ai_knows(text_format("agent %s", name), word->loc);
      continue;
    }
    if (is_word(word, "members")) {
      if (!team) fatal_at(word->loc, "Make a team of agents: ai.team(\"Shop team\", members: [\"Seller\", \"Buyer\"], ...)", "One agent has no members");
      if (has_members) fatal_at(word->loc, "Put all members into one list.", "`members` is written twice");
      has_members = true;
      TALK_LIST("members", help);
      for (bool next_one = !is(']') || !next(); next_one; next_one = talk_next_item(help)) {
        const Token *t = next();
        if (!talk_plain(t)) fatal_at(t->loc, help, "`members` needs the names of agents in quotes");
        for (int i = 0; i < member_count; i++) if (!strcmp(members[i].name, talk_plain(t))) fatal_at(t->loc, "Keep only one of them. A member can get several pieces of work at the same time.", "`%s` is in this team twice", talk_plain(t));
        LIST_ADD(members, member_count, member_cap, ((Name){.name = talk_plain(t), .loc = t->loc}));
      }
      continue;
    }
    if (is_word(word, "together")) {
      if (!team) fatal_at(word->loc, "It is for the members of an `ai.team`.", "`ai.agent` has nothing called `together`");
      if (has_together) fatal_at(word->loc, "Keep only one of them.", "`together` is written twice");
      const Token *t = next();
      has_together = true, together = is_word(t, "true");
      if (!together && !is_word(t, "false")) fatal_at(t->loc, "Write it like: together: false. Then one member works after the other.", "`together` can only be true or false");
      continue;
    }
    size_t k = 0;
    while (k < SETTINGS && !is_word(word, words[k])) k++;
    if (is_word(word, "files") || is_word(word, "programs") || is_word(word, "computer") || is_word(word, "servers")) fatal_at(word->loc, "Write a `tool` or an `action` that does exactly what it needs, and put it into `use`.", "An agent works alone, so it cannot use `%s`", word->text);
    if (k == SETTINGS) fatal_at(word->loc, text_format("It has: goal, %srules, use, knows, steps, limit, allow, every, when, as, tell, askAbove and model.", team ? "members, together, " : ""), "`%s` has nothing called `%s`", called, word->text);
    if (seen & 1u << k) fatal_at(word->loc, "Keep only one of them.", "`%s` is written twice", word->text);
    seen |= 1u << k;
    int from = now;
    switch (k) {
      case GOAL: case RULES: {
        const Token *t = next();
        if (!talk_plain(t) || !*talk_plain(t)) fatal_at(t->loc, help, "`%s` needs a plain text", word->text);
        if (k == GOAL) goal = *t; else rules = *t;
        break;
      }
      case USE: use = parse_ai_use(); break;
      case STEPS: {
        const Token *t = next();
        steps = t->kind == T_INT ? atoll(t->text) : 0;
        if (steps < 1 || steps > 200) fatal_at(t->loc, "Write it like: steps: 10. One step is one answer of the AI, with all that it does then.", "`steps` is a number from 1 to 200");
        break;
      }
      case LIMIT: money = parse_ai_money("limit"); break;
      case ABOVE: {
        const Token *t = next();
        if ((t->kind != T_INT && t->kind != T_FLOAT) || strspn(t->text, "0123456789.") != strlen(t->text)) fatal_at(t->loc, "Write it like: askAbove: 5000. The question of the action then says its sum: ask \"Buy it for {total}?\" amount total", "`askAbove` needs a number");
        above = t->text;
        break;
      }
      case MODEL: {
        if (starts_ai_service()) fatal_at(peek()->loc, "Write: ai.models(smart: claude(\"claude-opus-5-6\")), and here: model: smart", "The models of an agent stand in `ai.models`");
        const Token *t = expect_name("a model of `ai.models`, like: smart");
        model = t->text;
        LIST_ADD(ai_uses, ai_use_count, ai_use_cap, ((__typeof__(*ai_uses)){t->text, t->loc}));
        break;
      }
      case WHEN: { // when: row(Order), when: file("D:/bills/new")
        const Token *kind = next();
        if ((!is_word(kind, "row") && !is_word(kind, "file")) || !is('(')) fatal_at(kind->loc, "Write it like: when: row(Order), or: when: file(\"D:/bills/new\")", "An agent can start when a row or a file arrives");
        next();
        Token *both = mem(2 * sizeof *both);
        both[0] = *kind, both[1] = *next();
        expect_token(')', "`)`", "Write it like: when: row(Order)");
        parts[k] = (WorkPart){both, 2};
        break;
      }
      default:
        for (int deep = 0; !is(T_EOF) && !is(T_NEWLINE) && (deep || (!is(',') && !is(')'))); next()) deep += is('(') ? 1 : is(')') ? -1 : 0;
        if (from == now) fatal_at(peek()->loc, help, "`%s` has no value", word->text);
    }
    if (k != WHEN) parts[k] = work_range(from, now);
  }
  expect_close(')', "`)`", open);
  static const struct { int setting; const char *message, *help; } needed[] = {
    {GOAL, "Say what must be reached, with `goal`", "Write it like: goal: \"Keep the stock of each tea above 20\""},
    {USE, "Say which tools and actions the agent may use", "Write it like: use: [findStock, buy]"},
    {STEPS, "An agent needs a limit of steps, so that it always comes to an end", "Write it like: steps: 10"},
    {LIMIT, "An agent needs a limit of money, because it works alone", "Write it like: limit: \"1 dollar per day\""},
    {ALLOW, "Say who may start it and see its work", "Write it like: allow: role(\"admin\")"}};
  if (team && !has_members) fatal_at(loc, help, "Say who is in the team, with `members`");
  if (team && !member_count) fatal_at(loc, help, "A team needs at least one member");
  if (team && !use) use = "", seen |= 1u << USE;
  for (int i = 0; i < 5; i++) if (!(seen & 1u << needed[i].setting)) fatal_at(loc, needed[i].help, "%s", needed[i].message);

  if (knows) use = text_format("%s%s%s", use, *use ? " " : "", knows);
  Token texts[] = {talk_token(T_STRING, task, loc), *title, goal, rules, talk_token(T_STRING, " ", loc), talk_token(T_STRING, model, loc), talk_token(T_STRING, text_format("%s: %s", name, talk_plain(&goal)), loc), talk_token(T_STRING, " ", loc)};
  Token *all = mem(sizeof texts);
  memcpy(all, texts, sizeof texts);
  WorkPart about = {&all[6], 1}, list[16];
  int n = 0;
  Buf code = {0};
  buf_format(&code, "task %s @ ( say : string max 4000 = '' ) retry 5 allow @", task);
  list[n++] = about, list[n++] = parts[ALLOW];
  static const struct { int setting; const char *code; } options[] = {{EVERY, " every @"}, {WHEN, " when @"}, {AS, " as @"}, {TELL, " tell @"}};
  for (int i = 0; i < 4; i++) if (seen & 1u << options[i].setting) buf_text(&code, options[i].code), list[n++] = parts[options[i].setting];
  buf_format(&code, " { step 'Work' { try await agentTurn ( @ , @ , @ , @ , @ , @ , %lld , %lld , '%s' , say%s ) } } \n", money, steps, above, !team ? "" : together ? " , @ , true" : " , @ , false");
  for (int i = 0; i < 6; i++) list[n++] = (WorkPart){&all[i], 1};
  if (team) list[n++] = (WorkPart){&all[7], 1};
  work_read(code.data, loc, list);
  talk_import("agentTurn", "agent", loc);
  Route *r = parse_task(false);
  r->loc = title->loc;
  r->turns = (int)steps, r->is_team = team;
  const Node *call = r->fn->body->items[0]->b->items[0];
  while (call->kind != N_CALL) call = call->a;
  LIST_ADD(agents, agent_count, agent_cap, ((Agent){.name = name, .task = task, .use = use, .goal = talk_plain(&goal), .loc = title->loc, .tools = call->args[4].value, .team = team ? call->args[10].value : NULL, .members = members, .member_count = member_count, .route = r}));
}

// The lines of an `ai.team` for agent.an: "Seller\tagent_seller\tSells the tea\n"
static const char *agent_members(const Agent *team) {
  Buf all = {0};
  for (int i = 0; i < team->member_count; i++) {
    const Name *one = &team->members[i];
    const Agent *a = NULL;
    for (int k = 0; k < agent_count; k++) if (!strcmp(agents[k].name, one->name)) a = &agents[k];
    if (!a) fatal_at(one->loc, text_format("Add to the main file: ai.agent(\"%s\", goal: \"...\", use: [], steps: 10, limit: \"1 dollar per day\", allow: user)", one->name), "There is no `ai.agent(\"%s\")`", one->name);
    if (a->team) fatal_at(one->loc, "Put its agents into this team, or give this work to one agent.", "`%s` is a team itself, and a team can only have agents. So it always comes to an end", one->name);
    const Fn *lead = team->route->fn, *mine = a->route->fn;
    if (mine->needs_user && (!lead->needs_user || (mine->role && (!lead->role || strcmp(mine->role, lead->role))))) fatal_at(one->loc, "Give both the same `allow`. A member works for the person who started the team, and must be allowed to.", "Who may start `%s` may not start its member `%s`", team->name, one->name);
    char *goal = text_copy(a->goal, strlen(a->goal));
    for (char *c = goal; *c; c++) if (*c == '\t' || *c == '\n' || *c == '\r') *c = ' ';
    buf_format(&all, "%s\t%s\t%s\n", one->name, a->task, goal);
  }
  return all.data;
}

// After all files are read
static void agent_finish(void) {
  for (int k = 0; k < agent_run_count; k++) {
    bool found = false;
    for (int i = 0; i < agent_count; i++) found |= !strcmp(agents[i].name, agent_runs[k].name);
    if (!found) fatal_at(agent_runs[k].loc, text_format("Add to the main file: ai.agent(\"%s\", goal: \"...\", use: [], steps: 10, limit: \"1 dollar per day\", allow: user)", agent_runs[k].name), "There is no `ai.agent(\"%s\")`", agent_runs[k].name);
  }
  for (int i = 0; i < agent_count; i++) {
    const Agent *a = &agents[i];
    for (const char *c = a->use; *c;) {
      const char *name = text_copy(c, strcspn(c, " "));
      bool found = false;
      for (int k = 0; k < program->route_count; k++) found |= program->routes[k]->tool && !strcmp(program->routes[k]->tool, name);
      if (!strcmp(name, a->task) || !found) fatal_at(a->loc, text_format("Write it like: tool %s \"Says what it does\" () allow user { }", name), "There is no tool or action `%s`", name);
      c += strlen(name);
      c += *c == ' ';
    }
    a->tools->items[0]->name = a->use;
    if (a->team) a->team->items[0]->name = agent_members(a);
  }
}
