// The window and the browser on a website: window.width, copy("text"), await phone.place() and others. Part of check.c.
// The words are the same as in phone apps, where those have them: see window_check.h.

typedef struct { const char *name, *type, *first, *help; } WindowValue; // first: what the server uses, because it does not know the window
static const WindowValue window_values[] = {
  {"width", "i", "1024", "how wide the window is"}, {"height", "i", "768", "how high the window is"}, {"isDark", "b", "false", "the visitor sees dark colors"},
  {"language", "s", "en", "the first language of the browser, such as \"ur-PK\""}, {"isOnline", "b", "true", "the internet is there"}, {"isActive", "b", "true", "the page is in front, and not behind another tab"},
};
#define WINDOW_VALUES (int)(sizeof window_values / sizeof *window_values)

typedef struct { const char *name, *code, *takes, *usage; char gives; } BrowserWord; // takes: i a whole number, s text, S text that can be left out, T the same with the name `text`. gives: 0, p a place, s string?
static const BrowserWord browser_words[] = {
  {"copy", "copy", "s", "copy(\"0300 1234567\")", 0}, {"share", "share", "s", "share(\"Look at this: https://example.com\")", 0},
  {"printPage", "printPage", "S", "printPage() or printPage(\"Bill 12\")", 0}, {"goBack", "goBack", "", "goBack()", 0},
  {"download", "download", "sT", "download(\"list.csv\", text: lines) or download(\"/files/price-list.pdf\")", 0},
  {"notify", "notify", "sT", "notify(\"Tea is ready\", text: \"It is in the kitchen\")", 0}, {"speak", "speak", "s", "speak(\"Your tea is ready\")", 0},
  {"sound.play", "playSound", "S", "sound.play(\"/done.mp3\"), or sound.play() after a pause", 0}, {"sound.pause", "pauseSound", "", "sound.pause()", 0}, {"sound.volume", "soundVolume", "i", "sound.volume(50), from 0 to 100", 0}, {"sound.stop", "stopSound", "", "sound.stop()", 0},
  {"phone.buzz", "buzz", "", "phone.buzz()", 0}, {"phone.place", "place", "", "let place = await phone.place()", 'p'},
  {"camera", "camera", "", "let photo = await camera()", 's'}, {"record", "record", "", "let recording = await record()", 's'},
};
#define BROWSER_WORDS (int)(sizeof browser_words / sizeof *browser_words)

static bool is_free_word(const char *word) { return program->route_count && !program->window_count && !find_var(word) && !find_fn(word) && !find_class(word) && !find_enum(word) && !find_constant(word); }

static Type *check_browser_word(Node *n, const char *name) {
  const BrowserWord *w = NULL;
  for (int i = 0; i < BROWSER_WORDS; i++) if (!strcmp(browser_words[i].name, name)) w = &browser_words[i];
  if (!w) return NULL;
  Type *gives = w->gives == 'p' ? optional_of(place_class.type) : w->gives ? optional_of(&type_string) : &type_nothing;
  int most = (int)strlen(w->takes);
  bool right = !n->flag && n->arg_count <= most && (n->arg_count || !most || *w->takes == 'S');
  for (int i = 0; i < n->arg_count && right; i++) right = w->takes[i] == 'T' ? n->args[i].name && !strcmp(n->args[i].name, "text") : !n->args[i].name;
  if (!right) return error_at(n->loc, text_format("Use it like: %s", w->usage), "`%s` is not used correctly", name), check_args_only(n), gives;
  if (!in_event()) error_at(n->loc, text_format("Use it in an event, like: button(\"...\", onClick: () => %s)", w->gives ? "work()) with an `async fn work()" : most ? text_format("%s(...)", name) : w->usage), "`%s` works in the browser, so it cannot be used here", name);
  for (int i = 0; i < n->arg_count; i++) check_arg(n, i, w->takes[i] == 'i' ? &type_int : &type_string);
  n->items = mem(sizeof *n->items * 2);
  for (int i = 0; i < n->arg_count; i++) n->items[n->item_count++] = n->args[i].value;
  if (w->gives) takes_time(n, name);
  if (!strcmp(name, "share") || !strcmp(name, "notify") || !strcmp(name, "record")) screen_need_toast();
  n->arg_count = 0;
  n->a = NULL;
  n->kind = N_SERVER;
  n->name = text_format("%s%s", w->gives ? "browser_wait " : "browser ", w->code);
  return gives;
}

// window.width, phone.place() and sound.play("/done.mp3")
static Type *check_browser_member(Node *n) {
  if (n->kind != N_FIELD && n->kind != N_METHOD) return NULL;
  if (!n->a || n->a->kind != N_NAME || !is_free_word(n->a->name)) return NULL;
  const char *on = n->a->name;
  if (!strcmp(on, "phone") || !strcmp(on, "sound")) {
    if (n->kind != N_METHOD) return NULL;
    Type *t = check_browser_word(n, text_format("%s.%s", on, n->name));
    if (t || (!is_in(true) && !in_event())) return t;
    check_args_only(n);
    return error_at(n->loc2, !strcmp(on, "phone") ? "Write: phone.buzz() or await phone.place()" : "Write: sound.play(\"/done.mp3\"), sound.pause(), sound.volume(50) or sound.stop()", "On a website, `%s` has nothing called `%s`", on, n->name), &type_error;
  }
  if (strcmp(on, "window") || (!is_in(true) && !in_event())) return NULL;
  Buf all = {0};
  for (int i = 0; i < WINDOW_VALUES; i++) {
    const WindowValue *v = &window_values[i];
    buf_format(&all, "%s%s", i ? ", " : "", v->name);
    if (strcmp(v->name, n->name) || n->kind != N_FIELD || n->flag) continue;
    n->type = *v->type == 'i' ? &type_int : *v->type == 'b' ? &type_bool : &type_string;
    n->a = NULL;
    if (*v->type == 's') check_needed(n->a = text_node(v->first, n->loc), &type_string);
    n->kind = N_TEMP;
    n->name2 = text_format("an.windowNow(\"%s\")", v->name);
    n->name = v->first;
    return n->type;
  }
  check_args_only(n);
  return error_at(n->loc2, text_format("It has: %s", all.data), "`window` has nothing called `%s`", n->name), &type_error;
}

// address state tab = "all": the page has an input `tab`, and the state starts with it. Part of the parser's work is in address_states().
static void check_address_state(Node *n) {
  if (!current->is_page || current->is_layout) error_at(n->loc, "Write it in the page, and give the value to the view.", "`address state` can only be used directly in a `page`");
}

// For the editor
bool browser_word_at(int i, const char **name, const char **usage) {
  if (i >= BROWSER_WORDS) return false;
  *name = browser_words[i].name, *usage = browser_words[i].usage;
  return true;
}
const char *browser_word_name(const char *name) {
  for (int i = 0; i < BROWSER_WORDS; i++) if (!strcmp(browser_words[i].name, name)) return browser_words[i].usage;
  return NULL;
}
