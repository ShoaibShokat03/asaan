// Part of parser.c: ai.config(...) and ai.chat(). An `ai.config` becomes the address POST /ai/chat, or with a name /ai/tea-shop, which
// calls aiTalk(...) in runtime/talk.an. So `allow`, the login and the checks of visits are those of every other api.

typedef struct { const char *name; Loc loc; int allow; const char *role; } ChatPlace; // allow: 0 not known, 1 public, 2 user, 3 role
static ChatPlace *chats, *computer_lists, *server_lists; // ai.chat(), ai.computers() and ai.servers()
static int computer_list_count, computer_list_cap, server_list_count, server_list_cap;
static int chat_count, chat_cap;
static const char **helpers; // the names in the `ai.config`s of the main file, NULL without a name. Known before the first ai.chat() is read
static int helper_count, helper_cap;
static Loc ai_computer_loc; // of ai.computer(...)
static const char *helper_title; // of the one without a name: the name of the app

static void talk_parse_start(void) {
  chats = NULL, chat_count = chat_cap = 0;
  computer_lists = NULL, computer_list_count = computer_list_cap = 0;
  server_lists = NULL, server_list_count = server_list_cap = 0;
  helpers = NULL, helper_count = helper_cap = 0;
  helper_title = "Helper";
  ai_computer_loc = (Loc){0};
}

static const char *talk_slug(const char *name) { // "Tea Shop" is tea-shop
  Buf b = {0};
  uint32_t hash = 2166136261u;
  for (const char *c = name; *c; c++) {
    hash = (hash ^ (unsigned char)*c) * 16777619u;
    if (isalnum((unsigned char)*c)) buf_format(&b, "%c", tolower((unsigned char)*c)); else if (b.len && b.data[b.len - 1] != '-') buf_text(&b, "-");
  }
  while (b.len && b.data[b.len - 1] == '-') b.data[--b.len] = 0;
  bool plain = b.len;
  for (const char *c = name; *c; c++) plain &= !((unsigned char)*c & 0x80);
  return plain ? b.data : text_format("%s%s%08x", b.len ? b.data : "", b.len ? "-" : "", hash); // a name in Urdu
}

static Token talk_token(int kind, const char *text, Loc loc) {
  Token t = {.kind = kind, .loc = loc, .text = text};
  if (kind == T_STRING) {
    t.parts = mem(sizeof *t.parts);
    t.parts->text = text;
    t.part_count = *text ? 1 : 0;
  }
  return t;
}

static void talk_insert(int at, const Token *list, int count) {
  Token *all = mem(sizeof *all * (size_t)(token_count + count + 1));
  memcpy(all, tokens, sizeof *all * (size_t)at);
  memcpy(all + at, list, sizeof *all * (size_t)count);
  memcpy(all + at + count, tokens + at, sizeof *all * (size_t)(token_count - at));
  tokens = all, token_count += count;
}

static void talk_import(const char *name, const char *from_file, Loc loc) {
  for (int i = 0; i < program->import_count; i++) if (program->imports[i].file == file && !strcmp(program->imports[i].name, name)) return;
  int from = find_file(text_format("%s%s%s", OWN_FOLDER, from_file, LANG_EXT), loc);
  LIST_ADD(program->imports, program->import_count, program->import_cap, ((Import){.name = name, .own = name, .loc = loc, .as_loc = loc, .file = file, .from = from}));
}

static const char *talk_plain(const Token *t) { return t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL; }

static void find_helpers(void) { // in the main file
  int level = 0;
  for (int i = 0; i + 4 < token_count; i++) {
    if (tokens[i].kind == '{') level++;
    if (tokens[i].kind == '}') level--;
    if (level || tokens[i + 1].kind != '.' || tokens[i + 3].kind != '(' || (i && tokens[i - 1].kind == '.')) continue;
    int k = i + 4;
    while (tokens[k].kind == T_NEWLINE) k++;
    if (is_word(&tokens[i], "Ai") && is_word(&tokens[i + 2], "config")) LIST_ADD(helpers, helper_count, helper_cap, talk_plain(&tokens[k]));
    if (!is_word(&tokens[i], "app")) continue;
    if (is_word(&tokens[i + 2], "name") && talk_plain(&tokens[k])) helper_title = talk_plain(&tokens[k]);
    if (!is_word(&tokens[i + 2], "start")) continue;
    for (int deep = 1; k + 2 < token_count && deep && tokens[k].kind != T_EOF; k++) {
      deep += tokens[k].kind == '(' ? 1 : tokens[k].kind == ')' ? -1 : 0;
      if (deep == 1 && is_word(&tokens[k], "name") && tokens[k + 1].kind == ':' && talk_plain(&tokens[k + 2])) helper_title = talk_plain(&tokens[k + 2]);
    }
  }
  if (!*helper_title) helper_title = "Helper";
}

// ai.work() becomes AiWork(try await workList()), and ai.work(work.id, no: "Nein") becomes AiWork(try await workList(work.id), no: "Nein")
static void work_list(int i) {
  Loc loc = span(tokens[i].loc, tokens[i + 2].loc);
  int at = i + 4, end = at;
  while (tokens[at].kind == T_NEWLINE) at++;
  if (tokens[at].kind != ')' && tokens[at + 1].kind != ':')
    for (int deep = 0; tokens[end].kind != T_EOF && (deep || (tokens[end].kind != ',' && tokens[end].kind != ')')); end++) deep += tokens[end].kind == '(' ? 1 : tokens[end].kind == ')' ? -1 : 0;
  bool one = end > at;
  Token after[] = {talk_token(')', ")", loc), talk_token(',', ",", loc)};
  talk_insert(one ? end : at, after, one || tokens[at].kind == ')' ? 1 : 2);
  Token before[] = {talk_token(T_KEYWORD, "try", loc), talk_token(T_KEYWORD, "await", loc), talk_token(T_NAME, "workList", loc), talk_token('(', "(", loc)};
  talk_insert(at, before, 4);
  tokens[i].text = "AiWork", tokens[i].loc = loc;
  ai_remove(i + 1, 2);
  talk_import("AiWork", "work", loc), talk_import("workList", "work", loc);
}

// ai.computers() becomes AiComputers("chat", try await computerList("chat")), and ai.computers("Office", add: "Neu") has "office".
// ai.servers() is the same with AiServers and serverList
static void computer_list(int i) {
  bool servers = is_word(&tokens[i + 2], "servers");
  const char *view = servers ? "AiServers" : "AiComputers", *list = servers ? "serverList" : "computerList", *from = servers ? "mcp" : "far", *word = servers ? "servers" : "computers";
  Loc loc = span(tokens[i].loc, tokens[i + 2].loc);
  int at = i + 4;
  while (tokens[at].kind == T_NEWLINE) at++;
  bool named = tokens[at].kind != ')' && tokens[at + 1].kind != ':';
  const char *name = named ? talk_plain(&tokens[at]) : "";
  if (!name) fatal_at(tokens[at].loc, text_format("Write it like: ai.%s(), or with a name: ai.%s(\"Office\")", word, word), "`ai.%s` needs the name of an `ai.config` as plain text", word);
  if (servers) LIST_ADD(server_lists, server_list_count, server_list_cap, ((ChatPlace){.name = name, .loc = loc}));
  else LIST_ADD(computer_lists, computer_list_count, computer_list_cap, ((ChatPlace){.name = name, .loc = loc}));
  const char *slug = named ? talk_slug(name) : "chat";
  if (named) ai_remove(at, 1);
  Token t[] = {talk_token(T_STRING, slug, loc), talk_token(',', ",", loc), talk_token(T_KEYWORD, "try", loc), talk_token(T_KEYWORD, "await", loc), talk_token(T_NAME, list, loc), talk_token('(', "(", loc), talk_token(T_STRING, slug, loc), talk_token(')', ")", loc), talk_token(',', ",", loc)};
  talk_insert(at, t, tokens[at].kind == ')' || tokens[at].kind == ',' ? 8 : 9);
  tokens[i].text = view, tokens[i].loc = loc;
  ai_remove(i + 1, 2);
  talk_import(view, from, loc), talk_import(list, from, loc);
}

// Runs when the tokens of a file are new. ai.chat("Tea Shop") becomes AiChat("tea-shop", "Tea Shop"), and who may open the page is remembered.
static void simplify_chat(void) {
  if (is_own_file(file)) return;
  if (!file) find_helpers();
  bool own = false; // its own `chat`
  for (int i = 0; i + 1 < token_count; i++) own |= is_word(&tokens[i], "chat") && !(i && tokens[i - 1].kind == '.') && (tokens[i + 1].kind != '(' || (i && (is_word(&tokens[i - 1], "fn") || is_word(&tokens[i - 1], "view"))));
  ChatPlace now_in = {0};
  for (int i = 0; i + 2 < token_count; i++) {
    const Token *t = &tokens[i];
    if ((is_word(t, "view") && tokens[i + 1].kind == T_NAME) || (is_word(t, "layout") && tokens[i + 1].kind == '(')) now_in = (ChatPlace){0};
    if (is_word(t, "page") && tokens[i + 1].kind == T_STRING) {
      now_in = (ChatPlace){0};
      for (int k = i + 2; k + 3 < token_count && tokens[k].kind != '{' && tokens[k].kind != T_NEWLINE; k++) {
        if (!is_word(&tokens[k], "allow")) continue;
        const Token *who = &tokens[k + 1];
        now_in.allow = is_word(who, "public") ? 1 : is_word(who, "user") ? 2 : is_word(who, "role") ? 3 : 0;
        if (now_in.allow == 3) now_in.role = talk_plain(&tokens[k + 3]);
      }
    }
    if (!own && is_word(t, "chat") && tokens[i + 1].kind == '(' && tokens[i + 2].kind == T_STRING && !(i && tokens[i - 1].kind == '.')) fatal_at(t->loc, "The talk with an AI is written like: ai.chat()", "There is no `chat` here");
    if (is_word(t, "Ai") && tokens[i + 1].kind == '.' && is_word(&tokens[i + 2], "work") && tokens[i + 3].kind == '(' && !(i && tokens[i - 1].kind == '.')) {
      work_list(i);
      continue;
    }
    if (is_word(t, "Ai") && tokens[i + 1].kind == '.' && tokens[i + 3].kind == '(' && !(i && tokens[i - 1].kind == '.')) { // see halt.an
      if (is_word(&tokens[i + 2], "computers") || is_word(&tokens[i + 2], "servers")) {
        computer_list(i);
        continue;
      }
      static const char *const words[][2] = {{"stop", "aiStop"}, {"go", "aiGo"}, {"stopped", "aiStopped"}};
      for (int k = 0; k < 3; k++) if (is_word(&tokens[i + 2], words[k][0])) {
        if (!k && tokens[i + 4].kind == ')') fatal_at(span(t->loc, tokens[i + 2].loc), "Write it like: try await ai.stop(\"We look at a mistake\")", "`ai.stop` needs the reason, which people will read");
        tokens[i].text = words[k][1], tokens[i].loc = span(t->loc, tokens[i + 2].loc);
        ai_remove(i + 1, 2);
        talk_import(words[k][1], "halt", tokens[i].loc);
        uses_ai_stop = true;
        break;
      }
    }
    if (!is_word(t, "Ai") || tokens[i + 1].kind != '.' || !is_word(&tokens[i + 2], "chat") || tokens[i + 3].kind != '(' || (i && tokens[i - 1].kind == '.')) continue;
    Loc loc = span(t->loc, tokens[i + 2].loc);
    int at = i + 4;
    while (tokens[at].kind == T_NEWLINE) at++;
    const char *name = NULL;
    bool named = tokens[at].kind != ')' && tokens[at + 1].kind != ':';
    if (named) {
      name = talk_plain(&tokens[at]);
      if (!name) fatal_at(tokens[at].loc, "Write it like: ai.chat(), or with a name: ai.chat(\"Shop\")", "`ai.chat` needs the name of an `ai.config` as plain text");
      if (helper_count == 1 && !helpers[0]) fatal_at(tokens[at].loc, text_format("Write: ai.chat(). Or give it this name: ai.config(\"%s\", rules: \"...\")", name), "Your `ai.config` has no name");
      now_in.loc = tokens[at].loc;
    } else {
      if (helper_count > 1) fatal_at(loc, helpers[0] ? text_format("Write it like: ai.chat(\"%s\")", helpers[0]) : "Give each `ai.config` a name. Then write it like: ai.chat(\"Shop\")", "This program has more than one `ai.config`, so say with which one people talk");
      name = helper_count ? helpers[0] : NULL;
      now_in.loc = loc;
    }
    now_in.name = name ? name : "";
    LIST_ADD(chats, chat_count, chat_cap, now_in);
    uses_chat = true;
    // Ai . chat ( "Tea Shop"   becomes   AiChat ( "tea-shop" , "Tea Shop"
    tokens[i].text = "AiChat", tokens[i].loc = loc;
    ai_remove(i + 1, 2);
    at -= 2;
    Token more[] = {talk_token(T_STRING, name ? talk_slug(name) : "chat", loc), talk_token(',', ",", loc), talk_token(T_STRING, name ? name : helper_title, loc), talk_token(',', ",", loc)};
    talk_insert(at, more, named ? 2 : tokens[at].kind == ')' ? 3 : 4);
    talk_import("AiChat", "talk", loc);
    i = at + 1;
  }
}

// The first form of these words, or a guess
static void check_ai_words(void) {
  if (!is_word(peek(), "ai")) return;
  int after = tokens[now + 2].kind;
  if (is_word(peek_after(), "app") && after == T_STRING) fatal_at(span(peek()->loc, peek_after()->loc), "Write it like: ai.config(rules: \"You help customers of a tea shop.\")", "A helper is made with `ai.config`");
  if (is_word(peek_after(), "models") && after == '{') fatal_at(span(peek()->loc, peek_after()->loc), "Write it like: ai.models(smart: claude(\"claude-opus-5-6\")). With only one model: ai.config(model: claude(\"claude-opus-5-6\"))", "The models are written with `ai.models`");
}

// Programs that can start everything else, or change the rules of the computer. They need `anything` and a reason.
static bool talk_opens_all(const char *name) {
  static const char *const all[] = {"cmd", "command", "powershell", "pwsh", "bash", "sh", "zsh", "fish", "dash", "ksh", "csh", "tcsh", "busybox", "wsl", "python", "pythonw", "pypy", "py", "pyw", "node", "nodejs", "npm", "npx", "deno", "bun", "ruby", "perl", "php", "lua", "java", "javaw",
    "wscript", "cscript", "mshta", "rundll", "regsvr", "regasm", "installutil", "msbuild", "msiexec", "reg", "regedit", "schtasks", "at", "sc", "net", "netsh", "wmic", "certutil", "bitsadmin", "forfiles", "runas", "psexec", "ssh", "taskkill", "shutdown", "diskpart", "format", "vssadmin", "bcdedit", "takeown", "icacls", "cipher", "explorer",
    "sudo", "su", "doas", "env", "xargs", "find", "awk", "gawk", "sed", "osascript", "open", "systemctl", "launchctl", "crontab", "chmod", "chown", "rm", "dd", "mkfs", "asaan"};
  const char *stem = name;
  for (const char *c = name; *c; c++) if (*c == '/' || *c == '\\') stem = c + 1;
  size_t n = strlen(stem);
  if (n > 4 && same_letters(stem + n - 4, ".exe")) n -= 4;
  while (n && (isdigit((unsigned char)stem[n - 1]) || stem[n - 1] == '.' || stem[n - 1] == '-')) n--; // python3.12, rundll32
  const char *plain = text_copy(stem, n);
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (same_letters(plain, all[i])) return true;
  return false;
}

#define TALK_LIST(what, help) do { if (!take('[')) fatal_at(peek()->loc, help, "`%s` needs a list in [ ]", what); skip_newlines(); } while (0)
static bool talk_next_item(const char *help) { // after one item of a list. False at its end, which is read too
  skip_newlines();
  if (take(',')) {
    skip_newlines();
    if (!is(']')) return true;
  }
  expect_token(']', "`,` or `]`", help);
  return false;
}

// files: [folder("D:/bills", change: true), folder("D:/archive")]. A line for each, for runtime/system.an
static void parse_ai_files(Buf *all) {
  static const char *const help = "Write it like: files: [folder(\"D:/bills\", change: true), folder(\"D:/archive\")]";
  TALK_LIST("files", help);
  bool more = !is(']') || !next();
  while (more) {
    const Token *word = next();
    if (!is_word(word, "folder") || !is('(')) fatal_at(word->loc, help, "`files` needs folders");
    next();
    skip_newlines();
    const Token *t = next();
    const char *path = talk_plain(t);
    if (!path || !*path) fatal_at(t->loc, help, "`folder` needs a folder as plain text");
    if (strpbrk(path, "\n\r\t") || strstr(path, "..")) fatal_at(t->loc, "Write the whole path, like \"D:/bills\".", "This folder cannot be used");
    if (strlen(path) < 4 && (!strcmp(path, "/") || strchr(path, ':'))) fatal_at(t->loc, "Give only the folder that the helper needs, like \"D:/bills\".", "A whole disk cannot be given");
    bool change = false;
    skip_newlines();
    if (take(',')) {
      skip_newlines();
      if (!is(')')) {
        if (!is_word(peek(), "change") || peek_after()->kind != ':') fatal_at(peek()->loc, "Write it like: folder(\"D:/bills\", change: true). Without `change`, files are only read.", "`folder` has only `change`");
        next(), next();
        const Token *yes = next();
        change = is_word(yes, "true");
        if (!change && !is_word(yes, "false")) fatal_at(yes->loc, help, "`change` can only be true or false");
      }
    }
    skip_newlines();
    take(',');
    skip_newlines();
    expect_token(')', "`)`", help);
    buf_format(all, "%s %s\n", change ? "change" : "read", path);
    more = talk_next_item(help);
  }
}

// knows: [folder("handbook"), folder("salaries", allow: role("boss"))]. Makes a tool that only this AI has, and gives its name
static const char *parse_ai_knows(const char *name, Loc loc) {
  static const char *const help = "Write it like: knows: [folder(\"handbook\"), folder(\"salaries\", allow: role(\"boss\"))]";
  Buf all = {0}, names = {0};
  TALK_LIST("knows", help);
  bool more = !is(']') || !next();
  while (more) {
    const Token *word = next();
    if (!is_word(word, "folder") || !is('(')) fatal_at(word->loc, help, "`knows` needs folders");
    next();
    skip_newlines();
    const Token *t = next();
    const char *path = talk_plain(t), *who = "";
    if (!path || !*path) fatal_at(t->loc, help, "`folder` needs a folder as plain text");
    if (strpbrk(path, "\n\r\t") || strstr(path, "..")) fatal_at(t->loc, "Write the path from the folder of the program, like \"handbook\", or the whole path.", "This folder cannot be used");
    if (!strcmp(path, ".") || !strcmp(path, "./") || (strlen(path) < 4 && (!strcmp(path, "/") || strchr(path, ':')))) fatal_at(t->loc, "Make a folder for these documents, like \"handbook\".", "Give only the folder with the documents");
    size_t n = strlen(path);
    while (n > 1 && (path[n - 1] == '/' || path[n - 1] == '\\')) n--;
    path = text_copy(path, n);
    skip_newlines();
    if (take(',')) {
      skip_newlines();
      if (!is(')')) {
        if (!is_word(peek(), "allow") || peek_after()->kind != ':') fatal_at(peek()->loc, help, "`folder` in `knows` has only `allow`");
        program->knows_loc = peek()->loc;
        next(), next();
        const Token *rule = next();
        if (is_word(rule, "user")) who = "user";
        else if (is_word(rule, "role") && take('(') && talk_plain(peek())) who = text_format("role %s", talk_plain(next())), program->knows_role = true, expect_token(')', "`)`", help);
        else fatal_at(rule->loc, help, "Say who may know it, with `user` or `role(...)`");
      }
    }
    skip_newlines(), take(','), skip_newlines();
    expect_token(')', "`)`", help);
    buf_format(&all, "%s\t%s\n", path, who), *who ? (void)0 : buf_format(&names, "%s%s", names.len ? ", " : "", path);
    more = talk_next_item(help);
  }
  if (!all.len) fatal_at(loc, help, "`knows` has no folder");
  const char *slug = talk_slug(name);
  char *tool = (char *)text_format("look_up_%s", slug);
  for (char *c = tool; *c; c++) if (*c == '-') *c = '_';
  for (int i = 0; i < program->route_count; i++) if (program->routes[i]->tool && !strcmp(program->routes[i]->tool, tool)) fatal_at(loc, "Give one of them another name.", "There are two tools `%s`", tool);
  WorkPart parts[] = {work_text(text_format("Searches the documents of this app%s%s. Use it before you answer a question about rules or facts of the app, and say from which document the answer comes", names.len ? ", also: " : "", names.len ? names.data : ""), loc), work_text(all.data, loc)};
  work_read(text_format("tool %s @ ( words : string max 300 ) : [ string ] fails allow public { return try await knowsFind ( @ , words ) }", tool), loc, parts);
  talk_import("knowsFind", "knows", loc);
  Route *r = parse_tool();
  r->only_talk = true;
  add_route(r);
  return tool;
}

// programs: ["git", anything("python", why: "It makes our own report")]
static void parse_ai_programs(Buf *all) {
  static const char *const help = "Write it like: programs: [\"git\", \"ffmpeg\"]";
  TALK_LIST("programs", help);
  bool more = !is(']') || !next();
  while (more) {
    bool open = is_word(peek(), "anything") && peek_after()->kind == '(';
    if (open) next(), next();
    const Token *t = next();
    const char *name = talk_plain(t), *reason = "";
    if (!name || !*name || strpbrk(name, "\n\r\t \"")) fatal_at(t->loc, help, "`programs` needs the names of programs as plain text");
    if (open) {
      const char *how = text_format("Write it like: anything(\"%s\", why: \"It makes our own report\")", name);
      if (!take(',') || !is_word(peek(), "why") || peek_after()->kind != ':') fatal_at(peek()->loc, how, "`anything` needs a reason");
      next(), next();
      const Token *why = next();
      reason = talk_plain(why);
      if (!reason || strlen(reason) < 5 || strpbrk(reason, "\n\r\t")) fatal_at(why->loc, how, "`anything` needs a reason in one line");
      expect_token(')', "`)`", how);
    } else if (talk_opens_all(name)) fatal_at(t->loc, text_format("Better write a `tool` that does only what you need. If you really want it: anything(\"%s\", why: \"the reason\"). The person is still asked each time.", name), "`%s` can do anything on this computer, so it is not opened by its name alone", name);
    buf_format(all, "program %s%s%s\n", name, *reason ? "\t" : "", reason);
    more = talk_next_item(help);
  }
}

// servers: [mcp("Calendar", address: "https://calendar.example.com/mcp", key: env("CALENDAR_KEY"), read: ["list_events"], only: ["add_event"])]
// Lines for runtime/mcp.an. True: one of the tools can change something
static bool parse_ai_servers(Buf *all) {
  static const char *const help = "Write it like: servers: [mcp(\"Calendar\", address: \"https://calendar.example.com/mcp\", key: env(\"CALENDAR_KEY\"), read: [\"list_events\"], only: [\"add_event\"])]";
  bool changes = false;
  Buf names = {0}, tools = {0};
  TALK_LIST("servers", help);
  bool more = !is(']') || !next();
  while (more) {
    const Token *word = next();
    if (!is_word(word, "mcp") || !is('(')) fatal_at(word->loc, help, "`servers` needs servers with tools");
    Loc open = next()->loc;
    skip_newlines();
    const Token *title = next();
    const char *name = talk_plain(title), *address = NULL, *key = "";
    if (!name || !*name || strlen(name) > 40 || strpbrk(name, "\n\r\t")) fatal_at(title->loc, help, "`mcp` begins with a name of your own for the server, as plain text with at most 40 letters");
    char *slug = text_copy(talk_slug(name), strlen(talk_slug(name)));
    for (char *c = slug; *c; c++) if (*c == '-') *c = '_';
    if (strstr(text_format("\n%s", names.data ? names.data : ""), text_format("\n%s\n", slug))) fatal_at(title->loc, "Give it another name, or put all tools of one server into one `mcp`.", "There are two servers `%s`", name);
    buf_format(&names, "%s\n", slug);
    Loc address_loc = {0};
    Buf list = {0};
    unsigned seen = 0;
    while (ai_next_setting()) {
      static const char *const words[] = {"address", "key", "read", "only"};
      const Token *w = next();
      int k = 0;
      while (k < 4 && !is_word(w, words[k])) k++;
      if (k == 4 || next()->kind != ':') fatal_at(w->loc, help, "`mcp` has only: address, key, read and only");
      if (seen & 1u << k) fatal_at(w->loc, "Keep only one of them.", "`%s` is written twice", w->text);
      seen |= 1u << k;
      skip_newlines();
      if (k == 0) {
        address_loc = peek()->loc;
        address = talk_plain(next());
        if (!address || strpbrk(address, "\n\r\t ") || strlen(address) > 900) fatal_at(address_loc, help, "`address` needs the address of the server as plain text");
        if (strncmp(address, "http://", 7) && strncmp(address, "https://", 8)) fatal_at(address_loc, help, "The address must begin with https:// or http://");
        if (!strncmp(address, "http://", 7) && strncmp(address, "http://localhost", 16) && strncmp(address, "http://127.0.0.1", 16)) fatal_at(address_loc, "Write https:// in the address.", "Without https, others could read and change what this server says");
      } else if (k == 1) {
        if (is(T_STRING)) fatal_at(peek()->loc, "Put it in the file .env, and write: key: env(\"CALENDAR_KEY\")", "A key may not be written in the code");
        if (!is_word(peek(), "env") || peek_after()->kind != '(') fatal_at(peek()->loc, help, "Say in which setting of .env the key is");
        next(), next();
        const Token *t = next();
        key = talk_plain(t);
        if (!key || !*key || strpbrk(key, "\n\r\t ")) fatal_at(t->loc, help, "`env` needs the name of a setting as plain text");
        expect_token(')', "`)`", help);
      } else {
        TALK_LIST(w->text, help);
        bool other = !is(']') || !next();
        while (other) {
          const Token *t = next();
          const char *own = talk_plain(t);
          if (!own || !*own || strlen(own) > 128 || strpbrk(own, "\n\r\t ,")) fatal_at(t->loc, help, "`%s` needs the names of tools of this server as plain text", w->text);
          char *full = (char *)text_format("%s_%s", slug, own);
          for (char *c = full; *c; c++) if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-') *c = '_';
          if (strlen(full) > 64) fatal_at(t->loc, "Give the server a shorter name.", "The name of the server and of its tool together have more than 64 letters");
          if (strstr(text_format("\n%s", tools.data ? tools.data : ""), text_format("\n%s\n", full))) fatal_at(t->loc, "Each tool stands once: under `read` when it only reads, and under `only` when it changes something.", "The tool `%s` is written twice", own);
          buf_format(&tools, "%s\n", full);
          buf_format(&list, "%s\t%s\t%s\n", k == 2 ? "read" : "ask", full, own);
          changes |= k == 3;
          other = talk_next_item(help);
        }
      }
    }
    expect_close(')', "`)`", open);
    if (!address) fatal_at(title->loc, help, "Say where the server `%s` is, with `address`", name);
    if (!list.data) fatal_at(title->loc, "Under `read` are tools that only read, and under `only` are those that ask the person first. When you do not know the names, write one that you guess: the program then says which there are.", "Say which tools of `%s` may be used, with `read` and `only`", name);
    buf_format(all, "server\t%s\t%s\t%s\n%s", name, key, address, list.data);
    more = talk_next_item(help);
  }
  return changes;
}

// use: [findTeas, order]. An empty list is nothing
static const char *parse_ai_use(void) {
  static const char *const help = "Write it like: use: [findTeas, order], or for nothing: use: []";
  Buf use = {0};
  TALK_LIST("use", help);
  bool more = !is(']') || !next();
  while (more) {
    if (!is(T_NAME)) fatal_at(peek()->loc, help, "`use` needs the names of tools and actions, without quotes");
    buf_format(&use, "%s%s", use.len ? " " : "", next()->text);
    more = talk_next_item(help);
  }
  return use.data ? use.data : "";
}

// ai.computer("Shop PC", server: "https://office.example.com", files: [...], programs: [...], computer: true): the program of another computer.
// It becomes try await computerWork("Shop PC", "https://...", "read C:/export\n"), which never ends
static void parse_ai_computer(void) {
  static const char *const help = "Write it like: ai.computer(\"Shop PC\", server: \"https://office.example.com\", files: [folder(\"C:/export\")])";
  Loc loc = span(peek()->loc, tokens[now + 2].loc);
  if (file) fatal_at(loc, "Move it to the main file.", "`ai.computer` can only be in the file that is started");
  if (ai_computer_loc.len) fatal_at(loc, "One program is for one computer.", "There are two `ai.computer`");
  ai_computer_loc = loc;
  next(), next(), next();
  Loc open = next()->loc;
  skip_newlines();
  const Token *title = next();
  if (!talk_plain(title) || !*talk_plain(title)) fatal_at(title->loc, help, "`ai.computer` begins with the name of the computer");
  int from = 0, end = 0;
  Buf words = {0};
  unsigned seen = 0;
  while (ai_next_setting()) {
    static const char *const names[] = {"server", "files", "programs", "computer"};
    const Token *word = next();
    int k = 0;
    while (k < 4 && !is_word(word, names[k])) k++;
    if (k == 4 || next()->kind != ':') fatal_at(word->loc, help, "`ai.computer` has only: server, files, programs and computer");
    if (seen & 1u << k) fatal_at(word->loc, "Keep only one of them.", "`%s` is written twice", word->text);
    seen |= 1u << k;
    skip_newlines();
    if (k == 1) parse_ai_files(&words);
    if (k == 2) parse_ai_programs(&words);
    if (k == 3) {
      if (!is_word(peek(), "true") && !is_word(peek(), "false")) fatal_at(peek()->loc, "Write it like: computer: true", "`computer` can only be true or false");
      if (is_word(next(), "true")) buf_text(&words, "computer\n");
    }
    if (k) continue;
    for (from = now; !is(T_EOF) && (end || (!is(',') && !is(')'))); next()) end += is('(') ? 1 : is(')') ? -1 : 0;
    end = now;
  }
  expect_close(')', "`)`", open);
  if (from == end) fatal_at(loc, help, "Say where the server is, with `server`");
  if (!words.data) fatal_at(loc, help, "Say what is allowed on this computer, with `files`, `programs` or `computer: true`");
  WorkPart parts[] = {{title, 1}, {&tokens[from], end - from}, work_text(words.data, loc)};
  work_read("try await computerWork ( @ , @ , @ )", loc, parts);
  talk_import("computerWork", "near", loc);
}

// voice: true, or voice: { language: "ur", speed: 1.1, style: "calm", speak: true, onlyHere: true }. Gives "ur|1.1|1|1" for voice.js, and what the AI
// must know about it. NULL: voice: false
static const char *parse_ai_voice(const char **manner) {
  static const char *const help = "Write it like: voice: true, or: voice: { language: \"ur\", speed: 1.1, style: \"calm\", speak: true }";
  static const char *const names[] = {"language", "speed", "style", "speak", "onlyHere"}, *const later[] = {"gender", "age", "wake"};
  static const char *const styles[][2] = {{"friendly", "warm and friendly"}, {"calm", "calm, slow and patient"}, {"happy", "cheerful and light"}, {"serious", "serious and to the point"}};
  const char *language = "auto", *speed = "1", *style = "";
  bool speak = false, here = false;
  unsigned seen = 0;
  *manner = "";
  if (is_word(peek(), "false")) return next(), NULL;
  if (is_word(peek(), "true")) next();
  else {
    Loc open = peek()->loc;
    if (!take('{')) fatal_at(peek()->loc, help, "`voice` needs `true`, or its settings in { }");
    skip_newlines();
    while (!is('}')) {
      const Token *word = next();
      int k = 0;
      for (int i = 0; i < 3; i++) if (is_word(word, later[i])) fatal_at(word->loc, "The voice is one of the browser of each person. You can set: language, speed, style, speak and onlyHere.", "`%s` is not possible, because browsers cannot do it", word->text);
      while (k < 5 && !is_word(word, names[k])) k++;
      if (k == 5 || next()->kind != ':') fatal_at(word->loc, help, "`voice` has only: language, speed, style, speak and onlyHere");
      if (seen & 1u << k) fatal_at(word->loc, "Keep only one of them.", "`%s` is written twice", word->text);
      seen |= 1u << k;
      skip_newlines();
      const Token *t = next();
      const char *text = talk_plain(t);
      if (k == 0) {
        size_t n = text ? strlen(text) : 0;
        bool fine = n >= 2 && n <= 12 && isalpha((unsigned char)text[0]) && isalpha((unsigned char)text[1]);
        for (size_t i = 0; i < n; i++) fine &= isalnum((unsigned char)text[i]) || text[i] == '-';
        if (!fine || (n > 3 && text[2] != '-' && text[3] != '-' && strcmp(text, "auto"))) fatal_at(t->loc, "Write it like: language: \"ur\", language: \"en-GB\", or language: \"auto\" for the language of the browser.", "`language` needs the short name of a language");
        language = text;
      } else if (k == 1) {
        double x = t->kind == T_INT || t->kind == T_FLOAT ? atof(t->text) : 0;
        if (x < 0.5 || x > 2) fatal_at(t->loc, "Write it like: speed: 1.1", "`speed` is a number from 0.5 to 2");
        speed = text_format("%g", x);
      } else if (k == 2) {
        for (int i = 0; i < 4; i++) if (text && !strcmp(text, styles[i][0])) style = styles[i][1];
        if (!*style) fatal_at(t->loc, "Write it like: style: \"calm\"", "`style` can be friendly, calm, happy or serious");
      } else {
        if (!is_word(t, "true") && !is_word(t, "false")) fatal_at(t->loc, text_format("Write it like: %s: true", word->text), "`%s` can only be true or false", word->text);
        if (k == 3) speak = is_word(t, "true"); else here = is_word(t, "true");
      }
      skip_newlines();
      if (!take(',') && !is('}')) fatal_at(peek()->loc, help, "Expected `,` or `}` here");
      skip_newlines();
    }
    expect_close('}', "`}`", open);
  }
  *manner = text_format("\nPeople often speak with you, and your answers are read aloud. Write as one speaks: short sentences without lists, links, signs and abbreviations. The question can have words that were heard wrong: when it matters, ask back.%s%s%s", *style ? " Speak " : "", style, *style ? "." : "");
  uses_voice = true;
  return text_format("%s|%s|%d|%d", language, speed, speak, here);
}

// ai.config(...) or ai.config("Shop", ...)
static const char *talk_called(const struct AiApp *app) { return app->no_name ? "ai.config" : text_format("ai.config(\"%s\")", app->name); }

static Route *parse_ai_app(void) {
  static const char *const help = "Write it like: ai.config(model: claude(\"claude-opus-5-6\"), rules: \"You help customers of a tea shop.\")";
  static const char *const words[] = {"rules", "model", "limit", "userLimit", "use", "allow", "files", "programs", "computer", "computers", "servers"};
  Loc loc = span(peek()->loc, tokens[now + 2].loc), start = loc;
  if (file) fatal_at(loc, "Move it to the main file.", "`ai.config` can only be in the file that is started");
  next(), next(), next();
  Loc open = next()->loc;
  skip_newlines();
  const char *name = NULL;
  bool more = !is(')');
  if (is(T_STRING)) {
    const Token *title = next();
    name = talk_plain(title), start = title->loc;
    if (!name || strlen(name) > 60) fatal_at(title->loc, "Write it like: ai.config(\"Shop\", rules: \"...\")", "The name in `ai.config` is plain text with at most 60 letters");
    more = ai_next_setting();
  }
  const char *slug = name ? talk_slug(name) : "chat";
  for (int i = 0; i < program->ai_app_count; i++) {
    if (!name || program->ai_apps[i].no_name) fatal_at(start, "Give each one a name, like: ai.config(\"Shop\", rules: \"...\"). Then: ai.chat(\"Shop\")", "This program has more than one `ai.config`, so each one needs a name");
    if (!strcmp(program->ai_apps[i].slug, slug)) fatal_at(start, "Give it another name.", "There are two of `ai.config(\"%s\")`", name);
  }
  bool no_name = !name;
  if (no_name) name = helper_title;
  Token rules = talk_token(T_STRING, "", loc);
  const char *voice = NULL, *manner = "";
  const Token *first = NULL;
  Loc mood_loc = {0};
  bool mood = false;
  const char *model = "", *use = NULL, *knows = NULL;
  int allow = 0, allow_end = 0;
  long long all = 0, each = 0;
  unsigned seen = 0;
  Loc far_loc = {0};
  Buf system = {0}, servers = {0};
  bool changes = false; // a tool of another server
  ai_one.count++;
  for (; more; more = ai_next_setting()) {
    const Token *word = peek();
    if (word->kind != T_NAME || peek_after()->kind != ':') fatal_at(word->loc, help, "Write each setting of `ai.config` with its name");
    next(), next();
    skip_newlines();
    size_t k = 0;
    if (parse_ai_share(word)) {
      if (ai_models.data || program->ai_app_count) fatal_at(word->loc, text_format("Write it there, like: ai.models(smart: claude(\"claude-opus-5-6\"), %s: \"20 dollars per day\")", word->text), "This limit counts for the whole program, so it stands in `ai.models`");
      continue;
    }
    while (k < sizeof words / sizeof *words && !is_word(word, words[k])) k++;
    if (is_word(word, "knows")) {
      if (knows) fatal_at(word->loc, "Put all folders into one list.", "`knows` is written twice");
      knows = parse_ai_knows(name ? name : helper_title, word->loc);
      continue;
    }
    if (is_word(word, "voice")) {
      if (voice) fatal_at(word->loc, "Keep only one of them.", "`voice` is written twice");
      voice = parse_ai_voice(&manner);
      continue;
    }
    if (is_word(word, "first")) { // first: news
      if (first) fatal_at(word->loc, "Keep only one of them.", "`first` is written twice");
      if (!is(T_NAME) || peek_after()->kind == '(') fatal_at(peek()->loc, "Write only its name, like: first: news. And: async fn news(): string? fails { return null }", "`first` needs one of your functions");
      first = next();
      continue;
    }
    if (is_word(word, "mood")) {
      const Token *t = next();
      if (mood_loc.len) fatal_at(word->loc, "Keep only one of them.", "`mood` is written twice");
      if (!is_word(t, "true") && !is_word(t, "false")) fatal_at(t->loc, "Write it like: mood: true", "`mood` can only be true or false");
      mood_loc = word->loc, mood = is_word(t, "true");
      continue;
    }
    if (is_word(word, "modes")) fatal_at(word->loc, "It comes in a later version. For now, write a `tool` that gives the AI what it needs.", "`%s` is not possible yet", word->text);
    if (k == sizeof words / sizeof *words) fatal_at(word->loc, "It has: model, rules, limit, userLimit, departmentLimit, companyLimit, use, knows, voice, first, mood, allow, files, programs, computer, computers and servers.", "`ai.config` has nothing called `%s`", word->text);
    if (seen & 1u << k) fatal_at(word->loc, "Keep only one of them.", "`%s` is written twice", word->text);
    seen |= 1u << k;
    switch (k) {
      case 0:
        if (!is(T_STRING)) fatal_at(peek()->loc, help, "`rules` needs a text");
        rules = *next();
        break;
      case 1:
        if (starts_ai_service()) ai_one.model_loc = peek()->loc, ai_one.model = parse_ai_service();
        else {
          const Token *t = expect_name("a model, like: claude(\"claude-opus-5-6\")");
          model = t->text;
          LIST_ADD(ai_uses, ai_use_count, ai_use_cap, ((__typeof__(*ai_uses)){t->text, t->loc}));
        }
        break;
      case 2: all = ai_one.limit = parse_ai_money("limit"); break;
      case 3: each = parse_ai_money("userLimit"); break;
      case 4: use = parse_ai_use(); break;
      case 5:
        allow = now;
        for (int deep = 0; !is(T_EOF) && !is(T_NEWLINE) && (deep || (!is(',') && !is(')'))); next()) deep += is('(') ? 1 : is(')') ? -1 : 0;
        allow_end = now;
        if (allow == allow_end) fatal_at(peek()->loc, "Write it like: allow: user, or: allow: role(\"admin\")", "Say who may use it");
        break;
      case 6: parse_ai_files(&system); break;
      case 7: parse_ai_programs(&system); break;
      case 10: changes = parse_ai_servers(&servers); break;
      default: {
        const Token *t = next();
        if (!is_word(t, "true") && !is_word(t, "false")) fatal_at(t->loc, text_format("Write it like: %s: true", word->text), "`%s` can only be true or false", word->text);
        if (k == 9 && is_word(t, "true")) far_loc = word->loc;
        else if (is_word(t, "true")) buf_text(&system, "computer\n");
      }
    }
  }
  expect_close(')', "`)`", open);
  if (far_loc.len && system.data) fatal_at(far_loc, "Make a second one with a name, like: ai.config(\"Office\", computers: true, use: [])", "One `ai.config` works with this computer or with other ones, not with both");
  const char *ground = far_loc.len ? "" : system.data;
  bool has_allow = allow_end > allow;
  if (ground && has_allow && is_word(&tokens[allow], "public")) fatal_at(tokens[allow].loc, "Say who may use it, like: allow: role(\"admin\")", "A helper that works with the computer cannot be for everybody");
  if (changes && has_allow && is_word(&tokens[allow], "public")) fatal_at(tokens[allow].loc, "Say who may use it, like: allow: user. Or put only tools under `read`.", "A helper that changes something on another server cannot be for everybody");
  if (mood) manner = text_format("%s\nWhen the words of the person sound angry, sad or hurried, answer calmer, shorter and more kindly. Never say what you think they feel, never write it into a tool or an action, and never use it to sell something or to decide about the person.", manner);
  if (*manner) {
    StrPart *all_parts = mem(sizeof *all_parts * (size_t)(rules.part_count + 1));
    if (rules.part_count) memcpy(all_parts, rules.parts, sizeof *all_parts * (size_t)rules.part_count);
    all_parts[rules.part_count] = (StrPart){.text = manner};
    rules.parts = all_parts, rules.part_count++;
  }
  // api POST "/ai/tea-shop" (say: string max 4000 = "", ...) fails allow public { try await aiTalk(...) }
  static const struct { const char *name, *most; } inputs[] = {{"say", "4000"}, {"talk", "40"}, {"act", "1100"}};
  Token t[160];
  int n = 0;
#define ADD(kind, text) (t[n++] = talk_token(kind, text, loc))
#define SIGN(c) ADD((c)[0], c)
  ADD(T_NAME, "api"), ADD(T_NAME, "POST"), ADD(T_STRING, text_format("/ai/%s", slug)), SIGN("(");
  for (int i = 0; i < 3; i++) {
    if (i) SIGN(",");
    ADD(T_NAME, inputs[i].name), SIGN(":"), ADD(T_NAME, "string"), ADD(T_NAME, "max"), ADD(T_INT, inputs[i].most), SIGN("="), ADD(T_STRING, "");
  }
  SIGN(")"), ADD(T_NAME, "fails");
  ADD(T_NAME, "allow");
  if (!has_allow) ADD(T_NAME, "public");
  for (int i = allow; i < allow_end && n < 60; i++) t[n++] = tokens[i];
  SIGN("{"), ADD(T_NAME, "try"), ADD(T_NAME, "await"), ADD(T_NAME, "aiTalk"), SIGN("(");
  ADD(T_STRING, slug), SIGN(","), ADD(T_STRING, name), SIGN(","), t[n++] = rules, SIGN(","), ADD(T_STRING, " "), SIGN(","), ADD(T_STRING, model), SIGN(",");
  ADD(T_INT, text_format("%lld", all ? all : 100000000000LL)), SIGN(","), ADD(T_INT, text_format("%lld", each ? each : 200000LL)), SIGN(",");
  ADD(T_NAME, "say"), SIGN(","), ADD(T_NAME, "talk"), SIGN(","), ADD(T_NAME, "act");
  if (servers.data) SIGN(","), ADD(T_NAME, "aiServers"), SIGN("("), ADD(T_STRING, slug), SIGN(","), ADD(T_STRING, servers.data);
  if (far_loc.len) SIGN(","), ADD(T_NAME, "aiComputers"), SIGN("("), ADD(T_STRING, slug), SIGN(")");
  else if (ground) SIGN(","), ADD(T_NAME, "aiSystem"), SIGN("("), ADD(T_STRING, slug), SIGN(","), ADD(T_STRING, ground), SIGN(")");
  if (servers.data) SIGN(")");
  if (first) {
    static const char *const before[] = {"first", ":", "if", "act"}, *const after[] = {"{", "try", "await"};
    SIGN(",");
    for (int i = 0; i < 4; i++) if (i == 1) SIGN(":"); else ADD(i == 2 ? T_KEYWORD : T_NAME, before[i]);
    ADD(T_EQ, "=="), ADD(T_STRING, "first");
    for (int i = 0; i < 3; i++) if (!i) SIGN("{"); else ADD(T_KEYWORD, after[i]);
    t[n++] = *first;
    SIGN("(");
    for (int i = 0; i + 3 < token_count; i++) { // fn news(user: User?) gets the person who is signed in
      if (!is_word(&tokens[i], "fn") || tokens[i + 1].kind != T_NAME || strcmp(tokens[i + 1].text, first->text) || tokens[i + 2].kind != '(' || tokens[i + 3].kind == ')') continue;
      ADD(T_KEYWORD, "try"), ADD(T_KEYWORD, "await"), ADD(T_NAME, "auth"), SIGN("."), ADD(T_NAME, "user"), SIGN("("), SIGN(")");
      break;
    }
    SIGN(")"), SIGN("}"), ADD(T_KEYWORD, "else"), SIGN("{"), ADD(T_KEYWORD, "null"), SIGN("}");
  }
  SIGN(")"), SIGN("}");
#undef SIGN
#undef ADD
  for (int i = 0; i < n; i++) if (t[i].kind == T_NAME && (is_word(&t[i], "try") || is_word(&t[i], "await"))) t[i].kind = T_KEYWORD;
  talk_insert(now, t, n);
  talk_import("aiTalk", "talk", loc);
  if (far_loc.len) talk_import("aiComputers", "far", loc);
  else if (ground) talk_import("aiSystem", "system", loc);
  if (servers.data) talk_import("aiServers", "mcp", loc);
  Group *around = group;
  group = NULL;
  Route *r = parse_route();
  group = around;
  r->limit = 60, r->limit_seconds = 60;
  r->has_computers = far_loc.len;
  const Node *call = r->fn->body->items[0];
  while (call->kind != N_CALL) call = call->a;
  LIST_ADD(program->ai_apps, program->ai_app_count, program->ai_app_cap, ((struct AiApp){.name = name, .slug = slug, .use = use, .knows = knows, .voice = voice, .first = first != NULL, .loc = start, .route = r, .no_name = no_name, .has_allow = has_allow, .has_system = ground != NULL, .has_servers = servers.data != NULL, .changes = changes, .tools = call->args[3].value}));
  uses_ai = true;
  if (talk_app) uses_ask = true;
  return r;
}

// After all files are read: the tools of each `ai.config`, and who may talk with it
static void talk_finish(void) {
  Buf all = {0};
  for (int i = 0; i < program->route_count; i++) if (program->routes[i]->tool && !program->routes[i]->only_talk) buf_format(&all, "%s%s", all.len ? " " : "", program->routes[i]->tool);
  for (int i = 0; i < program->ai_app_count; i++) {
    struct AiApp *app = &program->ai_apps[i];
    if (!app->use && all.len && program->ai_app_count > 1) fatal_at(app->loc, text_format("Add those that it may use, like: use: [%.*s]. Or write: use: []", (int)strcspn(all.data, " "), all.data), "Say which tools `%s` may use, because this program has more than one `ai.config`", app->name);
    for (const char *c = app->use; c && *c;) {
      const char *name = text_copy(c, strcspn(c, " "));
      if (!strstr(text_format(" %s ", all.data ? all.data : ""), text_format(" %s ", name))) fatal_at(app->loc, text_format("Write it like: tool %s \"Says what it does\" () allow public { }", name), "There is no tool or action `%s`", name);
      c += strlen(name);
      c += *c == ' ';
    }
    for (int k = 0; app->use && k < program->route_count; k++) // who can start a long work can also look at it and stop it
      if (program->routes[k]->task && strstr(text_format(" %s ", app->use), text_format(" %s ", program->routes[k]->task))) {
        app->use = text_format("%s show_work stop_work", app->use);
        break;
      }
    const char *names = app->use ? app->use : all.data ? all.data : "";
    app->tools->items[0]->name = app->knows ? text_format("%s%s%s", names, *names ? " " : "", app->knows) : names;
    for (int k = 0; (app->has_system || app->has_servers) && k < program->route_count; k++) {
      static const char *const own[] = {"find_files", "read_files", "change_files", "undo_changes", "run_program", "computer_facts", "list_computers"};
      const Route *r = program->routes[k];
      if (!r->tool || !strstr(text_format(" %s ", app->tools->items[0]->name), text_format(" %s ", r->tool))) continue;
      if (r->is_action && !r->asks) fatal_at(r->loc, text_format("Remove `without asking` here, or leave `%s` out of `use` in `%s`.", r->tool, talk_called(app)), app->has_system ? "`%s` works with the computer, so it cannot have an action that does not ask" : "`%s` reads what other servers say, so it cannot have an action that does not ask", app->name);
      for (size_t m = 0; m < sizeof own / sizeof *own; m++) if (!strcmp(r->tool, own[m])) fatal_at(r->loc, "Give it another name.", "`%s` is the name of a tool that `ai.config` has itself, for files and programs", r->tool);
    }
    if (app->has_allow) continue;
    // Without its own `allow`, it is for the people who can open the page with its chat
    const ChatPlace *first = NULL;
    for (int k = 0; k < chat_count; k++) {
      const ChatPlace *c = &chats[k];
      if (app->no_name ? *c->name : strcmp(c->name, app->name)) continue;
      if (!c->allow || (first && (c->allow != first->allow || (c->role && strcmp(c->role, first->role))))) fatal_at(app->loc, "Write it like: allow: user", "Say who may talk with `%s`, with `allow`", app->name);
      first = c;
    }
    Fn *fn = app->route->fn;
    app->route->only_talk = !first;
    if (first && first->allow == 1 && app->has_system) fatal_at(app->loc, "Write it like: allow: role(\"admin\")", "`%s` works with the computer, but everybody can open the page with its chat", app->name);
    if (first && first->allow == 1 && app->changes) fatal_at(app->loc, "Write it like: allow: user. Or put only tools under `read`.", "`%s` can change something on another server, but everybody can open the page with its chat", app->name);
    if (first && first->allow > 1) fn->needs_user = true, fn->role = first->role;
  }
  Buf voices = {0};
  for (int i = 0; i < program->ai_app_count; i++) if (program->ai_apps[i].voice) buf_format(&voices, "%s %s\n", program->ai_apps[i].slug, program->ai_apps[i].voice);
  for (int i = 0; i < program->ai_app_count; i++) if (program->ai_apps[i].first) buf_format(&voices, "-first %s\n", program->ai_apps[i].slug);
  for (int i = 0; voices.len && i < program->fn_count; i++) {
    Fn *fn = program->fns[i];
    if (!strcmp(fn->name, "aiVoices") && !strcmp(files[file_of(fn->loc.pos)].name, OWN_FOLDER "talk" LANG_EXT)) fn->body->items[0]->a->items[0]->name = voices.data;
  }
  for (int k = 0; k < computer_list_count; k++) {
    const struct AiApp *app = NULL;
    for (int i = 0; i < program->ai_app_count; i++) if (program->ai_apps[i].no_name ? !*computer_lists[k].name : !strcmp(program->ai_apps[i].name, computer_lists[k].name)) app = &program->ai_apps[i];
    const char *name = *computer_lists[k].name ? text_format("\"%s\", ", computer_lists[k].name) : "";
    if (!app || !app->route->has_computers) fatal_at(computer_lists[k].loc, text_format("Write in the main file: ai.config(%scomputers: true, allow: role(\"admin\"))", name), "`ai.computers` needs an `ai.config` with `computers: true`");
  }
  for (int k = 0; k < server_list_count; k++) {
    bool found = false;
    for (int i = 0; i < program->ai_app_count; i++) found |= program->ai_apps[i].has_servers && (program->ai_apps[i].no_name ? !*server_lists[k].name : !strcmp(program->ai_apps[i].name, server_lists[k].name));
    if (!found) fatal_at(server_lists[k].loc, text_format("Write in the main file: ai.config(%sservers: [mcp(\"Calendar\", address: \"https://calendar.example.com/mcp\", read: [\"list_events\"])])", *server_lists[k].name ? text_format("\"%s\", ", server_lists[k].name) : ""), "`ai.servers` needs an `ai.config` with `servers`");
  }
  if (ai_computer_loc.len) for (int i = 0; i < program->route_count; i++) if (!is_own_file(file_of(program->routes[i]->loc.pos))) fatal_at(program->routes[i]->loc, "Leave the pages in the program of the server. This one is only for the other computer.", "A program with `ai.computer` has no pages");
  for (int k = 0; k < chat_count; k++) {
    bool found = false;
    for (int i = 0; i < program->ai_app_count; i++) found |= program->ai_apps[i].no_name ? !*chats[k].name : !strcmp(program->ai_apps[i].name, chats[k].name);
    if (!found) fatal_at(chats[k].loc, *chats[k].name ? text_format("Add to the main file: ai.config(\"%s\", rules: \"You help with ...\")", chats[k].name) : "Add to the main file: ai.config(rules: \"You help with ...\")", *chats[k].name ? "There is no `ai.config(\"%s\")`" : "`ai.chat` needs an `ai.config`%s", chats[k].name);
  }
}
