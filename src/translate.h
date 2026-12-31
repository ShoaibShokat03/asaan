// Part of check.c: translate "ur" { "Welcome" => "..." }, t"Welcome", and offline "/notes".

// A text with values is kept as one text, where {name} is \1name\2. So "Hello {name}" is found again.
#define MOST_IN_TEXT 26

static bool put_name(Buf *b, const Node *n) { // name, or user.name
  if (n->kind == N_FIELD && !n->flag && n->a) {
    if (!put_name(b, n->a)) return false;
    buf_text(b, ".");
  } else if (n->kind != N_NAME) return false;
  buf_text(b, n->name);
  return true;
}

// NULL when there is a mistake in it.
static const char *text_key(const Node *n) {
  Buf b = {0};
  int count = 0;
  for (int i = 0; i < n->item_count; i++) {
    const Node *item = n->items[i];
    if (item->kind == N_TEXT) {
      if (strpbrk(item->name, "\1\2")) {
        error_at(n->loc, "Remove it.", "This text has a letter that cannot be shown");
        return NULL;
      }
      buf_text(&b, item->name);
      continue;
    }
    buf_text(&b, "\1");
    if (!put_name(&b, item)) {
      error_at(item->loc, "Save it in a `let` first, and use that name in the text.", "Only a name can go inside { } of a text that is translated");
      return NULL;
    }
    buf_text(&b, "\2");
    if (++count > MOST_IN_TEXT) {
      error_at(item->loc, "Make two texts of it.", "A text that is translated can have at most %d values", MOST_IN_TEXT);
      return NULL;
    }
  }
  return b.len ? b.data : "";
}

static const char *shown_text(const char *key) { // for messages
  Buf b = {0};
  size_t len = strlen(key);
  for (size_t i = 0; i < len && i < 60; i++) buf_add(&b, key[i] == '\1' ? "{" : key[i] == '\2' ? "}" : key[i] == '\n' ? " " : key + i, 1);
  while (len > 60 && b.len && ((unsigned char)key[b.len] & 0xC0) == 0x80) b.len--; // not half a letter
  if (len > 60) b.data[b.len] = 0, buf_text(&b, "...");
  return b.len ? b.data : "";
}

// The place of this name between the values of the text, or -1.
static int place_in_text(const char *key, const char *name, size_t len) {
  int at = 0;
  for (const char *s = key; (s = strchr(s, '\1')); at++) {
    const char *end = strchr(++s, '\2');
    if ((size_t)(end - s) == len && !memcmp(s, name, len)) return at;
  }
  return -1;
}

// `same`: every name of `a` is also in `b`.
static bool has_names(const char *a, const char *b, Loc loc, bool is_new) {
  for (const char *s = a; (s = strchr(s, '\1'));) {
    const char *end = strchr(++s, '\2');
    int len = (int)(end - s);
    if (place_in_text(b, s, (size_t)len) >= 0) continue;
    if (is_new) error_at(loc, "Use the names of the first text.", "The first text has no value called `%.*s`", len, s);
    else error_at(loc, text_format("Put {%.*s} where it belongs in the translated text.", len, s), "The value `%.*s` is missing in this translation", len, s);
    return false;
  }
  return true;
}

static bool is_language_code(const char *s) {
  size_t n = strspn(s, "abcdefghijklmnopqrstuvwxyz"), more = 0;
  if (n < 2 || n > 3) return false;
  if (!s[n]) return true;
  if (s[n] != '-') return false;
  for (s += n + 1; s[more]; more++) if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", s[more])) return false;
  return more >= 2 && more <= 8;
}

#define CODE_HELP "Use a short code, like: \"ur\", \"ar\", \"de\" or \"pt-BR\""

static void check_translations(void) {
  int count = 0;
  for (int i = 0; i < program->language_count; i++) {
    Language *from = &program->languages[i], *to = NULL;
    if (!is_language_code(from->code)) error_at(from->loc, CODE_HELP, "`%s` is not the code of a language", from->code);
    for (int k = 0; k < count && !to; k++) if (!strcasecmp(program->languages[k].code, from->code)) to = &program->languages[k];
    Translation *texts = from->texts;
    int text_count = from->text_count;
    if (!to) { // the first part of this language. Other files can have more of it
      to = &program->languages[count++];
      *to = (Language){.code = from->code, .loc = from->loc};
    }
    for (int k = 0; k < text_count; k++) {
      Translation *t = &texts[k];
      t->key = text_key(t->from);
      t->text = t->key ? text_key(t->to) : NULL;
      if (!t->text || !has_names(t->text, t->key, t->to->loc, true) || !has_names(t->key, t->text, t->to->loc, false)) continue;
      bool twice = false;
      for (int j = 0; j < to->text_count && !twice; j++) twice = !strcmp(to->texts[j].key, t->key);
      if (twice) error_at(t->from->loc, "Remove one of them.", "\"%s\" is translated twice for `%s`", shown_text(t->key), to->code);
      else LIST_ADD(to->texts, to->text_count, to->text_cap, *t);
    }
  }
  program->language_count = count;
}

static const char *find_translation(const char *key, int language) {
  const Language *l = &program->languages[language];
  for (int i = 0; i < l->text_count; i++) if (!strcmp(l->texts[i].key, key)) return l->texts[i].text;
  return NULL;
}

// For the generators: the text with \1A for the first value, \1B for the second. NULL: there is no translation.
const char *translated_text(const char *key, int language) {
  const char *s = language < 0 ? key : find_translation(key, language);
  if (!s) return NULL;
  Buf b = {0};
  for (; *s; s++) {
    buf_add(&b, s, 1);
    if (*s != '\1') continue;
    const char *end = strchr(++s, '\2');
    char letter = (char)('A' + place_in_text(key, s, (size_t)(end - s)));
    buf_add(&b, &letter, 1);
    s = end;
  }
  return b.len ? b.data : "";
}

// The texts in inLanguage(user.id, t"Welcome") and notify(user.id, title: t"Welcome") are written in the language of the first
// input, and not in that of the visitor. So they must stand there, and not in another function.
static struct { const Fn *fn; int count; bool on; } for_user;

// t"Hello {name}"
static Type *check_translated(Node *n) {
  if (for_user.on && current != for_user.fn) error_at(n->loc, "Write the text with t directly there, or call inLanguage inside this function.", "A short function does not know the language of the other person");
  else if (for_user.on) n->for_user = true, for_user.count++;
  const char *key = text_key(n);
  for (int i = 0; i < n->item_count; i++) check_needed(n->items[i], NULL), require_text(n->items[i]);
  n->name = key ? key : "";
  bool known = !key;
  for (int i = 0; i < program->text_count && !known; i++) known = !strcmp(program->texts[i], key);
  if (!known) LIST_ADD(program->texts, program->text_count, program->text_cap, key);
  return &type_string;
}

static Loc user_language_loc; // of the first inLanguage(user.id, ...)

// inLanguage("ur", t"Welcome"), or: await inLanguage(user.id, t"Welcome")
static Type *check_in_language(Node *n) {
  static const char *const help = "Write it like: await inLanguage(user.id, t\"Welcome\"), or: inLanguage(\"ur\", t\"Welcome\")";
  if (n->arg_count != 2 || n->args[0].name || n->args[1].name) return check_args_only(n), error_at(n->loc, help, "`inLanguage` needs a language, and a text"), &type_string;
  if (!current || in_event()) return check_args_only(n), error_at(n->loc, "Do it in a page, an `api`, a job or a `server fn`.", "`inLanguage` works only on the server"), &type_string;
  Type *who = check_needed(n->args[0].value, NULL);
  if (who->kind != TY_INT && who->kind != TY_STRING && !has_error(who)) error_at(n->args[0].value->loc, help, "`inLanguage` needs the id of a user or the code of a language, but this is `%s`", who->name);
  if (who->kind == TY_INT) {
    takes_time(n, "inLanguage");
    uses_task = program->user_languages = true;
    if (!user_language_loc.len) user_language_loc = n->loc;
  }
  typeof(for_user) outer = for_user;
  int errors = mistakes();
  for_user = (typeof(for_user)){current, 0, true};
  check_needed(n->args[1].value, &type_string), require_text(n->args[1].value);
  if (!for_user.count && mistakes() == errors) error_at(n->args[1].value->loc, "Put a t before the text: t\"Welcome\". A text that was made before cannot change its language.", "There is no text with t here, so nothing can be translated");
  for_user = outer;
  n->for_user = true;
  n->a = NULL;
  uses_web = true;
  n->kind = N_MORE, n->op = MORE_IN_LANGUAGE;
  return &type_string;
}

// notify(user.id, title: t"Your order is ready") of asaan/notify
static bool is_notify(const Fn *fn) { return !fn->class && !strcmp(fn->name, "notify") && !strcmp(files[file_of(fn->loc.pos)].name, OWN_FOLDER "notify" LANG_EXT); }

static void check_message(Node *n, Fn *fn) {
  typeof(for_user) outer = for_user;
  for_user = (typeof(for_user)){current, 0, true};
  check_inputs(n, fn);
  if (for_user.count) n->for_user = program->user_languages = true;
  for_user = outer;
  for (int i = 0; i < n->arg_count; i++) {
    const Node *a = n->args[i].value;
    if (a && a->kind == N_NAME && a->var && a->var->is_translated && program->language_count) warn_at(a->loc, "Write the text here, like: title: t\"Your order is ready\"", "`%s` is in the language of the person who sends it, and not of the one who gets it", a->name);
  }
}

static void check_user_languages(void) {
  if (user_language_loc.len && !uses_login) error_at(user_language_loc, "Use a code, like: inLanguage(\"ur\", t\"Welcome\"). Or let people sign in, see: asaan guide logins", "Nobody signs in to this program, so it does not know the language of a user");
}

// One warning for each language, with the texts that it does not have.
static void warn_translations(void) {
  for (int i = 0; i < program->language_count; i++) {
    Buf all = {0};
    int missing = 0;
    for (int k = 0; k < program->text_count; k++) {
      if (find_translation(program->texts[k], i)) continue;
      if (++missing <= 20) buf_format(&all, "%s\"%s\"", missing > 1 ? ", " : "", shown_text(program->texts[k]));
    }
    if (missing > 20) buf_format(&all, " and %d more", missing - 20);
    if (missing) warn_at(program->languages[i].loc, "Add them here. Until then, visitors see the text as it is in the code.", "`%s` has no translation for: %s", program->languages[i].code, all.data);
  }
}

// ---------- app.start(install: "icon.png") ----------

int read_start(const char *path, unsigned char *b, int most); // main.c

static void check_install(void) {
  const char *name = program->app_install;
  if (!name) return;
  if (*name == '/') name = program->app_install = name + 1;
  Loc loc = program->app_install_loc;
  size_t n = strlen(name);
  bool svg = n > 4 && !strcasecmp(name + n - 4, ".svg"), named = false;
  here = file_of(loc.pos);
  for (int i = 0; i < program->app_count; i++) named |= !strcmp(program->app[i].name, "APP_NAME");
  if (!named) error_at(loc, "Add it, like: app.start(name: \"My shop\", install: \"icon.png\")", "On a phone, the website needs a name under its picture");
  if (!svg && (n < 5 || strcasecmp(name + n - 4, ".png"))) { error_at(loc, "Best is a square .png picture of 512 x 512.", "The picture for a phone must be a .png or .svg file"); return; }
  if (strchr(name, ':') || strchr(name, '\\') || strstr(name, "..") || strpbrk(name, "\"'<>& %?#")) { error_at(loc, "Put it in the folder public, and write: install: \"icon.png\"", "This cannot be the name of the picture"); return; }
  unsigned char b[24] = {0};
  int got = read_start(text_format("%spublic/%s", main_folder ? main_folder : "", name), b, sizeof b);
  if (got < 0) { error_at(loc, "Put the picture in the folder public beside your main file.", "There is no file public/%s", name); return; }
  if (svg) return;
  if (got < 24 || memcmp(b, "\x89PNG\r\n\x1a\n", 8)) { error_at(loc, "Save it again as a real PNG picture.", "public/%s is not a PNG picture", name); return; }
  for (int k = 0; k < 2; k++) program->app_install_size[k] = b[16 + 4 * k] << 24 | b[17 + 4 * k] << 16 | b[18 + 4 * k] << 8 | b[19 + 4 * k];
  int wide = program->app_install_size[0], high = program->app_install_size[1];
  if (wide != high || wide < 192) error_at(loc, "Best is a square picture of 512 x 512.", "The picture for a phone must be square and at least 192 x 192, but public/%s is %d x %d", name, wide, high);
}

// ---------- offline "/notes" ----------

static void check_offline(void) {
  for (int i = 0; i < program->offline_count; i++) {
    const Offline *o = &program->offline[i];
    const Route *page = NULL;
    const Input *needed = NULL;
    for (int k = 0; k < i; k++) if (!strcmp(program->offline[k].path, o->path)) error_at(o->loc, "Remove one of them.", "`offline \"%s\"` is there twice", o->path);
    if (strchr(o->path, '{')) {
      error_at(o->loc, "Use a page with one address, like: offline \"/notes\"", "A page with an input in its address cannot be used offline");
      continue;
    }
    for (int k = 0; k < program->route_count && !page; k++) {
      const Route *r = program->routes[k];
      if (r->fn->is_page && !r->special && !strcmp(r->path, o->path)) page = r;
    }
    if (!page) {
      error_at(o->loc, text_format("Write the address of a page that this program has, like: page \"%s\" () allow public { }", *o->path == '/' ? o->path : "/notes"), "There is no page \"%s\"", o->path);
      continue;
    }
    if (page->fn->needs_user) error_at(o->loc, "Use a page with `allow public`.", "The page \"%s\" needs a signed-in user, so it cannot be kept in the browser", o->path);
    for (int k = 0; k < page->fn->input_count && !needed; k++) {
      const Input *in = &page->fn->inputs[k];
      if (!in->fallback && in->type->kind != TY_OPTIONAL && in->type->kind != TY_LIST) needed = in;
    }
    if (needed) error_at(o->loc, text_format("Give it a default value, or make it optional: %s: %s?", needed->name, needed->type->name), "The page \"%s\" needs the input `%s`, so it cannot open without it", o->path, needed->name);
  }
}
