// The events that each part of a page can have: box(onHover: () => { }), image("/a.jpg", onLoad: ...). Part of style.c.
// The function gets the values in `gives`, and can leave out the last ones or all of them.

typedef struct {
  const char *name, *gives; // x: a place, h: the keys that are held, t: a text, n: a number
  const char *parts;        // NULL: all of them
} PartEvent;

static const PartEvent part_events[] = {
  {"onClick", "xxh", NULL}, {"onDoubleClick", "xxh", NULL}, {"onRightClick", "xxh", NULL}, {"onLongPress", "xx", NULL},
  {"onHover", "", NULL}, {"onLeave", "", NULL}, {"onMove", "xxh", NULL}, {"onPress", "xxh", NULL}, {"onRelease", "xxh", NULL}, {"onSwipe", "t", NULL},
  {"onKey", "th", NULL}, {"onFocus", "", NULL}, {"onBlur", "", NULL}, {"onPaste", "t", NULL},
  {"onChange", "", " input textarea select radio checkboxes dateRange checkbox switch "},
  {"onScroll", "nn", NULL}, {"onSeen", "", NULL}, {"onReorder", "nn", " column row grid box "},
  {"onLoad", "", " image avatar "}, {"onError", "", " image avatar video "}, {"onPlay", "", " video "}, {"onPause", "", " video "}, {"onEnd", "", " video "},
  {0},
};
static const char *const often[] = {"onChange", "onMove", "onScroll", "onKey", NULL}; // these can have `wait` and `most`

const char *event_name(int i) { return part_events[i].name; } // for the editor
bool event_fits(int i, const char *part) { return !part_events[i].parts || strstr(part_events[i].parts, text_format(" %s ", part)); }

static bool is_event_word(const char *name) {
  if (!strcmp(name, "wait") || !strcmp(name, "most") || !strcmp(name, "only")) return true;
  for (int i = 0; part_events[i].name; i++) if (!strcmp(part_events[i].name, name)) return true;
  return false;
}

// The names of JavaScript, and what they are here.
static const char *event_help(const char *name) {
  static const char *const other[][2] = {
    {"onDblClick", "onDoubleClick"}, {"onContextMenu", "onRightClick"}, {"onMouseEnter", "onHover"}, {"onMouseOver", "onHover"}, {"onPointerEnter", "onHover"},
    {"onMouseLeave", "onLeave"}, {"onMouseOut", "onLeave"}, {"onPointerLeave", "onLeave"}, {"onMouseMove", "onMove"}, {"onPointerMove", "onMove"}, {"onTouchMove", "onMove"},
    {"onMouseDown", "onPress"}, {"onPointerDown", "onPress"}, {"onTouchStart", "onPress"}, {"onMouseUp", "onRelease"}, {"onPointerUp", "onRelease"}, {"onTouchEnd", "onRelease"},
    {"onKeyDown", "onKey"}, {"onKeyUp", "onKey"}, {"onKeyPress", "onKey"}, {"onInput", "onChange"}, {"onEnded", "onEnd"}, {"onVisible", "onSeen"}, {"onSort", "onReorder"},
    {"debounce", "wait"}, {"delay", "wait"}, {"throttle", "most"}, {"stop", "only"}};
  for (size_t i = 0; i < sizeof other / sizeof *other; i++) {
    const char *a = other[i][0], *b = name;
    while (*a && (*a | 32) == (*b | 32)) a++, b++;
    if (!*a && !*b) return text_format("Write `%s`.", other[i][1]);
  }
  const char *best = NULL;
  int limit = 4;
  if (strncmp(name, "on", 2)) return NULL;
  for (int i = 0; part_events[i].name; i++) closer(name, part_events[i].name, &best, &limit);
  return best ? text_format("Did you mean `%s`?", best) : "Events are: onClick, onDoubleClick, onRightClick, onLongPress, onHover, onLeave, onMove, onPress, onRelease, onSwipe, onKey, onFocus, onBlur, onPaste, onChange, onScroll, onSeen, onReorder, onLoad, onError, onPlay, onPause and onEnd.";
}

// A function that takes the first values, or none.
static void check_event_values(Node *f, const char *gives) {
  static Type *types[4];
  int most = (int)strlen(gives), count = most;
  for (int i = 0; i < most; i++) types[i] = gives[i] == 'x' || gives[i] == 'n' ? &type_int : &type_string;
  if (inputs_of_event(f) >= 0 && inputs_of_event(f) < most) count = inputs_of_event(f);
  Type **inputs = mem(sizeof *inputs * (size_t)(count + 1));
  memcpy(inputs, types, sizeof *inputs * (size_t)count);
  check_event(f, fn_type(inputs, count, &type_nothing, false));
}

static void check_part_event(const Node *n, const ScreenPart *part, Arg *a) {
  a->input = LOOK_EVENT;
  if (!strcmp(a->name, "only")) { check_as(a->value, &type_bool); return; }
  if (!strcmp(a->name, "wait") || !strcmp(a->name, "most")) {
    check_as(a->value, &type_int);
    if (a->value->kind == N_INT && strtoll(a->value->name, NULL, 10) > 60000) error_at(a->value->loc, "1000 is one second.", "`%s` can be at most 60000 milliseconds", a->name);
    bool useful = false;
    for (int i = 0; i < n->arg_count; i++) for (int k = 0; often[k]; k++) useful |= n->args[i].name && !strcmp(n->args[i].name, often[k]);
    if (!useful) error_at(a->loc, text_format("Write it like: input(\"Search\", bind: word, onChange: search, %s: 300)", a->name), "`%s` belongs to onChange, onMove, onScroll or onKey", a->name);
    return;
  }
  int i = 0;
  while (strcmp(part_events[i].name, a->name)) i++;
  if (!event_fits(i, part->name)) {
    const char *names = part_events[i].parts + 1;
    a->value->type = &type_error;
    error_at(a->loc, text_format("It works with: %.*s.", (int)strlen(names) - 1, names), "`%s` has no `%s`", part->name, a->name);
    return;
  }
  bool bound = false;
  for (int k = 0; k < n->arg_count; k++) bound |= n->args[k].name && !strcmp(n->args[k].name, "bind");
  if (!strcmp(a->name, "onChange") && !bound) error_at(a->loc, text_format("Write it like: %s(..., bind: word, onChange: () => search(word))", part->name), "`onChange` needs `bind`, because the new value is in that `state`");
  check_event_values(a->value, part_events[i].gives);
}

// shortcut "Ctrl+S" { save() }
void check_shortcut(const Node *text) {
  static const char *const help = "Write it like: shortcut \"Ctrl+S\" { save() }, or: shortcut \"Escape\" { close() }";
  static const char *const keys = " Enter Escape Tab Space Backspace Delete Insert Home End PageUp PageDown ArrowUp ArrowDown ArrowLeft ArrowRight F1 F2 F3 F4 F5 F6 F7 F8 F9 F10 F11 F12 ";
  const char *s = fixed_text(text), *at = s;
  if (!s) { error_at(text->loc, help, "`shortcut` needs the keys as a plain text"); return; }

  static const char *const held[] = {"Ctrl+", "Shift+", "Alt+"};
  for (int i = 0; i < 3; i++) if (!strncmp(at, held[i], strlen(held[i])) && at[strlen(held[i])]) at += strlen(held[i]);
  bool one = *at && (unsigned char)*at > ' ' && !at[1]; // one sign
  if ((!one && (!*at || strchr(at, ' ') || strchr(at, '+') || !strstr(keys, text_format(" %s ", at)))) || (one && *at >= 'a' && *at <= 'z'))
    error_at(text->loc, one ? text_format("Write the letter large: \"%.*s%c\"", (int)(at - s), s, *at - 32) : "First Ctrl, then Shift, then Alt, then one key: \"Ctrl+Shift+P\", \"Alt+N\", \"Escape\", \"F2\", \"ArrowUp\", \"?\".", "\"%s\" is not a shortcut", s);
  static const char *const browser[] = {"Ctrl+T", "Ctrl+N", "Ctrl+W", "Ctrl+Shift+N", "Ctrl+Shift+T", "Ctrl+Shift+W", "F11", "F12"};
  for (size_t i = 0; i < sizeof browser / sizeof *browser; i++) if (!strcmp(s, browser[i])) warn_at(text->loc, "Choose other keys, such as \"Alt+N\".", "Browsers keep \"%s\" for themselves", s);

}
