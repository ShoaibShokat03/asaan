// fn string.shout() { }: own functions on ready types, and signs of a class: fn +(other: Money): Money { }. Part of parser.c.

static enum { SIGNS_NONE, SIGNS_CLASS, SIGNS_STATIC } allow_signs; // directly in a class, or after `static`

// Does a type with a dot come after `fn`, as in: fn [int].total() ?
static bool starts_own(void) {
  if (is('[') || is('{')) return true;
  if (!is(T_NAME)) return false;
  int at = now + 1, level = 0;
  if (tokens[at].kind == '<')
    for (; at < token_count; at++) {
      int kind = tokens[at].kind;
      level += (kind == '<') - (kind == '>');
      if (!level) { at++; break; }
      if (kind == T_NEWLINE || kind == '(') return false;
    }
  return at < token_count && (tokens[at].kind == '.' || tokens[at].kind == T_SAFE);
}

static Type *parse_own_type(void) {
  Loc loc = peek()->loc;
  if (in_server_fn) fatal_at(loc, "Make a normal one, and give it the value: server fn save(text: string) allow public { }", "A `server fn` cannot be a function of a type");
  if (!allow_params) fatal_at(loc, "Move it to the top of a file, outside classes, pages and other functions.", "A function of another type cannot be made here");
  Type *on = parse_plain_type();
  if (is('?') || is(T_SAFE)) fatal_at(peek()->loc, text_format("Write it for `%s`. A value that may be null can use it with `?.`, like: name?.shout()", on->name), "A function cannot be for a type with `?`");
  const Type *in = on;
  while (in->kind == TY_LIST || in->kind == TY_SET || in->kind == TY_MAP) in = in->item;
  const char *called = in->name;
  if (in->kind == TY_NAMED && strlen(called) == 1 && file_with(&called) == file && !makes_type(tokens, token_count, in->name))
    fatal_at(loc, "Write one for each type, like: fn [int].first(): int? { }. Or make a normal function: fn first<T>(items: [T]): T? { }", "A function of a type cannot be for every `%s`", in->name);
  expect_token('.', "`.` and a name", "Write it like: fn string.shout(): string { return \"{this}!\" }");
  if (peek()->kind != T_NAME && peek()->kind != T_KEYWORD) fatal_at(peek()->loc, "Signs can only be written in your own class, like: class Money { fn +(other: Money): Money { ... } }", "Expected a function name, but found %s", describe(peek()));
  if (peek_after()->kind == '<') fatal_at(peek_after()->loc, "Make a normal `fn`, like: fn firstOr<T>(items: [T], other: T): T { }", "A function of a type cannot have types in < >");
  return on;
}

// `this` is the first input, as in the functions of an enum.
static void give_this(Fn *fn) {
  Input *inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
  inputs[0] = (Input){.name = "this", .loc = fn->loc, .type = fn->on};
  for (int i = 0; i < fn->input_count; i++) inputs[i + 1] = fn->inputs[i];
  fn->inputs = inputs;
  fn->input_count++;
  fn->name = text_format("%s.%s", fn->on->name, fn->name);
}

// The sign after `fn`, or NULL when it is a name.
static Token *parse_sign(void) {
  static const int known[] = {'+', '-', '*', '/', '%', T_EQ, '<'};
  static const int other[] = {T_NE, '>', T_LE, T_GE, T_AND, T_OR, '!', '=', T_ADD_SET, T_SUB_SET, T_MUL_SET, T_DIV_SET, T_DEFAULT, T_RANGE, T_SHL, '&', '|', '^', '~'};
  Token *t = peek();
  bool can = false, is_other = false;
  for (size_t i = 0; i < sizeof known / sizeof *known; i++) can |= t->kind == known[i];
  for (size_t i = 0; i < sizeof other / sizeof *other; i++) is_other |= t->kind == other[i];
  if (!can && !is_other) return NULL;
  if (is_other) {
    const char *help = t->kind == T_NE ? "Write only `==`. Then `!=` works too." : t->kind == '>' || t->kind == T_LE || t->kind == T_GE ? "Write only `<`. Then `>`, `<=` and `>=` work too."
      : t->kind >= T_ADD_SET && t->kind <= T_DIV_SET ? text_format("Write only `%.1s`. Then `%s` works too.", source.text + t->loc.pos, text_copy(source.text + t->loc.pos, 2)) : "The signs that a class can have are: + - * / % == <";
    fatal_at(t->loc, help, "A class cannot have its own %s", describe(t));
  }
  if (allow_signs == SIGNS_STATIC) fatal_at(t->loc, "Remove `static`.", "A function with the name %s cannot be `static`", describe(t));
  if (!allow_signs) fatal_at(t->loc, "Write it like: class Money { fn +(other: Money): Money { ... } }", "A function with the name %s can only be directly inside a class", describe(t));
  next();
  t->text = text_copy(source.text + t->loc.pos, (size_t)t->loc.len);
  return t;
}

static void end_sign(Fn *fn) {
  bool is_minus = !strcmp(fn->name, "-");
  const char *form = !strcmp(fn->name, "==") || !strcmp(fn->name, "<") ? "bool" : "Money";
  const char *help = text_format("Write it like: fn %s(other: Money): %s { ... }", fn->name, form);
  if (is_minus && !fn->input_count) fn->name = "-()";
  else if (fn->input_count != 1) fatal_at(fn->loc, is_minus ? "For a - b, write: fn -(other: Money): Money { ... }. For -a, write: fn -(): Money { ... }" : help, "`%s` needs one input: the value on its right side", fn->name);
  if (fn->input_count && fn->inputs[0].is_rest) fatal_at(fn->inputs[0].loc, "Remove the `...`. A sign has one value on its right side.", "This input cannot take several values");
  if (fn->input_count && fn->inputs[0].fallback) fatal_at(fn->inputs[0].loc, "Remove it. A sign always has a value on its right side.", "This input cannot have a default value");
  if (fn->result == &type_nothing) fatal_at(fn->loc, is_minus && !fn->input_count ? "Write it like: fn -(): Money { ... }" : help, "`%s` needs a result", strcmp(fn->name, "-()") ? fn->name : "-");
  if (fn->is_async || fn->fails) fatal_at(fn->loc, "Make a function with a name for work that can fail or that takes time.", "A sign cannot be `%s`", fn->is_async ? "async" : "fails");
}
