// Windows apps, as C. Part of generate.c. The functions that this calls are in runtime/window.h

// Each `computed` is worked out again when it is read, because an event can have changed what it is made of.
static void window_computed(const Var *var) { EMIT("win_count%d(%s);\n", var->id, var_name(var->window->this_var)); }

static void set_window_field(const Var *var, Node *from) {
  const char *c = take(value(from), from->type), *place = var_name(var);
  if (!is_counted(var->type)) {
    EMIT("%s = %s;\n", place, c);
    return;
  }
  const char *old = new_name();
  EMIT("%s %s = %s;\n%s = %s;\n", c_type(var->type), old, place, place, c);
  release((Held){old, is_text(var->type)});
}

static const char *window_value(const Node *n, const Value *all, const char *name, const char *normal) {
  const ScreenPart *part = &screen_parts[n->op];
  for (int i = 0; i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    const char *given = a->input >= 0 ? part->inputs[a->input].name : a->name;
    if (given && !strcmp(given, name)) return all[i].c;
  }
  return normal;
}

// What `bind` shows and changes: the object, and the place in it.
static const char *window_bind(Node *n, Value *object) {
  if (n->kind == N_NAME) return text_format("(an_head *)%s, &%s", var_name(n->var->window->this_var), var_name(n->var));
  *object = value(n->a);
  return text_format("(an_head *)%s, &%s", object->c, field_place(object->c, n->a->type->class, n->name));
}

// slider(...), chart(...) and all the others that only a phone has. They go to the program in one way, see an_pane_much in runtime/window_extra.h
static const char *const more_parts = " slider stepper rating choice radio chips tags like slideTo refresh sensor ring progress counter done ticker loading badge alert spark heat chart qr avatar avatars bubble steps banner calendar timeline gallery player countdown range compare cover ";

static void window_more(const Node *n, const Value *all, int site, const char *bound) {
  const char *name = screen_parts[n->op].name;
  bool few = !strcmp(name, "steps"), banner = !strcmp(name, "banner"), cover = !strcmp(name, "cover");
  const char *text = banner || cover ? window_value(n, all, "title", "NULL") : window_value(n, all, "text", window_value(n, all, !strcmp(name, "avatar") ? "name" : "title", "NULL"));
  EMIT("an_pane_more(%d, &(an_pane_much){.name = \"%s\", .text = %s, .label = %s, .kind = %s, .image = %s", site, name, text, window_value(n, all, banner ? "text" : "label", "NULL"), window_value(n, all, banner ? "button" : cover ? "text" : !strcmp(name, "compare") ? "after" : "kind", "NULL"),
    window_value(n, all, banner ? "icon" : cover || !strcmp(name, "player") ? "src" : !strcmp(name, "compare") ? "before" : "image", "NULL"));
  EMIT(", .value = (double)%s, .min = (double)%s, .max = (double)%s, .step = (double)%s", window_value(n, all, few ? "at" : !strcmp(name, "countdown") ? "until" : "value", "0"), window_value(n, all, "min", "0"), window_value(n, all, "max", !strcmp(name, "rating") ? "5" : !strcmp(name, "stepper") ? "1000000" : "100"), window_value(n, all, "step", "1"));
  EMIT(", .texts = %s, .numbers = %s", window_value(n, all, !strcmp(name, "gallery") ? "photos" : "options", !strcmp(name, "avatar") ? "NULL" : window_value(n, all, "names", "NULL")), window_value(n, all, "values", "NULL"));
  EMIT(", .disabled = %s, .on = %s, .event = (an_head *)%s", window_value(n, all, "disabled", "false"), window_value(n, all, "mine", "false"), window_value(n, all, "onClick", "NULL"));
  if (!strcmp(name, "timeline") || !strcmp(name, "calendar")) EMIT(", .also = %s", window_value(n, all, *name == 't' ? "times" : "marks", "NULL"));
  if (bound) {
    const char *place = strstr(bound, ", &");
    EMIT(", .set = '%c', .object = %.*s, .place = %s", strstr(" slider stepper rating sensor ", text_format(" %s ", name)) ? 'i' : !strcmp(name, "range") ? 'r' : !strcmp(name, "like") ? 'b' : !strcmp(name, "chips") || !strcmp(name, "tags") ? 'l' : 's', (int)(place - bound), bound, place + 2);
  }
  EMIT("});\n");
}

static Value window_part(Node *n) {
  const char *name = screen_parts[n->op].name, *bound = NULL;
  Value *all = mem(sizeof *all * (size_t)(n->arg_count + 1)), object = {"", PLAIN};
  Node *owner = NULL;
  for (int i = 0; i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    if (a->input >= 0 ? screen_parts[n->op].inputs[a->input].kind == PART_BIND : a->name && !strcmp(a->name, "bind")) {
      bound = window_bind(a->value, &object);
      if (a->value->kind == N_FIELD) owner = a->value->a;
    } else all[i] = value(a->value);
  }
#define GIVEN(name, normal) window_value(n, all, name, normal)
  int site = next_id++, key = 0;
  const char *keys = NULL;
  for (int i = 0; i < n->arg_count; i++)
    if (n->args[i].name && !strcmp(n->args[i].name, "key")) keys = n->args[i].value->items[0]->name, key = window_key(keys);
  const char *shortcut = text_format("%d, %s%s%s", key, keys ? "\"" : "", keys ? keys : "NULL", keys ? "\"" : "");
  const char *width = GIVEN("width", "0"), *disabled = GIVEN("disabled", "false"), *label = GIVEN("label", "NULL");
  const char *ink = GIVEN("color", NULL), *behind = GIVEN("background", NULL);
  if (ink || behind) EMIT("an_pane_look(%s, %s);\n", ink ? ink : "NULL", behind ? behind : "NULL"); // for the next part
  const char *icon = GIVEN("icon", NULL);
  if (icon && (!strcmp(name, "button") || !strcmp(name, "tab"))) EMIT("an_pane_icon_next(%s);\n", icon);
  if (phone_words && !strcmp(name, "list")) EMIT("an_pane_list_more((an_head *)%s, (an_head *)%s, %s, (an_head *)%s, (an_head *)%s);\n", GIVEN("text", "NULL"), GIVEN("icon", "NULL"), GIVEN("empty", "NULL"), GIVEN("group", "NULL"), GIVEN("onSwipe", "NULL"));
  if (GIVEN("letters", NULL)) EMIT("an_pane_letters_next(%s);\n", GIVEN("letters", NULL));
  if (GIVEN("floating", NULL)) EMIT("an_pane_floating_next(%s);\n", GIVEN("floating", NULL));
  const char *suggest = GIVEN("suggest", NULL), *moves = GIVEN("moves", NULL);
  if (suggest) EMIT("an_pane_suggest_next(%s);\n", suggest);
  if (moves) EMIT("an_pane_moves_next(%s);\n", moves);
  if (!strcmp(name, "column") || !strcmp(name, "row")) EMIT("an_pane_place(%s, %d, %s, %s, %s);\n", *name == 'r' ? "true" : "false", site, GIVEN("gap", "3"), GIVEN("padding", behind ? "3" : "0"), width);
  else if (!strcmp(name, "text")) EMIT("an_pane_text(%d, %s, 0, %s);\n", site, GIVEN("text", ""), width);
  else if (!strcmp(name, "heading")) EMIT("an_pane_text(%d, %s, an_pane_level_of(%s), %s);\n", site, GIVEN("text", ""), GIVEN("level", "1"), width);
  else if (!strcmp(name, "button")) EMIT("an_pane_button(%d, %s, %s, %s, (an_head *)%s, %s, %s);\n", site, GIVEN("text", ""), GIVEN("kind", "NULL"), disabled, GIVEN("onClick", "NULL"), width, shortcut);
  else if (!strcmp(name, "input")) EMIT("an_pane_input(%d, %s, %s, %s, %s, %s, %s);\n", site, label, GIVEN("type", "NULL"), GIVEN("placeholder", "NULL"), disabled, bound, width);
  else if (!strcmp(name, "textarea")) EMIT("an_pane_textarea(%d, %s, %s, %s, %s, %s);\n", site, label, GIVEN("rows", "0"), disabled, bound, width);
  else if (!strcmp(name, "tabs")) EMIT("an_pane_tabs(%d);\n", site);
  else if (!strcmp(name, "drawer")) EMIT("an_pane_drawer(%d, %s, %s);\n", site, GIVEN("title", ""), GIVEN("text", "NULL"));
  else if (!strcmp(name, "tab")) EMIT("bool tab%d = an_pane_tab(%d, %s);\n", site, site, GIVEN("title", ""));
  else if (!strcmp(name, "checkbox")) EMIT("an_pane_checkbox(%d, %s, %s, %s, %s);\n", site, label, disabled, bound, shortcut);
  else if (!strcmp(name, "select")) EMIT("an_pane_select(%d, %s, %s, %s, %s, %s);\n", site, label, GIVEN("options", ""), disabled, bound, width);
  else if (!strcmp(name, "image")) EMIT("an_pane_image(%d, %s, %s, %s);\n", site, GIVEN("src", ""), label, width);
  else if (!strcmp(name, "menu")) EMIT("an_pane_menu(%d, %s);\n", site, GIVEN("name", ""));
  else if (!strcmp(name, "switch")) EMIT("an_pane_switch(%d, %s, %s, %s, (an_head *)%s);\n", site, label, disabled, bound, GIVEN("onChange", "NULL"));
  else if (!strcmp(name, "card")) EMIT("an_pane_card(%d, %s, %s);\n", site, GIVEN("title", "NULL"), GIVEN("gap", "3"));
  else if (!strcmp(name, "icon")) EMIT("an_pane_icon(%d, %s, %s);\n", site, GIVEN("name", ""), label);
  else if (!strcmp(name, "item")) EMIT("an_pane_entry(%d, %s, %s, %s, %s, (an_head *)%s);\n", site, GIVEN("title", ""), GIVEN("text", "NULL"), GIVEN("icon", "NULL"), GIVEN("image", "NULL"), GIVEN("onClick", "NULL"));
  else if (!strcmp(name, "stat")) EMIT("an_pane_stat(%d, %s, %s, %s, %s);\n", site, label, GIVEN("value", ""), GIVEN("change", NULL) ? "true" : "false", GIVEN("change", "0"));
  else if (!strcmp(name, "shimmer")) EMIT("an_pane_shimmer(%d);\n", site);
  else if (!strcmp(name, "tour")) EMIT("an_pane_tour(%s);\n", GIVEN("steps", ""));
  else if (!strcmp(name, "divider")) EMIT("an_pane_divider(%d);\n", site);
  else if (!strcmp(name, "grid") || !strcmp(name, "shelf")) EMIT("an_pane_cells(%d, %s);\n", site, *name == 'g' ? GIVEN("columns", "2") : "0");
  else if (!strcmp(name, "sheet")) EMIT("bool tab%d = an_pane_sheet(%d, %s, %s);\n", site, site, GIVEN("title", "NULL"), bound);
  else if (!strcmp(name, "accordion")) EMIT("bool tab%d = an_pane_opens(%d, %s, %s);\n", site, site, GIVEN("title", ""), GIVEN("open", "false"));
  else if (strstr(more_parts, text_format(" %s ", name))) window_more(n, all, site, bound);
  else if (!strcmp(name, "list") || !strcmp(name, "table")) {
    const Type *item = NULL;
    for (int i = 0; i < n->arg_count; i++) if (!strcmp(n->args[i].name, "rows") || !strcmp(n->args[i].name, "items")) item = n->args[i].value->type->item;
    EMIT("an_pane_list(%d, %s, %s, %s, (an_head *)%s, %s, (an_head *)%s, %s, %s, %s, %s, %s);\n", site, GIVEN("columns", "NULL"), GIVEN(*name == 't' ? "rows" : "items", ""), is_text(item) ? "true" : "false",
         GIVEN("row", "NULL"), bound ? bound : "NULL, NULL", GIVEN("onOpen", "NULL"), label, width, GIVEN("height", "0"), *name == 't' ? "true" : "false", GIVEN("sort", "true"));
  }
#undef GIVEN
  if (owner) done_with(object, owner->type);
  for (int i = n->arg_count - 1; i >= 0; i--) if (all[i].c) done_with(all[i], n->args[i].value->type);
  bool tab = !strcmp(name, "tab") || !strcmp(name, "sheet") || !strcmp(name, "accordion");
  if (tab) EMIT("if (tab%d) {\n", site); // the others are not made
  if (n->b) block(n->b), EMIT(!strcmp(name, "tabs") || !strcmp(name, "drawer") ? "an_pane_tabs_end();\n" : "an_pane_leave();\n");
  if (tab) EMIT("}\n");
  return (Value){"", PLAIN};
}

// timer 1000 { seconds += 1 }
static const char *live_key(const char *key, const char *given, Type *t) { // a number for a value, to see that it changed
  const char *copy = new_name();
  EMIT("%s %s = %s;\n%s = an_win_live_key(%s, %s, &%s);\n", c_type(t), copy, given, key, key, type_ref(t), copy);
  return key;
}

// live orders = ..., after its first value. And: watch orders { }
static void window_follow(Node *n, const Var *var) {
  const char *key = new_name();
  int before = held_count;
  EMIT("uint64_t %s = 1469598103934665603u;\n", key);
  if (!n->is_live) {
    Value v = value(n->a);
    live_key(key, v.c, n->a->type);
    done_with(v, n->a->type);
  } else for (int i = 0; i < var->need_count; i++) {
    Node read = {.kind = N_NAME, .name = var->needs[i]->name, .loc = n->loc, .var = var->needs[i], .type = var->needs[i]->type};
    if (!var->needs[i]->window || plain(read.type)->kind == TY_FN) continue;
    Value v = value(&read);
    live_key(key, v.c, read.type);
    done_with(v, read.type);
  }
  Value run = value(n->b);
  EMIT("an_pane_live(%d, %s, (an_head *)%s, %s);\n", next_id++, key, run.c, n->is_live ? "false" : "true");
  done_with(run, n->b->type);
  release_down_to(before);
}

static void window_timer(Node *n) {
  if (n->is_live || !n->flag) {
    window_follow(n, n->is_live ? n->b->fn->body->items[0]->b->var : NULL);
    return;
  }
  Value every = value(n->a), run = value(n->b);
  EMIT("an_pane_timer(%d, %s, (an_head *)%s);\n", next_id++, every.c, run.c);
  done_with(run, n->b->type);
  done_with(every, n->a->type);
}

static int notice_kind(const Input *input) { // the letters of an_open_make
  int kind = input->type->kind;
  return kind == TY_STRING ? !strcmp(input->name, "answer") || !strcmp(input->name, "shared") ? 'a' : 's' : kind == TY_BOOL ? 'b' : kind == TY_TIME ? 't' : 'i';
}

static const char *notice_kinds(const Fn *fn) {
  char *kinds = mem((size_t)fn->input_count + 1);
  for (int i = 0; i < fn->input_count; i++) kinds[i] = (char)notice_kind(&fn->inputs[i]);
  return kinds;
}

// open: Details(note.id), as text
static Value notice_open(Node *call) {
  const Fn *fn = call->fn;
  Value *inputs = inputs_of(call, fn);
  const char *name = new_name();
  EMIT("an_str *%s = an_open_make(\"%s\", \"%s\", (const an_open_part[]){", name, fn->name, notice_kinds(fn));
  for (int i = 0; i < fn->input_count; i++) EMIT(fn->inputs[i].type->kind == TY_STRING ? "{.text = %s}, " : "{.number = %s}, ", inputs[i].c);
  EMIT("{0}});\n");
  for (int i = fn->input_count - 1; i >= 0; i--) done_with(inputs[i], fn->inputs[i].type);
  return hold(name, &type_string);
}

// Opens a screen from that text, also in an app that has just started
static void notice_screens(const Program *p) {
  bool any = false;
  for (int i = 0; i < p->window_count; i++) any |= p->windows[i]->from_notice;
  if (!any) return;
  EMIT("\nstatic void open_notice(const an_open_from *from) {\nint64_t n[13];\nan_str *s[13];\n(void)n, (void)s;\n");
  for (int i = 0; i < p->window_count; i++) {
    const Fn *w = p->windows[i];
    if (!w->from_notice) continue;
    int id = w->hidden->id;
    EMIT("if (an_open_read(from, \"%s\", \"%s\", n, s)) {\nan_head *w = an_new(%s, sizeof(c%d));\n", w->name, notice_kinds(w), type_ref(w->hidden->type), id);
    for (int k = 0; k < w->input_count; k++) EMIT("((c%d *)w)->f_%s = %s[%d];\n", id, w->inputs[k].name, w->inputs[k].type->kind == TY_STRING ? "s" : "n", k);
    EMIT("an_win_open(w, win_make%d, win_show%d);\nreturn;\n}\n", id, id);
  }
  EMIT("}\n");
}

// every 15 minutes on phone { }
static void phone_work(const Program *p) {
  if (!p->phone_job_count) return;
  for (int i = 0; i < p->phone_job_count; i++) {
    start_code(p->phone_jobs[i], &type_nothing);
    EMIT("\nstatic void phone_job%d(void) ", i);
    block(p->phone_jobs[i]->body);
  }
  EMIT("\nstatic const an_phone_job phone_jobs[] = {");
  for (int i = 0; i < p->phone_job_count; i++) EMIT("{phone_job%d, %d}, ", i, p->phone_jobs[i]->seconds);
  EMIT("};\n");
}

static void notice_ready(const Program *p) {
  if (p->phone_job_count) EMIT("an_phone_jobs = phone_jobs, an_phone_job_count = %d;\n", p->phone_job_count);
  for (int i = 0; i < p->window_count; i++) if (p->windows[i]->from_notice) { EMIT("an_open_screen = open_notice;\n"); break; }
  if (p->takes_shared) {
    Value v = notice_open(p->takes_shared);
    EMIT("an_app_shared(%s);\n", v.c), done_with(v, &type_string);
  }
  for (int i = 0; i < p->shortcut_count; i++) {
    Value v = notice_open(p->shortcuts[i].screen);
    EMIT("an_app_shortcut("), c_string(out, p->shortcuts[i].name), EMIT(", %s);\n", v.c), done_with(v, &type_string);
  }
  if (p->app_update) EMIT("an_app_update("), c_string(out, p->app_update), EMIT(", "), c_string(out, app_number()), EMIT(");\n");
  if (p->is_phone) EMIT("an_app_phone(%d, %d);\n", p->shortcut_count, p->lock_after - 1);
}

static Value notify_word(Node *n) {
  Value v[14] = {{0}};
  const char *every = n->op ? text_format("'%c'", n->op) : "0";
  for (int i = 0; i < n->arg_count; i++) if (n->args[i].input != 4) v[n->args[i].input] = n->args[i].input == 5 ? notice_open(n->args[i].value) : value(n->args[i].value);
  const char *news = text_format("&(an_notice){.name = %s, .title = %s, .text = %s, .open = %s, .kind = %s, .quiet = %s, .image = %s, .progress = %s, .buttons = %s, .reply = %s}", v[2].c ? v[2].c : "NULL", v[0].c, v[1].c ? v[1].c : "NULL",
    v[5].c ? v[5].c : "NULL", v[6].c ? v[6].c : "NULL", v[7].c ? v[7].c : "false", v[8].c ? v[8].c : "NULL", v[9].c ? v[9].c : "-1", v[10].c ? v[10].c : "NULL", v[11].c ? v[11].c : "NULL");
  for (int i = 0; i < 4; i++) if (!v[i].c) v[i].c = "NULL";
  if (n->builtin == B_NOTIFY) EMIT("an_notify(%s);\n", news);
  else if (n->builtin == B_REMIND) EMIT("an_remind(%s, %s, %s);\n", news, v[3].c, every);
  else if (n->builtin == B_TOAST) EMIT("an_toast(%s, (an_head *)%s, %s);\n", v[0].c, v[12].c ? v[12].c : "NULL", v[13].c ? v[13].c : "NULL");
  else if (n->builtin == B_SPEAK) EMIT("an_device_speak(%s);\n", v[0].c);
  else if (n->builtin == B_CELEBRATE) EMIT("an_celebrate();\n");
  else if (n->builtin == B_COPY || n->builtin == B_SHARE) EMIT("an_device_%s(%s);\n", n->builtin == B_COPY ? "copy" : "share", v[0].c);
  else if (n->builtin == B_PRINT_PAGE) EMIT("an_device_print(%s, %s);\n", v[0].c, v[1].c);
  else EMIT("an_remind_stop(%s);\n", v[0].c);
  for (int i = n->arg_count - 1; i >= 0; i--) if (n->args[i].input != 4) done_with(v[n->args[i].input], n->args[i].input == 5 ? &type_string : n->args[i].value->type);
  return (Value){"", PLAIN};
}

static Value window_word(Node *n) {
  if (n->builtin >= B_NOTIFY) return notify_word(n);
  if (n->builtin == B_CHOOSE_FILE || n->builtin == B_CHOOSE_SAVE_FILE) {
    Value *all = mem(sizeof *all * (size_t)(n->arg_count + 1));
    for (int i = 0; i < n->arg_count; i++) all[i] = value(n->args[i].value);
    const char *path = new_name();
    EMIT("an_str *%s = an_choose_file(%s, %d, (const an_str *[]){", path, n->builtin == B_CHOOSE_FILE ? "false" : "true", n->arg_count);
    for (int i = 0; i < n->arg_count; i++) EMIT("%s, ", all[i].c);
    EMIT("NULL});\n");
    for (int i = n->arg_count - 1; i >= 0; i--) done_with(all[i], &type_string);
    return hold(path, &type_string);
  }
  if (n->builtin == B_CAMERA || n->builtin == B_CHOOSE_PHOTO || n->builtin == B_RECORD || n->builtin == B_LISTEN) {
    const char *path = new_name();
    EMIT("an_str *%s = %s();\n", path, n->builtin == B_LISTEN ? "an_device_listen" : n->builtin == B_CAMERA ? "an_camera" : n->builtin == B_RECORD ? "an_record" : "an_choose_photo");
    return hold(path, &type_string);
  }
  if (n->builtin == B_PLACE) {
    const char *place = new_name(), *type = type_ref(place_class.type);
    int id = place_class.id;
    EMIT("double %s_a = 0, %s_b = 0;\nint64_t %s_c = 0;\nan_head *%s = NULL;\n", place, place, place, place);
    EMIT("if (an_device_place(&%s_a, &%s_b, &%s_c)) {\n%s = an_new(%s, sizeof(c%d));\n", place, place, place, place, type, id);
    EMIT("((c%d *)%s)->f_latitude = %s_a, ((c%d *)%s)->f_longitude = %s_b, ((c%d *)%s)->f_within = %s_c;\n}\n", id, place, place, id, place, place, id, place, place);
    return hold(place, place_class.type);
  }
  Value a = n->arg_count ? value(n->args[0].value) : (Value){"", PLAIN}, b = n->arg_count > 1 ? value(n->args[1].value) : (Value){"", PLAIN};
  const char *answer = "";
  switch (n->builtin) {
    case B_WIN_TITLE: EMIT("an_pane_title(%s, %s);\n", a.c, *b.c ? b.c : "false"); break;
    case B_WIN_SIZE: EMIT("an_pane_size(%s, %s, %d);\n", a.c, b.c, place_of(n->loc.pos)); break;
    case B_WIN_DARK: EMIT("an_pane->want_dark = %s;\n", a.c); break;
    case B_WIN_CLOSE: EMIT("an_win_close(%s);\n", var_name(n->var)); break;
    case B_SOUND_PLAY: EMIT("an_sound_play(%s);\n", a.c); break;
    case B_SOUND_STOP: EMIT("an_sound_stop();\n"); break;
    case B_BUZZ: EMIT("an_device_buzz();\n"); break;
    case B_STAY_ON: EMIT("an_pane->want_on = %s;\n", a.c); break;
    case B_TURNED: EMIT("an_pane->want_turned = %s;\n", a.c); break;
    case B_LIGHT: EMIT("an_pane->want_light = %s;\n", a.c); break;
    case B_SAVING_POWER: answer = new_name(), EMIT("bool %s = an_device_saving_power();\n", answer); break;
    case B_BACKUP: answer = new_name(), EMIT("bool %s = an_phone_backup();\n", answer); break;
    case B_RESTORE: answer = new_name(), EMIT("bool %s = an_phone_restore();\n", answer); break;
    case B_CAN_NOTIFY: answer = new_name(), EMIT("bool %s = an_device_can_notify();\n", answer); break;
    case B_UNLOCK: answer = new_name(), EMIT("bool %s = an_device_unlock(%s);\n", answer, a.c); break;
    case B_MESSAGE: EMIT("an_message(%s);\n", a.c); break;
    default:
      answer = new_name();
      EMIT("bool %s = an_confirm(%s);\n", answer, a.c);
  }
  if (n->arg_count) done_with(a, n->args[0].value->type);
  return (Value){answer, PLAIN};
}

// Details(note).open()
static Value open_window(Node *n) {
  const Fn *fn = n->fn;
  Value *inputs = inputs_of(n->a, fn);
  const char *name = new_name();
  EMIT("an_head *%s = an_new(%s, sizeof(c%d));\n", name, type_ref(fn->hidden->type), fn->hidden->id);
  for (int i = fn->input_count - 1; i >= 0; i--) {
    const char *v = take(inputs[i], fn->inputs[i].type);
    EMIT("((c%d *)%s)->f_%s = %s;\n", fn->hidden->id, name, fn->inputs[i].name, v);
  }
  EMIT("an_win_open(%s, win_make%d, win_show%d);\n", name, fn->hidden->id, fn->hidden->id);
  return (Value){"", PLAIN};
}

static void window_names(const Fn *fn) {
  int id = fn->hidden->id;
  EMIT("static bool win_make%d(an_head *%s);\nstatic void win_show%d(an_head *%s);\n", id, var_name(fn->this_var), id, var_name(fn->this_var));
  for (int i = 0; i < fn->body->item_count; i++) {
    const Node *n = fn->body->items[i];
    if (n->kind == N_LET && n->op == LET_COMPUTED) EMIT("static void win_count%d(an_head *%s);\n", n->var->id, var_name(fn->this_var));
  }
}

// The first value of a `state` can read a `let` or a `computed` above it. So these are made there too, and only these.
static void need(const Var *var, bool computed) {
  for (int i = 0; i < var->need_count; i++) {
    Var *v = var->needs[i];
    if (v->needed || v->kind == VAR_STATE || (v->kind == VAR_COMPUTED && !computed)) continue;
    v->needed = true;
    need(v, computed);
  }
}

static void forget_needed(const Fn *fn) {
  for (int i = 0; i < fn->body->item_count; i++) {
    const Node *n = fn->body->items[i];
    if (n->kind == N_LET) n->var->needed = false;
    if (n->kind == N_LET_GROUP) for (int k = 0; k < n->item_count; k++) if (n->items[k]->var) n->items[k]->var->needed = false;
  }
}

static void needed_line(Node *n) {
  bool needed = n->kind == N_LET && n->var->needed && n->op != LET_STATE && n->op != LET_LOAD;
  if (n->kind == N_LET_GROUP) for (int k = 0; k < n->item_count; k++) needed |= n->items[k]->var && n->items[k]->var->needed;
  if (!needed) return;
  if (n->kind == N_LET && n->op == LET_COMPUTED) window_computed(n->var);
  else statement(n);
}

// Three kinds of functions: the first values of `state` and `load`, each `computed`, and all that is shown.
static void window_code(const Fn *fn) {
  int id = fn->hidden->id;
  const char *this = var_name(fn->this_var);
  for (int i = 0; i < fn->body->item_count; i++) {
    const Node *n = fn->body->items[i];
    if (n->kind != N_LET || n->op != LET_COMPUTED) continue;
    start_code(fn, &type_nothing);
    EMIT("\nstatic void win_count%d(an_head *%s) {\n", n->var->id, this);
    forget_needed(fn);
    need(n->var, false);
    for (int k = 0; k < i; k++) needed_line(fn->body->items[k]);
    set_window_field(n->var, n->a);
    release_down_to(0);
    EMIT("}\n");
  }
  start_code(fn, &type_bool);
  EMIT("\nstatic bool win_make%d(an_head *%s) {\n", id, this);
  forget_needed(fn);
  for (int i = 0; i < fn->body->item_count; i++) {
    const Node *n = fn->body->items[i];
    if (n->kind == N_LET && (n->op == LET_STATE || n->op == LET_LOAD)) need(n->var, true);
  }
  for (int i = 0; i < fn->body->item_count; i++) {
    Node *n = fn->body->items[i];
    needed_line(n);
    if (n->kind != N_LET || (n->op != LET_STATE && n->op != LET_LOAD)) continue;
    int before = held_count;
    EMIT("{\n");
    set_window_field(n->var, n->a);
    release_down_to(before);
    held_count = before;
    EMIT("}\n");
  }
  release_down_to(0);
  EMIT("return true;\n}\n");
  start_code(fn, &type_nothing);
  EMIT("\nstatic void win_show%d(an_head *%s) ", id, this);
  block(fn->body);
}

// `screen Login()` opens by itself when the server says that nobody is signed in.
// Or the screen of app.login(...).
static bool is_login(const Fn *w) {
  if (uses_calls && program->login_screen) return w == program->login_screen->fn;
  return uses_calls && w->is_screen && !strcmp(w->name, "Login") && !w->input_count;
}

static void login_code(const Fn *w) {
  if (!program->login_screen) {
    EMIT("\nstatic void open_login(void) { an_win_open(an_new(%s, sizeof(c%d)), win_make%d, win_show%d); }\n", type_ref(w->hidden->type), w->hidden->id, w->hidden->id, w->hidden->id);
    return;
  }
  Node open = {.kind = N_METHOD, .name = "open", .loc = program->login_screen->loc, .a = program->login_screen, .fn = program->login_screen->fn, .type = &type_nothing};
  start_code(w, &type_nothing);
  EMIT("\nstatic void open_login(void) {\n");
  open_window(&open);
  release_down_to(0);
  EMIT("}\n");
}

static void app_server(const Program *p) {
  if (!uses_calls) return;
  if (p->app_server) EMIT("an_call_home = \"%s\";\n", p->app_server);
  for (int i = 0; i < p->window_count; i++) if (is_login(p->windows[i])) EMIT("an_wins.login = open_login, an_wins.login_show = win_show%d;\n", p->windows[i]->hidden->id);
}

static void app_color(const Program *p) {
  if (p->app_color) EMIT("an_app_color(%d);\n", color_number(p->app_color));
}

// The names of the pictures in the program. Their data has the numbers 100, 101, ..., see add_picture in main.c.
static void window_pictures(const Program *p) {
  if (!p->picture_count) return;
  EMIT("static const char *const pictures[] = {");
  for (int i = 0; i < p->picture_count; i++) c_string(out, p->pictures[i]), EMIT(", ");
  EMIT("};\nan_win_pictures(pictures, %d);\n", p->picture_count);
}
