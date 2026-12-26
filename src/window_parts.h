// The parts that a window can have. Part of style.c. They are written as in a page, but Windows draws them, so there are fewer.

static const struct { const char *part, *inputs; } window_parts[] = {
  {"column", " gap padding width "}, {"row", " gap padding width "}, {"text", " text width "}, {"heading", " text level width "},
  {"button", " text kind disabled onClick width "}, {"input", " label type placeholder disabled bind width "},
  {"checkbox", " label disabled bind "}, {"select", " label options disabled bind width "},
};

bool is_window_part(const char *name) {
  for (size_t i = 0; i < sizeof window_parts / sizeof *window_parts; i++) if (!strcmp(window_parts[i].part, name)) return true;
  return false;
}

static void check_window_part(Node *n) {
  const ScreenPart *part = &screen_parts[n->op];
  const char *allowed = NULL;
  for (size_t i = 0; i < sizeof window_parts / sizeof *window_parts; i++) if (!strcmp(window_parts[i].part, part->name)) allowed = window_parts[i].inputs;
  bool given[12] = {0}, binds = find_input(part, "bind") >= 0;
  int errors_before = error_count;
  if (!allowed) error_at(n->loc, WINDOW_PARTS, "`%s` does not work in a window yet", part->name);
  for (int i = 0; i < n->arg_count; i++) {
    Arg *a = &n->args[i];
    a->input = LOOK_FIXED;
    int at = a->name ? find_input(part, a->name) : i < part->in_order ? i : -1;
    const char *name = a->name ? a->name : at >= 0 ? part->inputs[at].name : NULL;
    bool ok = allowed && name && strstr(allowed, text_format(" %s ", name));
    if (!ok) {
      if (at >= 0 && (part->inputs[at].kind == PART_EVENT || part->inputs[at].kind >= PART_KEY)) check_input(&part->inputs[at], a, NULL);
      else check_as(a->value, NULL);
      if (!allowed) continue;
      Buf help = {0};
      buf_format(&help, "In a window, `%s` can have:%.*s.", part->name, (int)strlen(allowed) - 1, allowed);
      for (char *c = help.data + strcspn(help.data, ":") + 2; *c; c++) if (*c == ' ') *c = ','; // text,kind,...
      Buf nice = {0};
      for (const char *c = help.data; *c; c++) buf_format(&nice, *c == ',' ? ", " : "%c", *c);
      if (!name) error_at(a->value->loc, text_format("Use it like: %s", part->usage), "`%s` is not used correctly", part->name);
      else if (binds && (!strcmp(name, "name") || !strcmp(name, "value") || !strcmp(name, "checked") || !strcmp(name, "required"))) error_at(a->loc, "Use `bind` with a `state`: it holds what is in the field, also at the start.", "A window sends no form, so `%s` has no `%s` here", part->name, name);
      else error_at(a->loc, nice.data, "`%s` has no `%s` in a window", part->name, name);
      continue;
    }
    for (int k = 0; k < i; k++) if (n->args[k].name && a->name && !strcmp(n->args[k].name, name)) error_at(a->loc, "Remove one of them.", "`%s` is given twice", name);
    if (at < 0) { // gap, padding or width
      check_as(a->value, &type_int);
      a->input = LOOK_LATER;
      continue;
    }
    if (given[at]) error_at(a->loc, "Remove one of them.", "`%s` is given twice", name);
    given[at] = true;
    a->input = at;
    check_input(&part->inputs[at], a, !strcmp(part->name, "checkbox") ? &type_bool : &type_string);
    if (!strcmp(name, "bind") && a->value->kind == N_INDEX) error_at(a->value->loc, "Use the field of an object, like: bind: item.name", "In a window, `bind` cannot use a place in a list");
    const char *type = !strcmp(name, "type") ? fixed_text(a->value) : NULL;
    if (type && (!strcmp(type, "date") || !strcmp(type, "time"))) error_at(a->value->loc, "Use a normal field, and read the text later.", "An `input` for a %s does not work in a window yet", type);
  }
  for (int i = 0; part->inputs[i].name && errors_before == error_count; i++)
    if (part->inputs[i].needed && !given[i]) error_at(n->loc, text_format("Use it like: %s", part->usage), "`%s` needs `%s`", part->name, part->inputs[i].name);
  if (binds && errors_before == error_count && !has_input(part, given, "bind"))
    error_at(n->loc, !strcmp(part->name, "checkbox") ? "Write it like: state done = false, and: checkbox(label: \"Done\", bind: done)" : !strcmp(part->name, "select") ? "Write it like: state size = \"Small\", and: select(label: \"Size\", options: sizes, bind: size)" : "Write it like: state word = \"\", and: input(label: \"Word\", bind: word)", "In a window, `%s` needs `bind`", part->name);
  if (allowed) check_place(n, part);
}
