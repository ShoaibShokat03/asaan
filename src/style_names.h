// style: card, style: [card, sale], and style: done ? finished : open. Part of style.c.

static void put_pieces(Buf *out) {
  for (int i = 0; i < program->style_count; i++) put_style_uses(out, program->styles[i]);
  for (int i = 0; i < mixed_count; i++) put_style_uses(out, mixed[i]);
}

static Style *named_style(const Node *n) {
  const char *text = fixed_text(n), *name = n->kind == N_NAME ? n->name : text, *best;
  if (!name) {
    error_at(n->loc, "Write it like: style: card, or: style: [card, sale]", "`style` needs the name of a style");
    return NULL;
  }
  Style *s = find_style(name, &best);
  if (!s) error_at(n->loc, best ? text_format("Did you mean `%s`?", best) : "Make it at the top level of the file, like: style card { padding: 4 }", "There is no style called `%s`", name);
  else if (text) error_at(n->loc, text_format("Write it without quotes: style: %s", name), "`style` needs a name, not text");
  return s;
}

// What comes later in the list wins.
static Style *mixed_style(const Node *n) {
  Buf name = {0};
  Style *s = mem(sizeof *s);
  for (int i = 0; i < n->item_count; i++) {
    Style *one = named_style(n->items[i]);
    if (!one) return NULL;
    buf_format(&name, "%s%s", name.len ? "-" : "", one->name);
    Style own = *one;
    take_style(&own, s);
    s->parts = own.parts, s->part_count = own.part_count;
  }
  if (!name.len) {
    error_at(n->loc, "Write the names in it, like: style: [card, sale]", "This list has no styles");
    return NULL;
  }
  for (int i = 0; i < mixed_count; i++) if (!strcmp(mixed[i]->name, name.data)) return mixed[i];
  s->name = name.data, s->loc = n->loc, s->state = 2;
  check_style_values(s);
  put_rules(&style_rules, s, text_format(".s-%s", s->name), -1);
  LIST_ADD(mixed, mixed_count, mixed_cap, s);
  return s;
}

// `passed`: it goes to an own part, whose outer parts are `parts`.
static void check_style_name(Buf *classes, const Node *n, const int *parts, int count, bool passed) {
  Style *s = n->kind == N_LIST ? n->item_count == 1 ? named_style(n->items[0]) : mixed_style(n) : named_style(n);
  if (!s || !s->on) return;
  for (int k = 0; k < count; k++) {
    for (int i = 0; i < s->part_count; i++) {
      const char *piece = s->parts[i].piece;
      if (!piece || piece_of(parts[k], piece) || !s->parts[i].css) continue;
      const char *help = piece_help(parts[k], piece);
      error_at(n->loc, help ? help : text_format("Take `%s { }` out of the style, or use another style here.", piece), "The style `%s` has `%s { }`, but `%s` has no such piece", s->name, piece, screen_parts[parts[k]].name);
      return;
    }
    (passed ? s->passed : s->on)[parts[k]] = true;
  }
  buf_format(classes, "%s%s-%s", classes->len ? " " : "", passed ? "o" : "s", s->name);
}

static Node *last_value(const Node *n, int side) {
  Node *block = side ? n->c : n->b, *last = block && block->item_count ? block->items[block->item_count - 1] : NULL;
  return last && last->kind == N_EXPR ? last : NULL;
}

// [card, sale ? red : blue] becomes sale ? [card, red] : [card, blue]
static Node *split_styles(Node *n) {
  int at = 0;
  while (n->kind == N_LIST && at < n->item_count && n->items[at]->kind != N_IF) at++;
  if (n->kind != N_LIST || at == n->item_count) return n;
  Node *test = n->items[at];
  for (int i = at + 1; i < n->item_count; i++)
    if (n->items[i]->kind == N_IF) return error_at(n->items[i]->loc, "Use `class` for more: class: big ? \"big\" : \"\". Or make a style for each case.", "A list of styles can have one `?`"), n->items[0];
  for (int side = 0; side < 2; side++) {
    Node *last = last_value(test, side), *list = mem(sizeof *list);
    if (!last) return test;
    *list = *n;
    list->items = mem(sizeof *list->items * (size_t)n->item_count);
    memcpy(list->items, n->items, sizeof *list->items * (size_t)n->item_count);
    list->items[at] = last->a;
    last->a = split_styles(list);
  }
  return test;
}

static Node *text_node(Loc loc, const char *text) {
  Node *part = mem(sizeof *part), *string = mem(sizeof *string), **items = mem(sizeof *items);
  *part = (Node){.kind = N_TEXT, .loc = loc, .name = text};
  *items = part;
  *string = (Node){.kind = N_STRING, .loc = loc, .items = items, .item_count = 1};
  return string;
}

// style: done ? finished : open. The names become the classes that the CSS file has for them.
static void style_choice(Node *n, const int *parts, int count, bool passed) {
  for (int i = 0; i < 2; i++) {
    Node *last = last_value(n, i);
    if (!last) {
      error_at(n->loc, "Write it like: style: done ? finished : open", "`style` needs the name of a style on both sides");
      return;
    }
    Node *name = last->a = split_styles(last->a);
    if (name->kind == N_IF) {
      style_choice(name, parts, count, passed);
      continue;
    }
    Buf class = {0};
    check_style_name(&class, name, parts, count, passed);
    last->a = text_node(name->loc, class.len ? class.data : "");
  }
}

// Panel("Orders", style: sale)
Node *passed_style(Node *n, const int *parts, int count) {
  Buf classes = {0};
  n = split_styles(n);
  if (n->kind == N_IF) return style_choice(n, parts, count, true), n;
  check_style_name(&classes, n, parts, count, true);
  return text_node(n->loc, classes.len ? classes.data : "");
}
