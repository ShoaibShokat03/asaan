// The parts that a window can have. Part of style.c. They are written as in a page, but Windows draws them, so there are fewer.

static const struct { const char *part, *inputs; } window_parts[] = {
  {"column", " gap padding width background "}, {"row", " gap padding width background "}, {"text", " text color width "}, {"heading", " text level color width "},
  {"button", " text kind color disabled onClick width key "}, {"input", " label type placeholder disabled bind width "},
  {"checkbox", " label disabled bind key "}, {"select", " label options disabled bind width "},
  {"list", " items row label bind onOpen width height "}, {"table", " columns rows row label bind onOpen sort width height "},
  {"textarea", " label rows disabled bind width "}, {"tabs", " "}, {"tab", " title "},
  {"image", " src label width "}, {"menu", " name "}, {"divider", " "},
};

// What only a phone has, or has more than a window.
static const struct { const char *part, *inputs; } phone_parts[] = {
  {"button", " text kind icon floating color disabled onClick width "}, {"switch", " label disabled bind onChange "}, {"tab", " title icon "},
  {"card", " title gap "}, {"icon", " name label color "}, {"item", " title text icon image onClick "},
  {"list", " items row text group icon letters label empty bind onOpen onSwipe width height "},
  {"input", " label type placeholder suggest disabled bind width "}, {"image", " src label moves width "},
  {"stat", " label value change "}, {"shimmer", " "}, {"tour", " steps "},
  {"slider", " label min max step disabled bind "}, {"stepper", " label min max step disabled bind "}, {"rating", " label max disabled bind "},
  {"choice", " label options disabled bind "}, {"radio", " label options disabled bind "}, {"chips", " label options disabled bind "}, {"tags", " label disabled bind "},
  {"like", " label disabled bind "}, {"slideTo", " text disabled onClick "}, {"refresh", " onClick "}, {"sensor", " kind bind "}, {"ring", " value label max "}, {"progress", " value label max "},
  {"counter", " value label "}, {"done", " text "}, {"ticker", " text "}, {"loading", " text "}, {"badge", " text kind "}, {"alert", " text kind "},
  {"spark", " values label "}, {"heat", " values label "}, {"chart", " names values label kind "}, {"qr", " text label "}, {"avatar", " name image "}, {"avatars", " names "},
  {"bubble", " text mine "}, {"steps", " names at "}, {"grid", " columns "}, {"shelf", " "}, {"sheet", " title bind "}, {"drawer", " title text "}, {"accordion", " title open "},
  {"banner", " title text button icon disabled onClick "}, {"calendar", " label marks disabled bind "}, {"timeline", " names times "}, {"gallery", " photos label "}, {"player", " src label disabled "},
  {"countdown", " until label "}, {"range", " label min max step disabled bind "}, {"compare", " before after label "}, {"cover", " src label title text "},
};

static const char *window_inputs(const char *name) { // NULL: there is no such part here
  for (size_t i = 0; program->is_phone && i < sizeof phone_parts / sizeof *phone_parts; i++) if (!strcmp(phone_parts[i].part, name)) return phone_parts[i].inputs;
  for (size_t i = 0; i < sizeof window_parts / sizeof *window_parts; i++) if (!strcmp(window_parts[i].part, name)) return window_parts[i].inputs;
  return NULL;
}

bool is_window_part(const char *name) {
  for (size_t i = 0; i < sizeof window_parts / sizeof *window_parts; i++) if (!strcmp(window_parts[i].part, name)) return true;
  return false;
}

// "Ctrl+Shift+S": the number of the key, + 256 with Shift, + 512 with Ctrl, + 1024 with Alt. 0: this cannot be a shortcut.
int window_key(const char *keys) {
  int with = 0;
  for (;;) {
    if (!strncmp(keys, "Ctrl+", 5) && !with) with |= 512, keys += 5;
    else if (!strncmp(keys, "Alt+", 4) && !with) with |= 1024, keys += 4;
    else if (!strncmp(keys, "Shift+", 6) && !(with & 256)) with |= 256, keys += 6;
    else break;
  }
  if (*keys == 'F' && keys[1]) {
    int n = atoi(keys + 1);
    return n >= 1 && n <= 12 && n != 10 && !strcmp(keys + 1, text_format("%d", n)) && !(with & 1024 && n == 4) ? with | (0x6F + n) : 0; // F10 opens the menu, Alt+F4 closes
  }
  bool one = keys[0] && !keys[1] && ((*keys >= 'A' && *keys <= 'Z') || (*keys >= '0' && *keys <= '9'));
  return one && with & (512 | 1024) ? with | *keys : 0;
}

// color: "#b42318", or with a state: color: late ? "#b42318" : "#1a7f37"
static void check_window_color(const char *name, Arg *a) {
  Node *v = a->value;
  const char *text = fixed_text(v), *help = text_format("Write it like: %s: \"#2456e6\"", name);
  an_rgb color;
  if (v->kind == N_FIELD && v->a->kind == N_NAME && !strcmp(v->a->name, "theme")) error_at(v->loc, help, "A Windows app has no `theme`");
  else if (text && !an_color_read(text, (long long)strlen(text), &color)) error_at(v->loc, help, "\"%s\" is not a color", text);
  else if (v->kind == N_INT || v->kind == N_FLOAT) error_at(v->loc, help, "`%s` needs a color", name);
  else check_as(v, &type_string);
}

static void check_window_key(Arg *a) {
  check_as(a->value, &type_string);
  const char *keys = fixed_text(a->value);
  int key = keys ? window_key(keys) : 0;
  if (!key) error_at(a->value->loc, "Write it like: key: \"Ctrl+S\", \"Ctrl+Shift+S\", \"Alt+1\" or \"F5\". F10 and Alt+F4 belong to Windows.", "This cannot be the `key` of a button");
  else if (key & 512 && !(key & 256) && strchr("ACVXZ", key & 255)) error_at(a->value->loc, "Take another letter.", "Text fields already use %s", keys);
}

// list(notes, row: (note) => note.title, bind: chosen) and table(["Name"], notes, row: (note) => [note.title]).
// `row` gives the text of one item, and runs only for the rows that can be seen.
static void check_window_list(Node *n, const ScreenPart *part, const char *allowed) {
  static const char *const names[] = {"columns", "rows", "items", "row", "label", "bind", "onOpen", "width", "height", "sort", "text", "group", "icon", "empty", "onSwipe", "letters"};
  enum { COLUMNS, ROWS, ITEMS, ROW, LABEL, BIND_TO, OPEN, WIDTH, HEIGHT, SORT, SECOND, GROUP, ICON, EMPTY, SWIPE, LETTERS, COUNT };
  Arg *given[COUNT] = {0};
  bool table = !strcmp(part->name, "table");
  const char *usage = table ? "Write it like: table([\"Name\", \"Price\"], items, row: (item) => [item.name, \"{item.price}\"])" : "Write it like: list(names), or: list(notes, row: (note) => note.title)";
  for (int i = 0; i < n->arg_count; i++) {
    Arg *a = &n->args[i];
    a->input = LOOK_LATER;
    if (!a->name) a->name = table && i < 2 ? names[i] : !table && !i ? "items" : "";
    int at = 0;
    while (at < COUNT && (strcmp(names[at], a->name) || !strstr(allowed, text_format(" %s ", names[at])))) at++;
    if (at < COUNT && !given[at]) {
      given[at] = a;
      continue;
    }
    check_as(a->value, NULL);
    if (at < COUNT) error_at(a->loc, "Remove one of them.", "`%s` is given twice", a->name);
    else if (!*a->name) error_at(a->value->loc, usage, "`%s` is not used correctly", part->name);
    else if (program->is_phone) error_at(a->loc, "On a phone, `list` can have: items, row, text, group, icon, letters, label, empty, bind, onOpen, onSwipe, width and height.", "`%s` has no `%s`", part->name, a->name);
    else error_at(a->loc, text_format("In a window, `%s` can have: %srow, label, bind, onOpen, %swidth and height.", part->name, table ? "columns, rows, " : "items, ", table ? "sort, " : ""), "`%s` has no `%s` in a window", part->name, a->name);
  }
  Arg *items = given[table ? ROWS : ITEMS];
  if (given[COLUMNS]) check_as(given[COLUMNS]->value, list_of(&type_string));
  if (given[LABEL]) check_as(given[LABEL]->value, &type_string);
  if (given[EMPTY]) check_as(given[EMPTY]->value, &type_string);
  if (given[WIDTH]) check_as(given[WIDTH]->value, &type_int);
  if (given[HEIGHT]) check_as(given[HEIGHT]->value, &type_int);
  if (given[SORT]) check_as(given[SORT]->value, &type_bool);
  if (given[LETTERS]) check_as(given[LETTERS]->value, &type_bool);
  Type *line = table ? list_of(&type_string) : &type_string, *item = NULL;
  if (!items || (table && !given[COLUMNS])) error_at(n->loc, usage, "`%s` needs %s", part->name, table ? "the names of its columns, and its rows" : "its items");
  if (items) {
    check_as(items->value, items->value->kind == N_LIST && !given[ROW] ? list_of(line) : NULL);
    Type *t = items->value->type;
    if (t && t->kind == TY_LIST) item = t->item;
    if (t && t->kind != TY_LIST && t->kind != TY_ERROR) error_at(items->value->loc, usage, "`%s` needs a list, not `%s`", part->name, t->name);
    else if (item && item->kind == TY_ERROR) item = NULL;
    else if (item && !given[ROW] && item != line) {
      error_at(items->value->loc, usage, "`%s` does not know which text to show for a `%s`", part->name, item->name);
      item = NULL;
    } else if (item && item->kind != TY_CLASS && item->kind != TY_STRING && item->kind != TY_LIST) {
      error_at(items->value->loc, "Make a list of text first, like: numbers.map((n) => \"{n}\")", "The items of a `%s` are objects or text, not `%s`", part->name, item->name);
      item = NULL;
    }
  }
  Type **inputs = mem(sizeof *inputs);
  *inputs = item;
  for (int i = ROW; i <= SWIPE; i++) {
    if (!given[i] || i == LABEL || i == EMPTY || (i > OPEN && i < SECOND)) continue;
    Node *v = given[i]->value;
    if (!item) {
      if (v->kind != N_LAMBDA) check_as(v, NULL);
      else v->type = &type_error;
    } else if (i == ROW || (i >= SECOND && i <= ICON)) {
      check_as(v, fn_type(inputs, 1, i == ROW ? line : &type_string, false));
      const Node *body = i == ICON && v->kind == N_LAMBDA ? v->fn->body : NULL, *last = body && body->item_count ? body->items[body->item_count - 1] : NULL;
      if (last && last->a && (last->kind == N_EXPR || last->kind == N_RETURN)) check_choice(last->a, "icon", icon_choices());
    }
    else if (i == OPEN || i == SWIPE) check_event(v, fn_type(inputs, 1, &type_nothing, false));
    else {
      check_bind(v, optional_of(item));
      if (v->kind == N_INDEX) error_at(v->loc, "Use a `state` of the window.", "In a window, `bind` cannot use a place in a list");
    }
  }
  check_place(n, part);
}

// image("logo.png"), sound.play("done.mp3"): a name that is written in the code goes into the program. Also both names of: dark ? "a.png" : "b.png"
static void keep_file(Node *n, bool sound) {
  if (n->kind == N_CONVERT) n = n->a;
  for (int i = 0; n->kind == N_IF && i < 2; i++) {
    const Node *block = i ? n->c : n->b, *last = block && block->item_count ? block->items[block->item_count - 1] : NULL;
    if (last && last->kind == N_EXPR) keep_file(last->a, sound);
  }
  const char *name = fixed_text(n);
  if (!name) return;
  size_t len = strlen(name);
  const char *end = len > 4 ? name + len - 4 : "";
  if (sound && strcasecmp(end, ".mp3") && strcasecmp(end, ".wav")) {
    error_at(n->loc, "Save the sound as a .mp3 or .wav file.", "An app can play mp3 and wav sounds");
    return;
  }
  if (!sound && strcasecmp(end, ".png") && strcasecmp(end, ".jpg") && strcasecmp(end, "jpeg") && strcasecmp(end, "webp")) {
    error_at(n->loc, "Save the picture as a .png, .jpg or .webp file.", "A window can show png, jpg and webp pictures");
    return;
  }
  if (strchr(name, ':') || *name == '/' || *name == '\\') {
    error_at(n->loc, sound ? "Put the sound beside your program, and write: sound.play(\"done.mp3\")" : "Put the picture beside your program, and write: image(\"logo.png\", label: \"Our logo\")", "The name of a %s starts at the folder of your program", sound ? "sound" : "picture");
    return;
  }
  if (!file_exists(text_format("%s%s", main_folder ? main_folder : "", name))) {
    error_at(n->loc, sound ? "The name starts at the folder of your main file, like: sound.play(\"sounds/done.mp3\")" : "The name starts at the folder of your main file, like: image(\"pictures/logo.png\", label: \"Our logo\")", "There is no %s `%s`", sound ? "sound" : "picture", name);
    return;
  }
  for (int i = 0; i < program->picture_count; i++) if (!strcmp(program->pictures[i], name)) return;
  LIST_ADD(program->pictures, program->picture_count, program->picture_cap, name);
}
void keep_picture(Node *n) { keep_file(n, false); }
void keep_sound(Node *n) { keep_file(n, true); }

// What can be in a menu, and where a menu can be.
static void check_menu_place(const Node *n, const ScreenPart *part) {
  const char *parent = around_count ? around[around_count - 1]->name : "";
  bool menu = !strcmp(part->name, "menu"), item = menu || !strcmp(part->name, "button") || !strcmp(part->name, "checkbox") || !strcmp(part->name, "divider");
  if (!strcmp(parent, "menu") && !item) error_at(n->loc, "A menu can have: button, checkbox, divider and another menu.", "`%s` cannot be in a menu", part->name);
  if (menu && *parent && strcmp(parent, "menu")) error_at(n->loc, "Write it directly in the window. It is always shown at the top.", "A `menu` cannot be inside `%s`", parent);
}

// drawer("My shop") { }: the menu of a whole screen. A screen has this or tabs at the bottom, not both.
static bool has_drawer, has_tabs;
void window_places(void) { has_drawer = has_tabs = false; }
static void check_drawer_place(const Node *n, const ScreenPart *part) {
  bool drawer = !strcmp(part->name, "drawer"), tabs = !around_count && !strcmp(part->name, "tabs");
  if (drawer && around_count) error_at(n->loc, "Write it directly in the screen.", "A `drawer` cannot be inside `%s`", around[around_count - 1]->name);
  else if (drawer && has_drawer) error_at(n->loc, "Put all its parts into one `drawer`.", "A screen can have only one `drawer`");
  else if ((drawer && has_tabs) || (tabs && has_drawer))
    error_at(n->loc, "For 3 to 5 places take `tabs`, for more take `drawer`. Inside a `tab` of the drawer, `tabs` can be used.", "A screen cannot have both `drawer` and `tabs`");
  if (drawer && !around_count) has_drawer = true;
  if (tabs) has_tabs = true;
}

bool uses_steps;

// What the `state` of a part holds.
static Type *bind_type(const char *part) {
  const char *name = text_format(" %s ", part);
  return strstr(" checkbox switch like sheet ", name) ? &type_bool : strstr(" slider stepper rating sensor ", name) ? &type_int : strstr(" chips tags ", name) ? list_of(&type_string) : !strcmp(part, "range") ? list_of(&type_int) : &type_string;
}

static void check_window_part(Node *n) {
  const ScreenPart *part = &screen_parts[n->op];
  const char *allowed = window_inputs(part->name);
  if (program->is_phone && (!strcmp(part->name, "table") || !strcmp(part->name, "menu"))) allowed = NULL;
  if (allowed) check_menu_place(n, part), check_drawer_place(n, part);
  if (allowed && (!strcmp(part->name, "list") || !strcmp(part->name, "table"))) {
    check_window_list(n, part, allowed);
    return;
  }
  bool given[32] = {0}, binds = find_input(part, "bind") >= 0;
  if (!strcmp(part->name, "sensor") && n->arg_count) {
    const char *kind = fixed_text(n->args[0].value);
    uses_steps |= !kind || !strcmp(kind, "steps");
  }
  int errors_before = error_count;
  if (!allowed) error_at(n->loc, WINDOW_PARTS, "`%s` does not work in a window yet", part->name);
  for (int i = 0; i < n->arg_count; i++) {
    Arg *a = &n->args[i];
    a->input = LOOK_FIXED;
    int at = a->name ? find_input(part, a->name) : i < part->in_order ? i : -1;
    const char *name = a->name ? a->name : at >= 0 ? part->inputs[at].name : NULL;
    bool ok = allowed && name && strstr(allowed, text_format(" %s ", name));
    if (name && !strcmp(name, "key") && program->is_phone && allowed) {
      check_as(a->value, NULL), a->input = LOOK_LATER;
      error_at(a->loc, "Leave it out.", "A phone has no keys for a `key`");
      continue;
    }
    if (!ok) {
      if (at >= 0 && (part->inputs[at].kind == PART_EVENT || part->inputs[at].kind >= PART_KEY)) check_input(&part->inputs[at], a, NULL);
      else check_as(a->value, NULL);
      if (!allowed) continue;
      Buf help = {0};
      buf_format(&help, "In a window, `%s` can have:%.*s.", part->name, (int)strlen(allowed) - 1, allowed);
      for (char *c = help.data + strcspn(help.data, ":") + 2; *c; c++) if (*c == ' ') *c = ','; // text,kind,...
      Buf nice = {0};
      for (const char *c = help.data; *c; c++) buf_format(&nice, *c == ',' && c[1] != ' ' ? ", " : "%c", *c);
      if (strlen(allowed) == 1) error_at(name ? a->loc : a->value->loc, text_format("Use it like: %s", part->usage), "In a window, `%s` takes no inputs", part->name);
      else if (!name) error_at(a->value->loc, text_format("Use it like: %s", part->usage), "`%s` is not used correctly", part->name);
      else if (binds && (!strcmp(name, "name") || !strcmp(name, "value") || !strcmp(name, "checked") || !strcmp(name, "required"))) error_at(a->loc, "Use `bind` with a `state`: it holds what is in the field, also at the start.", "A window sends no form, so `%s` has no `%s` here", part->name, name);
      else error_at(a->loc, nice.data, "`%s` has no `%s` in a window", part->name, name);
      continue;
    }
    for (int k = 0; k < i; k++) if (n->args[k].name && a->name && !strcmp(n->args[k].name, name)) error_at(a->loc, "Remove one of them.", "`%s` is given twice", name);
    if (!strcmp(name, "key")) {
      check_window_key(a);
      a->input = LOOK_LATER;
      continue;
    }
    if (at < 0 && !strcmp(name, "icon")) {
      check_as(a->value, &type_string);
      check_choice(a->value, "icon", icon_choices());
      a->input = LOOK_LATER;
      continue;
    }
    if (at < 0 && !strcmp(name, "onChange")) {
      check_event(a->value, fn_type(NULL, 0, &type_nothing, false));
      a->input = LOOK_LATER;
      continue;
    }
    if (at < 0 && !strcmp(name, "floating")) {
      check_as(a->value, &type_bool);
      a->input = LOOK_LATER;
      continue;
    }
    if (at < 0 && (!strcmp(name, "suggest") || !strcmp(name, "moves"))) {
      check_as(a->value, *name == 's' ? list_of(&type_string) : &type_string);
      a->input = LOOK_LATER;
      continue;
    }
    if (at < 0) { // gap, padding, width, color or background
      if (!strcmp(name, "color") || !strcmp(name, "background")) check_window_color(name, a);
      else check_as(a->value, &type_int);
      a->input = LOOK_LATER;
      continue;
    }
    if (given[at]) error_at(a->loc, "Remove one of them.", "`%s` is given twice", name);
    given[at] = true;
    a->input = at;
    check_input(&part->inputs[at], a, bind_type(part->name));
    if (!strcmp(part->name, "player") && !strcmp(name, "src")) keep_sound(a->value);
    else if (!strcmp(name, "photos")) {
      uses_image = uses_std = true;
      for (int k = 0; a->value->kind == N_LIST && k < a->value->item_count; k++) keep_picture(a->value->items[k]);
    } else if (!strcmp(name, "src") || !strcmp(name, "image") || !strcmp(name, "before") || !strcmp(name, "after")) uses_image = uses_std = true, keep_picture(a->value);
    if (!strcmp(name, "bind") && a->value->kind == N_INDEX) error_at(a->value->loc, "Use the field of an object, like: bind: item.name", "In a window, `bind` cannot use a place in a list");
    const char *type = !strcmp(name, "type") ? fixed_text(a->value) : NULL;
    if (type && !program->is_phone && (!strcmp(type, "date") || !strcmp(type, "time"))) error_at(a->value->loc, "Use a normal field, and read the text later.", "An `input` for a %s does not work in a window yet", type);
  }
  for (int i = 0; part->inputs[i].name && errors_before == error_count; i++)
    if (part->inputs[i].needed && !given[i]) error_at(n->loc, text_format("Use it like: %s", part->usage), "`%s` needs `%s`", part->name, part->inputs[i].name);
  if (!strcmp(part->name, "banner") && errors_before == error_count && has_input(part, given, "button") != has_input(part, given, "onClick"))
    error_at(n->loc, text_format("Use it like: %s", part->usage), "A `banner` with a button needs both `button` and `onClick`");
  if (binds && errors_before == error_count && !has_input(part, given, "bind"))
    error_at(n->loc, !strcmp(part->name, "checkbox") ? "Write it like: state done = false, and: checkbox(label: \"Done\", bind: done)" : !strcmp(part->name, "switch") ? "Write it like: state news = true, and: switch(label: \"News\", bind: news)" : !strcmp(part->name, "select") ? "Write it like: state size = \"Small\", and: select(label: \"Size\", options: sizes, bind: size)" : !strcmp(part->name, "textarea") ? "Write it like: state notes = \"\", and: textarea(label: \"Notes\", bind: notes)" : !strcmp(part->name, "input") ? "Write it like: state word = \"\", and: input(label: \"Word\", bind: word)" : text_format("Give it a `state`, like: %s", part->usage), "In a window, `%s` needs `bind`", part->name);
  if (allowed) check_place(n, part);
}
