// Finds what editors ask for: the meaning of a word, where it was made, and what can be written.
#include "editor.h"
#include "library.h"
#include <string.h>

void buf_json(Buf *b, const char *s, size_t len) {
  buf_text(b, "\"");
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    size_t more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9, k = 1;
    while (k <= more && i + k < len && ((unsigned char)s[i + k] & 0xC0) == 0x80) k++;
    if (c < 32 || c == 127) buf_format(b, "\\u%04x", c);
    else if (c == '"' || c == '\\') buf_format(b, "\\%c", c);
    else if (k <= more) buf_text(b, "\\ufffd"); // not UTF-8
    else buf_add(b, s + i, more + 1), i += more;
  }
  buf_text(b, "\"");
}

static bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// Calls that belong to the language: what is before the point, the name, and how to write it.
static const char *const parts[][3] = {
  {"db", "connect", "db.connect(\"mysql\", host: env(\"DB_HOST\"), user: env(\"DB_USER\"), password: env(\"DB_PASSWORD\"), name: env(\"DB_NAME\"))"},
  {"db", "all", "try await db.all<Note>((note) => note.text == word, sort: \"-id\", take: 20)"}, {"db", "one", "try await db.one<Note>(id)"},
  {"db", "exists", "try await db.exists<User>((user) => user.email == email)"}, {"db", "average", "try await db.average<Order>(\"price\")"}, {"db", "min", "try await db.min<Order>(\"price\")"}, {"db", "max", "try await db.max<Order>(\"price\")"},
  {"db", "run", "try await db.run(sql\"...\")"}, {"db", "save", "try await db.save<Product>(by: \"code\", code: \"A1\", price: 5)"}, {"db", "add", "try await db.add<Product>(id, stock: -1)"}, {"db", "insertAll", "try await db.insertAll(products)"}, {"db", "insert", "try await db.insert<Note>(text: \"...\")"},
  {"db", "update", "try await db.update<Note>(id, text: \"...\")"}, {"db", "delete", "try await db.delete<Note>(id)"}, {"db", "restore", "try await db.restore<Note>(id)"}, {"db", "trash", "try await db.trash<Note>()"}, {"db", "deleteForever", "try await db.deleteForever<Note>(id)"}, {"db", "history", "try await db.history<Note>(id)"}, {"db", "count", "try await db.count<Note>()"}, {"db", "sum", "try await db.sum<Order>(\"price\")"},
  {"db", "transaction", "try await db.transaction { ... }"}, {"db", "backup", "try await db.backup(\"backups/monday.db\")"}, {"db", "version", "try await db.version()"}, {"db", "status", "await db.status()"},
  {"file", "read", "try await file.read(path)"}, {"file", "write", "try await file.write(path, text)"},
  {"sound", "play", "sound.play(\"done.mp3\")"}, {"sound", "stop", "sound.stop()"},
  {"window", "width", "window.width: how wide the window is, on a website"}, {"window", "height", "window.height"}, {"window", "isDark", "window.isDark: the visitor sees dark colors"}, {"window", "language", "window.language, such as \"ur-PK\""}, {"window", "isOnline", "window.isOnline: the internet is there"}, {"window", "isActive", "window.isActive: the page is in front"},
  {"phone", "buzz", "phone.buzz()"}, {"phone", "backup", "await phone.backup()"}, {"phone", "restore", "await phone.restore()"}, {"phone", "listen", "await phone.listen()"}, {"phone", "stayOn", "phone.stayOn(true)"}, {"phone", "turned", "phone.turned(true)"}, {"phone", "light", "phone.light(80)"}, {"phone", "savingPower", "if await phone.savingPower() { }"}, {"phone", "canNotify", "if await phone.canNotify() { }"}, {"phone", "place", "let place = await phone.place()"}, {"phone", "unlock", "if await phone.unlock(\"Open your notes\") { }"},
  {"markdown", "read", "try await markdown.read(\"posts/first.md\")"}, {"markdown", "all", "try await markdown.all(\"posts\")"}, {"markdown", "toHtml", "markdown.toHtml(text)"},
  {"ai", "computers", "ai.computers(\"Office\")"}, {"ai", "servers", "ai.servers()"}, {"ai", "computer", "ai.computer(\"Shop PC\", server: \"https://office.example.com\", files: [folder(\"C:/export\")])"}, {"ai", "log", "ai.log(to: \"https://logs.example.com/in\", key: env(\"LOG_KEY\"), keep: \"2 years\")"}, {"ai", "stop", "try await ai.stop(\"We look at a mistake\")"}, {"ai", "go", "try await ai.go()"}, {"ai", "stopped", "try await ai.stopped()"}, {"ai", "config", "ai.config(rules: \"You help customers.\", voice: { language: \"ur\", speed: 1.1, style: \"calm\", speak: true })"}, {"ai", "team", "ai.team(\"Shop team\", goal: \"Plan the week\", members: [\"Seller\", \"Buyer\"], steps: 10, limit: \"2 dollars per day\", allow: role(\"admin\"))"}, {"ai", "start", "ai.config(model: claude(\"claude-opus-5-6\"), rules: \"You help customers of a tea shop.\", limit: \"2 dollars per day\")"}, {"ai", "models", "ai.models(smart: claude(\"claude-opus-5-6\"), quick: claude(\"claude-haiku-5-5\"), backup: openai(\"gpt-5\", price: \"1.25 in, 10 out\"))"}, {"ai", "chat", "page \"/\" () allow public { ai.chat() }"},
  {"ai", "write", "let text = try await ai.write(\"Thank {name} for the order\", most: 50 words)"}, {"ai", "read", "let bill = try await ai.read<Bill>(photo)"}, {"ai", "choose", "let mood = try await ai.choose<Mood>(message)"}, {"ai", "practice", "ai.practice(\"thank\", \"Thank you!\")"},
  {"video", "read", "let film = try await video.read(\"film.mp4\")"}, {"video", "convert", "try await video.convert(\"film.mov\", to: \"film.mp4\", height: 720)"}, {"video", "picture", "let picture = try await video.picture(\"film.mp4\", second: 3.0)"}, {"video", "sound", "try await video.sound(\"film.mp4\", to: \"song.mp3\")"},
  {"file", "append", "try await file.append(path, text)"}, {"file", "exists", "await file.exists(path)"},
  {"file", "list", "try await file.list(path)"}, {"file", "remove", "try await file.remove(path)"},
  {"file", "makeFolder", "try await file.makeFolder(path)"}, {"file", "readBytes", "try await file.readBytes(path)"}, {"file", "writeBytes", "try await file.writeBytes(path, bytes)"}, {"json", "text", "json.text(value)"},
  {"json", "parse", "try json.parse<Settings>(text)"}, {"int", "parse", "try int.parse(text)"},
  {"float", "parse", "try float.parse(text)"}, {"decimal", "parse", "try decimal.parse(text)"},
  {"auth", "hash", "try await auth.hash(password)"}, {"auth", "check", "try await auth.check(password, user?.passwordHash, login: email)"},
  {"auth", "signIn", "try await auth.signIn(user, goTo: \"/\")"}, {"auth", "signOut", "try await auth.signOut()"},
  {"auth", "user", "try await auth.user()"}, {"auth", "resetCode", "try await auth.resetCode(user)"},
  {"auth", "userOfCode", "try await auth.userOfCode(code)"},
  {"auth", "companies", "try await auth.companies()"}, {"auth", "member", "try await auth.member()"}, {"auth", "switchCompany", "try await auth.switchCompany(id)"},
  {"auth", "invite", "let code = try await auth.invite(email, role: \"user\")"}, {"auth", "join", "try await auth.join(code)"}, {"auth", "companyOfAddress", "let company = try await auth.companyOfAddress()"},
  {"auth", "newCode", "auth.newCode()"}, {"auth", "codeImage", "raw(auth.codeImage(user.codeSecret, name: user.email))"}, {"auth", "checkCode", "try await auth.checkCode(code, user.codeSecret, login: user.email)"},
  {"http", "get", "try await http.get(url, query: {\"name\": value}, timeoutMs: 5000)"}, {"http", "post", "try await http.post(url, value)"},
  {"http", "put", "try await http.put(url, value)"}, {"http", "patch", "try await http.patch(url, value)"}, {"http", "delete", "try await http.delete(url)"},
  {"json", "read", "try json.read(text)"}, {"program", "args", "program.args"}, {"program", "run", "let result = try await program.run(\"git\", [\"log\", \"-1\"])"},
  {"cache", "get", "try await cache.get(\"top\", minutes: 10, () => loadTop())"}, {"cache", "remove", "cache.remove(\"top\")"}, {"cache", "clear", "cache.clear()"},
  {"image", "read", "let picture = try await image.read(path)"}, {"image", "from", "let picture = try await image.from(photo.bytes)"},
  {"Picture", "fit", "picture.fit(800, 600)"}, {"Picture", "crop", "picture.crop(200, 200)"}, {"Picture", "save", "try await picture.save(\"public/photo.jpg\", quality: 80)"}, {"Picture", "toBytes", "try await picture.toBytes(\"jpg\")"},
  {"email", "send", "try await email.send(to: address, subject: \"Hello\", text: \"...\")"},
  {"Pdf", "heading", "doc.heading(\"Invoice 12\")"}, {"Pdf", "text", "doc.text(\"Hello\", size: 11, bold: true, align: \"right\")"}, {"Pdf", "table", "doc.table([\"Item\", \"Price\"], rows)"},
  {"Pdf", "line", "doc.line()"}, {"Pdf", "space", "doc.space(10)"}, {"Pdf", "newPage", "doc.newPage()"}, {"Pdf", "font", "try await doc.font(\"fonts/My.ttf\", bold: \"fonts/My-Bold.ttf\")"}, {"Pdf", "save", "try await doc.save(\"invoice.pdf\")"}, {"Pdf", "toBytes", "try doc.toBytes()"},
  {"excel", "read", "let products = try await excel.read<Product>(\"products.xlsx\", sheet: \"Prices\")"}, {"excel", "from", "let products = try await excel.from<Product>(upload.bytes)"},
  {"pdf", "read", "let pages = try await pdf.read(\"bill.pdf\")"}, {"pdf", "from", "let pages = try await pdf.from(upload.bytes)"}, {"pdf", "shrink", "try await pdf.shrink(\"scan.pdf\", to: \"small.pdf\")"},
  {"excel", "write", "try await excel.write(\"orders.xlsx\", orders)"}, {"excel", "toBytes", "let data = try excel.toBytes(orders)"},
  {"Json", "text", "data[\"name\"].text ?? \"none\""}, {"Json", "int", "data[\"age\"].int ?? 0"}, {"Json", "float", "data[\"size\"].float ?? 0.0"}, {"Json", "bool", "data[\"paid\"].bool ?? false"},
  {"Json", "decimal", "data[\"price\"].decimal ?? 0"}, {"Json", "list", "for item in data[\"items\"].list { }"}, {"Json", "keys", "data.keys"}, {"Json", "exists", "data[\"name\"].exists"}, {"Json", "isNull", "data[\"name\"].isNull"},
};

// ---------- Walking through a program ----------

static int wanted;         // the place that was asked for
static const char *marker; // the name that stands at the cursor, for suggestions
static About found;
static Node *marked;       // the part a.marker
static Var **scope, **seen;
static int scope_count, scope_cap, seen_count;
static bool has_scope;
static void (*every_use)(Loc at, Loc made); // not one place, but all: see editor_uses

static bool holds(Loc loc, int pos) { return loc.pos <= pos && pos <= loc.pos + loc.len; }

static void add_var(Var *var) {
  if (var) LIST_ADD(scope, scope_count, scope_cap, var);
}

// The deepest part around the cursor knows which names can be used there.
static void end_scope(Loc loc, int start) {
  if (!has_scope && holds(loc, wanted)) {
    has_scope = true;
    seen_count = scope_count;
    seen = mem(sizeof *seen * (size_t)(scope_count + 1));
    if (scope_count) memcpy(seen, scope, sizeof *seen * (size_t)scope_count);
  }
  scope_count = start;
}

static void found_at(Loc at, Loc made, const char *text) {
  if (every_use) { every_use(at, made); return; }
  if (holds(at, wanted) && !found.text) found = (About){.text = text, .at = at, .made = made};
}

static bool asked(Loc at) { return every_use ? at.len > 0 : holds(at, wanted) && !found.text; }

static const char *type_name(const Type *t) { return t ? t->name : "?"; }

static const char *about_fn(const Fn *fn);
static const char *about_var(const Var *v) {
  if (v->made && v->made->input_count && v->made->inputs[v->made->input_count - 1].is_rest) { // its type does not show the `...`
    Fn fn = *v->made;
    fn.name = v->name;
    return about_fn(&fn);
  }
  static const char *const words[] = {[VAR_LET] = "let ", [VAR_VAR] = "var ", [VAR_INPUT] = "", [VAR_LOOP] = "", [VAR_STATE] = "state ", [VAR_COMPUTED] = "computed "};
  return text_format("%s%s: %s", words[v->kind], v->name, type_name(v->type));
}

// The <T: Shape> of a function or class.
static void about_params(Buf *b, const Param *params, int count) {
  for (int i = 0; i < count; i++) buf_format(b, "%s%s%s%s", i ? ", " : "<", params[i].name, params[i].limit ? ": " : "", params[i].limit ? params[i].limit->name : "");
  if (count) buf_text(b, ">");
}

static const char *about_constant(const Constant *c, const Type *t) {
  if (c->value->kind == N_DATABASE) return text_format("let %s: Database", c->name);
  const Type *type = t ? t : c->type;
  bool is_short = c->value->loc.len <= 60 && !memchr(source.text + c->value->loc.pos, '\n', (size_t)c->value->loc.len);
  return text_format("const %s%s%s%s%.*s", c->name, type ? ": " : "", type ? type->name : "", is_short ? " = " : "", is_short ? c->value->loc.len : 0, source.text + c->value->loc.pos);
}

static const char *about_fn(const Fn *fn) {
  Buf b = {0};
  if (fn->library) buf_text(&b, "unsafe ");
  buf_format(&b, "%sfn %s%s%s", fn->is_async ? "async " : "", fn->class ? fn->class->name : "", fn->class ? "." : "", strcmp(fn->name, "-()") ? fn->name : "-");
  about_params(&b, fn->params, fn->param_count);
  if (fn->is_getter) return text_format("get %s: %s", b.data + 3, type_name(fn->result));
  buf_text(&b, "(");
  int first = fn->of_enum || fn->on; // `this`
  for (int i = first; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    if (in->is_look) continue; // `style` and `class` of a view
    buf_format(&b, "%s%s%s: ", i > first ? ", " : "", in->is_rest ? "..." : "", in->name);
    if (!in->choices) buf_text(&b, type_name(in->is_rest ? in->type->item : in->type));
    for (const char *c = in->choices ? in->choices : ""; *c; c = strchr(c, ';') + 1) buf_format(&b, "%s\"%.*s\"", c == in->choices ? "" : " | ", (int)strcspn(c, ";"), c);
    if (in->fallback) buf_text(&b, " = ...");
  }
  buf_text(&b, ")");
  if (fn->result && fn->result->kind != TY_NOTHING) buf_format(&b, ": %s", fn->result->name);
  if (fn->fails) buf_text(&b, " fails");
  return b.data;
}

static const char *about_view(const Fn *fn) { return text_format("view %s", about_fn(fn) + 3); }

static const char *about_class(const Class *c) {
  Buf b = {0};
  buf_format(&b, "%s %s", c->is_interface ? "interface" : c->is_error ? "error" : "class", c->name);
  about_params(&b, c->params, c->param_count);
  if (c->parent && !c->is_error) buf_format(&b, " extends %s", c->parent->name);
  buf_text(&b, " {\n");
  for (int i = 0; i < c->field_count && i < 40; i++)
    buf_format(&b, "  %s%s%s: %s\n", c->fields[i]->is_private ? "private " : c->fields[i]->is_secret ? "secret " : "", c->fields[i]->is_var ? "var " : "", c->fields[i]->name, type_name(c->fields[i]->type));
  for (int i = 0; i < c->method_count && i < 40; i++) buf_format(&b, "  fn %s(...)\n", strcmp(c->methods[i]->name, "-()") ? c->methods[i]->name : "-");
  buf_text(&b, "}");
  return b.data;
}

static const char *about_enum(const Enum *e) {
  Buf b = {0};
  buf_format(&b, "enum %s {\n", e->name);
  for (int i = 0; i < e->choice_count && i < 60; i++) buf_format(&b, "  %s\n", e->choices[i].name);
  buf_text(&b, "}");
  return b.data;
}

static const char *about_field(const Field *f) {
  return text_format("%s%s%s.%s: %s", f->is_secret ? "secret " : "", f->is_var ? "var " : "", f->class ? f->class->name : "", f->name, type_name(f->type));
}

static Field *field_of(const Class *c, const char *name) {
  for (int i = 0; c && i < c->field_count; i++)
    if (!strcmp(c->fields[i]->name, name)) return c->fields[i];
  return NULL;
}

static void walk_fn(Fn *fn);
bool server_name(int i, const char **group, const char **name, const char **usage); // see server_check.h
bool room_name(int i, const char **name, const char **usage); // see check_rooms.h

static void walk(Node *n) {
  if (!n) return;
  int start = scope_count;
  Loc name = {n->loc.pos, n->name ? (int)strlen(n->name) : 0};
  Loc member = n->loc2.len ? n->loc2 : (Loc){0, -1};
  if (n->constant) { // the parts of its value are in another place
    if (asked(n->loc)) found_at(n->loc, n->constant->loc, about_constant(n->constant, n->type));
    return;
  }
  switch (n->kind) {
    case N_TEXT: case N_TEMP: return;
    case N_NAME:
      if (n->var && asked(n->loc)) {
        Type *made = n->var->type;
        if (n->type && n->type != made && is_union(made && made->kind == TY_OPTIONAL ? made->item : made)) made = n->type; // what it is here
        Var shown = *n->var;
        shown.type = made;
        found_at(n->loc, n->var->loc, about_var(&shown));
      }
      break;
    case N_FN_VALUE:
      if (n->fn && asked(n->loc)) found_at(n->loc, n->fn->loc, about_fn(n->fn));
      break;
    case N_CALL:
      if (n->fn && (n->fn->owner || n->fn->of_enum || n->fn->on)) {
        if (asked(member)) found_at(member, n->fn->loc, about_fn(n->fn));
      } else if (n->fn && asked(name)) found_at(name, n->fn->loc, about_fn(n->fn));
      break;
    case N_NEW:
      if (n->class && asked(name)) found_at(name, n->class->loc, about_class(n->class));
      break;
    case N_CHOICE:
      if (n->type && n->type->choices && asked(member)) found_at(member, n->fn ? n->fn->loc : (Loc){0}, text_format("%s.%s", n->type->choices->name, n->name));
      break;
    case N_LIBRARY:
      if (asked(member)) found_at(member, (Loc){0}, text_format("%s\ngives %s", library_usage(n->lib), type_name(n->type)));
      break;
    case N_FIELD: case N_METHOD:
      if (marker && n->name && !strcmp(n->name, marker)) marked = n;
      if (n->fn && asked(member)) found_at(member, n->fn->loc, about_fn(n->fn));
      else if (n->a && n->a->type && asked(member)) {
        Field *f = n->a->type->kind == TY_CLASS ? field_of(n->a->type->class, n->name) : NULL;
        const char *built, *usage;
        if (f) found_at(member, f->loc, about_field(f));
        for (int i = 0; !found.text && builtin_name(n->a->type->kind, i, &built, &usage); i++)
          if (!strcmp(built, n->name)) found_at(member, (Loc){0}, text_format("%s\ngives %s", usage, type_name(n->type)));
      }
      break;
    case N_DB: case N_FILE: case N_JSON: case N_AUTH: case N_HTTP: case N_MORE: {
      const char *group = n->kind == N_MORE ? (n->op == MORE_JSON_READ ? "json" : n->op < MORE_ARGS ? "Json" : n->op == MORE_VISIT ? "" : n->op <= MORE_RUN ? "program" : n->op >= MORE_PARALLEL && n->op <= MORE_SHARED_CHANGE ? "parallel" : n->op >= MORE_EXCEL_READ ? "excel" : n->op >= MORE_PDF_NEW ? "Pdf" : n->op >= MORE_IMAGE_FIT ? "Picture" : n->op >= MORE_IMAGE_READ ? "image" : n->op == MORE_EMAIL ? "email" : n->op == MORE_IN_LANGUAGE ? "" : "cache") : n->kind == N_DB ? "db" : n->kind == N_FILE ? "file" : n->kind == N_JSON ? "json" : n->kind == N_HTTP ? "http" : "auth";
      for (size_t i = 0; asked(member) && n->name && i < sizeof parts / sizeof *parts; i++)
        if (!strcmp(parts[i][0], group) && !strcmp(parts[i][1], n->name)) found_at(member, (Loc){0}, text_format("%s\ngives %s", parts[i][2], type_name(n->type)));
      break;
    }
    case N_FOR:
      walk(n->a);
      walk(n->b);
      if (n->op == FOR_RANGE) walk(n->by);
      if (n->var && asked(n->loc)) found_at(n->loc, n->var->loc, about_var(n->var));
      if (n->var2 && asked(n->loc2)) found_at(n->loc2, n->var2->loc, about_var(n->var2));
      add_var(n->var);
      add_var(n->var2);
      walk(n->c);
      if (n->c) end_scope(n->c->loc, start);
      return;
    case N_CATCH:
      walk(n->a);
      if (n->flag && n->var && asked(n->loc2)) found_at(n->loc2, n->var->loc, about_var(n->var));
      if (n->flag) add_var(n->var);
      walk(n->b);
      if (n->b) end_scope(n->b->loc, start);
      return;
    case N_TRY_BLOCK:
      walk(n->b);
      if (n->var && asked(n->loc2)) found_at(n->loc2, n->var->loc, about_var(n->var));
      add_var(n->var);
      walk(n->c);
      if (n->c) end_scope(n->c->loc, start);
      return;
    case N_SAFE:
      walk(n->a);
      walk(n->b);
      return;
    case N_SQL:
      if (!n->var) break;
      add_var(n->var); // the row of a condition
      walk(n->by);
      end_scope(n->loc, start);
      return;
    case N_LAMBDA: case N_LOCAL_FN:
      if (n->fn) walk_fn(n->fn);
      return;
    default: break;
  }
  walk(n->a);
  if (n->kind == N_LET && n->var) {
    if (asked(n->loc)) found_at(n->loc, n->var->loc, about_var(n->var));
    add_var(n->var); // stays until the block ends
  }
  walk(n->b);
  if (n->kind != N_SET) walk(n->c);
  for (int i = 0; i < n->item_count; i++) walk(n->items[i]);
  if (n->kind == N_LET_GROUP)
    for (int i = 0; i < n->item_count; i++) {
      Var *var = n->items[i]->var;
      if (var && asked(n->items[i]->loc)) found_at(n->items[i]->loc, var->loc, about_var(var));
      add_var(var);
    }
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    Loc at = {arg->loc.pos, arg->name ? (int)strlen(arg->name) : 0};
    const Fn *fn = n->kind == N_NEW && n->class ? &n->class->make : n->fn;
    if (arg->name && fn && arg->input >= 0 && arg->input < fn->input_count && asked(at))
      found_at(at, fn->inputs[arg->input].loc, text_format("%s: %s", arg->name, type_name(fn->inputs[arg->input].type)));
    walk(arg->value);
  }
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    int before = scope_count;
    for (int k = 0; arm->vars && k < arm->name_count; k++) {
      if (arm->vars[k] && asked(arm->name_locs[k])) found_at(arm->name_locs[k], arm->vars[k]->loc, about_var(arm->vars[k]));
      add_var(arm->vars[k]);
    }
    walk(arm->guard);
    for (int k = 0; k < arm->value_count; k++) walk(arm->values[k]);
    walk(arm->body);
    if (arm->body) end_scope(arm->body->loc, before);
  }
  if (n->kind == N_BLOCK) end_scope(n->loc, start);
}

static void walk_fn(Fn *fn) {
  int start = scope_count;
  if (fn->is_loose) { // the whole file, also after its last line
    walk(fn->body);
    for (int i = 0; fn->body && i < fn->body->item_count; i++) {
      const Node *line = fn->body->items[i];
      if (line->kind == N_LET) add_var(line->var);
      for (int k = 0; line->kind == N_LET_GROUP && k < line->item_count; k++) add_var(line->items[k]->var);
    }
    end_scope((Loc){files[0].start, files[0].end - files[0].start}, start);
    return;
  }
  add_var(fn->this_var);
  add_var(fn->user_var); // `allow user`
  for (int i = 0; i < fn->input_count; i++) {
    Input *in = &fn->inputs[i];
    if (in->loc.pos != fn->loc.pos && asked(in->loc)) found_at(in->loc, in->loc, text_format("%s: %s", in->name, type_name(in->type))); // `this` has the place of the function
    if (!in->is_look) add_var(in->var);
  }
  if (!fn->is_short && !fn->is_test && !fn->is_page && !fn->is_api && asked(fn->loc)) found_at(fn->loc, fn->loc, about_fn(fn));
  walk(fn->body);
  if (fn->body) end_scope(fn->body->loc, start);
  scope_count = start;
}

static void walk_all(Program *p, int pos) {
  wanted = pos;
  found = (About){0};
  marked = NULL;
  scope = seen = NULL;
  scope_count = scope_cap = seen_count = 0;
  has_scope = false;
  for (int i = 0; i < p->default_count; i++) walk(p->defaults[i]->value);
  for (int i = 0; i < p->class_count; i++) {
    Class *c = p->classes[i];
    for (int k = 0; k < c->field_count; k++)
      if (asked(c->fields[k]->loc)) found_at(c->fields[k]->loc, c->fields[k]->loc, about_field(c->fields[k]));
    for (int k = 0; k < c->method_count; k++) walk_fn(c->methods[k]);
  }
  Fn *loose = NULL;
  for (int i = 0; i < p->fn_count; i++)
    if (p->fns[i]->is_loose) loose = p->fns[i]; else walk_fn(p->fns[i]);
  for (int i = 0; i < p->view_count; i++) walk_fn(p->views[i]);
  for (int i = 0; i < p->route_count; i++) {
    walk_fn(p->routes[i]->fn);
    if (p->routes[i]->open) walk_fn(p->routes[i]->open);
    if (p->routes[i]->close) walk_fn(p->routes[i]->close);
  }
  for (int i = 0; i < p->step_count; i++) walk_fn(p->steps[i]->fn);
  for (int i = 0; i < p->timed_count; i++) walk_fn(p->timed[i]);
  for (int i = 0; i < p->phone_job_count; i++) walk_fn(p->phone_jobs[i]);
  for (int i = 0; i < p->test_count; i++) walk_fn(p->tests[i]);
  if (loose) walk_fn(loose);
}

void editor_uses(Program *p, void (*use)(Loc at, Loc made)) {
  every_use = use;
  walk_all(p, -1);
  every_use = NULL;
}

// ---------- The word under the mouse ----------

// Which file has this name, when it is used in the main file? `name` becomes the name that it has there.
static int file_with(const Program *p, const char **name) {
  for (int i = 0; i < p->import_count; i++)
    if (p->imports[i].file == 0 && !strcmp(p->imports[i].name, *name)) return *name = p->imports[i].own, p->imports[i].from;
  return 0;
}

static About about_name(Program *p, const char *name, int file) {
  for (int i = 0; i < p->constant_count; i++)
    if (file_of(p->constants[i]->loc.pos) == file && !strcmp(p->constants[i]->name, name)) return (About){.text = about_constant(p->constants[i], NULL), .made = p->constants[i]->loc};
  for (int i = 0; i < p->generic_class_count; i++)
    if (file_of(p->generic_classes[i]->loc.pos) == file && !strcmp(p->generic_classes[i]->name, name)) return (About){.text = about_class(p->generic_classes[i]), .made = p->generic_classes[i]->loc};
  for (int i = 0; i < p->generic_fn_count; i++)
    if (file_of(p->generic_fns[i]->loc.pos) == file && !strcmp(p->generic_fns[i]->name, name)) return (About){.text = about_fn(p->generic_fns[i]), .made = p->generic_fns[i]->loc};
  for (int i = 0; i < p->class_count; i++)
    if (file_of(p->classes[i]->loc.pos) == file && !strcmp(p->classes[i]->name, name)) return (About){.text = about_class(p->classes[i]), .made = p->classes[i]->loc};
  for (int i = 0; i < p->enum_count; i++)
    if (file_of(p->enums[i]->loc.pos) == file && !strcmp(p->enums[i]->name, name)) return (About){.text = about_enum(p->enums[i]), .made = p->enums[i]->loc};
  for (int i = 0; i < p->table_count; i++)
    if (file_of(p->tables[i]->loc.pos) == file && !strcmp(p->tables[i]->name, name)) return (About){.text = text_format("table %s of %s", name, p->tables[i]->class_name.name), .made = p->tables[i]->loc};
  for (int i = 0; i < p->fn_count; i++)
    if (!p->fns[i]->is_loose && file_of(p->fns[i]->loc.pos) == file && !strcmp(p->fns[i]->name, name)) return (About){.text = about_fn(p->fns[i]), .made = p->fns[i]->loc};
  for (int i = 0; i < p->view_count; i++)
    if (file_of(p->views[i]->loc.pos) == file && !strcmp(p->views[i]->name, name)) return (About){.text = about_view(p->views[i]), .made = p->views[i]->loc};
  for (int i = 0; i < p->own_fn_count; i++) // import { shout }
    if (file_of(p->own_fns[i]->loc.pos) == file && !strcmp(strrchr(p->own_fns[i]->name, '.') + 1, name)) return (About){.text = about_fn(p->own_fns[i]), .made = p->own_fns[i]->loc};
  for (int i = 0; i < p->group_count; i++) {
    const Group *g = p->groups[i];
    if (g->file == file && !strcmp(g->name, name)) return (About){.text = text_format("group %s%s%s%s", name, g->has_path ? " \"" : "", g->path, g->has_path ? "\"" : ""), .made = g->name_loc};
  }
  const char *built, *usage;
  for (int i = 0; builtin_name(TY_NOTHING, i, &built, &usage); i++)
    if (!strcmp(built, name)) return (About){.text = usage};
  const char *group;
  for (int i = 0; server_name(i, &group, &built, &usage); i++)
    if (!strcmp(group ? group : built, name)) return (About){.text = usage};
  for (int i = 0; room_name(i, &built, &usage); i++) if (!strcmp(built, name)) return (About){.text = usage};
  for (const ScreenPart *part = screen_parts; part->name; part++)
    if (!strcmp(part->name, name) && find_screen_part(name) >= 0) return (About){.text = part->usage};
  if (browser_word_name(name)) return (About){.text = browser_word_name(name)};
  if (!strcmp(name, "toast")) return (About){.text = "toast(\"Saved\"), in an event: a short message"};
  return (About){0};
}

// The lines with // just above the place where something is made.
static const char *notes_above(int pos) {
  const SourceFile *f = &files[file_of(pos)];
  int line = line_of(pos) - 1, first = line;
  Buf b = {0};
  while (first > 0 && line - first < 20) {
    int i = f->lines[first - 1];
    while (source.text[i] == ' ' || source.text[i] == '\t') i++;
    if (source.text[i] != '/' || source.text[i + 1] != '/') break;
    first--;
  }
  for (; first < line; first++) {
    int i = f->lines[first], end = f->lines[first + 1] - 1;
    while (source.text[i] != '/') i++;
    for (i += 2; source.text[i] == ' '; i++) {}
    while (end > i && source.text[end - 1] == '\r') end--;
    if (end > i) buf_add(&b, source.text + i, (size_t)(end - i));
    buf_text(&b, "\n");
  }
  return b.data;
}

About editor_about(int pos) {
  Program *p = program_at(pos);
  if (!p || pos < files[0].start || pos > files[0].end) return (About){0};
  marker = NULL;
  int start = pos, end = pos;
  while (start > files[0].start && is_letter(source.text[start - 1])) start--;
  while (end < files[0].end && is_letter(source.text[end])) end++;
  if (start == end) return (About){0};
  walk_all(p, pos);
  if (!found.text && end - start < 200) {
    int before = start;
    while (before > files[0].start && (source.text[before - 1] == ' ' || source.text[before - 1] == '\t')) before--;
    if (before == files[0].start || source.text[before - 1] != '.') {
      const char *name = text_copy(source.text + start, (size_t)(end - start));
      int file = file_with(p, &name);
      for (int i = 0; i < p->import_count; i++) // the `total` of: import { total as shopTotal }
        if (p->imports[i].file == 0 && p->imports[i].loc.pos == start) name = p->imports[i].own, file = p->imports[i].from;
      found = about_name(p, name, file);
    }
    found.at = (Loc){start, end - start};
  }
  if (found.text && found.made.len) found.notes = notes_above(found.made.pos);
  return found;
}

// ---------- Suggestions ----------

#define MARKER "asaanCursorIsHere"
enum { METHOD = 2, FUNCTION = 3, FIELD = 5, VARIABLE = 6, CLASS = 7, INTERFACE = 8, ENUM = 13, KEYWORD = 14, CHOICE = 20, TYPE = 25 };

static Suggestion *list;
static int list_count, list_cap;

static void suggest(const char *name, const char *detail, int kind) {
  if (list_count >= 1000 || !strcmp(name, MARKER) || !strncmp(name, "_taken", 6)) return;
  for (int i = 0; i < list_count; i++)
    if (!strcmp(list[i].name, name)) return;
  LIST_ADD(list, list_count, list_cap, ((Suggestion){name, detail, kind}));
}

static void suggest_members(Program *p, Node *n) {
  const char *name, *usage;
  if (model_call_word(n->a, 0)) {
    for (int i = 0; (name = model_call_word(n->a, i)); i++) suggest(name, text_format("try await %s.%s.%s(...)", n->a->a->name && n->a->a->kind == N_NAME ? n->a->a->name : "row", n->a->name, name), METHOD);
    return;
  }
  const Type *t = n->a ? n->a->type : NULL;
  if (t && t->kind == TY_OPTIONAL) t = t->item;
  if (t && t->kind != TY_ERROR) {
    if (t->kind == TY_CLASS) {
      bool own = n->a->kind == N_NAME && !strcmp(n->a->name, "this");
      for (size_t i = 0; (t->class == &json_class || t->class == &picture_class) && i < sizeof parts / sizeof *parts; i++)
        if (!strcmp(parts[i][0], t->class->name)) suggest(parts[i][1], parts[i][2], FIELD);
      for (size_t i = 0; t->class == &database_class && i < sizeof parts / sizeof *parts; i++)
        if (!strcmp(parts[i][0], "db") && strcmp(parts[i][1], "connect")) suggest(parts[i][1], parts[i][2], METHOD);
      if (t->class == &database_class) suggest("kind", "db.kind()", METHOD);
      for (size_t i = 0; t->class == &pdf_class && i < sizeof parts / sizeof *parts; i++)
        if (!strcmp(parts[i][0], "Pdf")) suggest(parts[i][1], parts[i][2], METHOD);
      for (int i = 0; i < t->class->field_count; i++)
        if (own || !t->class->fields[i]->is_private || t->class == &upload_class) suggest(t->class->fields[i]->name, type_name(t->class->fields[i]->type), FIELD);
      for (int i = 0; model_word(t->class, i, &name, &usage); i++) suggest(name, usage, METHOD);
      for (const Class *c = t->class; c; c = c->parent)
        for (int i = 0; i < c->method_count; i++)
          if (!is_sign(c->methods[i]->name) && (own || !c->methods[i]->is_private)) suggest(c->methods[i]->name, about_fn(c->methods[i]), c->methods[i]->is_getter ? FIELD : METHOD);
    }
    for (int i = 0; t->kind == TY_ENUM && i < t->choices->fn_count; i++) suggest(strrchr(t->choices->fns[i]->name, '.') + 1, about_fn(t->choices->fns[i]), METHOD);
    for (int i = 0; i < p->own_fn_count; i++) {
      const Fn *fn = p->own_fns[i];
      const char *short_name = strrchr(fn->name, '.') + 1;
      bool here = file_of(fn->loc.pos) == 0, fits = fits_type((Type *)t, fn->on);
      for (int k = 0; k < p->import_count && !here; k++) here = p->imports[k].file == 0 && p->imports[k].from == file_of(fn->loc.pos) && !strcmp(p->imports[k].name, short_name) && fn->is_exported;
      if (here && fits) suggest(short_name, about_fn(fn), METHOD);
    }
    for (int i = 0; t->kind != TY_NOTHING && builtin_name(t->kind, i, &name, &usage); i++) suggest(name, usage, strchr(usage, '(') ? METHOD : FIELD);
    return;
  }
  if (!n->a || n->a->kind != N_NAME) return;
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++)
    if (!strcmp(parts[i][0], n->a->name)) suggest(parts[i][1], parts[i][2], METHOD);
  for (int i = 0; !strcmp(n->a->name, "db") && model_word(NULL, i, &name, &usage); i++) suggest(name, usage, FIELD);
  const char *group;
  for (int i = 0; server_name(i, &group, &name, &usage); i++)
    if (group && !strcmp(group, n->a->name)) suggest(name, usage, METHOD);
  for (int i = 0; library_at(i); i++)
    if (!strcmp(library_at(i)->on, n->a->name) && (!library_on_value(library_at(i)) || !strcmp(n->a->name, "time"))) suggest(library_at(i)->name, text_format("%s%s", library_at(i)->flags & L_FAILS ? "try " : "", library_usage(library_at(i))), METHOD);
  if (!strcmp(n->a->name, "log")) {
    suggest("info", "log.info(\"Order saved\", order: 15)", METHOD);
    suggest("warn", "log.warn(\"Slow page\", milliseconds: 1500)", METHOD);
    suggest("error", "log.error(\"Mail was not sent\")", METHOD);
  }
  const char *own = n->a->name;
  int file = file_with(p, &own);
  for (int i = 0; i < p->enum_count; i++) {
    const Enum *e = p->enums[i];
    if (strcmp(e->name, own) || file_of(e->loc.pos) != file) continue;
    bool holds_data = false;
    for (int k = 0; k < e->choice_count; k++) suggest(e->choices[k].name, text_format("%s.%s", e->name, e->choices[k].name), CHOICE), holds_data |= e->choices[k].make.input_count;
    if (!holds_data) suggest("all", text_format("[%s]: a list of all choices", e->name), FIELD);
  }
  for (int i = 0; i < p->class_count; i++) {
    const Class *c = p->classes[i];
    if (strcmp(c->name, own) || file_of(c->loc.pos) != file) continue;
    for (int k = 0; k < c->static_count; k++) if (!c->statics[k]->is_private) suggest(strrchr(c->statics[k]->name, '.') + 1, about_fn(c->statics[k]), METHOD);
  }
}

// The name that this has in the main file, or NULL when it cannot be used there.
static const char *name_here(const Program *p, const char *own, Loc made) {
  int file = file_of(made.pos);
  for (int i = 0; file && i < p->import_count; i++)
    if (p->imports[i].file == 0 && p->imports[i].from == file && !strcmp(p->imports[i].own, own)) return p->imports[i].name;
  return file ? NULL : own;
}

static void suggest_names(Program *p) {
  static const char *const words[] = {"let", "var", "fn", "if", "else", "while", "do", "for", "foreach", "in", "break", "continue", "return", "true", "false", "null",
                                      "class", "interface", "enum", "match", "try", "catch", "fail", "fails", "async", "await", "import", "as", "export", "this", "const", "error", "is", "type", "with", "step", "yield", "each", "static fn", "get", "unsafe",
                                      "page", "static page", "page 404", "layout", "sitemap", "view", "window", "screen", "on phone", "state", "saved state", "page state", "address state", "computed", "load", "live", "watch", "server fn", "offline fn", "style", "theme", "api", "table", "test", "testData", "job", "event", "on", "webhook", "tool", "action", "ask", "without asking", "task", "step", "approve by role(\"boss\") above", "when row", "when file", "tell", "retry", "socket", "group", "before", "after", "every", "timer", "use browser library", "shortcut", "onMount", "onLeavePage", "onDestroy", "optimistic", "translate", "offline", "allow public", "allow user", "allow role(\"admin\")", "allow member", "allow member(\"admin\")", "allow token", "secret", "private", "owner", "company", "company limit", "member", "auto", "unique", "max", "references", "trash", "history", "limit", "from",
                                      "db", "auth", "file", "markdown", "video", "ai", "json", "http", "env", "cache", "email", "image", "program", "parallel", "request", "visitor", "server", "app"};
  static const char *const types[] = {"int", "float", "decimal", "bool", "string", "time", "bytes", "html", "Upload", "Set", "Bytes", "Database", "parts"};
  const char *as;
  if (p) {
    for (int i = seen_count - 1; i >= 0; i--)
      if (seen[i]->loc.pos < wanted) suggest(seen[i]->name, type_name(seen[i]->type), VARIABLE);
    for (int i = 0; i < p->fn_count; i++)
      if (!p->fns[i]->is_loose && !p->fns[i]->copy && !p->fns[i]->owner && !p->fns[i]->of_enum && !p->fns[i]->on && !strchr(p->fns[i]->name, '$') && (as = name_here(p, p->fns[i]->name, p->fns[i]->loc))) suggest(as, about_fn(p->fns[i]), FUNCTION);
    for (int i = 0; i < p->constant_count; i++)
      if ((as = name_here(p, p->constants[i]->name, p->constants[i]->loc))) suggest(as, about_constant(p->constants[i], NULL), VARIABLE);
    for (int i = 0; i < p->generic_fn_count; i++)
      if ((as = name_here(p, p->generic_fns[i]->name, p->generic_fns[i]->loc))) suggest(as, about_fn(p->generic_fns[i]), FUNCTION);
    for (int i = 0; i < p->generic_class_count; i++)
      if ((as = name_here(p, p->generic_classes[i]->name, p->generic_classes[i]->loc))) suggest(as, "class", CLASS);
    for (int i = 0; i < p->class_count; i++)
      if (!p->classes[i]->copy && (as = name_here(p, p->classes[i]->name, p->classes[i]->loc))) suggest(as, p->classes[i]->is_interface ? "interface" : p->classes[i]->is_error ? "error" : "class", p->classes[i]->is_interface ? INTERFACE : CLASS);
    for (int i = 0; i < p->enum_count; i++)
      if ((as = name_here(p, p->enums[i]->name, p->enums[i]->loc))) suggest(as, "enum", ENUM);
  }
  for (int i = 0; p && i < p->group_count; i++)
    if ((as = name_here(p, p->groups[i]->name, p->groups[i]->name_loc))) suggest(as, text_format("group \"%s\"", p->groups[i]->path), VARIABLE);
  for (int i = 0; p && i < p->view_count; i++)
    if ((as = name_here(p, p->views[i]->name, p->views[i]->loc))) suggest(as, about_view(p->views[i]), FUNCTION);
  for (int i = 0; event_name(i); i++) suggest(event_name(i), "an event of a part: () => { }", FUNCTION);
  const char *name, *usage;
  for (int i = 0; builtin_name(TY_NOTHING, i, &name, &usage); i++) suggest(name, usage, FUNCTION);
  const char *group;
  for (int i = 0; server_name(i, &group, &name, &usage); i++)
    if (!group) suggest(name, usage, FUNCTION);
  for (int i = 0; room_name(i, &name, &usage); i++) suggest(name, usage, FUNCTION);
  suggest("connect", "let chat = connect(\"/chat\", onMessage: (text) => all.add(text)), in a page", FUNCTION);
  for (const ScreenPart *part = screen_parts; part->name; part++)
    if (find_screen_part(part->name) >= 0) suggest(part->name, part->usage, FUNCTION);
  suggest("toast", "toast(\"Saved\"), in an event: a short message", FUNCTION);
  const char *word;
  for (int i = 0; browser_word_at(i, &word, &usage); i++) if (!strchr(word, '.')) suggest(word, usage, FUNCTION);
  suggest("visit", "try await visit(\"/shop\"), in a test", FUNCTION);
  suggest("inLanguage", "await inLanguage(user.id, t\"Welcome\"): the text in the language of this user. Or: inLanguage(\"ur\", t\"Welcome\")", FUNCTION);
  for (size_t i = 0; i < sizeof types / sizeof *types; i++) suggest(types[i], "type", TYPE);
  for (int i = 0; library_group(i); i++) suggest(library_group(i), "ready functions", VARIABLE);
  for (size_t i = 0; i < sizeof words / sizeof *words; i++) suggest(words[i], NULL, KEYWORD);
}

// While somebody types, the program is almost never complete. So the word at the cursor becomes
// a marker, and when that is not enough, the rest of its line is closed in a simple way.
static const char *repaired(const char *text, int len, int start, int end, int way, int *new_len) {
  Buf b = {0};
  if (start) buf_add(&b, text, (size_t)start);
  buf_text(&b, MARKER);
  int rest = end;
  if (way) {
    int first = start, depth = 0, lost = 0;
    char open[64];
    while (first > 0 && text[first - 1] != '\n') first--;
    for (int i = first; i < start; i++) {
      if (strchr("([", text[i]) && text[i] && depth < 64) open[depth++] = text[i];
      if ((text[i] == ')' || text[i] == ']') && depth) depth--;
    }
    while (rest < len && text[rest] != '\n') lost += (text[rest] == '{') - (text[rest] == '}'), rest++;
    while (depth) buf_text(&b, open[--depth] == '(' ? ")" : "]");
    if (way == 2) buf_text(&b, " { }");
    for (; lost > 0 && way == 1; lost--) buf_text(&b, " {");
    for (; lost < 0; lost++) buf_text(&b, " }");
  }
  buf_add(&b, text + rest, (size_t)(len - rest));
  *new_len = (int)b.len;
  return b.data;
}

// Is this place directly in `style name { }`, or in the { } of one of its moments and pieces?
static bool in_style(const char *text, int pos) {
  int depth = 0, i = pos - 1;
  while (i >= 0 && text[i] != '\n' && text[i] != '{' && text[i] != ':') i--;
  if (i < 0 || text[i] == ':') return false; // a value
  for (; i >= 0; i--) {
    if (text[i] == '}') depth++;
    if (text[i] != '{' || depth-- > 0) continue;
    depth = 0;
    int line = i;
    while (line > 0 && text[line - 1] != '\n') line--;
    if (!strncmp(text + line, "style ", 6) || !strncmp(text + line, "export style ", 13)) return true;
    if (text[line] != ' ' && text[line] != '\t') return false;
  }
  return false;
}

Suggestion *editor_suggest(const char *path, const char *text, int len, int pos, int *count) {
  int start = pos, end = pos, before, new_len;
  while (start > 0 && is_letter(text[start - 1])) start--;
  while (end < len && is_letter(text[end])) end++;
  for (before = start; before > 0 && (text[before - 1] == ' ' || text[before - 1] == '\t');) before--;
  bool member = before > 0 && text[before - 1] == '.' && (before < 2 || text[before - 2] != '.');
  list = NULL;
  list_count = list_cap = 0;
  const char *name, *usage;
  for (int i = 0; !member && in_style(text, start) && (name = style_name(i, &usage)); i++)
    if (strcmp(name, "fill")) suggest(name, usage, FIELD);
  if (list_count) return *count = list_count, list;
  Program *p = NULL;
  marker = MARKER;
  for (int way = 0; way < 3; way++) {
    const char *changed = repaired(text, len, start, end, way, &new_len);
    Buf none = {0};
    compile(path, changed, new_len, MODE_CHECK, &none);
    if (!last_program) continue;
    p = program_at(start);
    walk_all(p, start);
    if (!member) break;
    if (marked) suggest_members(p, marked);
    if (list_count) break;
  }
  if (!member) suggest_names(p);
  marker = NULL;
  *count = list_count;
  return list;
}

// A word of the language that can use something outside the program, such as file, db or email. See needed_tests.c
bool is_outside_word(const char *word) {
  const char *group, *name, *usage;
  if (is_library_group(word) || !strcmp(word, "env") || !strcmp(word, "user")) return true;
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) if (!strcmp(parts[i][0], word)) return true;
  for (int i = 0; server_name(i, &group, &name, &usage); i++) if (!strcmp(group ? group : name, word)) return true;
  for (int i = 0; room_name(i, &name, &usage); i++) if (!strcmp(name, word)) return true;
  return false;
}
