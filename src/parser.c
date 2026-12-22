// Turns tokens into a program tree.
#include "asaan.h"
#include <string.h>

static Token *tokens;
static int token_count, now, depth;
static int height;    // how tall the tree is, inside the value that is being read
static int operators; // in the statement that is being read
static Program *program;

static Node *parse_value(void);
static Node *parse_block(void);
static Node *parse_statement(void);

static Token *peek(void) { return &tokens[now]; }
static Token *peek_after(void) { return &tokens[now + 1 < token_count ? now + 1 : now]; }
static bool is(int kind) { return peek()->kind == kind; }
static bool is_word(const Token *t, const char *word) { return (t->kind == T_NAME || t->kind == T_KEYWORD) && !strcmp(t->text, word); }

static Token *next(void) {
  Token *t = peek();
  if (now < token_count - 1) now++;
  return t;
}

static bool take(int kind) { return is(kind) ? next(), true : false; }
static bool take_word(const char *word) { return is_word(peek(), word) ? next(), true : false; }
static void skip_newlines(void) { while (take(T_NEWLINE)) {} }

static const char *describe(const Token *t) {
  switch (t->kind) {
    case T_EOF: return "the end";
    case T_NEWLINE: return "a new line";
    case T_STRING: return "text";
    default: return text_format("`%.*s`", t->loc.len, source.text + t->loc.pos);
  }
}

static void expect_token(int kind, const char *what, const char *help) {
  if (!take(kind)) fatal_at(peek()->loc, help, "Expected %s, but found %s", what, describe(peek()));
}

static void go_deeper(void) {
  if (++depth > 200) fatal_at(peek()->loc, "Split it into smaller functions.", "This code is nested too deeply");
}

static void grow_taller(void) {
  if (++height > 3000 || ++operators > 10000) fatal_at(peek()->loc, "Split it with `let`.", "This calculation is too long");
}

static Node *node(NodeKind kind, Loc loc) {
  Node *n = mem(sizeof *n);
  n->kind = kind;
  n->loc = loc;
  return n;
}

static Loc span(Loc from, Loc to) { return (Loc){from.pos, to.pos + to.len - from.pos}; }

// Words from other languages, and the way to say them here.
static const char *help_for_word(const Token *t) {
  static const char *const words[][2] = {
    {"const", "Use `let` for a value that does not change."},
    {"function", "Use `fn` to make a function."}, {"func", "Use `fn` to make a function."},
    {"def", "Use `fn` to make a function."}, {"fun", "Use `fn` to make a function."},
    {"echo", "Use print(...) to show something."}, {"printf", "Use print(...) to show something."},
    {"elseif", "Write `else if` as two words."}, {"elif", "Write `else if`."},
    {"foreach", "Use `for item in list { }`"}, {"switch", "Use `match` for an enum, or `if` and `else if`."},
    {"do", "Use `while condition { }`"}, {"until", "Use `while !condition { }`"},
    {"and", "Write && for \"and\"."}, {"or", "Write || for \"or\"."}, {"not", "Write ! for \"not\"."},
    {"int", "Write the name first: `let count: int = 5`"}, {"float", "Write the name first: `let size: float = 1.5`"},
    {"string", "Write the name first: `let name: string = \"Ali\"`"}, {"bool", "Write the name first: `let ready: bool = true`"},
    {"console", "Use print(...) to show something."}, {"throw", "Write: fail \"message\""}, {"new", "Leave it out: User(\"Ali\")"},
    {"struct", "Use `class`."}, {"nil", "Write `null`."}, {"None", "Write `null`."}, {"undefined", "Write `null`."}, {"self", "Write `this`."},
  };
  if (t->kind != T_NAME) return NULL;
  for (size_t i = 0; i < sizeof words / sizeof *words; i++)
    if (!strcmp(words[i][0], t->text)) return words[i][1];
  return NULL;
}

// Parts of the language that are designed but not built yet.
int planned_stage(const char *word) {
  static const struct { const char *word; int stage; } later[] = {
    {"import", 4}, {"export", 4}, {"async", 4}, {"server", 4}, {"migration", 4},
    {"secret", 4}, {"bytes", 4}, {"file", 4}, {"http", 4}, {"json", 4}, {"db", 4}, {"auth", 4}, {"env", 4}, {"log", 4}, {"time", 4},
    {"view", 5}, {"theme", 5}, {"style", 5}, {"state", 5}, {"computed", 5}, {"load", 5}, {"watch", 5},
  };
  for (size_t i = 0; i < sizeof later / sizeof *later; i++)
    if (!strcmp(later[i].word, word)) return later[i].stage;
  return 0;
}

static _Noreturn void not_built(Loc loc, const char *what, int stage) {
  fatal_at(loc, "See README.md for the stages.", "%s is planned for stage %d and is not built yet", what, stage);
}

static void check_stage(const Token *t) {
  int stage = t->kind == T_KEYWORD || t->kind == T_NAME ? planned_stage(t->text) : 0;
  if (stage) not_built(t->loc, text_format("`%s`", t->text), stage);
}

static Token *expect_name(const char *what) {
  Token *t = peek();
  if (t->kind == T_KEYWORD)
    fatal_at(t->loc, "Choose another name.", "`%s` is a word of the language, so it cannot be %s", t->text, what);
  if (t->kind != T_NAME) fatal_at(t->loc, NULL, "Expected %s, but found %s", what, describe(t));
  return next();
}

static Type *parse_type(void);

static Type *parse_plain_type(void) {
  static const char *const help = "Types are int, float, decimal, bool, string, a list like [int], a map like {string: int}, and your own classes.";
  Token *t = peek();
  if (take('[')) {
    Type *item = parse_type();
    expect_token(']', "`]`", "A list type looks like: [int]");
    return list_of(item);
  }
  if (take('{')) {
    skip_newlines();
    Type *key = parse_type();
    expect_token(':', "`:`", "A map type looks like: {string: int}");
    Type *item = parse_type();
    skip_newlines();
    Loc end = peek()->loc;
    expect_token('}', "`}`", "A map type looks like: {string: int}");
    Type *map = map_of(key, item);
    if (!map->loc.len) map->loc = span(t->loc, end);
    return map;
  }
  if (take('(')) {
    Type *inner = parse_type();
    expect_token(')', "`)`", NULL);
    return inner;
  }
  if (is_word(t, "fn")) {
    next();
    expect_token('(', "`(`", "A function type looks like: fn(int): string");
    Type **inputs = NULL, *result = &type_nothing;
    int count = 0, cap = 0;
    while (!is(')')) {
      LIST_ADD(inputs, count, cap, parse_type());
      if (!take(',')) break;
    }
    expect_token(')', "`,` or `)`", NULL);
    if (take(':')) result = parse_type();
    return fn_type(inputs, count, result, take_word("fails"));
  }
  if (is_word(t, "async")) check_stage(t);
  if (t->kind != T_NAME) fatal_at(t->loc, help, "Expected a type, but found %s", describe(t));
  next();
  Type *all[] = {&type_int, &type_float, &type_decimal, &type_bool, &type_string, &type_html};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++)
    if (!strcmp(all[i]->name, t->text)) return all[i];
  return named_type(t->text, t->loc);
}

static Type *parse_type(void) {
  go_deeper();
  Type *t = parse_plain_type();
  if (is(T_DEFAULT)) fatal_at(peek()->loc, NULL, "One `?` is enough");
  if (take('?')) t = optional_of(t);
  if (is('?')) fatal_at(peek()->loc, NULL, "One `?` is enough");
  depth--;
  return t;
}

// ---------- Values ----------

static Node *parse_string(Token *t, NodeKind kind) {
  Node *n = node(kind, t->loc);
  int cap = 0;
  for (int i = 0; i < t->part_count; i++) {
    StrPart *p = &t->parts[i];
    Node *item;
    if (p->text) {
      item = node(N_TEXT, t->loc);
      item->name = p->text;
    } else {
      Token *saved = tokens;
      int saved_count = token_count, saved_now = now;
      tokens = lex(p->start, p->end, true, &token_count);
      now = 0;
      item = parse_value();
      if (!is(T_EOF)) fatal_at(peek()->loc, "Only one value can go inside { }.", "Unexpected %s inside text", describe(peek()));
      tokens = saved;
      token_count = saved_count;
      now = saved_now;
    }
    LIST_ADD(n->items, n->item_count, cap, item);
  }
  return n;
}

// Reads `(a, b, name: c)` into `n`.
static void parse_args(Node *n) {
  int cap = 0;
  next(); // (
  while (!is(')')) {
    Arg arg = {.loc = peek()->loc};
    if (is(T_NAME) && peek_after()->kind == ':') {
      arg.name = next()->text;
      next();
    } else if (n->arg_count && n->args[n->arg_count - 1].name) {
      fatal_at(peek()->loc, "Put the values with names at the end.", "A value without a name cannot come after one with a name");
    }
    arg.value = parse_value();
    LIST_ADD(n->args, n->arg_count, cap, arg);
    if (!take(',')) break;
  }
  Loc end = peek()->loc;
  expect_token(')', "`,` or `)`", NULL);
  n->loc = span(n->loc, end);
}

static Node *parse_list(void) {
  Node *n = node(N_LIST, next()->loc);
  int cap = 0;
  while (!is(']')) {
    LIST_ADD(n->items, n->item_count, cap, parse_value());
    if (!take(',')) break;
  }
  Loc end = peek()->loc;
  expect_token(']', "`,` or `]`", NULL);
  n->loc = span(n->loc, end);
  return n;
}

static Node *parse_map(void) {
  Node *n = node(N_MAP, next()->loc);
  int cap = 0;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    LIST_ADD(n->items, n->item_count, cap, parse_value());
    expect_token(':', "`:`", "A map looks like: { \"Ali\": 90, \"Sara\": 95 }");
    skip_newlines();
    LIST_ADD(n->items, n->item_count, cap, parse_value());
    skip_newlines();
    if (!take(',')) break;
  }
  Loc end = peek()->loc;
  expect_token('}', "`,` or `}`", "A map looks like: { \"Ali\": 90, \"Sara\": 95 }");
  n->loc = span(n->loc, end);
  return n;
}

// Is this `(` the start of a short function, like (x) => x * 2 ?
static bool starts_lambda(void) {
  int level = 0;
  for (int i = now; i < token_count; i++) {
    int kind = tokens[i].kind;
    if (kind == '(') level++;
    if (kind == ')' && --level == 0) return i + 1 < token_count && tokens[i + 1].kind == T_ARROW;
  }
  return false;
}

static Node *parse_lambda(void) {
  Token *start = next();
  Node *n = node(N_LAMBDA, start->loc);
  Fn *fn = n->fn = mem(sizeof *fn);
  int cap = 0;
  fn->name = "";
  fn->is_short = true;
  while (!is(')')) {
    Token *t = expect_name("an input name");
    Input input = {.name = t->text, .loc = t->loc};
    if (take(':')) input.type = parse_type();
    if (is('=')) fatal_at(peek()->loc, NULL, "Inputs of a short function cannot have default values");
    LIST_ADD(fn->inputs, fn->input_count, cap, input);
    if (!take(',')) break;
  }
  expect_token(')', "`,` or `)`", NULL);
  fn->loc = n->loc = span(start->loc, next()->loc);
  skip_newlines();
  if (is('{')) {
    fn->body = parse_block();
  } else {
    fn->is_line = true;
    Token *t = peek();
    if (is_word(t, "return")) fatal_at(t->loc, "Write only the value, like: (x) => x * 2", "`return` is not needed here");
    Node *line = parse_statement();
    if (line->kind != N_EXPR && line->kind != N_SET) fatal_at(t->loc, "Put it inside { }, like: () => { ... }", "`%s` cannot be used here", t->text);
    fn->body = node(N_BLOCK, line->loc);
    int line_cap = 0;
    LIST_ADD(fn->body->items, fn->body->item_count, line_cap, line);
  }
  return n;
}

static Node *parse_match(void) {
  Node *n = node(N_MATCH, next()->loc);
  int cap = 0;
  n->a = parse_value();
  expect_token('{', "`{`", "Write it like: match payment { cash => ... }");
  go_deeper();
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is_word(peek(), "else") || is_word(peek(), "default") || is_word(peek(), "_"))
      fatal_at(peek()->loc, "Write one line for each choice. Then a new choice shows you every place to update.", "`match` has no line for \"everything else\"");
    if (is(T_NAME) && peek_after()->kind == '.') fatal_at(peek()->loc, "Write only the choice, like: cash => ...", "The name of the enum is not needed here");
    Token *t = expect_name("a choice");
    Arm arm = {.name = t->text, .loc = t->loc};
    int names = 0, locs = 0, loc_count = 0;
    if (take('(')) {
      arm.has_names = true;
      while (!is(')')) {
        Token *name = expect_name("a name for the value");
        LIST_ADD(arm.names, arm.name_count, names, name->text);
        LIST_ADD(arm.name_locs, loc_count, locs, name->loc);
        if (!take(',')) break;
      }
      expect_token(')', "`,` or `)`", NULL);
    }
    expect_token(T_ARROW, "`=>`", "Write it like: cash => \"Paid in cash\"");
    skip_newlines();
    if (is('{')) {
      arm.body = parse_block();
    } else {
      Node *line = parse_statement();
      arm.body = node(N_BLOCK, line->loc);
      int line_cap = 0;
      LIST_ADD(arm.body->items, arm.body->item_count, line_cap, line);
    }
    LIST_ADD(n->arms, n->arm_count, cap, arm);
    if (is(',')) fatal_at(peek()->loc, "Put each choice on its own line.", "`,` is not used here");
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put each choice on its own line.", "Unexpected %s", describe(peek()));
  }
  next();
  depth--;
  return n;
}

static Node *parse_if(void) {
  Token *start = next();
  Node *n = node(N_IF, start->loc);
  n->a = parse_value();
  if (is('=')) fatal_at(peek()->loc, "Use == to compare.", "`=` sets a value. It does not compare");
  n->b = parse_block();
  int saved = now;
  skip_newlines();
  if (!take_word("else")) {
    const char *help = help_for_word(peek());
    if (is(T_NAME) && (!strcmp(peek()->text, "elif") || !strcmp(peek()->text, "elseif")))
      fatal_at(peek()->loc, help, "`%s` is not a word of this language", peek()->text);
    now = saved;
    return n;
  }
  if (is_word(peek(), "if")) {
    grow_taller(); // a long list of `else if` is not deep for the reader
    Node *inner = parse_if();
    Node *statement = node(N_EXPR, inner->loc);
    statement->a = inner;
    n->c = node(N_BLOCK, inner->loc);
    int cap = 0;
    LIST_ADD(n->c->items, n->c->item_count, cap, statement);
  } else {
    n->c = parse_block();
  }
  return n;
}

static Node *parse_simple(void) {
  Token *t = peek();
  Node *n;
  if (is_word(t, "new") && peek_after()->kind == T_NAME) fatal_at(t->loc, help_for_word(t), "`new` is not used here");
  if (t->kind == T_KEYWORD) check_stage(t);
  switch (t->kind) {
    case T_INT: case T_FLOAT:
      next();
      n = node(t->kind == T_INT ? N_INT : N_FLOAT, t->loc);
      n->name = t->text;
      return n;
    case T_STRING: next(); return parse_string(t, N_STRING);
    case '(': {
      if (starts_lambda()) return parse_lambda();
      next();
      n = parse_value();
      Loc end = peek()->loc;
      expect_token(')', "`)`", NULL);
      n->loc = span(t->loc, end);
      return n;
    }
    case '[': return parse_list();
    case '{': return parse_map();
    case T_NAME:
      next();
      if (is('(')) {
        n = node(N_CALL, t->loc);
        n->name = t->text;
        parse_args(n);
        return n;
      }
      if (is(T_ARROW)) fatal_at(t->loc, text_format("Write it like: (%s) => ...", t->text), "The inputs of a short function need ( )");
      if (is(T_STRING) && peek()->loc.pos == t->loc.pos + t->loc.len) {
        bool is_sql = is_word(t, "sql");
        if (is_sql || is_word(t, "html")) {
          uses_web = true;
          return parse_string(next(), is_sql ? N_SQL : N_HTML);
        }
        not_built(t->loc, text_format("Special text with `%s`", t->text), 4);
      }
      n = node(N_NAME, t->loc);
      n->name = t->text;
      return n;
    case T_KEYWORD:
      if (is_word(t, "true") || is_word(t, "false")) {
        next();
        n = node(N_BOOL, t->loc);
        n->flag = is_word(t, "true");
        return n;
      }
      if (is_word(t, "null")) return node(N_NULL, next()->loc);
      if (is_word(t, "if")) return parse_if();
      if (is_word(t, "match")) return parse_match();
      if (is_word(t, "this")) {
        n = node(N_NAME, next()->loc);
        n->name = "this";
        return n;
      }
      if (is_word(t, "super")) {
        next();
        if (!is('.')) fatal_at(t->loc, "Write it like: super.name()", "`super` can only be used to call a function of the parent");
        next();
        n = node(N_SUPER, t->loc);
        n->name = expect_name("a function name")->text;
        if (!is('(')) fatal_at(peek()->loc, "Fields of the parent are read with `this`, like: this.name", "`super` can only be used to call a function of the parent");
        parse_args(n);
        return n;
      }
      break;
  }
  fatal_at(t->loc, NULL, "Expected a value, but found %s", describe(t));
}

// Reads what can follow a value: .name  .name(...)  ?.name  [index]  (...)
static Node *parse_postfix(Node *n) {
  for (;; grow_taller()) {
    Loc start = n->loc;
    if (is('.') || is(T_SAFE)) {
      bool safe = next()->kind == T_SAFE;
      skip_newlines();
      Token *name = expect_name("a name after the `.`");
      Node *base = n;
      n = node(is('(') ? N_METHOD : N_FIELD, start);
      n->name = name->text;
      n->loc2 = name->loc;
      n->flag = safe;
      n->a = base;
      if (is('<') && base->kind == N_NAME && !strcmp(base->name, "db") && tokens[now + 1].kind == T_NAME && tokens[now + 2].kind == '>' && tokens[now + 3].kind == '(') {
        next();
        n->declared = parse_type();
        next();
        n->kind = N_METHOD;
      } else if (is('<') && base->kind == N_NAME && !strcmp(base->name, "db") && (is_word(name, "all") || is_word(name, "one") || is_word(name, "insert"))) {
        fatal_at(peek()->loc, text_format("Write it like: db.%s<Note>(...)", name->text), "`db.%s` needs the name of a class between `<` and `>`", name->text);
      } else if (is('<') && base->kind == N_NAME && strcmp(base->name, "db") && planned_stage(base->name)) not_built(start, text_format("`%s`", base->name), planned_stage(base->name));
      if (n->kind == N_METHOD) parse_args(n);
      else n->loc = span(start, name->loc);
    } else if (is('[')) {
      next();
      Node *base = n;
      n = node(N_INDEX, start);
      n->a = base;
      n->b = parse_value();
      n->loc = span(start, peek()->loc);
      expect_token(']', "`]`", NULL);
    } else if (is('(')) {
      Node *base = n;
      n = node(N_CALL_VALUE, start);
      n->a = base;
      parse_args(n);
    } else {
      return n;
    }
  }
}

static Node *parse_unary(void) {
  Token *t = peek();
  Node *n;
  go_deeper();
  if (t->kind == '-' || t->kind == '!') {
    next();
    n = node(t->kind == '-' ? N_NEGATE : N_NOT, t->loc);
    n->a = parse_unary();
    n->loc = span(t->loc, n->a->loc);
  } else if (is_word(t, "try") || is_word(t, "await")) {
    next();
    n = node(is_word(t, "try") ? N_TRY : N_AWAIT, t->loc);
    n->a = parse_unary();
    n->loc = span(t->loc, n->a->loc);
  } else {
    n = parse_simple();
    if (is('.') && is_word(t, "console")) fatal_at(t->loc, help_for_word(t), "`console` is not known here");
    n = parse_postfix(n);
  }
  depth--;
  return n;
}

static int strength(int kind) {
  switch (kind) {
    case T_DEFAULT: return 1;
    case T_OR: return 2;
    case T_AND: return 3;
    case T_EQ: case T_NE: return 4;
    case '<': case '>': case T_LE: case T_GE: return 5;
    case '+': case '-': return 6;
    case '*': case '/': case '%': return 7;
    default: return 0;
  }
}

static Node *parse_binary(int lowest) {
  Token *first = peek();
  Node *left = parse_unary();
  while (strength(peek()->kind) >= lowest) {
    grow_taller();
    Token *t = next();
    int s = strength(t->kind);
    skip_newlines();
    Node *n = node(t->kind == T_DEFAULT ? N_DEFAULT : N_BINARY, t->loc);
    n->op = t->kind;
    n->a = left;
    Token *second = peek();
    // a ?? b ?? c tries them from left to right, so the right side is read first.
    if (t->kind == T_DEFAULT) go_deeper();
    n->b = parse_binary(t->kind == T_DEFAULT ? s : s + 1);
    if (t->kind == T_DEFAULT) depth--;
    n->loc = span(left->loc, n->b->loc);
    bool mixed = t->kind == T_DEFAULT && ((left->kind == N_BINARY && (left->op == T_AND || left->op == T_OR) && first->kind != '(') ||
                                          (n->b->kind == N_BINARY && (n->b->op == T_AND || n->b->op == T_OR) && second->kind != '('));
    if (mixed) fatal_at(t->loc, "Add ( ) to show what belongs together, like: (a ?? false) && b", "`??` cannot be mixed with && or || like this");
    if ((s == 4 || s == 5) && strength(peek()->kind) == s)
      fatal_at(peek()->loc, "Join two comparisons with &&, like: a < b && b < c", "Only two values can be compared at a time");
    left = n;
  }
  return left;
}

static Node *parse_value(void) {
  int outer = height;
  go_deeper();
  height = 0;
  Node *n = parse_binary(1);
  if (is('?')) fatal_at(peek()->loc, "To choose between values: if ready { 1 } else { 2 }", "`?` cannot be used here");
  if (is_word(peek(), "catch")) {
    Node *left = n;
    n = node(N_CATCH, next()->loc);
    n->a = left;
    n->loc = span(left->loc, n->loc);
    if (is(T_NAME) && peek_after()->kind == '{') {
      Token *name = next();
      n->flag = true;
      n->name = name->text;
      n->loc2 = name->loc;
      n->b = parse_block();
    } else {
      if (is('{') && peek_after()->kind != '}' && peek_after()->kind != T_STRING && peek_after()->kind != T_INT)
        fatal_at(peek()->loc, "Write it like: catch err { ... }", "The error needs a name here");
      n->b = parse_value();
    }
  }
  grow_taller();
  if (height < outer) height = outer;
  depth--;
  return n;
}

// ---------- Statements ----------

static Node *parse_let(void) {
  Token *word = next();
  Token *name = expect_name("a name");
  Node *n = node(N_LET, name->loc);
  n->name = name->text;
  n->flag = is_word(word, "var");
  if (take(':')) n->declared = parse_type();
  expect_token('=', "`=` and a value", "Every name needs a value from the start, like: let count = 0");
  skip_newlines();
  n->a = parse_value();
  return n;
}

static Node *parse_for(void) {
  Node *n = node(N_FOR, next()->loc);
  if (is('(')) fatal_at(peek()->loc, "Write it like: for i in 1..10 { }", "`for` does not use ( )");
  Token *name = expect_name("a name");
  n->name = name->text;
  n->loc = name->loc;
  if (take(',')) {
    Token *second = expect_name("a second name");
    n->name2 = second->text;
    n->loc2 = second->loc;
  }
  static const char *const help = "Write it like: for item in list { }, or: for i in 1..10 { }";
  if (!take_word("in")) fatal_at(peek()->loc, help, "Expected `in`, but found %s", describe(peek()));
  n->a = parse_value();
  if (take(T_RANGE)) {
    n->b = parse_value();
    if (n->name2) fatal_at(n->loc2, "Write it like: for i in 1..10 { }", "Counting with `..` uses only one name");
  } else {
    n->op = FOR_LIST;
    if (!is('{')) fatal_at(peek()->loc, help, "Expected `{` or `..`, but found %s", describe(peek()));
  }
  n->c = parse_block();
  return n;
}

static Node *parse_statement(void) {
  Token *t = peek();
  Node *n;
  if (is_word(t, "let") || is_word(t, "var")) return parse_let();
  if (is_word(t, "while")) {
    n = node(N_WHILE, next()->loc);
    n->a = parse_value();
    if (is('=')) fatal_at(peek()->loc, "Use == to compare.", "`=` sets a value. It does not compare");
    n->b = parse_block();
    return n;
  }
  if (is_word(t, "for")) return parse_for();
  if (is_word(t, "break")) return node(N_BREAK, next()->loc);
  if (is_word(t, "continue")) return node(N_CONTINUE, next()->loc);
  if (is_word(t, "return")) {
    n = node(N_RETURN, next()->loc);
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) n->a = parse_value();
    return n;
  }
  if (is_word(t, "fail")) {
    n = node(N_FAIL, next()->loc);
    if (is(T_NEWLINE) || is('}') || is(T_EOF)) fatal_at(t->loc, "Write it like: fail \"The name is empty\"", "`fail` needs a message");
    n->a = parse_value();
    return n;
  }
  if (is_word(t, "fn")) fatal_at(t->loc, "Move it outside, to the top level of the file.", "A function cannot be made inside another function");
  if (t->kind == T_NAME) {
    int kind = peek_after()->kind;
    const char *help = help_for_word(t);
    if (kind == ':') fatal_at(t->loc, "Start with `let` or `var`, like: let count: int = 0", "A new name needs `let` or `var`");
    if (help && (kind == T_NAME || kind == T_STRING)) fatal_at(t->loc, help, "`%s` is not used like this", t->text);
    if (kind == T_NAME && planned_stage(t->text)) check_stage(t);
  }
  n = node(N_EXPR, t->loc);
  n->a = parse_value();
  n->loc = n->a->loc;
  if (is('=') || (peek()->kind >= T_ADD_SET && peek()->kind <= T_DIV_SET)) {
    NodeKind kind = n->a->kind;
    if ((kind != N_NAME && kind != N_FIELD && kind != N_INDEX) || !strcmp(n->a->name ? n->a->name : "", "this"))
      fatal_at(peek()->loc, "Only a name, a field or a place in a list or map can be set, like: count = 5", "`=` cannot be used here");
    n->kind = N_SET;
    n->b = n->a;
    n->op = next()->kind;
    skip_newlines();
    n->a = parse_value();
  }
  return n;
}

static Node *parse_block(void) {
  Node *block = node(N_BLOCK, peek()->loc);
  int cap = 0;
  go_deeper();
  expect_token('{', "`{`", NULL);
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(block->loc, "Add } where this part ends.", "This `{` has no matching `}`");
    int outer = operators;
    operators = 0;
    LIST_ADD(block->items, block->item_count, cap, parse_statement());
    operators = outer;
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) {
      const char *help = help_for_word(peek());
      fatal_at(peek()->loc, help ? help : "Put the next statement on a new line.", "Unexpected %s", describe(peek()));
    }
  }
  block->loc = span(block->loc, next()->loc);
  depth--;
  return block;
}

static Default *parse_default(const Token *name, Type *type) {
  Default *d = mem(sizeof *d);
  skip_newlines();
  int outer = operators;
  operators = 0;
  *d = (Default){.type = type, .loc = name->loc, .name = name->text, .id = program->default_count};
  d->value = parse_value();
  operators = outer;
  LIST_ADD(program->defaults, program->default_count, program->default_cap, d);
  return d;
}

static void parse_inputs(Fn *fn) {
  int cap = 0;
  next(); // (
  while (!is(')')) {
    Token *t = expect_name("an input name");
    Input input = {.name = t->text, .loc = t->loc};
    if (!take(':')) fatal_at(t->loc, text_format("Write it like: %s: int", t->text), "The input `%s` needs a type", t->text);
    input.type = parse_type();
    if (take('=')) input.fallback = parse_default(t, input.type);
    else if (!fn->is_api && !fn->is_page && fn->input_count && fn->inputs[fn->input_count - 1].fallback)
      fatal_at(t->loc, "Put inputs with default values at the end.", "An input without a default value cannot come after one with a default");
    LIST_ADD(fn->inputs, fn->input_count, cap, input);
    if (!take(',')) break;
  }
  expect_token(')', "`,` or `)`", NULL);
}

static Fn *parse_fn(bool has_body) {
  bool is_async = take_word("async");
  next();
  Token *name = expect_name("a function name");
  Fn *fn = mem(sizeof *fn);
  fn->is_async = is_async;
  fn->name = name->text;
  fn->loc = name->loc;
  fn->result = &type_nothing;
  if (!is('(')) expect_token('(', "`(`", "Write it like: fn name() { }");
  parse_inputs(fn);
  if (is('-')) fatal_at(peek()->loc, "Write the result type after `:`, like: fn add(a: int): int { }", "`->` is not used here");
  if (take(':')) fn->result = parse_type();
  fn->fails = take_word("fails");
  if (fn->fails && is(':')) fatal_at(peek()->loc, text_format("Write it like: fn %s(): int fails { }", fn->name), "`fails` comes after the result type");
  if (has_body) fn->body = parse_block();
  else if (is('{')) fatal_at(peek()->loc, "Write only the first line, like: fn price(): decimal", "A function in an interface has no code");
  return fn;
}

// ---------- Classes and enums ----------

static Name parse_class_name(const char *what) {
  Token *t = expect_name(what);
  return (Name){t->text, t->loc};
}

// `private`, `override` and `secret` are only special when a member follows them.
static bool take_modifier(const char *word) {
  if (!is_word(peek(), word) || (peek_after()->kind != T_NAME && peek_after()->kind != T_KEYWORD)) return false;
  next();
  return true;
}

static Class *parse_class(void) {
  Class *c = mem(sizeof *c);
  c->is_interface = is_word(next(), "interface");
  Name name = parse_class_name(c->is_interface ? "an interface name" : "a class name");
  c->name = name.name;
  c->loc = name.loc;
  c->type = named_type(name.name, name.loc);
  c->make.name = name.name;
  c->make.loc = name.loc;
  int cap = 0;
  if (is('(')) fatal_at(peek()->loc, "Write the fields inside { }, like: name: string", "A class has no list of inputs");
  if (!c->is_interface && take_word("extends")) {
    c->parent_name = parse_class_name("a class name");
    if (is(',')) fatal_at(peek()->loc, "Use interfaces for the others: class A extends B implements C, D", "A class can only have one parent");
  }
  if (!c->is_interface && take_word("implements"))
    do LIST_ADD(c->interface_names, c->interface_count, cap, parse_class_name("an interface name")); while (take(','));
  Loc open = peek()->loc;
  expect_token('{', "`{`", NULL);
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add } where this part ends.", "This `{` has no matching `}`");
    Token *start = peek();
    if (take_modifier("secret")) not_built(start->loc, "`secret`", 4);
    bool is_private = take_modifier("private"), is_override = take_modifier("override");
    if (!is_private) is_private = take_modifier("private");
    if (is_word(peek(), "fn") || (is_word(peek(), "async") && is_word(peek_after(), "fn"))) {
      Fn *fn = parse_fn(!c->is_interface);
      fn->class = c;
      fn->is_private = is_private;
      fn->is_override = is_override;
      if (c->is_interface && (is_private || is_override)) fatal_at(start->loc, NULL, "`%s` cannot be used in an interface", start->text);
      LIST_ADD(c->methods, c->method_count, c->method_cap, fn);
    } else {
      if (c->is_interface) fatal_at(start->loc, "Write only functions, like: fn price(): decimal", "An interface lists functions, but this is %s", describe(start));
      if (is_override) fatal_at(start->loc, NULL, "`override` is only for functions");
      if (is_word(peek(), "let")) fatal_at(peek()->loc, "Write only the name and type, like: name: string", "`let` is not used for fields");
      Field *f = mem(sizeof *f);
      f->is_private = is_private;
      f->is_var = take_word("var");
      f->class = c;
      Token *t = expect_name("a field or a function");
      f->name = t->text;
      f->loc = t->loc;
      if (is('(')) fatal_at(t->loc, text_format("Write it like: fn %s() { }", t->text), "A function starts with `fn`");
      if (!take(':')) fatal_at(t->loc, text_format("Write it like: %s: int", t->text), "The field `%s` needs a type", t->text);
      f->type = parse_type();
      if (take('=')) f->fallback = parse_default(t, f->type);
      LIST_ADD(c->fields, c->field_count, c->field_cap, f);
    }
    if (is(',')) fatal_at(peek()->loc, "Put each field on its own line.", "`,` is not used here");
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) fatal_at(peek()->loc, "Put each field and function on its own line.", "Unexpected %s", describe(peek()));
  }
  next();
  return c;
}

static Enum *parse_enum(void) {
  next();
  Enum *e = mem(sizeof *e);
  Name name = parse_class_name("an enum name");
  e->name = name.name;
  e->loc = name.loc;
  e->type = named_type(name.name, name.loc);
  int cap = 0;
  Loc open = peek()->loc;
  expect_token('{', "`{`", NULL);
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add } where this part ends.", "This `{` has no matching `}`");
    Token *t = expect_name("a choice");
    Choice choice = {.name = t->text, .loc = t->loc};
    choice.make.name = text_format("%s.%s", e->name, t->text);
    choice.make.loc = t->loc;
    if (is('(')) {
      parse_inputs(&choice.make);
      if (!choice.make.input_count) fatal_at(t->loc, "Remove the ( ).", "`%s` has empty brackets", t->text);
    }
    LIST_ADD(e->choices, e->choice_count, cap, choice);
    if (is(',')) fatal_at(peek()->loc, "Put each choice on its own line.", "`,` is not used here");
    if (is('=')) fatal_at(peek()->loc, "A choice is only a name. To keep data in it, write: card(last4: string)", "`=` cannot be used here");
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) fatal_at(peek()->loc, "Put each choice on its own line.", "Unexpected %s", describe(peek()));
  }
  next();
  if (!e->choice_count) fatal_at(e->loc, NULL, "The enum `%s` has no choices", e->name);
  return e;
}

// ---------- Tables, apis and pages ----------

// table notes of Note { id: auto }
static Table *parse_table(void) {
  static const char *const help = "The choices are: auto, unique, max 255, references other_table";
  next();
  Table *table = mem(sizeof *table);
  Token *name = expect_name("a table name");
  table->name = name->text;
  table->loc = name->loc;
  if (!take_word("of")) fatal_at(peek()->loc, "Write it like: table notes of Note { id: auto }", "Expected `of`, but found %s", describe(peek()));
  table->class_name = parse_class_name("a class name");
  Loc open = peek()->loc;
  int cap = 0;
  expect_token('{', "`{`", "Write it like: table notes of Note { id: auto }");
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add } where this part ends.", "This `{` has no matching `}`");
    Token *t = expect_name("a field of the class");
    TableField f = {.name = t->text, .loc = t->loc};
    expect_token(':', "`:`", "Write it like: id: auto");
    do {
      Token *option = peek();
      if (take_word("auto")) f.is_auto = true;
      else if (take_word("unique")) f.is_unique = true;
      else if (take_word("max")) {
        Token *number = peek();
        expect_token(T_INT, "a number", "Write it like: max 255");
        f.max_loc = number->loc;
        for (const char *c = number->text; *c && f.max < 100000000; c++) f.max = f.max * 10 + (*c - '0');
        if (f.max < 1 || f.max > 100000000) fatal_at(number->loc, NULL, "`max` must be from 1 to 100000000");
      } else if (take_word("references")) {
        Token *other = expect_name("a table name");
        f.references = other->text;
        f.references_loc = other->loc;
      } else {
        fatal_at(option->loc, help, "Expected what is special about `%s`, but found %s", f.name, describe(option));
      }
    } while (take(','));
    LIST_ADD(table->fields, table->field_count, cap, f);
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put each field on its own line.", "Unexpected %s", describe(peek()));
  }
  next();
  program->uses_db = uses_web = true;
  return table;
}

// The path of an api or page. A {name} in it becomes an input.
static const char *parse_path(void) {
  Token *t = peek();
  static const char *const help = "Write it like: \"/notes\", or with an input: \"/notes/{id}\"";
  if (t->kind != T_STRING) fatal_at(t->loc, help, "Expected a path, but found %s", describe(t));
  next();
  Buf path = {0};
  for (int i = 0; i < t->part_count; i++) {
    StrPart *p = &t->parts[i];
    if (p->text) {
      buf_text(&path, p->text);
      continue;
    }
    int count;
    Token *name = lex(p->start, p->end, true, &count);
    bool starts = path.len && path.data[path.len - 1] == '/';
    bool ends = i + 1 == t->part_count || (t->parts[i + 1].text && t->parts[i + 1].text[0] == '/');
    if (count != 2 || name->kind != T_NAME || !starts || !ends) fatal_at((Loc){p->start, p->end - p->start}, help, "Only the name of one input can go between two `/`");
    buf_format(&path, "{%s}", name->text);
  }
  if (!path.len || path.data[0] != '/') fatal_at(t->loc, help, "A path must start with `/`");
  for (const char *c = path.data; *c; c++)
    if (*c <= ' ' || *c > '~' || strchr("?#%\\\"<>", *c)) fatal_at(t->loc, help, "A path can only have letters, digits and signs such as `-`, `_` and `.`");
  if (strstr(path.data, "//")) fatal_at(t->loc, help, "A path cannot have two `/` together");
  return path.data;
}

static void parse_allow(void) {
  static const char *const help = "Write one of these before the `{`: allow public, allow user, allow role(\"admin\")";
  if (!is_word(peek(), "allow")) fatal_at(peek()->loc, help, "Say who can use this, with `allow`");
  next();
  if (is_word(peek(), "user") || is_word(peek(), "role")) not_built(peek()->loc, text_format("`allow %s`", peek()->text), 4);
  if (!take_word("public")) fatal_at(peek()->loc, help, "Expected who can use this, but found %s", describe(peek()));
}

// api GET "/notes/{id}" (id: int): Note fails allow public { }
// page "/" (search: string = "") allow public { }
static Route *parse_route(void) {
  Route *r = mem(sizeof *r);
  Fn *fn = r->fn = mem(sizeof *fn);
  Token *word = next();
  r->loc = fn->loc = word->loc;
  r->method = "GET";
  fn->is_page = is_word(word, "page");
  fn->is_api = !fn->is_page;
  fn->result = &type_nothing;
  if (fn->is_api) {
    static const char *const names[] = {"GET", "POST", "PUT", "PATCH", "DELETE"};
    Token *t = next();
    r->method = NULL;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
      if (is_word(t, names[i])) r->method = names[i];
    if (!r->method) fatal_at(t->loc, "Use GET, POST, PUT, PATCH or DELETE, like: api GET \"/notes\" (): [Note] allow public { }", "Expected a method, but found %s", describe(t));
  }
  r->path_loc = peek()->loc;
  r->path = parse_path();
  fn->name = text_format("%s %s", fn->is_page ? "page" : r->method, r->path);
  if (!is('(')) expect_token('(', "`(`", fn->is_page ? "Write it like: page \"/\" () allow public { }" : "Write it like: api GET \"/notes\" (): [Note] allow public { }");
  parse_inputs(fn);
  if (is(':') && fn->is_page) fatal_at(peek()->loc, "Remove the type. A page shows things with heading(...), text(...) and others.", "A page does not give a value back");
  if (take(':')) fn->result = parse_type();
  fn->fails = take_word("fails") || fn->is_page;
  if (fn->is_api && is(':')) fatal_at(peek()->loc, "Write it like: (): [Note] fails allow public { }", "`fails` comes after the result type");
  parse_allow();
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Write it like: (): [Note] fails allow public { }", "`fails` comes before `allow`");
  fn->body = parse_block();
  uses_web = true;
  return r;
}

static Fn *parse_test(void) {
  Token *t = (next(), next());
  if (t->part_count != 1 || !t->parts[0].text) fatal_at(t->loc, "Use plain text for the name.", "A test name cannot have values in it");
  Fn *fn = mem(sizeof *fn);
  fn->name = t->parts[0].text;
  fn->loc = t->loc;
  fn->result = &type_nothing;
  fn->is_test = true;
  fn->body = parse_block();
  return fn;
}

Program *parse(void) {
  Program *p = program = mem(sizeof *p);
  Fn *loose = NULL; // code outside functions becomes `main`
  int loose_cap = 0;
  tokens = lex(0, source.len, false, &token_count);
  now = depth = height = operators = 0;
  types_start();
  for (skip_newlines(); !is(T_EOF); skip_newlines()) {
    Token *t = peek();
    int after = peek_after()->kind;
    if (is_word(t, "fn") || (is_word(t, "async") && is_word(peek_after(), "fn"))) LIST_ADD(p->fns, p->fn_count, p->fn_cap, parse_fn(true));
    else if (is_word(t, "class") || is_word(t, "interface")) LIST_ADD(p->classes, p->class_count, p->class_cap, parse_class());
    else if (is_word(t, "enum")) LIST_ADD(p->enums, p->enum_count, p->enum_cap, parse_enum());
    else if (is_word(t, "test") && peek_after()->kind == T_STRING) LIST_ADD(p->tests, p->test_count, p->test_cap, parse_test());
    else if (is_word(t, "table") && after == T_NAME) LIST_ADD(p->tables, p->table_count, p->table_cap, parse_table());
    else if ((is_word(t, "page") && (after == T_STRING || after == T_NAME)) || (is_word(t, "api") && (after == T_NAME || after == T_STRING)))
      LIST_ADD(p->routes, p->route_count, p->route_cap, parse_route());
    else {
      if (t->kind == T_KEYWORD || after == T_NAME || after == T_KEYWORD || after == T_STRING) check_stage(t);
      if (!loose) {
        loose = mem(sizeof *loose);
        *loose = (Fn){.name = "main", .loc = t->loc, .result = &type_nothing, .body = node(N_BLOCK, t->loc), .is_loose = true};
      }
      operators = 0;
      LIST_ADD(loose->body->items, loose->body->item_count, loose_cap, parse_statement());
    }
    if (!is(T_NEWLINE) && !is(T_EOF)) {
      const char *help = help_for_word(peek());
      fatal_at(peek()->loc, help ? help : "Put the next part on a new line.", "Unexpected %s", describe(peek()));
    }
  }
  for (int i = 0; i < p->table_count; i++) p->tables[i]->id = i;
  for (int i = 0; i < p->route_count; i++) p->routes[i]->fn->id = i;
  if (loose) {
    for (int i = 0; i < p->fn_count; i++)
      if (!strcmp(p->fns[i]->name, "main"))
        fatal_at(loose->loc, "Move this code into `main`, or remove `fn main()`.", "This code is outside `main`, so it would never run");
    LIST_ADD(p->fns, p->fn_count, p->fn_cap, loose);
  }
  return p;
}
