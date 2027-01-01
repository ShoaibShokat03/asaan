// Windows apps, while checking. Part of check.c. See runtime/window.h for how a window works.
// window Main() { state count = 0  text("{count}")  button("Add", onClick: () => count += 1) }
// It is kept as a view with `is_window`. Its inputs, `state` and `computed` are the fields of a hidden class. So all functions
// inside the window share one object, and each opened window has its own.

static const Fn *window_around(void) { // the window whose code this is, or NULL. A `view` is not one
  const Fn *fn = current;
  while (fn && fn->outer) fn = fn->outer;
  return fn && fn->is_window ? fn : NULL;
}

// Is this code for later, such as a click? Only there a `state` can change.
static bool runs_later(const Fn *fn) {
  for (; fn; fn = fn->outer)
    if (fn->is_event || (fn->is_local && (fn->is_async || fn->changes))) return true;
  return false;
}

static void keep_in_window(Var *var) {
  Fn *fn = current;
  Class *c = fn->hidden;
  Field *f = mem(sizeof *f);
  *f = (Field){.name = var->name, .loc = var->loc, .type = var->type, .is_var = true, .class = c};
  LIST_ADD(c->fields, c->field_count, c->field_cap, f);
  var->window = fn;
}

static void enter_window(Fn *fn) {
  window_places();
  Class *c = fn->hidden = mem(sizeof *c);
  Type *t = mem(sizeof *t);
  *c = (Class){.name = text_format("window %s", fn->name), .loc = fn->loc, .type = t, .order = 2};
  *t = (Type){.kind = TY_CLASS, .name = c->name, .loc = fn->loc, .class = c};
  LIST_ADD(program->classes, program->class_count, program->class_cap, c);
  fn->this_var = declare(" window", fn->loc, t, VAR_INPUT);
  fn->this_var->name = "window"; // in the C code. No program can find it by this name
}

// A `state` can become null while this code waits, or in a function that it calls.
static void forget_window_state(void) {
  if (!program->window_count) return;
  Safe *left = NULL;
  for (Safe *s = safe_names; s; s = s->next)
    if (!s->var->window || s->var->kind == VAR_INPUT) left = add_safe(s->var, s->as, left);
  safe_names = left;
}

// Details(note).open()
static bool opens_window(const Node *n) {
  const Fn *fn = n->a->kind == N_CALL && !strcmp(n->name, "open") ? find_fn(n->a->name) : NULL;
  return fn && fn->is_window;
}

static Type *open_window(Node *n) {
  Node *call = n->a;
  call->fn = n->fn = find_fn_to_use(call->name);
  n->builtin = B_WIN_OPEN;
  if (n->arg_count) error_at(n->loc, text_format("Write it like: %s(...).open()", call->name), "`open` takes no inputs. They belong to the window"), check_args_only(n);
  if (current && (current->is_view || !runs_later(current)) && window_around()) error_at(n->loc, text_format("Open it in an event, like: button(\"Open\", onClick: () => %s(...).open())", call->name), "This would open again each time the window is shown");
  check_inputs(call, call->fn);
  call->type = &type_nothing;
  return &type_nothing;
}

static bool window_word_inputs(Node *n, int count, const char *usage) {
  bool right = count < 0 || n->arg_count == count;
  for (int i = 0; i < n->arg_count; i++) right &= !n->args[i].name;
  if (!right) error_at(n->loc, text_format("Use it like: %s", usage), "`%s` is not used correctly", n->name), check_args_only(n);
  return right;
}

// open: Details(note.id). The phone keeps this as text, also when the app is closed, so it cannot be an object.
static const Fn *check_notice_open(Node *v) {
  Fn *fn = v->kind == N_CALL ? find_fn(v->name) : NULL;
  if (!fn || !fn->is_window) {
    error_at(v->loc, "Write a screen with its inputs, like: open: Details(note.id)", "`open` needs one of your screens");
    if (v->kind == N_CALL) check_args_only(v); else check_value(v, NULL);
    return NULL;
  }
  v->fn = fn = find_fn_to_use(v->name);
  v->type = &type_nothing;
  check_inputs(v, fn);
  if (fn->input_count > 12) error_at(v->loc, "Give it the `id` of a row, and read the row in the screen.", "A screen from a notification can have at most 12 inputs");
  for (int i = 0; i < fn->input_count; i++) {
    const Type *t = fn->inputs[i].type;
    if (t->kind != TY_INT && t->kind != TY_STRING && t->kind != TY_BOOL && t->kind != TY_TIME && t->kind != TY_ERROR)
      error_at(fn->inputs[i].loc, "The app can be closed until the person taps. So give the screen the `id`, and read the row there.", "`%s` is opened by a notification, so `%s` can only be int, string, bool or time", fn->name, fn->inputs[i].name);
  }
  fn->from_notice = true;
  return fn;
}

// notify("Tea is ready", text: "In the kitchen"), remind("Drink water", at: time.tomorrow.clock(9), every: "day"), cancelReminder("Drink water"), toast("Saved"), celebrate()
static Type *check_notify(Node *n, Builtin b) {
  static const char *const words[] = {"title", "text", "name", "at", "every", "open", "kind", "quiet", "image", "progress", "buttons", "reply", "undo", "button"}; // the inputs, by their number
  static const char *const every[] = {"hour", "day", "week", "month", "year"};
  const char *usage = b == B_NOTIFY ? "notify(\"Tea is ready\", text: \"It is in the kitchen\")" : b == B_REMIND ? "remind(\"Drink water\", at: time.tomorrow.clock(9), every: \"day\")" : b == B_TOAST ? "toast(\"Saved\")" : b == B_CELEBRATE ? "celebrate()" : b == B_SPEAK ? "speak(\"Your tea is ready\")" : b == B_COPY ? "copy(\"0300 1234567\")" : b == B_SHARE ? "share(\"Look at this: https://example.com\")" : b == B_PRINT_PAGE ? "printPage(\"Bill\", text: \"Tea: 100\")" : "cancelReminder(\"Drink water\")";
  if (!program->is_phone) {
    error_at(n->loc, "Leave it out. To show a text in a window, use: await message(\"Saved\")", "`%s` is only for phone apps", n->name);
    check_args_only(n);
    return &type_nothing;
  }
  bool given[14] = {false}, right = true, news = b == B_NOTIFY || b == B_REMIND;
  int most = news ? 12 : b == B_TOAST ? 14 : b == B_CELEBRATE ? 0 : b == B_PRINT_PAGE ? 2 : 1;
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    int k = arg->name ? 1 : 0;
    while (arg->name && k < most && strcmp(words[k], arg->name)) k++;
    if (k >= most || (b == B_NOTIFY && (k == 3 || k == 4)) || (b == B_REMIND && k == 9) || (b == B_TOAST && k && k < 12) || given[k] || (!arg->name && i)) { right = false; break; }
    given[k] = true;
    arg->input = k;
  }
  if (!right || (most && !given[0]) || (b == B_REMIND && !given[3]) || (b == B_PRINT_PAGE && !given[1])) {
    error_at(n->loc, text_format("Use it like: %s", usage), b == B_REMIND && right && given[0] ? "`remind` needs the time" : "`%s` is not used correctly", n->name);
    check_args_only(n);
    return &type_nothing;
  }
  for (int i = 0; i < n->arg_count; i++) {
    Node *v = n->args[i].value;
    int which = n->args[i].input;
    if (which == 5) {
      const Fn *screen = check_notice_open(v);
      bool answers = false;
      for (int k = 0; screen && k < screen->input_count; k++) answers |= !strcmp(screen->inputs[k].name, "answer") && screen->inputs[k].type->kind == TY_STRING;
      if (screen && !answers && (given[10] || given[11])) error_at(v->loc, text_format("Write it like: screen %s(answer: string = \"\") { }. It is the word of the button, or what the person wrote.", screen->name), "The screen `%s` needs an input `answer` for what the person chooses", screen->name);
      continue;
    }
    if (which == 12) { check_event(v, fn_type(NULL, 0, &type_nothing, false)); continue; }
    Type *want = which == 3 ? &type_time : which == 7 ? &type_bool : which == 9 ? &type_int : which == 10 ? list_of(&type_string) : &type_string;
    if (check_needed(v, want)->kind != TY_ERROR) require(v, want);
    if (which == 8 && only_text(v)) keep_picture(v);
    if (which == 10 && v->kind == N_LIST && v->item_count > 3) error_at(v->loc, "Take the three most important ones.", "A notification has at most 3 buttons");
    if (which != 4) continue;
    const char *word = only_text(v);
    size_t k = 0;
    while (word && k < sizeof every / sizeof *every && strcmp(every[k], word)) k++;
    if (!word || k == sizeof every / sizeof *every) error_at(v->loc, "Write one of these: \"hour\", \"day\", \"week\", \"month\" or \"year\".", word ? "`every` cannot be \"%s\"" : "`every` needs a fixed text", word);
    else n->op = *word;
  }
  if (given[13] && !given[12]) error_at(n->loc, "Write it like: toast(\"Deleted\", undo: putBack, button: \"Undo\")", "`button` needs `undo`");
  if ((given[10] || given[11]) && !given[5]) error_at(n->loc, "Add the screen that gets the answer, like: open: Details(note.id)", "\"%s\" needs `open`", given[10] ? "buttons" : "reply");
  if (current && current->is_view) error_at(n->loc, text_format("Use it in an event, like: button(\"Remind me\", onClick: () => %s)", usage), "This would happen again each time the screen is shown");
  return &type_nothing;
}

static Type *check_window_word(Node *n);

// sound.play("done.mp3") and sound.stop(). From here on it is a word with this whole name.
static bool is_device(const Node *n, const char *word) {
  if (n->kind != N_METHOD || n->flag || n->a->kind != N_NAME || strcmp(n->a->name, word) || !program->window_count) return false;
  return !find_var(word) && !find_fn(word) && !find_class(word) && !find_enum(word);
}

static Type *check_sound(Node *n) {
  bool play = !strcmp(n->name, "play");
  if (!play && strcmp(n->name, "stop")) {
    error_at(n->loc2, "Write: sound.play(\"done.mp3\") or sound.stop()", "`sound` has nothing called `%s`", n->name);
    check_args_only(n);
    return &type_nothing;
  }
  n->kind = N_CALL, n->a = NULL;
  n->name = play ? "sound.play" : "sound.stop";
  return check_window_word(n);
}

// phone.buzz(), await phone.place() and await phone.unlock("Open your notes"), in the same way.
static Type *check_phone(Node *n) {
  static const char *const words[][2] = {{"backup", "phone.backup"}, {"restore", "phone.restore"}, {"listen", "phone.listen"}, {"stayOn", "phone.stayOn"}, {"turned", "phone.turned"}, {"light", "phone.light"}, {"savingPower", "phone.savingPower"}, {"canNotify", "phone.canNotify"}, {"buzz", "phone.buzz"}, {"place", "phone.place"}, {"unlock", "phone.unlock"}};
  for (int i = 0; i < (int)(sizeof words / sizeof *words); i++) {
    if (strcmp(words[i][0], n->name)) continue;
    n->kind = N_CALL, n->a = NULL;
    n->name = words[i][1];
    return check_window_word(n);
  }
  error_at(n->loc2, "It has: phone.buzz(), phone.stayOn(true), phone.turned(true), phone.light(80), await phone.place(), await phone.canNotify(), await phone.savingPower(), await phone.listen(), await phone.backup(), await phone.restore() and await phone.unlock(\"Open your notes\")", "`phone` has nothing called `%s`", n->name);
  check_args_only(n);
  return &type_nothing;
}

// title("My notes"), size(400, 300), close(), await message("Saved"), await confirm("Delete it?")
static Type *check_window_word(Node *n) {
  static const struct { const char *name; Builtin builtin; int count; const char *usage; } words[] = {
    {"title", B_WIN_TITLE, 1, "title(\"My notes\")"}, {"size", B_WIN_SIZE, 2, "size(400, 300)"}, {"darkMode", B_WIN_DARK, 1, "darkMode(true), or with a state: darkMode(dark)"}, {"close", B_WIN_CLOSE, 0, "close()"},
    {"message", B_MESSAGE, 1, "await message(\"Saved\")"}, {"confirm", B_CONFIRM, 1, "if await confirm(\"Delete it?\") { }"},
    {"chooseFile", B_CHOOSE_FILE, -1, "let path = await chooseFile(\"txt\", \"md\")"}, {"chooseSaveFile", B_CHOOSE_SAVE_FILE, 1, "let path = await chooseSaveFile(\"notes.txt\")"},
    {"camera", B_CAMERA, 0, "let photo = await camera()"}, {"choosePhoto", B_CHOOSE_PHOTO, 0, "let photo = await choosePhoto()"}, {"record", B_RECORD, 0, "let recording = await record()"},
    {"sound.play", B_SOUND_PLAY, 1, "sound.play(\"done.mp3\")"}, {"sound.stop", B_SOUND_STOP, 0, "sound.stop()"},
    {"phone.buzz", B_BUZZ, 0, "phone.buzz()"}, {"phone.place", B_PLACE, 0, "let place = await phone.place()"}, {"phone.savingPower", B_SAVING_POWER, 0, "if await phone.savingPower() { }"}, {"phone.stayOn", B_STAY_ON, 1, "phone.stayOn(true)"}, {"phone.turned", B_TURNED, 1, "phone.turned(true)"}, {"phone.light", B_LIGHT, 1, "phone.light(80)"},
    {"phone.backup", B_BACKUP, 0, "let saved = await phone.backup()"}, {"phone.restore", B_RESTORE, 0, "let done = await phone.restore()"}, {"phone.listen", B_LISTEN, 0, "let words = await phone.listen()"},
    {"phone.canNotify", B_CAN_NOTIFY, 0, "if await phone.canNotify() { }"}, {"phone.unlock", B_UNLOCK, 1, "if await phone.unlock(\"Open your notes\") { }"},
    {"notify", B_NOTIFY, 0, NULL}, {"remind", B_REMIND, 0, NULL}, {"cancelReminder", B_REMIND_STOP, 0, NULL},
    {"toast", B_TOAST, 0, NULL}, {"celebrate", B_CELEBRATE, 0, NULL}, {"copy", B_COPY, 0, NULL}, {"speak", B_SPEAK, 0, NULL}, {"share", B_SHARE, 0, NULL}, {"printPage", B_PRINT_PAGE, 0, NULL},
  };
  size_t i = 0;
  while (i < sizeof words / sizeof *words && strcmp(words[i].name, n->name)) i++;
  if (i == sizeof words / sizeof *words || find_fn(n->name) || find_class(n->name)) return NULL;
  const Var *own = find_var(n->name); // `state size = "Big"` is fine beside size(400, 300)
  if (own && plain(own->type)->kind == TY_FN) return NULL;
  const Fn *window = window_around();
  Builtin b = words[i].builtin;
  if (b <= B_WIN_CLOSE && !window) return NULL;
  n->builtin = b;
  if (b >= B_NOTIFY) return check_notify(n, b);
  Type *gives = b == B_PLACE ? optional_of(place_class.type) : b == B_CONFIRM || b == B_UNLOCK || b == B_BACKUP || b == B_RESTORE || b == B_CAN_NOTIFY || b == B_SAVING_POWER ? &type_bool : b == B_CHOOSE_FILE || b == B_CHOOSE_SAVE_FILE || b == B_CAMERA || b == B_CHOOSE_PHOTO || b == B_RECORD || b == B_LISTEN ? optional_of(&type_string) : &type_nothing;
  bool of_screen = b == B_STAY_ON || b == B_TURNED || b == B_LIGHT; // for as long as this screen is shown
  bool of_sound = b == B_SOUND_PLAY || b == B_SOUND_STOP || b == B_BUZZ; // done at once, without an answer
  if (!program->is_phone && (of_sound || of_screen || b == B_SAVING_POWER || b == B_PLACE || b == B_UNLOCK || b == B_BACKUP || b == B_RESTORE || b == B_LISTEN || b == B_CAN_NOTIFY || b == B_CAMERA || b == B_CHOOSE_PHOTO || b == B_RECORD)) {
    error_at(n->loc, b == B_CHOOSE_PHOTO || b == B_CAMERA ? "In a window, use: await chooseFile(\"jpg\", \"png\")" : "Leave it out.", "`%s` is only for phone apps", n->name);
    check_args_only(n);
    return gives;
  }
  if (program->is_phone && (b == B_WIN_SIZE || b == B_CHOOSE_FILE || b == B_CHOOSE_SAVE_FILE)) {
    error_at(n->loc, b == B_WIN_SIZE ? "Leave it out. Each phone has its own size." : NULL, b == B_WIN_SIZE ? "A screen has no `size`" : "`%s` does not work on a phone yet", n->name);
    check_args_only(n);
    return gives;
  }
  Arg *large = b == B_WIN_TITLE && n->arg_count == 2 && n->args[1].name && !strcmp(n->args[1].name, "large") ? &n->args[1] : NULL; // title("Notes", large: true)
  if (large) {
    if (!program->is_phone) error_at(large->loc, "Leave it out. For large words in the window, use: heading(\"Notes\")", "Only a phone app can have a `large` title");
    check_needed(large->value, &type_bool), require(large->value, &type_bool);
    n->arg_count = 1;
  }
  bool fits = window_word_inputs(n, words[i].count, words[i].usage);
  if (large) n->arg_count = 2;
  if (!fits) return gives;
  Type *want = b == B_WIN_SIZE || b == B_LIGHT ? &type_int : b == B_WIN_DARK || of_screen ? &type_bool : &type_string;
  for (int k = 0; k < (large ? 1 : n->arg_count); k++) check_needed(n->args[k].value, want), require(n->args[k].value, want);
  if ((b == B_BACKUP || b == B_RESTORE) && !program->table_count) error_at(n->loc, "Make a table first: table notes of Note on phone { id: auto }", "This app has no table on the phone, so there is nothing to save");
  if (b == B_CAMERA || b == B_CHOOSE_PHOTO) uses_image = uses_std = true; // the phone on the computer makes the photo smaller
  if (b == B_SOUND_PLAY) keep_sound(n->args[0].value);
  if (of_sound) {
    if (current && current->is_view) error_at(n->loc, text_format("Use it in an event, like: button(\"Play\", onClick: () => %s)", words[i].usage), "This would happen again each time the screen is shown");
  } else if (of_screen) {
    if (current != window) error_at(n->loc, "Write it directly in the screen. It can use a `state`, like: phone.stayOn(playing)", "`%s` cannot be used in a function", n->name);
  } else if (b == B_WIN_TITLE || b == B_WIN_SIZE || b == B_WIN_DARK) {
    if (current != window) error_at(n->loc, b == B_WIN_DARK ? "Write it directly in the window, with a `state`: darkMode(dark). Then change the `state` in the function." : "Write it directly in the window. It can use a `state`, like: title(\"Notes: {count}\")", "`%s` cannot be used in a function", n->name);
  } else if (b == B_WIN_CLOSE) {
    if (!runs_later(current) && !(current && current->is_local)) error_at(n->loc, "Use it in an event, like: button(\"Close\", onClick: () => close())", "The window would close at once");
    n->var = window->this_var;
    use_var(n->var);
  } else {
    if (current && current->is_view) error_at(n->loc, "Use it in an event, like: button(\"Save\", onClick: save)", "`%s` waits for an answer, so it cannot be used while the window is made", n->name);
    else takes_time(n, n->name);
    uses_task = true;
  }
  return gives;
}

// What only websites have.
static bool is_for_websites(const Node *n) {
  static const char *const words[] = {"raw", "goTo", "description", "canonical", "shareImage", "noIndex", "jsonLd", "stylesheet", "script", "meta", "headLink", "title", "saved"};
  if (find_fn(n->name) || find_class(n->name) || find_var(n->name)) return false;
  for (size_t i = 0; i < sizeof words / sizeof *words; i++) if (!strcmp(words[i], n->name)) return true;
  return is_tag(n) && find_screen_part(n->name) < 0;
}

// app.login(SignIn(signIn)): the screen that opens when the server says that nobody is signed in
static void check_app_login(Node *n) {
  here = file_of(n->loc.pos);
  Fn *fn = n->kind == N_CALL ? find_fn_to_use(n->name) : NULL;
  if (!fn || !fn->is_window) {
    error_at(n->loc, "Write it like: app.login(SignIn(signIn))", "`app.login` needs one of your screens");
    return;
  }
  for (int i = 0; i < program->window_count; i++) if (!strcmp(program->windows[i]->name, "Login") && program->windows[i] != fn) error_at(n->loc, "Keep one of them.", "The screen `Login` opens by itself, so `app.login` is not needed");
  n->fn = fn;
  n->type = &type_nothing;
  check_inputs(n, fn);
}

// app.shortcut(...), app.takeShared(...): what they open is fixed, because the phone knows it before the app starts.
static void check_app_screen(Node *n, bool takes) {
  here = file_of(n->loc.pos);
  const Fn *fn = check_notice_open(n);
  if (!fn) return;
  bool shared = false;
  for (int i = 0; i < fn->input_count; i++) shared |= !strcmp(fn->inputs[i].name, "shared") && fn->inputs[i].type->kind == TY_STRING;
  if (takes && !shared) error_at(n->loc, text_format("Write it like: screen %s(shared: string = \"\") { }", fn->name), "The screen `%s` needs an input `shared` for the text of the other app", fn->name);
  for (int i = 0; i < n->arg_count; i++) {
    const Node *v = n->args[i].value;
    if (v->kind != N_INT && v->kind != N_BOOL && !fixed_text(v)) error_at(v->loc, "Write a number, a text, true or false.", "Here an input must be a fixed value");
  }
}

static void check_windows(Mode mode) {
  Program *p = program;
  if (!p->window_count) return;
  Fn *first = NULL, *main = find_fn("main");
  if (p->phone_only_loc.len && !p->is_phone) here = file_of(p->phone_only_loc.pos), error_at(p->phone_only_loc, "Leave it out.", "This is only for phone apps");
  if (p->takes_shared) check_app_screen(p->takes_shared, true);
  if (p->login_screen) check_app_login(p->login_screen);
  for (int i = 0; i < p->shortcut_count; i++) check_app_screen(p->shortcuts[i].screen, false);
  here = 0;
  if (p->app_icon) {
    size_t n = strlen(p->app_icon);
    const char *end = n > 4 ? p->app_icon + n - 4 : "";
    here = file_of(p->app_icon_loc.pos);
    if (strcasecmp(end, ".png") && strcasecmp(end, ".ico") && strcasecmp(end, ".jpg")) error_at(p->app_icon_loc, "Best is a square .png picture of 256 x 256, like: app.icon(\"logo.png\")", "An icon is a png, jpg or ico file");
    else if (strchr(p->app_icon, ':') || *p->app_icon == '/' || *p->app_icon == '\\') error_at(p->app_icon_loc, strstr(p->app_icon, "://") ? "The icon becomes a part of the app, so it cannot come from the internet. Save the picture beside your program, and write: app.icon(\"logo.png\")" : "Put it beside your program, and write: app.icon(\"logo.png\")", "The name of a picture starts at the folder of your program");
    else if (!file_exists(text_format("%s%s", main_folder ? main_folder : "", p->app_icon))) error_at(p->app_icon_loc, "The name starts at the folder of your main file, like: app.icon(\"pictures/logo.png\")", "There is no picture `%s`", p->app_icon);
  }
  if (p->app_color) {
    here = file_of(p->app_color_loc.pos);
    if (!p->is_phone) error_at(p->app_color_loc, "Leave it out. A window has a color for each part, like: button(\"Save\", color: \"#2456e6\")", "`app.color` is only for phone apps");
    else if (color_number(p->app_color) < 0) error_at(p->app_color_loc, "Write it like: app.color(\"#0a5c4c\")", "\"%s\" is not a color", p->app_color);
  }
  for (int i = 0; i < p->view_count; i++) if (p->views[i]->is_window && !strcmp(p->views[i]->name, "Main")) first = p->views[i];
  for (int i = 0; i < p->window_count; i++) {
    here = file_of(p->windows[i]->loc.pos);
    for (int k = 0; k < p->windows[i]->input_count; k++) {
      Type *t = p->windows[i]->inputs[k].type;
      if (plain(t)->kind == TY_FN && is_places(plain(t))) error_at(p->windows[i]->inputs[k].loc, "Take this input away, and write the parts in the window.", "A window cannot take parts");
    }
  }
  here = 0;
  if (!first && mode == MODE_PROGRAM) error_at(p->windows[0]->loc, "Call the first one Main: window Main() { }", "The program does not know which window opens first");
  if (first && first->input_count) error_at(first->loc, "Write: window Main() { }", "The first window takes no inputs");
  if (main && !main->is_view) error_at(main->loc, "Move this code into `window Main()`: into a `state`, or into the function of a button.", "A program with windows starts with `window Main()`, so this would never run");
  if (p->route_count) error_at(p->routes[0]->loc, "Make two programs. What both need can be in files that they import.", "A program is a website or a Windows app, not both");
  if (p->shared_count) error_at(p->shared[0]->loc, "Write it in the window. To share it, make an object of a class with `var` fields, and give it to the other window.", "`state` outside a window does not work in Windows apps yet");
}
