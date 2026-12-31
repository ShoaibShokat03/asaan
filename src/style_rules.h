// style card { padding: 4  hover { shadow: 2 }  title { fontSize: 6 } } becomes CSS. Part of style.c.

// The pieces of the ready parts that a style can reach. `%` is the class of the style.
static const struct { const char *part, *name, *to; } pieces[] = {
  {"card", "title", "%>.an-heading:first-child,%>.an-cover:first-child+.an-heading"}, {"card", "image", "%>.an-cover"},
  {"section", "title", "%>.an-section-head>.an-heading"}, {"section", "text", "%>.an-section-head>.an-text"},
  {"hero", "title", "%>.an-hero-text>.an-heading:first-child"}, {"hero", "text", "%>.an-hero-text>.an-heading+.an-text"}, {"hero", "image", "%>.an-image"}, {"hero", "buttons", "%>.an-hero-text>.an-row"},
  {"menu", "name", "%>.an-brand"}, {"menu", "links", "%.an-menu>nav .an-link:not(.an-button)"},
  {"tabs", "title", "%>.an-tab+label"}, {"tabs", "openTitle", "%>.an-tab:checked+label"}, {"tabs", "content", "%>.an-tab+label+.an-panel"},
  {"dropdown", "button", "%>.an-button:first-child"}, {"dropdown", "box", "%>.an-drop"}, {"tooltip", "box", "%>.an-tip"},
  {"empty", "title", "%>.an-empty-title"}, {"empty", "text", "%>.an-empty-text"}, {"empty", "icon", "%>.an-icon:first-child"},
  {"dateRange", "label", "%>.an-label"}, {"dateRange", "field", "%>.an-range .an-input"},
  {"accordion", "title", "%>summary"}, {"accordion", "content", "%>.an-panel"},
  {"dialog", "box", "%+.an-dialog"}, {"dialog", "title", "%+.an-dialog>.an-dialog-head>.an-heading"}, {"dialog", "content", "%+.an-dialog>.an-panel"},
  {"input", "label", "%>.an-label"}, {"input", "field", "%>.an-input"}, {"textarea", "label", "%>.an-label"}, {"textarea", "field", "%>.an-input"},
  {"select", "label", "%>.an-label"}, {"select", "field", "%>.an-input"},
  {"radio", "label", "%>.an-label"}, {"radio", "choices", "%>.an-options"}, {"checkboxes", "label", "%>.an-label"}, {"checkboxes", "choices", "%>.an-options"},
  {"checkbox", "label", "%>span"}, {"switch", "label", "%>span"},
  {"alert", "icon", "%>.an-icon"}, {"alert", "text", "%>span"}, {"progress", "label", "%>.an-label"},
  {"table", "label", "%>table>caption"}, {"table", "head", "%>table>thead th"}, {"table", "rows", "%>table>tbody>tr"}, {"table", "cells", "%>table>tbody td"},
  {"dataTable", "tools", "%>.an-data-tools"}, {"dataTable", "head", "%>.an-data-box thead th"}, {"dataTable", "rows", "%>.an-data-box tbody tr"}, {"dataTable", "cells", "%>.an-data-box tbody td"},
  {"chart", "label", "%>figcaption"}, {"pager", "buttons", "%>.an-button"}, {"pager", "text", "%>span:not(.an-button)"},
};
#define PIECE_COUNT (sizeof pieces / sizeof *pieces)

static const char *piece_of(int part, const char *name) {
  for (size_t i = 0; i < PIECE_COUNT; i++) if (!strcmp(pieces[i].part, screen_parts[part].name) && !strcmp(pieces[i].name, name)) return pieces[i].to;
  return NULL;
}

// `part`: -1 for the pieces of all parts.
static const char *piece_help(int part, const char *name) {
  Buf all = {0};
  const char *best = NULL;
  int limit = 3;
  for (size_t i = 0; i < PIECE_COUNT; i++) {
    if (part >= 0 && strcmp(pieces[i].part, screen_parts[part].name)) continue;
    closer(name, pieces[i].name, &best, &limit);
    if (!all.data || !strstr(text_format(" %s,", all.data), text_format(" %s,", pieces[i].name))) buf_format(&all, "%s%s", all.len ? ", " : "", pieces[i].name);
  }
  if (best && strcmp(best, name)) return text_format("Did you mean `%s`?", best);
  return all.len ? text_format("Possible are: %s.", all.data) : NULL;
}

// ---------- Own fonts ----------

static const char **fonts; // the files of the program, such as /brand.woff2
static int font_count, font_cap;

// "/brand.woff2", which is public/brand.woff2, as a font for CSS.
static const char *font_file(const Node *n, const char *file) {
  size_t len = strlen(file);
  const char *end = strrchr(file, '.');
  bool good = len < 100 && !strstr(file, "..") && !strstr(file, "//") && strspn(file, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./") == len;
  if (!good || !end || (strcmp(end, ".woff2") && strcmp(end, ".woff") && strcmp(end, ".ttf") && strcmp(end, ".otf"))) {
    error_at(n->loc, "Put the font in the folder `public`, and write it like: font: \"/brand.woff2\"", "\"%s\" is not a font file", file);
    return NULL;
  }
  if (!file_exists(text_format("%spublic%s", main_folder ? main_folder : "", file))) {
    error_at(n->loc, text_format("Put the font there, or use one of these: \"system\", \"serif\", \"rounded\", \"mono\"."), "There is no file public%s", file);
    return NULL;
  }
  int i = 0;
  while (i < font_count && strcmp(fonts[i], file)) i++;
  if (i == font_count) LIST_ADD(fonts, font_count, font_cap, file);
  return text_format("an-f%d,system-ui,sans-serif", i + 1);
}

// ---------- One rule ----------

// `.s-card:active` for each selector in `to`.
static const char *selectors(const char *class, const char *to, const char *before, const char *after) {
  Buf b = {0};
  buf_text(&b, before);
  for (const char *c = to; *c; c++) {
    if (*c == '%') buf_text(&b, class);
    else if (*c == ',') buf_format(&b, "%s,%s", after, before);
    else buf_add(&b, c, 1);
  }
  buf_text(&b, after);
  return b.data;
}

static void put_rule(Buf *out, const char *class, const char *to, const StylePart *part) {
  const char *m = part->moment ? part->moment : "", *css = part->css;
  char when[AN_STYLE_ROOM];
#define RULE(before, after) selectors(class, to, before, after), css
  if (!strcmp(m, "hover")) buf_format(out, "@media (hover:hover){%s{%s}}\n", RULE("", ":hover"));
  else if (!strcmp(m, "press")) buf_format(out, "%s{%s}\n", RULE("", ":active"));
  else if (!strcmp(m, "focus")) { // also when something in it has the focus. Two rules: an old browser skips one that it does not know
    buf_format(out, "%s{%s}\n", RULE("", ":focus-visible"));
    buf_format(out, "%s{%s}\n", RULE("", ":has(:focus-visible)"));
  } else if (!strcmp(m, "disabled")) {
    buf_format(out, "%s{%s}\n", RULE("", ":disabled"));
    buf_format(out, "%s{%s}\n", RULE("", ":is(.an-field,.an-check):has(:disabled)"));
  } else if (!strcmp(m, "dark")) {
    buf_format(out, "@media screen and (prefers-color-scheme:dark){%s{%s}}\n", RULE(":where(:root:not([data-look=\"light\"])) ", ""));
    buf_format(out, "@media screen{%s{%s}}\n", RULE(":where(:root[data-look=\"dark\"]) ", ""));
  } else if (*m) buf_format(out, "%s{%s}\n", RULE("", !strcmp(m, "first") ? ":where(:first-child)" : !strcmp(m, "last") ? ":where(:last-child)" : ":where(:nth-child(even))"));
  else if (!part->op) buf_format(out, "%s{%s}\n", RULE("", ""));
  else {
    an_style_when(when, part->op == '<' ? "<" : part->op == '>' ? ">" : part->op == T_LE ? "<=" : ">=", part->pixels);
    buf_format(out, "@media %s{%s{%s}}\n", when, RULE("", ""));
  }
#undef RULE
}

// What comes later wins: a disabled button stays that way under the mouse.
static int rank(const StylePart *part) {
  static const char *const order[] = {"first", "last", "even", "when", "dark", "hover", "focus", "press", "disabled"};
  if (!part->op) return 0;
  for (size_t i = 0; i < sizeof order / sizeof *order; i++) if (!strcmp(order[i], part->moment ? part->moment : "when")) return (int)i + 1;
  return 0;
}

// The rules of a style on one ready part: of the part itself when `part` is -1, else of its pieces.
static void put_rules(Buf *out, const Style *s, const char *class, int part) {
  for (int r = 0; r < 10; r++)
    for (int i = 0; i < s->part_count; i++) {
      const StylePart *p = &s->parts[i];
      const char *to = part < 0 ? p->piece ? NULL : "%" : p->piece ? piece_of(part, p->piece) : NULL;
      if (to && p->css && rank(p) == r) put_rule(out, class, to, p);
    }
}

// ---------- One style ----------

static Style **mixed; // [card, sale]: made from both, with the name card-sale
static int mixed_count, mixed_cap;

static void needs_background(const Arg *args, int count) {
  const Arg *to = NULL;
  for (int i = 0; i < count; i++) if (args[i].name && !strcmp(args[i].name, "backgroundTo")) to = &args[i];
  for (int i = 0; i < count; i++) if (args[i].name && !strcmp(args[i].name, "background")) return;
  if (to) error_at(to->loc, "Write both: background: \"#2456e6\", and backgroundTo: \"#7b3fe4\"", "`backgroundTo` needs `background`: the color goes from one to the other");
}

// Puts the values of `from` under those of `s`. What `s` says itself wins.
static void take_style(Style *s, const Style *from) {
  StylePart *all = mem(sizeof *all * (size_t)(s->part_count + from->part_count + 1));
  int count = from->part_count;
  if (count) memcpy(all, from->parts, sizeof *all * (size_t)count);
  for (int i = 0; i < s->part_count; i++) {
    const StylePart *own = &s->parts[i];
    int k = 0;
    while (k < count && (all[k].op != own->op || all[k].pixels != own->pixels || strcmp(all[k].moment ? all[k].moment : "", own->moment ? own->moment : "") || strcmp(all[k].piece ? all[k].piece : "", own->piece ? own->piece : ""))) k++;
    if (k == count) {
      all[count++] = *own;
      continue;
    }
    StylePart *p = &all[k];
    Arg *args = mem(sizeof *args * (size_t)(p->arg_count + own->arg_count + 1));
    int n = 0;
    for (int a = 0; a < p->arg_count; a++) {
      bool again = false;
      for (int b = 0; b < own->arg_count; b++) again |= !strcmp(p->args[a].name, own->args[b].name);
      if (!again) args[n++] = p->args[a];
    }
    if (own->arg_count) memcpy(args + n, own->args, sizeof *args * (size_t)own->arg_count);
    p->args = args, p->arg_count = n + own->arg_count;
  }
  s->parts = all, s->part_count = count;
}

static void check_style_values(Style *s) {
  s->on = mem(sizeof *s->on * (size_t)PART_COUNT), s->passed = mem(sizeof *s->passed * (size_t)PART_COUNT);
  for (int i = 0; i < s->part_count; i++) {
    StylePart *part = &s->parts[i];
    Buf css = {0};
    Colors all = {.exact = part->moment && !strcmp(part->moment, "dark")};
    bool known = !part->piece;
    for (size_t k = 0; k < PIECE_COUNT; k++) known |= part->piece && !strcmp(pieces[k].name, part->piece);
    if (!known) {
      error_at(part->loc, piece_help(-1, part->piece), "No ready part has a piece called `%s`", part->piece);
      continue;
    }
    for (int k = 0; k < part->arg_count; k++) {
      Arg *a = &part->args[k];
      for (int j = 0; j < k; j++)
        if (!strcmp(part->args[j].name, a->name)) error_at(a->loc, "Remove one of them.", "`%s` is given twice", a->name);
      all.has_color |= !strcmp(a->name, "color");
      if (!is_look(a->name)) error_at(a->loc, look_help(a->name), "A style has no value called `%s`", a->name);
      else look_value(&css, a->name, a->value, false, false, &all);
    }
    if (!part->op) needs_background(part->args, part->arg_count);
    finish_colors(&css, &all, s->loc);
    part->css = css.len ? css.data : NULL;
  }
}

// The files of the program share their styles. So do the files of each package.
static bool share_styles(int a, int b) {
  size_t top = package_top(a);
  return top == package_top(b) && !strncmp(files[a].name, files[b].name, top);
}

Style *style_in(const Program *p, int file, const char *name) {
  for (int i = 0; i < p->style_count; i++)
    if (!strcmp(p->styles[i]->name, name) && share_styles(file, file_of(p->styles[i]->loc.pos))) return p->styles[i];
  return NULL;
}

// The style that a name in this file means: its own one, one of an `import`, or else the only one with this name
// or NULL, and then a text that helps.
static Style *find_style(int file, const char *name, const char **help) {
  int limit = 3, count = 0;
  const char *best = NULL;
  Style *found = style_in(program, file, name), *other = NULL;
  for (int i = 0; i < program->import_count && !found; i++)
    if (program->imports[i].file == file && !strcmp(program->imports[i].name, name)) found = style_in(program, program->imports[i].from, program->imports[i].own);
  if (found) return found;
  for (int i = 0; i < program->style_count; i++) {
    Style *s = program->styles[i];
    if (!strcmp(s->name, name)) other = s, count++;
    if (share_styles(file, file_of(s->loc.pos))) closer(name, s->name, &best, &limit);
  }
  *help = "Make it at the top level of a file, like: style card { padding: 4 }";
  if (best) *help = text_format("Did you mean `%s`?", best);
  if (count > 1) { // `other` is of a package, because only one of them can be of the program
    int from = file_of(other->loc.pos);
    *help = text_format("More than one package has it. Say which one, like: import { %s } from \"%.*s\"", name, (int)package_top(from) - 10, files[from].name + 9);
  }
  return count == 1 ? other : NULL;
}

// The name in the CSS file. That of a package starts with a digit, so it is never the one of another style.
static const char *style_class(Style *s) {
  int file = file_of(s->loc.pos), len = (int)package_top(file) - 10; // packages/kit/
  if (!s->class) s->class = len > 0 ? text_format("%d%.*s-%s", len, len, files[file].name + 9, s->name) : s->name;
  return s->class;
}

static void check_style(Style *s) {
  if (s->state) return;
  s->state = 1;
  for (int i = 0; i < program->style_count && program->styles[i] != s; i++)
    if (!strcmp(program->styles[i]->name, s->name) && share_styles(file_of(s->loc.pos), file_of(program->styles[i]->loc.pos))) error_at(s->loc, package_top(file_of(s->loc.pos)) ? "Choose another name. All files of a package share their styles." : "Choose another name. All files of a program share their styles.", "The style `%s` already exists", s->name);
  if (s->from) {
    const char *best;
    Style *from = find_style(file_of(s->loc.pos), s->from, &best);
    if (!from) error_at(s->from_loc, best, "There is no style called `%s`", s->from);
    else {
      int before = error_count;
      check_style(from);
      if (from->state == 1) error_at(s->from_loc, "Take one `from` away.", "`%s` is made from itself", s->name);
      else if (before == error_count) take_style(s, from);
    }
  }
  check_style_values(s);
  put_rules(&style_rules, s, text_format(".s-%s", style_class(s)), -1);
  s->state = 2;
}

// What depends on the ready parts that a style is used on. A style that was given to an own part, as in
// Panel(style: sale), wins from the one that the part has itself: its class is written twice.
static void put_style_uses(Buf *out, const Style *s) {
  const char *class = text_format(".s-%s", s->class), *given = text_format(".o-%s.o-%s", s->class, s->class);
  bool passed = false;
  for (int i = 0; i < PART_COUNT; i++) {
    if (s->on[i]) put_rules(out, s, class, i);
    passed |= s->passed[i];
  }
  if (passed) put_rules(out, s, given, -1);
  for (int i = 0; i < PART_COUNT; i++) if (s->passed[i]) put_rules(out, s, given, i);
}
