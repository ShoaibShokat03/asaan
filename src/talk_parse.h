// Part of parser.c: `ai app "Tea Shop" { }` and chat("Tea Shop"). An `ai app` becomes the address POST /ai/tea-shop, which
// calls aiTalk(...) in runtime/talk.an. So `allow`, the login and the checks of visits are those of every other api.

typedef struct { const char *name; Loc loc; int allow; const char *role; } ChatPlace; // allow: 0 not known, 1 public, 2 user, 3 role
static ChatPlace *chats;
static int chat_count, chat_cap;

static void talk_parse_start(void) { chats = NULL, chat_count = chat_cap = 0; }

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

// Runs when the tokens of a file are new. chat("Tea Shop") becomes AiChat("tea-shop", "Tea Shop"), and who may open the page is remembered.
static void simplify_chat(void) {
  if (is_own_file(file)) return;
  for (int i = 0; i + 1 < token_count; i++) // its own `chat`
    if (is_word(&tokens[i], "chat") && (tokens[i + 1].kind != '(' || (i && (is_word(&tokens[i - 1], "fn") || is_word(&tokens[i - 1], "view"))))) return;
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
    if (!is_word(t, "chat") || tokens[i + 1].kind != '(' || (i && tokens[i - 1].kind == '.')) continue;
    Loc loc = t->loc;
    const char *name = talk_plain(&tokens[i + 2]);
    if (!name) fatal_at(loc, "Write it like: chat(\"Tea Shop\"), with the name of an `ai app` in your program.", "`chat` needs the name of an `ai app` as plain text");
    now_in.name = name, now_in.loc = tokens[i + 2].loc;
    LIST_ADD(chats, chat_count, chat_cap, now_in);
    uses_chat = true;
    tokens[i].text = "AiChat";
    Token more[] = {talk_token(T_STRING, talk_slug(name), loc), talk_token(',', ",", loc)};
    talk_insert(i + 2, more, 2);
    talk_import("AiChat", "talk", loc);
    i += 4;
  }
}

static bool starts_ai_app(void) { return is_word(peek(), "ai") && is_word(peek_after(), "app") && tokens[now + 2].kind == T_STRING; }

// 20 cents per user per day. Gives millionths of a dollar
static long long talk_money(Token *number, Token *unit) {
  static const char *const help = "Write it like: limit 20 cents per user per day, or: limit 1 dollar per day";
  bool dollars = is_word(unit, "dollar") || is_word(unit, "dollars"), cents = is_word(unit, "cent") || is_word(unit, "cents");
  if ((number->kind != T_INT && number->kind != T_FLOAT) || (!dollars && !cents)) fatal_at(number->loc, help, "The limit is not correct");
  double limit = strtod(number->text, NULL) * (dollars ? 1e6 : 1e4);
  if (!(limit > 0) || limit > 1e11) fatal_at(number->loc, help, "The limit must be more than 0, and at most 100000 dollars");
  return (long long)limit;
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

// system { files "D:/bills" read, change    programs "git"    computer }. Gives a line for each, for runtime/system.an
static const char *parse_ai_system(Loc loc) {
  static const char *const help = "Write it like:\n  system {\n    files \"D:/bills\" read, change\n    programs \"git\"\n    computer\n  }";
  Buf all = {0};
  if (!is('{')) fatal_at(peek()->loc, help, "Expected `{`, but found %s", describe(peek()));
  next();
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *word = expect_name("`files`, `programs` or `computer`");
    if (is_word(word, "computer")) buf_text(&all, "computer\n");
    else if (is_word(word, "files")) {
      Token *t = next();
      const char *path = talk_plain(t);
      if (!path || !*path) fatal_at(t->loc, help, "`files` needs a folder as plain text");
      if (strpbrk(path, "\n\r\t") || strstr(path, "..")) fatal_at(t->loc, "Write the whole path, like \"D:/bills\".", "This folder cannot be used");
      if (strlen(path) < 4 && (!strcmp(path, "/") || strchr(path, ':'))) fatal_at(t->loc, "Give only the folder that the helper needs, like \"D:/bills\".", "A whole disk cannot be given");
      bool read = false, change = false;
      do {
        Token *w = next();
        if (is_word(w, "read")) read = true; else if (is_word(w, "change")) change = true;
        else fatal_at(w->loc, "Write it like: files \"D:/bills\" read, change", "Say what the helper may do in this folder: read, or read and change");
      } while (take(','));
      if (!read) fatal_at(t->loc, "Write it like: files \"D:/bills\" read, change", "Who changes files must read them too");
      buf_format(&all, "%s %s\n", change ? "change" : "read", path);
    } else if (is_word(word, "programs")) {
      do {
        skip_newlines();
        Token *t = next();
        const char *name = talk_plain(t), *reason = "";
        if (!name || !*name || strpbrk(name, "\n\r\t \"")) fatal_at(t->loc, "Write it like: programs \"git\", \"ffmpeg\"", "`programs` needs the names of programs as plain text");
        bool all_open = talk_opens_all(name);
        if (take_word("anything")) {
          Token *why = next();
          reason = talk_plain(why);
          if (!reason || strlen(reason) < 5 || strpbrk(reason, "\n\r\t")) fatal_at(why->loc, text_format("Write it like: programs \"%s\" anything \"It runs our own report\"", name), "`anything` needs a reason in one line");
        } else if (all_open) fatal_at(t->loc, text_format("Better write a `tool` that does only what you need. If you really want it: programs \"%s\" anything \"the reason\". The person is still asked each time.", name), "`%s` can do anything on this computer, so it is not opened by its name alone", name);
        buf_format(&all, "program %s%s%s\n", name, *reason ? "\t" : "", reason);
      } while (take(','));
    } else fatal_at(word->loc, help, "`system` has: files, programs and computer. `%s` does not belong here", word->text);
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Write each of them on its own line.", "Expected a new line, but found %s", describe(peek()));
  }
  next();
  if (!all.len) fatal_at(loc, help, "`system` is empty");
  return all.data;
}

static Route *parse_ai_app(void) {
  static const char *const help = "Write it like: ai app \"Tea Shop\" { rules \"You help customers of a tea shop.\" }";
  Loc loc = peek()->loc;
  if (file) fatal_at(loc, "Move it to the main file.", "An `ai app` can only be in the file that is started");
  next(), next();
  Token *title = next();
  const char *name = talk_plain(title);
  if (!name || strlen(name) > 60) fatal_at(title->loc, help, "The name of an `ai app` is plain text with at most 60 letters");
  const char *slug = talk_slug(name);
  for (int i = 0; i < program->ai_app_count; i++) if (!strcmp(program->ai_apps[i].slug, slug)) fatal_at(title->loc, "Give it another name.", "There are two of `ai app \"%s\"`", name);
  int allow = now, allow_end = now;
  while (!is('{') && !is(T_NEWLINE) && !is(T_EOF)) next();
  allow_end = now;
  if (!is('{')) fatal_at(peek()->loc, help, "Expected `{`, but found %s", describe(peek()));
  if (allow_end > allow && !is_word(&tokens[allow], "allow")) fatal_at(tokens[allow].loc, help, "Unexpected %s", describe(&tokens[allow]));
  next();
  Token rules = talk_token(T_STRING, "", loc);
  const char *model = "", *ground = NULL;
  long long all = 0, each = 0;
  Buf use = {0};
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *word = expect_name("`rules`, `use`, `model`, `limit` or `system`");
    if (is_word(word, "rules")) {
      Token *text = next();
      if (text->kind != T_STRING) fatal_at(text->loc, help, "`rules` needs a text");
      if (rules.part_count) fatal_at(word->loc, "Write all rules in one text. For more lines, use \"\"\".", "`rules` is written twice");
      rules = *text;
    } else if (is_word(word, "use")) {
      do {
        skip_newlines();
        buf_format(&use, "%s%s", use.len ? " " : "", expect_name("the name of a tool or an action")->text);
      } while (take(','));
    } else if (is_word(word, "model")) {
      Token *t = expect_name("the name of a model from `ai models`");
      model = t->text;
      LIST_ADD(ai_uses, ai_use_count, ai_use_cap, ((__typeof__(*ai_uses)){t->text, t->loc}));
    } else if (is_word(word, "limit")) {
      Token *number = next(), *unit = next();
      long long money = talk_money(number, unit);
      bool user = false, day = false;
      while (take_word("per")) {
        Token *t = next();
        if (is_word(t, "user")) user = true; else if (is_word(t, "day")) day = true;
        else fatal_at(t->loc, "Write it like: limit 20 cents per user per day", "A limit is per user, or per day");
      }
      if (!day) fatal_at(number->loc, "Write it like: limit 20 cents per user per day", "The limit is for one day");
      if (user ? each : all) fatal_at(word->loc, NULL, "This limit is written twice");
      if (user) each = money; else all = money;
    } else if (is_word(word, "system")) {
      if (ground) fatal_at(word->loc, "Write everything in one `system { }`.", "`system` is written twice");
      if (allow_end > allow + 1 && is_word(&tokens[allow + 1], "public")) fatal_at(tokens[allow + 1].loc, "Say who may use it, like: allow role(\"admin\")", "A helper that works with the computer cannot be for everybody");
      ground = parse_ai_system(word->loc);
    } else if (is_word(word, "knows") || is_word(word, "modes")) fatal_at(word->loc, "It comes in a later version. For now, write a `tool` that gives the AI what it needs.", "`%s` is not possible yet", word->text);
    else fatal_at(word->loc, "An `ai app` has: rules, use, model, limit and system.", "`%s` does not belong here", word->text);
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Write each of them on its own line.", "Expected a new line, but found %s", describe(peek()));
  }
  next();
  // api POST "/ai/tea-shop" (say: string max 4000 = "", ...) fails allow public { try await aiTalk(...) }
  static const struct { const char *name, *most; } inputs[] = {{"say", "4000"}, {"talk", "40"}, {"act", "1100"}};
  Token t[110];
  int n = 0;
#define ADD(kind, text) (t[n++] = talk_token(kind, text, loc))
#define SIGN(c) ADD((c)[0], c)
  ADD(T_NAME, "api"), ADD(T_NAME, "POST"), ADD(T_STRING, text_format("/ai/%s", slug)), SIGN("(");
  for (int i = 0; i < 3; i++) {
    if (i) SIGN(",");
    ADD(T_NAME, inputs[i].name), SIGN(":"), ADD(T_NAME, "string"), ADD(T_NAME, "max"), ADD(T_INT, inputs[i].most), SIGN("="), ADD(T_STRING, "");
  }
  SIGN(")"), ADD(T_NAME, "fails");
  if (allow_end == allow) ADD(T_NAME, "allow"), ADD(T_NAME, "public");
  for (int i = allow; i < allow_end && n < 60; i++) t[n++] = tokens[i];
  SIGN("{"), ADD(T_NAME, "try"), ADD(T_NAME, "await"), ADD(T_NAME, "aiTalk"), SIGN("(");
  ADD(T_STRING, slug), SIGN(","), ADD(T_STRING, name), SIGN(","), t[n++] = rules, SIGN(","), ADD(T_STRING, " "), SIGN(","), ADD(T_STRING, model), SIGN(",");
  ADD(T_INT, text_format("%lld", all ? all : 100000000000LL)), SIGN(","), ADD(T_INT, text_format("%lld", each ? each : 200000LL)), SIGN(",");
  ADD(T_NAME, "say"), SIGN(","), ADD(T_NAME, "talk"), SIGN(","), ADD(T_NAME, "act");
  if (ground) SIGN(","), ADD(T_NAME, "aiSystem"), SIGN("("), ADD(T_STRING, slug), SIGN(","), ADD(T_STRING, ground), SIGN(")");
  SIGN(")"), SIGN("}");
#undef SIGN
#undef ADD
  for (int i = 0; i < n; i++) if (t[i].kind == T_NAME && (is_word(&t[i], "try") || is_word(&t[i], "await"))) t[i].kind = T_KEYWORD;
  talk_insert(now, t, n);
  talk_import("aiTalk", "talk", loc);
  if (ground) talk_import("aiSystem", "system", loc);
  Group *around = group;
  group = NULL;
  Route *r = parse_route();
  group = around;
  r->limit = 60, r->limit_seconds = 60;
  const Node *call = r->fn->body->items[0];
  while (call->kind != N_CALL) call = call->a;
  LIST_ADD(program->ai_apps, program->ai_app_count, program->ai_app_cap, ((struct AiApp){.name = name, .slug = slug, .use = use.data, .loc = title->loc, .route = r, .has_allow = allow_end > allow, .has_system = ground != NULL, .tools = call->args[3].value}));
  uses_ai = true;
  if (talk_app) uses_ask = true;
  return r;
}

// After all files are read: the tools of each `ai app`, and who may talk with it
static void talk_finish(void) {
  Buf all = {0};
  for (int i = 0; i < program->route_count; i++) if (program->routes[i]->tool) buf_format(&all, "%s%s", all.len ? " " : "", program->routes[i]->tool);
  for (int i = 0; i < program->ai_app_count; i++) {
    struct AiApp *app = &program->ai_apps[i];
    if (!app->use && all.len && program->ai_app_count > 1) fatal_at(app->loc, text_format("Add a line with those that it may use, like: use %.*s. Or write: use nothing", (int)strcspn(all.data, " "), all.data), "Say which tools `%s` may use, because this program has more than one `ai app`", app->name);
    if (app->use && !strcmp(app->use, "nothing") && !strstr(text_format(" %s ", all.data ? all.data : ""), " nothing ")) app->use = "";
    for (const char *c = app->use; c && *c;) {
      const char *name = text_copy(c, strcspn(c, " "));
      if (!strstr(text_format(" %s ", all.data ? all.data : ""), text_format(" %s ", name))) fatal_at(app->loc, text_format("Write it like: tool %s \"Says what it does\" () allow public { }", name), "There is no tool or action `%s`", name);
      c += strlen(name);
      c += *c == ' ';
    }
    app->tools->items[0]->name = app->use ? app->use : all.data ? all.data : "";
    for (int k = 0; app->has_system && k < program->route_count; k++) {
      static const char *const own[] = {"find_files", "read_files", "change_files", "undo_changes", "run_program", "computer_facts"};
      const Route *r = program->routes[k];
      if (!r->tool || !strstr(text_format(" %s ", app->tools->items[0]->name), text_format(" %s ", r->tool))) continue;
      if (r->is_action && !r->asks) fatal_at(r->loc, text_format("Remove `without asking` here, or leave `%s` out of `use` in `%s`.", r->tool, app->name), "`%s` works with the computer, so it cannot have an action that does not ask", app->name);
      for (size_t m = 0; m < sizeof own / sizeof *own; m++) if (!strcmp(r->tool, own[m])) fatal_at(r->loc, "Give it another name.", "`%s` is the name of a tool that `system` has itself", r->tool);
    }
    if (app->has_allow) continue;
    // Without its own `allow`, it is for the people who can open the page with its chat
    const ChatPlace *first = NULL;
    for (int k = 0; k < chat_count; k++) {
      const ChatPlace *c = &chats[k];
      if (strcmp(c->name, app->name)) continue;
      if (!c->allow || (first && (c->allow != first->allow || (c->role && strcmp(c->role, first->role))))) fatal_at(app->loc, text_format("Write it like: ai app \"%s\" allow user { }", app->name), "Say who may talk with `%s`, with `allow`", app->name);
      first = c;
    }
    Fn *fn = app->route->fn;
    app->route->only_talk = !first;
    if (first && first->allow == 1 && app->has_system) fatal_at(app->loc, text_format("Write it like: ai app \"%s\" allow role(\"admin\") { }", app->name), "`%s` works with the computer, but everybody can open the page with its chat", app->name);
    if (first && first->allow > 1) fn->needs_user = true, fn->role = first->role;
  }
  for (int k = 0; k < chat_count; k++) {
    bool found = false;
    for (int i = 0; i < program->ai_app_count; i++) found |= !strcmp(program->ai_apps[i].name, chats[k].name);
    if (!found) fatal_at(chats[k].loc, text_format("Add to the main file: ai app \"%s\" { rules \"You help with ...\" }", chats[k].name), "There is no `ai app \"%s\"`", chats[k].name);
  }
}
