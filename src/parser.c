// Turns tokens into a program tree.
#include <ctype.h>
#include <stdio.h>
#include "packages.h"
#include <string.h>

static Token *tokens;
static int token_count, now, depth;
static int height;    // how tall the tree is, inside the value that is being read
static int operators; // in the statement that is being read
static Program *program;
static int file; // the number of the file that is being read
static bool in_screen; // inside a page or view
static bool in_window; // inside a window or a screen of an app
static Param *params;  // the T of the function or class that is being read
static int param_count;

static Node *parse_value(void);
static Node *parse_block(void);
static Node *parse_statement(void);
static Node *parse_let(void);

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

static const char *help_for_word(const Token *t);

static void expect_token(int kind, const char *what, const char *help) {
  if (!help && !is(kind)) help = help_for_word(peek());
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

// A bracket that is never closed is only noticed on a later line, so the message points at the bracket.
static void expect_close(int kind, const char *what, Loc open) {
  if (!is(kind) && (is(T_EOF) || line_of(peek()->loc.pos) != line_of(open.pos)) && !help_for_word(peek()))
    fatal_at(open, text_format("Add `%c` where this part ends. After it, %s was found on line %d.", kind, describe(peek()), line_of(peek()->loc.pos)), "This `%c` has no matching `%c`", kind == ')' ? '(' : '[', kind);
  expect_token(kind, what, NULL);
}

// Words from other languages, and the way to say them here.
static const char *help_for_word(const Token *t) {
  static const char *const words[][2] = {
    {"const", "Use `let` here. `const` is for a fixed value at the top of a file, outside functions, like: const maxItems = 50"},
    {"type", "Write `type` at the top of a file, outside functions, like: type UserId = int"},
    {"func", "Use `fn` to make a function."},
    {"def", "Use `fn` to make a function."}, {"fun", "Use `fn` to make a function."},
    {"echo", "Use print(...) to show something."}, {"printf", "Use print(...) to show something."},
    {"elseif", "Write `else if` as two words."}, {"elif", "Write `else if`."},
    {"switch", "Use `match`, like: match status { 200 => \"OK\" ... }"},
    {"do", "Write it like: do { ... } while tries < 3"}, {"until", "Use `while !condition { }`"},
    {"and", "Write && for \"and\"."}, {"or", "Write || for \"or\"."}, {"not", "Write ! for \"not\"."},
    {"int", "Write the name first: `let count: int = 5`"}, {"float", "Write the name first: `let size: float = 1.5`"},
    {"string", "Write the name first: `let name: string = \"Ali\"`"}, {"bool", "Write the name first: `let ready: bool = true`"},
    {"console", "Use print(...) to show something."}, {"throw", "Write: fail \"message\""}, {"new", "Leave it out: User(\"Ali\")"},
    {"in", "To see if a list has an item, write: list.contains(item)"}, {"is", "Use == to compare. `is` is for classes and errors, like: if err is OutOfStock { }"}, {"unless", "Use `if !condition { }`"}, {"function", "Use `fn` to make a function."},
    {"struct", "Use `class`."}, {"nil", "Write `null`."}, {"None", "Write `null`."}, {"undefined", "Write `null`."}, {"self", "Write `this`."},
  };
  if (t->kind != T_NAME && !is_word(t, "in")) return NULL;
  for (size_t i = 0; i < sizeof words / sizeof *words; i++)
    if (!strcmp(words[i][0], t->text)) return words[i][1];
  return NULL;
}

// Parts of the language that are designed but not built yet.
int planned_stage(const char *word) {
  static const struct { const char *word; int stage; } later[] = {
    {"migration", 4}, {"db", 4},
  };
  for (size_t i = 0; i < sizeof later / sizeof *later; i++)
    if (!strcmp(later[i].word, word)) return later[i].stage;
  return 0;
}

static _Noreturn void not_built(const Token *t) { fatal_at(t->loc, help_for_planned(t->text), "`%s` does not exist yet", t->text); }

static void check_stage(const Token *t) {
  static const char *const screen[] = {"state", "computed", "load", "live", "watch"};
  for (size_t i = 0; i < sizeof screen / sizeof *screen; i++)
    if (t->kind == T_NAME && !strcmp(screen[i], t->text) && t[1].kind == T_NAME)
      fatal_at(t->loc, "Write it like: page \"/\" () allow public { state count = 0 }", "`%s` can only be used directly inside a `page` or `view`", t->text);
  if (is_word(t, "server") || is_word(t, "view")) fatal_at(t->loc, is_word(t, "view") ? "Write it like: view Card(title: string) { }" : "Write it like: server fn save(text: string) fails allow public { }", "`%s` is not used correctly", t->text);
  if ((t->kind == T_KEYWORD || t->kind == T_NAME) && planned_stage(t->text)) not_built(t);
}

static Token *expect_name(const char *what) {
  Token *t = peek();
  if (t->kind == T_KEYWORD)
    fatal_at(t->loc, "Choose another name.", "`%s` is a word of the language, so it cannot be %s", t->text, what);
  if (t->kind != T_NAME) fatal_at(t->loc, NULL, "Expected %s, but found %s", what, describe(t));
  return next();
}

static bool in_guard; // in the condition of a line of `match`, so `(ok) =>` is not a short function
static Node **pending; // the names of `let { name, age } = user` that come after its value
static int pending_count, pending_cap, taken_count;

// Adds a statement, and the ones that belong to it.
static void add_line(Node *block, int *cap, Node *line) {
  LIST_ADD(block->items, block->item_count, *cap, line);
  for (int i = 0; i < pending_count; i++) LIST_ADD(block->items, block->item_count, *cap, pending[i]);
  pending_count = 0;
}
static Type *parse_type(void);
static int find_file(const char *name, Loc loc);
static const char *import_name(const Token *t);
static bool starts_unsafe(void); // see unsafe_parse.h
static Node *parse_unsafe(void);

// `markdown` and `video` are classes in runtime/, which are imported by themselves
static struct { const char *word, *class; bool here; } own_classes[] = {{"markdown", "Markdown", false}, {"video", "Video", false}, {"ai", "Ai", false}}; // here: this file uses it, see find_own_classes
#define OWN_CLASSES (int)(sizeof own_classes / sizeof *own_classes)
#define OWN_AI (OWN_CLASSES - 1)
#include "ai_parse.h"

static void simplify_own_classes(void) {
  for (int k = 0; k < OWN_CLASSES; k++) for (int i = 0; own_classes[k].here && i < token_count; i++)
    if (tokens[i].kind == T_NAME && !strcmp(tokens[i].text, own_classes[k].word) && tokens[i + 1].kind == '.' && (!i || (tokens[i - 1].kind != '.' && tokens[i - 1].kind != T_SAFE))) {
      tokens[i].text = own_classes[k].class;
      if (k == OWN_AI) simplify_ai(i);
    }
}
static bool own_json, own_picture, own_pdf; // this file makes its own type with the name `Json` or `Picture`

// The file that a type name comes from. An imported one is the same type as in its own file.
static const char *imported_from; // set while the type of an alias in another file is read. See aliases.h
static int scanned_file(const char **own);
static bool makes_type(const Token *t, int count, const char *name);
// `own` becomes the name that it has there, which is another one after: import { total as shopTotal }
static int file_with(const char **own) {
  const char *name = *own;
  if (imported_from) return scanned_file(own);
  int from = strcmp(name, "Error") && strcmp(name, "HttpReply") && strcmp(name, "Upload") ? file : 0;
  if ((!own_json && !strcmp(name, "Json")) || (!own_pdf && !strcmp(name, "Pdf"))) from = JSON_FILE;
  if (!own_picture && !strcmp(name, "Picture")) from = PICTURE_FILE;
  if ((!strcmp(name, "ProgramResult") || !strcmp(name, "Database") || !strcmp(name, "DatabaseStatus") || !strcmp(name, "Shared") || !strcmp(name, "Background")) && !makes_type(tokens, token_count, name)) from = JSON_FILE;
  for (int i = program->import_count - 1; i >= 0 && (program->imports[i].file == file || is_records_file(file)); i--)
    if (program->imports[i].file == file && !strcmp(program->imports[i].name, name)) from = program->imports[i].from, *own = program->imports[i].own;
  return from;
}

#include "aliases.h"

static Type *type_called(const char *name, Loc loc) {
  for (int i = 0; i < param_count; i++)
    if (!strcmp(params[i].name, name)) return params[i].type;
  Type *other = alias_called(name, loc);
  if (other) return other;
  int from = file_with(&name);
  return named_type(name, loc, from);
}

// Reads <string, int> after a name.
static Type **parse_given(int *count) {
  Type **given = NULL;
  int cap = 0;
  Loc open = next()->loc;
  *count = 0;
  while (!is('>')) {
    LIST_ADD(given, *count, cap, parse_type());
    if (!take(',')) break;
  }
  if (!*count) fatal_at(open, "Write it like: Page<string>", "There is no type between `<` and `>`");
  expect_token('>', "`,` or `>`", "Write it like: Page<string>");
  return given;
}

static bool in_each; // in a function that gives its values with `yield`

// each int, after the `:` of a function
static bool starts_each(void) { return is(T_NAME) && is_word(peek(), "each") && (peek_after()->kind == T_NAME || strchr("[{(", peek_after()->kind < 128 ? peek_after()->kind : ' ')); }

#define MOST_VALUES 5 // that can be together in ( )

// (int, string), after its first type
static Type *parse_many_type(const Token *open, Type *first) {
  Type **inputs = NULL;
  int count = 0, cap = 0;
  LIST_ADD(inputs, count, cap, first);
  while (take(',') && !is(')')) LIST_ADD(inputs, count, cap, parse_type());
  Loc all = span(open->loc, peek()->loc);
  expect_token(')', "`,` or `)`", "Write it like: (int, string)");
  if (count < 2) fatal_at(all, text_format("Write only: %s", first->name), "One type needs no `,`");
  if (count > MOST_VALUES) fatal_at(all, "Make a class with a field for each value.", "There can be at most %d values in ( ), but here are %d", MOST_VALUES, count);
  return many_of(program, inputs, count, all);
}

// [uint16]: a list of small numbers. Gives NULL for any other list.
static Type *parse_small_list(void) {
  static const struct { const char *name; CType kind; } sizes[] = {{"int8", C_INT8}, {"int16", C_INT16}, {"int32", C_INT32}, {"uint8", C_UINT8}, {"uint16", C_UINT16}, {"uint32", C_UINT32}, {"float32", C_FLOAT32}};
  if (peek_after()->kind != ']') return NULL;
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++)
    if (is_word(peek(), sizes[i].name)) return next(), next(), small_list(sizes[i].kind, sizes[i].name);
  return NULL;
}

static Type *parse_plain_type(void) {
  static const char *const help = "Types are int, float, decimal, bool, string, time, a list like [int], a map like {string: int}, and your own classes.";
  Token *t = peek();
  if (is_word(t, "null") && peek_after()->kind == '|') return next(), &type_null;
  if (starts_each()) fatal_at(t->loc, "Write it after a function: fn count(to: int): each int { }. To keep all values, use a list, like: [int]", "Only the result of a `fn` can be `each`");
  if (take('[')) {
    Type *small = parse_small_list();
    if (small) return small;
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
    if (is(',')) return parse_many_type(t, inner);
    expect_token(')', "`)`", NULL);
    return inner;
  }
  bool is_async = is_word(t, "async") && is_word(peek_after(), "fn");
  if (is_word(t, "fn") || is_async) {
    if (is_async) next();
    next();
    expect_token('(', "`(`", "A function type looks like: fn(int): string");
    Type **inputs = NULL, *result = &type_nothing;
    int count = 0, cap = 0;
    while (!is(')')) {
      if (is(T_SPREAD)) fatal_at(peek()->loc, "Use a list, like: fn([int]): int", "`...` cannot be used in the type of a function");
      LIST_ADD(inputs, count, cap, parse_type());
      if (!take(',')) break;
    }
    expect_token(')', "`,` or `)`", NULL);
    if (take(':')) result = parse_type();
    bool fails = take_word("fails");
    return is_async ? async_fn_type(inputs, count, result, fails) : fn_type(inputs, count, result, fails);
  }
  if (t->kind != T_NAME) fatal_at(t->loc, help, "Expected a type, but found %s", describe(t));
  next();
  Type *all[] = {&type_int, &type_float, &type_decimal, &type_bool, &type_time, &type_string, &type_html, &type_bytes};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++)
    if (!strcmp(all[i]->name, t->text)) return all[i];
  if (is('<')) {
    int count;
    Type **given = parse_given(&count);
    if (!strcmp(t->text, "Set") && count == 1) {
      Type *set = set_of(given[0]);
      if (!set->loc.len) set->loc = span(t->loc, tokens[now - 1].loc);
      return set;
    }
    const char *base = t->text;
    int from = file_with(&base);
    return generic_type(base, t->loc, from, given, count);
  }
  return type_called(t->text, t->loc);
}

// string | int | null, from the first `|` on.
static Type *parse_union(Type *first) {
  Type **members = NULL;
  int count = 0, cap = 0;
  Loc loc = tokens[now - 1].loc;
  LIST_ADD(members, count, cap, first);
  while (take('|')) {
    Type *t = &type_null;
    loc = span(loc, peek()->loc);
    if (!take_word("null")) t = parse_plain_type();
    if (take('?')) t = optional_of(t);
    LIST_ADD(members, count, cap, t);
  }
  for (int i = 0; i < count; i++)
    if (without_rules(members[i]) != members[i]) fatal_at(loc, text_format("Write the type without rules here: %s", without_rules(members[i])->name), "`%s` has rules, so it cannot be one of several types", members[i]->name);
  Type *t = union_of(members, count), *all = t->kind == TY_OPTIONAL ? t->item : t;
  if (is_union(all) && !all->loc.len) all->loc = loc;
  return t;
}

static bool in_js_library;
extern Type type_part;
static Type *parse_type(void) {
  if (in_js_library && is_word(peek(), "Part")) return next(), &type_part;
  go_deeper();
  Type *t = parse_plain_type();
  if (is(T_DEFAULT)) fatal_at(peek()->loc, NULL, "One `?` is enough");
  if (take('?')) t = optional_of(t);
  if (is('?')) fatal_at(peek()->loc, NULL, "One `?` is enough");
  if (is('|')) t = parse_union(t);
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
      simplify_own_classes();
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

// cache.get("top", minutes: 10, () => loadTop()): here the function comes last.
static bool is_cache_get(const Node *n) {
  return n->kind == N_METHOD && !strcmp(n->name, "get") && n->a->kind == N_NAME && !strcmp(n->a->name, "cache") && n->arg_count == 2 && !strcmp(n->args[1].name, "minutes");
}

static Node *parse_spread(void);

// Reads `(a, b, name: c)` into `n`.
// {class: "card", data-id: id}: the names of attributes need no quotes.
static Node *parse_attributes(const char *like) {
  Node *n = node(N_MAP, next()->loc);
  int cap = 0;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Node *key, *text;
    if (is(T_STRING)) key = parse_string(next(), N_STRING);
    else {
      if (!is(T_NAME) && !is(T_KEYWORD)) fatal_at(peek()->loc, text_format("Write it like: %s", like), "Expected a name, but found %s", describe(peek()));
      Token *t = next();
      const char *name = t->text;
      while (is('-') && (peek_after()->kind == T_NAME || peek_after()->kind == T_KEYWORD)) next(), name = text_format("%s-%s", name, next()->text);
      key = node(N_STRING, t->loc);
      text = node(N_TEXT, t->loc);
      text->name = name;
      int count = 0;
      LIST_ADD(key->items, key->item_count, count, text);
    }
    LIST_ADD(n->items, n->item_count, cap, key);
    expect_token(':', "`:`", text_format("Write it like: %s", like));
    skip_newlines();
    LIST_ADD(n->items, n->item_count, cap, parse_value());
    skip_newlines();
    if (!take(',')) break;
  }
  Loc end = peek()->loc;
  expect_token('}', "`,` or `}`", text_format("Write it like: %s", like));
  n->loc = span(n->loc, end);
  return n;
}

static bool has_own_fn(const char *name) {
  for (int i = 1; i < token_count; i++) if (tokens[i].kind == T_NAME && is_word(&tokens[i - 1], "fn") && !strcmp(tokens[i].text, name)) return true;
  return false;
}

static void parse_args(Node *n) {
  int cap = 0;
  Loc open = next()->loc;
  bool guard = in_guard;
  in_guard = false;
  while (!is(')')) {
    Arg arg = {.loc = peek()->loc};
    if ((is(T_NAME) || is_word(peek(), "class") || is_word(peek(), "in")) && peek_after()->kind == ':') {
      arg.name = next()->text;
      next();
    } else if (n->arg_count && n->args[n->arg_count - 1].name && !is_cache_get(n)) {
      fatal_at(peek()->loc, "Put the values with names at the end.", "A value without a name cannot come after one with a name");
    }
    bool attributes = is('{') && !arg.name && !n->arg_count && n->kind == N_CALL && n->name && is_html_tag(n->name) && !has_own_fn(n->name);
    bool filter = is('{') && arg.name && !strcmp(arg.name, "filter") && n->kind == N_METHOD && n->declared; // db.all<Product>(filter: { city: city })
    bool cells = is('{') && arg.name && n->kind == N_CALL && n->types && !strcmp(n->name, "dataTable") && (!strcmp(arg.name, "cells") || !strcmp(arg.name, "titles"));
    arg.value = is(T_SPREAD) ? parse_spread() : attributes ? parse_attributes("div({class: \"card\", id: \"first\"}, \"Hello\")") : filter ? parse_attributes("filter: { city: city, size: size }") : cells ? parse_attributes(*arg.name == 't' ? "titles: { price: \"Price in rupees\" }" : "cells: { price: (p) => \"{p.price} Rs\" }") : parse_value();
    LIST_ADD(n->args, n->arg_count, cap, arg);
    if (arg.name && n->kind == N_CALL && (!strcmp(arg.name, "style") || !strcmp(arg.name, "class"))) LIST_ADD(program->looked, program->looked_count, program->looked_cap, n);
    if (!take(',')) break;
  }
  if (is('=') && n->arg_count && n->args[n->arg_count - 1].value->kind == N_NAME)
    fatal_at(peek()->loc, text_format("Write it like: %s: ...", n->args[n->arg_count - 1].value->name), "Use `:` to give an input by its name");
  Loc end = peek()->loc;
  expect_close(')', "`,` or `)`", open);
  n->loc = span(n->loc, end);
  in_guard = guard;
}

// ...items, inside [ ], { } or the ( ) of a call
static Node *parse_spread(void) {
  Node *n = node(N_SPREAD, next()->loc);
  n->a = parse_value();
  n->loc = span(n->loc, n->a->loc);
  return n;
}

static Node *parse_list(void) {
  Node *n = node(N_LIST, next()->loc);
  int cap = 0;
  while (!is(']')) {
    LIST_ADD(n->items, n->item_count, cap, is(T_SPREAD) ? parse_spread() : parse_value());
    if (!take(',')) break;
  }
  Loc end = peek()->loc;
  expect_close(']', "`,` or `]`", n->loc);
  n->loc = span(n->loc, end);
  return n;
}

static Node *parse_map(void) {
  Node *n = node(N_MAP, next()->loc);
  int cap = 0;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_SPREAD)) {
      Node *spread = parse_spread();
      LIST_ADD(n->items, n->item_count, cap, spread);
      LIST_ADD(n->items, n->item_count, cap, node(N_SPREAD, spread->loc));
      skip_newlines();
      if (!take(',')) break;
      continue;
    }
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
  for (int i = now + is_word(peek(), "async"); i < token_count; i++) {
    int kind = tokens[i].kind;
    if (kind == '(') level++;
    if (kind == ')' && --level == 0) return i + 1 < token_count && tokens[i + 1].kind == T_ARROW;
  }
  return false;
}

static Node *parse_lambda(void) {
  bool is_async = take_word("async");
  Token *start = next();
  Node *n = node(N_LAMBDA, start->loc);
  Fn *fn = n->fn = mem(sizeof *fn);
  int cap = 0;
  fn->name = "";
  fn->is_short = true;
  fn->is_async = is_async;
  while (!is(')')) {
    if (is(T_SPREAD)) fatal_at(peek()->loc, "Take a list, like: (numbers: [int]) => ... Or make a `fn` with a name.", "A short function cannot take any number of inputs");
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

// int => ... in a `match` on int | string. NULL for a name that can be a choice of an enum: the checker finds it.
static Type *type_of_arm(const Token *t) {
  Type *all[] = {&type_int, &type_float, &type_decimal, &type_bool, &type_time, &type_string};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!strcmp(all[i]->name, t->text)) return all[i];
  for (int i = 0; i < param_count; i++) if (!strcmp(params[i].name, t->text)) return params[i].type;
  return t->text[0] >= 'A' && t->text[0] <= 'Z' ? alias_called(t->text, t->loc) : NULL;
}

// One of the values that a line of `match` is for: 200, 400..499, "text", null, or the name of a constant.
static Node *parse_match_value(void) {
  Token *t = peek();
  Node *n;
  if (take('-')) {
    if (!is(T_INT) && !is(T_FLOAT)) fatal_at(peek()->loc, "Write it like: -1 => ...", "Expected a number after `-`, but found %s", describe(peek()));
    n = node(N_NEGATE, t->loc);
    n->a = parse_match_value();
    n->loc = span(t->loc, n->a->loc);
    return n;
  }
  if (is('[') || (is(T_NAME) && peek_after()->kind == '<')) { // [int] => ...
    n = node(N_NAME, t->loc);
    n->declared = parse_plain_type();
    n->name = n->declared->name;
    n->flag = true;
    return n;
  }
  if (is(T_INT) || is(T_FLOAT) || is(T_NAME) || is_word(t, "null") || is_word(t, "true") || is_word(t, "false")) {
    next();
    n = node(is_word(t, "null") ? N_NULL : t->kind == T_INT ? N_INT : t->kind == T_FLOAT ? N_FLOAT : t->kind == T_NAME ? N_NAME : N_BOOL, t->loc);
    n->name = t->text;
    n->flag = is_word(t, "true");
    if (t->kind == T_NAME) n->declared = type_of_arm(t);
    return n;
  }
  if (is(T_STRING)) {
    for (int i = 0; i < t->part_count; i++)
      if (!t->parts[i].text) fatal_at(t->loc, "Use `if` and `else if` for a text with values in it.", "The text in a line of `match` must be plain");
    return parse_string(next(), N_STRING);
  }
  if (t->kind == T_KEYWORD) expect_name("a choice");
  fatal_at(t->loc, "Write it like: 200 => \"OK\", or: 400..499 => \"Your mistake\"", "Expected a value, but found %s", describe(t));
}

static Node *parse_match(void) {
  Node *n = node(N_MATCH, next()->loc);
  int cap = 0;
  n->a = parse_value();
  expect_token('{', "`{`", "Write it like: match payment { cash => ... }");
  go_deeper();
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if ((is_word(peek(), "default") || is_word(peek(), "_")) && peek_after()->kind == T_ARROW) fatal_at(peek()->loc, "Write: else => ...", "The line for all other values starts with `else`");
    if (is(T_NAME) && peek_after()->kind == '.') fatal_at(peek()->loc, "Write only the choice, like: cash => ...", "The name of the enum is not needed here");
    Token *t = peek();
    Arm arm = {.loc = t->loc};
    int names = 0, locs = 0, loc_count = 0, value_cap = 0;
    if (n->arm_count && n->arms[n->arm_count - 1].is_else) fatal_at(n->arms[n->arm_count - 1].loc, "Move it to the end.", "`else` must be the last line of a `match`");
    if (take_word("else")) arm.is_else = true;
    else do {
      Node *value = parse_match_value();
      if (is(T_RANGE)) {
        Node *range = node(N_BINARY, value->loc);
        range->op = next()->kind;
        range->a = value;
        range->b = parse_match_value();
        range->loc = span(value->loc, range->b->loc);
        value = range;
      }
      LIST_ADD(arm.values, arm.value_count, value_cap, value);
    } while (take(',') && (skip_newlines(), true));
    if (arm.value_count == 1 && arm.values[0]->kind == N_NAME) arm.name = arm.values[0]->name;
    if (is('|')) fatal_at(peek()->loc, "Write one line for each type.", "A line of a `match` has one type");
    if (arm.name && take('(')) {
      arm.has_names = true;
      while (!is(')')) {
        Token *name = expect_name("a name for the value");
        LIST_ADD(arm.names, arm.name_count, names, name->text);
        LIST_ADD(arm.name_locs, loc_count, locs, name->loc);
        if (!take(',')) break;
      }
      expect_token(')', "`,` or `)`", NULL);
    }
    if (is_word(peek(), "if")) {
      if (arm.is_else) fatal_at(peek()->loc, "Write the condition on its own line above `else`.", "`else` cannot have a condition");
      next();
      in_guard = true;
      arm.guard = parse_value();
      in_guard = false;
    }
    expect_token(T_ARROW, "`=>`", "Write it like: cash => \"Paid in cash\"");
    skip_newlines();
    if (is('{')) {
      arm.body = parse_block();
    } else {
      Node *line = parse_statement();
      arm.body = node(N_BLOCK, line->loc);
      int line_cap = 0;
      add_line(arm.body, &line_cap, line);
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
  bool of_match = is_word(peek(), "else") && peek_after()->kind == T_ARROW; // the `else` of a match around it
  if (of_match || !take_word("else")) {
    const char *help = help_for_word(peek());
    if (!of_match && is(T_NAME) && (!strcmp(peek()->text, "elif") || !strcmp(peek()->text, "elseif")))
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

static _Noreturn void no_inner_fn(const Token *t) {
  fatal_at(t->loc, "Give it a name on its own line: fn double(n: int): int { }. Or make a short function: let double = (n: int) => n * 2", "`fn` is not a value, so it cannot be used here");
}

// Is this <string, int>( as in Page<string>(items), and not a comparison? In f(a < b, c > (d)) the names between them
// do not look like types.
static bool starts_given(void) {
  static const char *const basic[] = {"int", "float", "decimal", "bool", "string", "time", "html", "bytes"};
  int level = 0;
  for (int i = now; i < token_count; i++) {
    const Token *t = &tokens[i];
    if (t->kind == '<') level++;
    else if (t->kind == '>') {
      if (!--level) return i > now + 1 && i + 1 < token_count && tokens[i + 1].kind == '(';
    } else if (t->kind == T_NAME) {
      bool is_type = t->text[0] >= 'A' && t->text[0] <= 'Z';
      for (size_t k = 0; k < sizeof basic / sizeof *basic; k++) is_type |= !strcmp(basic[k], t->text);
      if (!is_type) return false;
    } else if (!strchr("[]{}:?,|", t->kind < 128 ? t->kind : ' ') && !is_word(t, "null")) return false;
  }
  return false;
}

static Node *parse_simple(void) {
  Token *t = peek();
  Node *n;
  if (is_word(t, "new") && peek_after()->kind == T_NAME) fatal_at(t->loc, help_for_word(t), "`new` is not used here");
  if (is_word(t, "async")) {
    if (peek_after()->kind == '(' && starts_lambda()) return parse_lambda();
    if (is_word(peek_after(), "fn")) no_inner_fn(t);
    fatal_at(t->loc, "Write it like: async fn load() { }, or for a short function: async () => ...", "`async` can only come before a function");
  }
  switch (t->kind) {
    case T_INT: case T_FLOAT:
      next();
      n = node(t->kind == T_INT ? N_INT : N_FLOAT, t->loc);
      n->name = t->text;
      return n;
    case T_STRING: next(); return parse_string(t, N_STRING);
    case '(': {
      if (!in_guard && starts_lambda()) return parse_lambda();
      next();
      bool guard = in_guard;
      in_guard = false;
      n = parse_value();
      if (is(',')) { // return (1, 9)
        Node *first = n;
        int cap = 0;
        n = node(N_MANY, t->loc);
        LIST_ADD(n->args, n->arg_count, cap, ((Arg){.loc = first->loc, .value = first}));
        while (take(',') && !is(')')) {
          Loc at = peek()->loc;
          LIST_ADD(n->args, n->arg_count, cap, ((Arg){.loc = at, .value = parse_value()}));
        }
        if (n->arg_count < 2) fatal_at(t->loc, "Remove the `,`.", "There is only one value between `(` and `)`");
      }
      in_guard = guard;
      Loc end = peek()->loc;
      expect_token(')', "`)`", NULL);
      n->loc = span(t->loc, end);
      return n;
    }
    case '[': return parse_list();
    case '{': return parse_map();
    case T_NAME:
      next();
      if (is_word(t, "not") && (is(T_NAME) || is(T_KEYWORD) || is('('))) fatal_at(t->loc, help_for_word(t), "`not` is not a word of this language");
      if ((is_word(t, "function") || is_word(t, "lambda")) && (is('(') || is(T_NAME))) fatal_at(t->loc, "A short function looks like: (n: int) => n * 2", "`%s` is not a word of this language", t->text);
      if (is('(') || (is('<') && starts_given())) {
        n = node(N_CALL, t->loc);
        n->name = t->text;
        if (is('<')) n->types = parse_given(&n->type_count);
        parse_args(n);
        return n;
      }
      if (is(T_ARROW) && !in_guard) fatal_at(t->loc, text_format("Write it like: (%s) => ...", t->text), "The inputs of a short function need ( )");
      if (is(T_STRING) && peek()->loc.pos == t->loc.pos + t->loc.len) {
        bool is_sql = is_word(t, "sql");
        if (is_sql || is_word(t, "html")) {
          uses_web = true;
          return parse_string(next(), is_sql ? N_SQL : N_HTML);
        }
        if (is_word(t, "css") || is_word(t, "js")) {
          uses_web = true;
          n = parse_string(next(), N_CODE);
          n->flag = is_word(t, "css");
          return n;
        }
        if (is_word(t, "t")) {
          uses_web = true; // it knows the language of the visitor
          return parse_string(next(), N_TRANSLATE);
        }
        fatal_at(t->loc, is_word(t, "f") ? "Remove it. Every text can have values inside { }." : "Remove it. Only sql, html, css, js and t can stand before a text.", "`%s` cannot be used before a text", t->text);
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
  bool is_arrow = t->kind == '>' && now && tokens[now - 1].kind == '-' && tokens[now - 1].loc.pos + 1 == t->loc.pos;
  if (is_arrow) fatal_at((Loc){t->loc.pos - 1, 2}, "Use a dot for a field, like: user.name. A short function uses =>, like: (n) => n * 2", "`->` is not used here");
  if (t->kind == '<') fatal_at(t->loc, "Html goes inside a special text: html\"<b>Hello</b>\"", "Expected a value, but found `<`");
  if (t->kind == '}') fatal_at(t->loc, "Remove it, or add the missing part before it.", "Expected a value, but found `}`");
  fatal_at(t->loc, NULL, "Expected a value, but found %s", describe(t));
}

// Is this <Type>( as in reply.json<Weather>(), and not a comparison?
static bool is_type_call(void) {
  int at = now, level = 0;
  if (!is('<')) return false;
  for (; tokens[at].kind == T_NAME || is_word(&tokens[at], "null") || strchr("<>[]{}:?,|", tokens[at].kind < 128 ? tokens[at].kind : ' '); at++) {
    level += (tokens[at].kind == '<') - (tokens[at].kind == '>');
    if (!level) return at > now + 1 && tokens[at + 1].kind == '(';
  }
  return false;
}

// Reads what can follow a value: .name  .name(...)  ?.name  [index]  (...)
// user with { age: 31 }
static Node *parse_with(Node *base) {
  static const char *const help = "Write it like: user with { age: 31, name: \"Ali\" }";
  Node *n = node(N_WITH, base->loc);
  int cap = 0;
  n->a = base;
  n->loc2 = next()->loc;
  Loc open = next()->loc;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = expect_name("the name of a field");
    if (!is(':')) fatal_at(peek()->loc, help, "Expected `:` and a value after `%s`, but found %s", t->text, describe(peek()));
    next();
    skip_newlines();
    Arg arg = {.name = t->text, .loc = t->loc, .value = parse_value()};
    LIST_ADD(n->args, n->arg_count, cap, arg);
    if (!is('}') && !is(',') && !is(T_NEWLINE)) fatal_at(peek()->loc, help, "Expected `,` or `}`, but found %s", describe(peek()));
    take(',');
  }
  if (!n->arg_count) fatal_at(open, help, "There are no fields between `{` and `}`");
  n->loc = span(base->loc, next()->loc);
  return n;
}

// The calls of a database that need a class: oldShop.all<Order>(...)
static bool is_typed_call(const Token *t) { return is_word(t, "all") || is_word(t, "one") || is_word(t, "insert") || is_word(t, "update") || is_word(t, "delete") || is_word(t, "count") || is_word(t, "sum")
  || is_word(t, "exists") || is_word(t, "average") || is_word(t, "min") || is_word(t, "max") || is_word(t, "save") || is_word(t, "add") || is_word(t, "insertAll"); }

// Is there an `await` right before the part that starts here? After `try`, the checker says that `await` is missing.
static bool is_awaited(Loc start) {
  int i = now;
  while (i > 0 && tokens[i].loc.pos > start.pos) i--;
  return i > 0 && (is_word(&tokens[i - 1], "await") || is_word(&tokens[i - 1], "try"));
}

static Node *parse_postfix(Node *n) {
  for (;; grow_taller()) {
    Loc start = n->loc;
    if (is('.') || is(T_SAFE)) {
      bool safe = next()->kind == T_SAFE;
      skip_newlines();
      Token *name = expect_name("a name after the `.`");
      Node *base = n;
      if (!safe && is('{') && is_word(name, "transaction") && ((base->kind == N_NAME && !strcmp(base->name, "db")) || is_awaited(start))) {
        n = node(N_METHOD, span(start, name->loc));
        n->name = name->text;
        n->loc2 = name->loc;
        n->a = base;
        n->b = parse_block();
        continue;
      }
      n = node(is('(') ? N_METHOD : N_FIELD, start);
      n->name = name->text;
      n->loc2 = name->loc;
      n->flag = safe;
      n->a = base;
      if (is_word(name, "json") && is_type_call()) {
        next();
        n->declared = parse_type();
        next();
        n->kind = N_METHOD;
      } else if (is('<') && ((base->kind == N_NAME && !strcmp(base->name, "db")) || is_typed_call(name)) && tokens[now + 1].kind == T_NAME && tokens[now + 2].kind == '>' && tokens[now + 3].kind == '(') {
        next();
        n->declared = parse_type();
        next();
        n->kind = N_METHOD;
      } else if (is('<') && base->kind == N_NAME && !strcmp(base->name, "db") && is_typed_call(name)) {
        fatal_at(peek()->loc, text_format("Write it like: db.%s<Note>(...)", name->text), "`db.%s` needs the name of a class between `<` and `>`", name->text);
      } else if (is('<') && base->kind == N_NAME && !strcmp(base->name, "json") && (is_word(name, "parse") || is_word(name, "shape"))) {
        next();
        n->declared = parse_type();
        if (!is('>') || peek_after()->kind != '(') fatal_at(peek()->loc, "Write it like: try json.parse<Settings>(text)", "Expected `>` and `(`, but found %s", describe(peek()));
        next();
        n->kind = N_METHOD;
      } else if (is('<') && base->kind == N_NAME && !strcmp(base->name, "excel") && (is_word(name, "read") || is_word(name, "from")) && tokens[now + 1].kind == T_NAME && tokens[now + 2].kind == '>') {
        next();
        n->declared = parse_type();
        if (peek_after()->kind != '(') fatal_at(peek()->loc, "Write it like: try await excel.read<Product>(\"products.xlsx\")", "Expected `(` after `>`, but found %s", describe(peek_after()));
        next();
        n->kind = N_METHOD;
      } else if (is('<') && base->kind == N_NAME && strcmp(base->name, "db") && planned_stage(base->name)) fatal_at(start, help_for_planned(base->name), "`%s` does not exist yet", base->name);
      if (n->kind == N_METHOD) parse_args(n);
      else n->loc = span(start, name->loc);
      if (n->kind == N_METHOD && base->kind == N_NAME && is_word(name, "from") && base->name[0] >= 'A' && base->name[0] <= 'Z') {
        Type *ruled = alias_called(base->name, base->loc);
        if (ruled && ruled->rules) {
          if (n->arg_count != 1 || n->args[0].name) fatal_at(n->loc, text_format("Write it like: let value = try %s.from(value)", base->name), "`%s.from` needs one value", base->name);
          n->kind = N_RULED, n->declared = ruled, n->a = n->args[0].value, n->arg_count = 0;
        }
      }
    } else if (is('[')) {
      next();
      Node *base = n;
      n = node(N_INDEX, start);
      n->a = base;
      static const char *const both = "Write both places, like: items[1..3]. To go on to the end, write: items.slice(1)";
      if (is(T_RANGE)) fatal_at(peek()->loc, both, "The first place of this part is missing");
      n->b = parse_value();
      if (take(T_RANGE)) {
        if (is(']')) fatal_at(peek()->loc, both, "The last place of this part is missing");
        n->c = parse_value();
      }
      n->loc = span(start, peek()->loc);
      expect_token(']', "`]`", NULL);
    } else if (is(T_NAME) && is_word(peek(), "with") && peek_after()->kind == '{') {
      n = parse_with(n);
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
  if (t->kind == T_SPREAD) fatal_at(t->loc, "Write it like: [...first, ...second], or: { ...prices, \"tea\": 80 }, or: sum(...numbers)", "`...` can only be used inside a list, a map or the ( ) of a call");
  if (t->kind == '-' || t->kind == '!') {
    next();
    n = node(t->kind == '-' ? N_NEGATE : N_NOT, t->loc);
    n->a = parse_unary();
    n->loc = span(t->loc, n->a->loc);
  } else if (t->kind == '~') { // ~a is the same as a ^ -1
    next();
    n = node(N_BINARY, t->loc);
    n->op = '^';
    n->flag = true;
    n->a = parse_unary();
    n->loc = span(t->loc, n->a->loc);
    n->b = node(N_NEGATE, t->loc);
    n->b->a = node(N_INT, t->loc);
    n->b->a->name = "1";
  } else if (is_word(t, "try") || is_word(t, "await")) {
    next();
    if (is('{') && is_word(t, "try")) fatal_at(t->loc, "Write it as a line of its own: try { ... } catch err { ... }. For one value: let text = load() catch \"\"", "`try { }` does not give a value");
    n = node(is_word(t, "try") ? N_TRY : N_AWAIT, t->loc);
    n->a = parse_unary();
    n->loc = span(t->loc, n->a->loc);
  } else {
    n = starts_unsafe() ? parse_unsafe() : parse_simple();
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
    case '|': return 6;
    case '^': return 7;
    case '&': return 8;
    case T_SHL: case T_SHR: return 9;
    case '+': case '-': return 10;
    case '*': case '/': case '%': return 11;
    default: return 0;
  }
}

static bool is_joined(int i) { return i + 1 < token_count && tokens[i].loc.pos + tokens[i].loc.len == tokens[i + 1].loc.pos; }

// The sign between two values. `>>` is two parts, because of Page<Page<int>>
static int operator_here(void) { return is('>') && is_joined(now) && peek_after()->kind == '>' ? T_SHR : peek()->kind; }

// flags |= 4 and a >>> 2
static void check_bit_sign(int op, const Token *t) {
  const char *sign = op == T_SHL ? "<<" : op == T_SHR ? ">>" : text_format("%c", op);
  if (!is_joined(now - 1)) return;
  if (op == T_SHR && is('>')) fatal_at(span(t->loc, peek()->loc), "Use `>>`. It keeps the minus of a number below 0.", "This language has no `>>>`");
  if (is('=') || is(T_GE)) fatal_at(span(t->loc, peek()->loc), text_format("Write it like: flags = flags %s 4", sign), "This language has no `%s=`", sign);
}

// shape is Circle
static bool starts_is(void) { return is(T_NAME) && is_word(peek(), "is") && (peek_after()->kind == T_NAME || (peek_after()->kind == '[' && peek()->loc.pos + peek()->loc.len < peek_after()->loc.pos)); }

static Node *parse_binary(int lowest) {
  Token *first = peek();
  Node *left = parse_unary();
  for (int op; strength(op = operator_here()) >= lowest || (lowest <= 4 && starts_is());) {
    grow_taller();
    Token *t = next();
    if (op == T_SHR) next();
    if (t->kind == T_NAME) {
      Node *test = node(N_IS, left->loc);
      if (is_word(peek(), "not")) fatal_at(peek()->loc, "Write it like: !(shape is Circle)", "`is not` cannot be used here");
      test->loc2 = peek()->loc;
      test->a = left;
      test->declared = parse_plain_type();
      if (is('|')) fatal_at(peek()->loc, "Write: x is int || x is string", "`is` looks for one type");
      test->loc = (Loc){left->loc.pos, tokens[now - 1].loc.pos + tokens[now - 1].loc.len - left->loc.pos};
      left = test;
      continue;
    }
    int s = strength(op);
    if (s >= 6 && s <= 9) check_bit_sign(op, t);
    if (op == '>' && is(T_GE) && is_joined(now - 1)) check_bit_sign(T_SHR, t);
    skip_newlines();
    Node *n = node(op == T_DEFAULT ? N_DEFAULT : N_BINARY, t->loc);
    n->op = op;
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
    if ((s == 4 || s == 5) && strength(operator_here()) == s)
      fatal_at(peek()->loc, "Join two comparisons with &&, like: a < b && b < c", "Only two values can be compared at a time");
    left = n;
  }
  return left;
}

// Long choices can have their `?` and `:` at the start of the next lines.
static bool next_line_starts(int kind) {
  int i = now;
  while (tokens[i].kind == T_NEWLINE) i++;
  return i > now && tokens[i].kind == kind;
}

// One of the values of a choice, as the block of an `if`.
static Node *choice_part(void) {
  skip_newlines();
  Node *v = parse_value(), *line = node(N_EXPR, v->loc), *block = node(N_BLOCK, v->loc);
  int cap = 0;
  line->a = v;
  LIST_ADD(block->items, block->item_count, cap, line);
  return block;
}

// ready ? 1 : 2  is the same as  if ready { 1 } else { 2 }
static Node *parse_choice(Node *test) {
  static const char *const help = "Write it like: age > 17 ? \"adult\" : \"child\"";
  Loc mark = next()->loc;
  if (is(':')) fatal_at(span(mark, peek()->loc), "For a value that can be `null`, write: name ?? \"nobody\"", "`?:` is not used here");
  Node *n = node(N_IF, test->loc);
  n->a = test;
  n->b = choice_part();
  if (next_line_starts(':')) skip_newlines();
  if (!is(':')) fatal_at(peek()->loc, help, "Expected `:` and the other value, but found %s", describe(peek()));
  next();
  n->c = choice_part();
  n->loc = span(test->loc, n->c->loc);
  return n;
}

static Node *parse_value(void) {
  int outer = height;
  go_deeper();
  height = 0;
  Node *n = parse_binary(1);
  if (next_line_starts('?')) skip_newlines();
  if (is('?')) n = parse_choice(n);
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

// let (a, b) = await all(f(), g()), or: let (low, high) = minMax(list)
static Node *parse_let_group(const Token *word) {
  static const char *const help = "Write it like: let (low, high) = minMax(list)";
  Node *n = node(N_LET_GROUP, next()->loc);
  n->flag = is_word(word, "var");
  int cap = 0;
  while (!is(')')) {
    Token *t = expect_name("a name");
    Node *name = node(N_NAME, t->loc);
    name->name = t->text;
    LIST_ADD(n->items, n->item_count, cap, name);
    if (!take(',')) break;
  }
  if (is(':')) fatal_at(peek()->loc, "Write only the names. The function already says the types.", "A name in ( ) has no type");
  n->loc = span(n->loc, peek()->loc);
  expect_token(')', "`,` or `)`", help);
  if (!n->item_count) fatal_at(n->loc, help, "There is no name between `(` and `)`");
  expect_token('=', "`=` and a value", help);
  skip_newlines();
  n->a = parse_value();
  return n;
}

// let { name, age } = user  becomes  let _taken1 = user  and then  let name = _taken1.name, and so on.
static Node *parse_let_fields(const Token *word) {
  static const char *const help = "Write it like: let { name, age } = user";
  Loc open = next()->loc;
  Token **names = NULL;
  int count = 0, cap = 0;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = expect_name("the name of a field");
    if (is(':')) fatal_at(peek()->loc, text_format("Give it another name on its own line, like: let other = user.%s", t->text), "A field keeps its own name here");
    LIST_ADD(names, count, cap, t);
    skip_newlines();
    if (!take(',') && !is('}')) fatal_at(peek()->loc, help, "Expected `,` or `}`, but found %s", describe(peek()));
  }
  if (!count) fatal_at(open, help, "There is no name between `{` and `}`");
  Node *n = node(N_LET, span(open, next()->loc));
  expect_token('=', "`=` and a value", help);
  skip_newlines();
  n->name = text_format("_taken%d", ++taken_count);
  n->name2 = "{}";
  n->a = parse_value();
  for (int i = 0; i < count; i++) {
    Node *line = node(N_LET, names[i]->loc), *field = node(N_FIELD, names[i]->loc), *from = node(N_NAME, names[i]->loc);
    line->name = field->name = names[i]->text;
    line->flag = is_word(word, "var");
    line->a = field;
    field->a = from;
    field->loc2 = names[i]->loc;
    from->name = n->name;
    LIST_ADD(pending, pending_count, pending_cap, line);
  }
  return n;
}

static Node *parse_let(void) {
  static const char *const kinds[] = {"let", "state", "computed", "load"};
  Token *word = next();
  if (is('(')) return parse_let_group(word);
  if (is('{')) return parse_let_fields(word);
  Token *name = expect_name("a name");
  Node *n = node(N_LET, name->loc);
  n->name = name->text;
  n->flag = is_word(word, "var");
  for (int i = LET_STATE; i <= LET_LOAD; i++)
    if (is_word(word, kinds[i])) n->op = i;
  if (is_word(word, "live")) n->op = LET_LOAD, n->is_live = true;
  if (take(':')) n->declared = parse_type();
  if (is(',')) fatal_at(peek()->loc, "For a function that gives several values, write: let (a, b) = ... For other values, write a line for each name.", "`let` makes one name");
  expect_token('=', "`=` and a value", "Every name needs a value from the start, like: let count = 0");
  skip_newlines();
  int from = now;
  n->a = parse_value();
  if (n->is_live && in_window) { // the same once more, for each change. window_lives puts it below the line
    now = from;
    Node *again = n->c = node(N_WATCH, n->loc), *run = again->b = node(N_LAMBDA, n->loc), *set = node(N_SET, n->loc);
    again->is_live = again->flag = true;
    again->a = node(N_INT, n->loc), again->a->name = "1000";
    set->op = '=', set->b = node(N_NAME, n->loc), set->b->name = n->name, set->a = parse_value();
    run->fn = mem(sizeof *run->fn);
    *run->fn = (Fn){.name = "", .loc = n->loc, .is_short = true, .body = node(N_BLOCK, n->loc)};
    int cap = 0;
    LIST_ADD(run->fn->body->items, run->fn->body->item_count, cap, set);
  }
  return n;
}

// Is there a `;` in the ( ) that starts here?
static bool has_semicolon(void) {
  int level = 0;
  for (int i = now; i < token_count; i++) {
    int kind = tokens[i].kind;
    if (kind == ';' && level == 1) return true;
    level += (kind == '(' || kind == '[' || kind == '{') - (kind == ')' || kind == ']' || kind == '}');
    if (!level) return false;
  }
  return false;
}

static bool sets_name(const Node *n, const char *name) {
  if (!n) return false;
  if (n->kind == N_SET && n->b->kind == N_NAME && !strcmp(n->b->name, name)) return true;
  if (sets_name(n->a, name) || sets_name(n->b, name) || sets_name(n->c, name)) return true;
  for (int i = 0; i < n->item_count; i++) if (sets_name(n->items[i], name)) return true;
  for (int i = 0; i < n->arg_count; i++) if (sets_name(n->args[i].value, name)) return true;
  for (int i = 0; i < n->arm_count; i++) if (sets_name(n->arms[i].body, name)) return true;
  return false;
}

static Node *new_line(Node *v) {
  Node *n = node(N_EXPR, v->loc);
  n->a = v;
  return n;
}

static Node *new_name(const char *name, Loc loc) {
  Node *n = node(N_NAME, loc);
  n->name = name;
  return n;
}

static Node *new_bool(bool value, Loc loc) {
  Node *n = node(N_BOOL, loc);
  n->flag = value;
  return n;
}

static Node *new_block(Node *a, Node *b, Node *c, Loc loc) {
  Node *n = node(N_BLOCK, loc), *all[] = {a, b, c};
  int cap = 0;
  for (int i = 0; i < 3; i++) if (all[i]) LIST_ADD(n->items, n->item_count, cap, all[i]);
  return n;
}

// A page shows its parts again when a value changes, so there a loop that only counts becomes: for i in 0..9 { }
static Node *simple_count(Node *start, Node *test, Node *step, Node *body) {
  if (!start || start->kind != N_LET || start->declared || !test || test->kind != N_BINARY || !step || step->kind != N_SET) return NULL;
  bool up = step->op == T_ADD_SET, edge = test->op == T_LE || test->op == T_GE;
  if (test->op != (up ? edge ? T_LE : '<' : edge ? T_GE : '>') || (!up && step->op != T_SUB_SET)) return NULL;
  if (test->a->kind != N_NAME || strcmp(test->a->name, start->name) || step->b->kind != N_NAME || strcmp(step->b->name, start->name)) return NULL;
  if (step->a->kind != N_INT || sets_name(body, start->name)) return NULL;
  Node *n = node(N_FOR, start->loc);
  n->op = FOR_RANGE;
  n->name = start->name;
  n->a = start->a;
  n->b = test->b;
  if (!edge) { // i < 10 ends at 9
    n->b = node(N_BINARY, test->b->loc);
    n->b->op = up ? '-' : '+';
    n->b->a = test->b;
    n->b->b = node(N_INT, test->b->loc);
    n->b->b->name = "1";
  }
  n->by = step->a;
  if (!up) n->by = node(N_NEGATE, step->a->loc), n->by->a = step->a;
  n->c = body;
  return n;
}

// for (let i = 0; i < 3; i++) { ... }  becomes
// { var i = 0  var first = true  while true { if first { first = false } else { i += 1 }  if !(i < 3) { break }  { ... } } }
// So `continue` also goes on with the last part, i++.
static Node *parse_count_for(Loc loc, Loc open) {
  static const char *const help = "Write it like: for (let i = 0; i < 10; i++) { }";
  Node *start = NULL, *test = NULL, *step = NULL;
  if (!is(';')) {
    start = is_word(peek(), "let") || is_word(peek(), "var") ? parse_let() : parse_statement();
    if (start->kind == N_LET && !start->op && !start->name2) start->flag = true; // it changes
    else if (start->kind != N_SET && start->kind != N_EXPR) fatal_at(start->loc, help, "This cannot be the first part of `for ( )`");
  }
  expect_token(';', "`;`", help);
  if (!is(';')) test = parse_value();
  expect_token(';', "`;`", help);
  if (!is(')')) {
    step = parse_statement();
    if (step->kind != N_SET && step->kind != N_EXPR) fatal_at(step->loc, help, "This cannot be the last part of `for ( )`");
  }
  if (is(',')) fatal_at(peek()->loc, "Put the other change inside the { }.", "Only one thing can change in the last part of `for ( )`");
  expect_close(')', "`)`", open);
  Node *body = parse_block(), *simple = in_screen ? simple_count(start, test, step, body) : NULL;
  if (simple) return simple;

  Node *first = NULL, *turn = NULL, *stop = NULL;
  if (step) {
    const char *name = text_format("_first%d", ++taken_count);
    first = node(N_LET, step->loc);
    first->name = name;
    first->flag = true;
    first->a = new_bool(true, step->loc);
    Node *done = node(N_SET, step->loc), *choose = node(N_IF, step->loc);
    done->op = '=';
    done->a = new_bool(false, step->loc);
    done->b = new_name(name, step->loc);
    choose->a = new_name(name, step->loc);
    choose->b = new_block(done, NULL, NULL, step->loc);
    choose->c = new_block(step, NULL, NULL, step->loc);
    turn = new_line(choose);
  }
  if (test) {
    Node *end = node(N_IF, test->loc);
    end->a = node(N_NOT, test->loc);
    end->a->a = test;
    end->b = new_block(node(N_BREAK, test->loc), NULL, NULL, test->loc);
    stop = new_line(end);
  }
  Node *loop = node(N_WHILE, loc);
  loop->a = new_bool(true, loc);
  loop->b = new_block(turn, stop, body, body->loc);
  return new_block(start, first, loop, span(loc, body->loc));
}

// for item in list { }, for i in 1..10 { }, for (const item of list) { }, foreach (list as item) { }, foreach (map as key => value) { }
// (name, price) of: for (name, price) in list { }. NULL when it is another kind of loop.
static int made_count; // of hidden names, in the program that is read now
static Node *parse_apart(void) {
  int i = now + 1;
  while (i + 1 < token_count && tokens[i].kind == T_NAME && tokens[i + 1].kind == ',') i += 2;
  if (i == now + 1 || i + 2 >= token_count || tokens[i].kind != T_NAME || tokens[i + 1].kind != ')' || !is_word(&tokens[i + 2], "in")) return NULL;
  Node *n = node(N_LET_GROUP, next()->loc);
  int cap = 0;
  do {
    Token *t = next();
    Node *name = node(N_NAME, t->loc);
    name->name = t->text;
    LIST_ADD(n->items, n->item_count, cap, name);
  } while (take(','));
  n->loc = span(n->loc, next()->loc);
  return n;
}

static Node *parse_for(void) {
  static const char *const helps[] = {"Write it like: for item in list { }, or: for i in 1..10 { }", "Write it like: foreach (list as item) { }, or: foreach (map as key => value) { }"};
  Token *word = next();
  bool each = is_word(word, "foreach"), round = is('(');
  const char *help = helps[each];
  Loc open = peek()->loc;
  Node *apart = round && !each ? parse_apart() : NULL;
  if (apart) round = false;
  if (round && !each && has_semicolon()) return next(), parse_count_for(word->loc, open);
  if (round) next();
  Node *n = node(N_FOR, word->loc);
  Token *first, *second = NULL;
  bool made = round && (take_word("const") || take_word("let") || take_word("var"));
  bool names_first = made || !each || (is(T_NAME) && (is_word(peek_after(), "in") || is_word(peek_after(), "of") || peek_after()->kind == ','));
  if (apart) {
    Token *own = mem(sizeof *own);
    *own = (Token){.kind = T_NAME, .loc = apart->loc, .text = text_format("_apart%d", ++made_count)};
    first = own;
    next();
    n->a = parse_value();
    if (is(T_RANGE)) fatal_at(peek()->loc, "Write it like: for i in 1..10 { }", "Counting with `..` uses only one name");
  } else if (names_first) {
    bool pair = made && take('['); // const [key, value] of map
    first = expect_name("a name");
    if (take(',')) second = expect_name("a second name");
    if (pair) expect_token(']', "`]`", "Write it like: for (const [key, value] of map) { }");
    if (made && !each && is_word(peek(), "in")) fatal_at(peek()->loc, "Write it like: for (const item of list) { }, or: for i, item in list { }", "Use `of` here, to get the items and not their positions");
    if (!take_word("in") && !take_word("of")) fatal_at(peek()->loc, help, "Expected `in`, but found %s", describe(peek()));
    n->a = parse_value();
  } else {
    n->a = parse_value();
  }
  if (take(T_RANGE)) {
    n->b = parse_value();
    if (names_first && second) fatal_at(second->loc, "Write it like: for i in 1..10 { }", "Counting with `..` uses only one name");
    if (take_word("step")) n->by = parse_value();
  } else {
    n->op = FOR_LIST;
    if (is_word(peek(), "step")) fatal_at(peek()->loc, "Write it like: for i in 0..100 step 5 { }", "`step` is only for counting with `..`");
  }
  if (!names_first) {
    if (!take_word("as")) fatal_at(peek()->loc, help, "Expected `as`, but found %s", describe(peek()));
    first = expect_name("a name");
    if (take(T_ARROW)) second = expect_name("a second name");
    if (n->op == FOR_RANGE && second) fatal_at(second->loc, "Write it like: foreach (1..10 as i) { }", "Counting with `..` uses only one name");
  }
  if (n->op == FOR_LIST && in_screen && take_word("by")) n->by = parse_value();
  n->name = first->text;
  n->loc = first->loc;
  if (second) n->name2 = second->text, n->loc2 = second->loc;
  if (round) expect_close(')', "`)`", open);
  else if (!is('{')) fatal_at(peek()->loc, help, n->op == FOR_LIST ? "Expected `{` or `..`, but found %s" : "Expected `{`, but found %s", describe(peek()));
  n->c = parse_block();
  if (apart) { // the names are taken out of each item, at the start of the block
    apart->a = node(N_NAME, apart->loc);
    apart->a->name = n->name;
    Node **items = mem(sizeof *items * (size_t)(n->c->item_count + 1));
    items[0] = apart;
    for (int i = 0; i < n->c->item_count; i++) items[i + 1] = n->c->items[i];
    n->c->items = items;
    n->c->item_count++;
  }
  return n;
}

static Fn *parse_fn(bool has_body);

// What only a page or view can have. NULL when it is something else.
static Node *parse_screen_statement(void) {
  Token *t = peek();
  int after = peek_after()->kind;
  if (after == T_NAME && (is_word(t, "state") || is_word(t, "computed") || is_word(t, "load") || is_word(t, "live"))) return parse_let();
  if (is_word(t, "address") && is_word(peek_after(), "state") && tokens[now + 2].kind == T_NAME) {
    next();
    Node *n = parse_let();
    n->shared = SHARED_ADDRESS;
    return n;
  }
  bool is_timer = is_word(t, "timer") && (after == T_INT || after == T_NAME);
  if (is_timer || (after == T_NAME && is_word(t, "watch"))) {
    Node *n = node(N_WATCH, next()->loc), *run = n->b = node(N_LAMBDA, t->loc);
    n->flag = is_timer;
    n->a = parse_value();
    run->fn = mem(sizeof *run->fn);
    *run->fn = (Fn){.name = "", .loc = t->loc, .is_short = true, .body = parse_block()};
    return n;
  }
  bool mounts = is_word(t, "onMount"), keys = is_word(t, "shortcut") && after == T_STRING;
  if (keys || (after == '{' && (mounts || is_word(t, "onDestroy") || is_word(t, "onLeavePage")))) {
    Node *n = node(N_WATCH, next()->loc), *run = n->b = node(N_LAMBDA, t->loc);
    n->op = keys ? WATCH_SHORTCUT : mounts ? WATCH_MOUNT : is_word(t, "onLeavePage") ? WATCH_LEAVE : WATCH_DESTROY;
    if (keys) n->a = parse_value();
    run->fn = mem(sizeof *run->fn);
    *run->fn = (Fn){.name = "", .loc = t->loc, .is_short = true, .body = parse_block()};
    return n;
  }
  if (is_word(t, "fn") || (is_word(t, "async") && is_word(peek_after(), "fn"))) {
    Node *n = node(N_LOCAL_FN, t->loc);
    n->fn = parse_fn(true);
    n->fn->is_local = true;
    return n;
  }
  return NULL;
}

static bool allow_params;

// fn add(n: int): int { }, inside another function: like `let add = (n: int) => { }`, with a written result
static Node *parse_inner_fn(void) {
  bool outer = allow_params;
  allow_params = false;
  Fn *fn = parse_fn(true);
  allow_params = outer;
  if (fn->result->kind == TY_EACH) fatal_at(fn->loc, "Move it outside, and give it what it needs as inputs.", "A function inside another function cannot give its values one by one");
  for (int i = 0; i < fn->input_count; i++)
    if (fn->inputs[i].fallback) fatal_at(fn->inputs[i].loc, "Give the value in every call, or move the function outside.", "Inputs of a function inside another function cannot have default values");
  Node *n = node(N_LET, fn->loc);
  n->a = node(N_LAMBDA, fn->loc);
  n->name = fn->inner_name = fn->name;
  fn->name = "";
  fn->is_short = true;
  n->a->fn = fn;
  return n;
}

// defer file.close(), or defer { ... }
static Node *parse_defer(void) {
  Node *n = node(N_DEFER, next()->loc);
  if (is('{')) {
    n->b = parse_block();
    return n;
  }
  Token *t = peek();
  Node *line = parse_statement();
  if (line->kind == N_LET || line->kind == N_LET_GROUP || line->kind == N_DEFER) fatal_at(t->loc, "Write what must happen at the end, like: defer print(\"done\"), or: defer { ... }", "`%s` cannot be used after `defer`", t->text);
  int cap = 0;
  n->b = node(N_BLOCK, line->loc);
  LIST_ADD(n->b->items, n->b->item_count, cap, line);
  return n;
}

// yield n * 2. In other functions `yield` can be a name, when it is used like one.
static bool starts_yield(void) {
  int after = peek_after()->kind;
  if (!is(T_NAME) || !is_word(peek(), "yield")) return false;
  if (in_each) return after != '=' && after != '.' && !(after >= T_ADD_SET && after <= T_DIV_SET);
  return after == T_NAME || after == T_INT || after == T_FLOAT || after == T_STRING;
}

static bool uses_name(const Node *n, const char *name);

// do { ... } while tries < 3
static Node *parse_do(void) {
  static const char *const help = "Write it like: do { ... } while tries < 3";
  Node *n = node(N_WHILE, next()->loc);
  n->op = 1;
  n->b = parse_block();
  skip_newlines(); // `while` can be on the next line
  if (is_word(peek(), "until")) fatal_at(peek()->loc, "Write the opposite with `while`, like: do { ... } while !done", "There is no `until`");
  if (!is_word(peek(), "while")) fatal_at(n->loc, help, "`do { }` needs `while` and a condition after it");
  next();
  if (is(T_NEWLINE) || is(T_EOF)) fatal_at(peek()->loc, help, "`while` needs a condition");
  n->a = parse_value();
  if (is('=')) fatal_at(peek()->loc, "Use == to compare.", "`=` sets a value. It does not compare");
  if (is('{')) fatal_at(peek()->loc, "The code of the loop stands before `while`: do { ... } while tries < 3. For a loop that checks first, leave out `do { }`.", "This `{ }` cannot be here");
  for (int i = 0; i < n->b->item_count; i++) {
    const Node *line = n->b->items[i];
    if (line->kind == N_LET && line->name && uses_name(n->a, line->name))
      fatal_at(n->a->loc, text_format("Make it before the loop, like: var %s = ..., and change it inside: %s = ...", line->name, line->name), "`%s` is made inside the `{ }`, so the condition after `while` cannot see it", line->name);
  }
  return n;
}

static Node *parse_statement(void) {
  Token *t = peek();
  Node *n;
  if (starts_yield()) {
    n = node(N_YIELD, next()->loc);
    if (is(T_NEWLINE) || is('}') || is(T_EOF)) fatal_at(t->loc, "Write it like: yield total", "`yield` needs a value");
    n->a = parse_value();
    return n;
  }
  if (is_word(t, "defer") && (peek_after()->kind == T_NAME || peek_after()->kind == T_KEYWORD || peek_after()->kind == '{')) return parse_defer();
  if (in_screen && (n = parse_screen_statement())) return n;
  if (is_word(t, "use") && is_word(peek_after(), "fake") && tokens[now + 2].kind == T_NAME) { // use fake clock, fake files
    static const char *const kinds[] = {"clock", "files", "network", "email", "random"}, *const help = "Write it like: use fake clock, fake files. There are: clock, files, network, email and random.";
    n = node(N_BLOCK, next()->loc);
    int cap = 0;
    do {
      if (!take_word("fake")) fatal_at(peek()->loc, help, "Expected `fake`, but found %s", describe(peek()));
      Token *kind = next();
      bool known = false;
      for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++) known |= is_word(kind, kinds[i]);
      if (!known) fatal_at(kind->loc, help, "There is no fake for %s", describe(kind));
      Node *call = node(N_METHOD, kind->loc), *group = node(N_NAME, kind->loc);
      group->name = "a fake";
      call->a = group;
      call->name = kind->text;
      call->loc2 = kind->loc;
      LIST_ADD(n->items, n->item_count, cap, new_line(call));
    } while (take(','));
    return n;
  }
  if (is_word(t, "shortcut") && peek_after()->kind == T_STRING) fatal_at(t->loc, "Move it out of the { }, to the top of the page.", "`shortcut` can only be used directly inside a `page`, `layout` or `view`");
  if (is_word(t, "timer") && peek_after()->kind == T_INT) fatal_at(t->loc, "Move it into a page or view. For work on the server, use: every 1 minute { }", "`timer` can only be used directly inside a `page` or `view`");
  if (is_word(t, "let") || is_word(t, "var")) return parse_let();
  if (is_word(t, "while")) {
    n = node(N_WHILE, next()->loc);
    n->a = parse_value();
    if (is('=')) fatal_at(peek()->loc, "Use == to compare.", "`=` sets a value. It does not compare");
    n->b = parse_block();
    return n;
  }
  if (is_word(t, "do") && peek_after()->kind == '{') return parse_do();
  if (is_word(t, "for")) return parse_for();
  if (is_word(t, "foreach")) {
    int after = peek_after()->kind;
    bool apart = t->loc.pos + t->loc.len < peek_after()->loc.pos; // foreach[0] is a place in a list
    if (after == '(' || after == T_NAME || after == T_INT || after == T_STRING || (after == '[' && apart)) return parse_for();
  }
  if (is_word(t, "break")) return node(N_BREAK, next()->loc);
  if (is_word(t, "continue")) return node(N_CONTINUE, next()->loc);
  if (is_word(t, "return")) {
    n = node(N_RETURN, next()->loc);
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) n->a = parse_value();
    return n;
  }
  if (starts_ask()) return parse_ask();
  if (is_word(t, "fail")) {
    n = node(N_FAIL, next()->loc);
    if (is(T_NEWLINE) || is('}') || is(T_EOF)) fatal_at(t->loc, "Write it like: fail \"The name is empty\"", "`fail` needs a message");
    n->a = parse_value();
    return n;
  }
  bool optimistic = is_word(t, "optimistic");
  if ((optimistic || is_word(t, "try")) && peek_after()->kind == '{') {
    const char *form = optimistic ? "Write it like: optimistic { ... } catch err { ... }" : "Write it like: try { ... } catch err { ... }";
    n = node(N_TRY_BLOCK, next()->loc);
    n->flag = optimistic;
    n->b = parse_block();
    skip_newlines(); // `catch` can be on the next line
    if (!is_word(peek(), "catch")) fatal_at(is_word(peek(), "finally") ? peek()->loc : t->loc, is_word(peek(), "finally") ? "Leave `finally` out, and put that code after the `catch` part." : form, "`%s { }` needs a `catch` part", t->text);
    next();
    if (is('(')) fatal_at(peek()->loc, "Write it without ( ): catch err { ... }", "`catch` has no ( )");
    if (!is(T_NAME)) fatal_at(peek()->loc, form, "The error needs a name here");
    Token *name = next();
    n->name = name->text;
    n->loc2 = name->loc;
    n->c = parse_block();
    if (is_word(peek(), "finally")) fatal_at(peek()->loc, "Leave `finally` out, and put that code after the `catch` part.", "There is no `finally`");
    return n;
  }
  if (is_word(t, "fn") && peek_after()->kind == '(') no_inner_fn(t);
  if (is_word(t, "fn") || (is_word(t, "async") && is_word(peek_after(), "fn"))) return parse_inner_fn();
  if (t->kind == T_NAME) {
    int kind = peek_after()->kind;
    const char *help = help_for_word(t);
    if (kind == ':') fatal_at(t->loc, "Start with `let` or `var`, like: let count: int = 0", "A new name needs `let` or `var`");
    if (is_word(t, "print") && (kind == T_STRING || kind == T_NAME || kind == T_INT)) fatal_at(t->loc, "Write it like: print(\"Hello\")", "`print` needs ( )");
    static const char *const blocks[] = {"switch", "elif", "elseif", "until", "unless"}; // never the names of functions
    bool is_block = kind == '{';
    if (in_screen && kind == '(' && find_screen_part(t->text) >= 0) help = NULL; // switch(label: ...)
    for (size_t i = 0; (kind == '(' || kind == T_INT || kind == T_FLOAT || kind == T_KEYWORD) && i < sizeof blocks / sizeof *blocks; i++) is_block |= is_word(t, blocks[i]);
    if (help && (kind == T_NAME || kind == T_STRING || is_block)) fatal_at(t->loc, help, "`%s` is not used like this", t->text);
    if (kind == T_NAME && planned_stage(t->text)) check_stage(t);
  }
  Token *one = is(T_ADD_ONE) || is(T_SUB_ONE) ? next() : NULL; // ++count
  n = node(N_EXPR, t->loc);
  n->a = parse_value();
  n->loc = n->a->loc;
  if (!one && (is(T_ADD_ONE) || is(T_SUB_ONE))) one = next(); // count++
  if (one) { // count += 1
    if ((n->a->kind != N_NAME && n->a->kind != N_FIELD && n->a->kind != N_INDEX) || n->a->c || (n->a->name && !strcmp(n->a->name, "this")))
      fatal_at(one->loc, "Use it after a name, a field or a place in a list or map, like: count++", "%s cannot be used here", describe(one));
    n->kind = N_SET;
    n->op = one->kind == T_ADD_ONE ? T_ADD_SET : T_SUB_SET;
    n->b = n->a;
    n->a = node(N_INT, one->loc);
    n->a->name = "1";
    return n;
  }
  // A screen part with others inside: row(gap: 2) { }, or only: row { }
  if (is('{') && (n->a->kind == N_CALL || (n->a->kind == N_NAME && t->kind == T_NAME && !help_for_word(t)))) {
    n->a->kind = N_CALL;
    n->a->b = parse_block();
  }
  if (is('=') || (peek()->kind >= T_ADD_SET && peek()->kind <= T_DIV_SET)) {
    NodeKind kind = n->a->kind;
    if ((kind != N_NAME && kind != N_FIELD && kind != N_INDEX) || !strcmp(n->a->name ? n->a->name : "", "this"))
      fatal_at(peek()->loc, n->a->name && !strcmp(n->a->name, "this") && kind == N_NAME ? "`this` cannot be set. Give the new value back with `return`." : "Only a name, a field or a place in a list or map can be set, like: count = 5", "`=` cannot be used here");
    if (n->a->c) fatal_at(n->a->loc, "Set one place at a time, like: items[1] = value", "A part of a list or text cannot be set");
    n->kind = N_SET;
    n->b = n->a;
    n->op = next()->kind;
    skip_newlines();
    n->a = parse_value();
  }
  return n;
}

// Is this the first line of a function, class or page? Then the part before it was never closed.
static bool starts_new_part(void) {
  const Token *t = peek(), *after = peek_after();
  int pos = t->loc.pos;
  if (pos && source.text[pos - 1] != '\n') return false;
  if (is_word(t, "async")) return is_word(after, "fn");
  if (is_word(t, "fn") || is_word(t, "class") || is_word(t, "interface") || is_word(t, "enum") || is_word(t, "error") || is_word(t, "const") || is_word(t, "type")) return after->kind == T_NAME || (is_word(t, "fn") && (after->kind == '[' || after->kind == '{'));
  return is_word(t, "import") || is_word(t, "export") || ((is_word(t, "test") || is_word(t, "page")) && after->kind == T_STRING);
}

static Node *parse_block(void) {
  Node *block = node(N_BLOCK, peek()->loc);
  int cap = 0;
  go_deeper();
  if (!is('{') && !help_for_word(peek())) expect_token('{', "`{`", "Put the code of this part between { and }.");
  expect_token('{', "`{`", NULL);
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (starts_new_part()) fatal_at(block->loc, text_format("Add } where this part ends, before `%s` on line %d.", peek()->text, line_of(peek()->loc.pos)), "This `{` has no matching `}`");
    if (is(T_EOF)) fatal_at(block->loc, "Add } where this part ends.", "This `{` has no matching `}`");
    int outer = operators;
    operators = 0;
    add_line(block, &cap, parse_statement());
    operators = outer;
    if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) {
      const char *help = is(',') ? "To give back more than one value, write: return (a, b)" : is(T_ADD_ONE) || is(T_SUB_ONE) ? "Write it on a line of its own: count++" : help_for_word(peek());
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
  if (!param_count) LIST_ADD(program->defaults, program->default_count, program->default_cap, d); // otherwise its copies are added
  return d;
}

// A value that the compiler writes itself.
static Default *default_text(const Token *name, const char *text) {
  Default *d = mem(sizeof *d);
  *d = (Default){.type = optional_of(&type_string), .loc = name->loc, .name = name->text, .id = program->default_count};
  Node *part = node(N_TEXT, name->loc);
  part->name = text;
  d->value = node(N_STRING, name->loc);
  d->value->items = mem(sizeof *d->value->items);
  d->value->items[0] = part;
  d->value->item_count = 1;
  LIST_ADD(program->defaults, program->default_count, program->default_cap, d);
  return d;
}

// The <T, U: Shape> after the name of a function or class.
static void parse_params(void) {
  static const char *const help = "Write it like: fn firstOr<T>(items: [T], other: T): T { }, or: class Page<T> { }";
  int cap = 0;
  Param *list = NULL;
  int count = 0;
  next(); // <
  while (!is('>')) {
    Token *t = expect_name("a name for the type");
    if (t->text[0] < 'A' || t->text[0] > 'Z') fatal_at(t->loc, help, "The name of a type in < > starts with a capital letter, like `T`");
    for (int i = 0; i < count; i++) if (!strcmp(list[i].name, t->text)) fatal_at(t->loc, NULL, "`%s` is written twice", t->text);
    Param p = {.name = t->text, .loc = t->loc, .type = mem(sizeof(Type))};
    *p.type = (Type){.kind = TY_PARAM, .name = t->text, .loc = t->loc, .file = file};
    if (take(':')) {
      Token *limit = expect_name("the name of a class or interface");
      const char *own = limit->text;
      int from = file_with(&own);
      p.limit = named_type(own, limit->loc, from);
    }
    LIST_ADD(list, count, cap, p);
    if (!take(',')) break;
  }
  if (!count) fatal_at(peek()->loc, help, "There is no name between `<` and `>`");
  expect_token('>', "`,` or `>`", help);
  params = list;
  param_count = count;
}

// The group around the part that is read now, or NULL.
static Group *group;

#include "server_parse.h"

static bool allow_rest; // only a `fn` can have ...numbers: int

// content: parts, or buttons: parts? for a place that can stay empty. A type of the program with this name goes first.
static Type *parse_places(const Fn *fn) {
  int after = peek_after()->kind;
  if (!fn->is_view || fn->is_window || !is_word(peek(), "parts") || (after != ',' && after != ')' && after != '?' && after != '=')) return NULL;
  for (int i = 1; i < token_count; i++)
    if (is_word(&tokens[i], "parts") && (is_word(&tokens[i - 1], "type") || is_word(&tokens[i - 1], "class") || is_word(&tokens[i - 1], "enum") || is_word(&tokens[i - 1], "interface"))) return NULL;
  next();
  Type *t = take('?') ? optional_of(&type_parts) : &type_parts;
  if (is('=')) fatal_at(peek()->loc, "A place that can stay empty is written with `?`, like: buttons: parts?", "A place for parts has no default value");
  return t;
}

// kind: "small" | "big"
static const char *parse_choices(const Fn *fn) {
  static const char *const help = "Write it like: kind: \"small\" | \"big\" = \"small\"";
  Buf all = {0};
  if (!is(T_STRING)) return NULL;
  if (!fn->is_view) fatal_at(peek()->loc, "Make an `enum` for a fixed list of words. Or write: string", "Only an input of a `view` can be one of a few words");
  do {
    Token *t = peek();
    const char *word = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
    if (!word || strpbrk(word, ";=")) fatal_at(t->loc, help, "Expected a word in quotes, but found %s", describe(t));
    if (all.data && strstr(text_format(";%s", all.data), text_format(";%s;", word))) fatal_at(t->loc, "Remove one of them.", "\"%s\" is here twice", word);
    next();
    buf_format(&all, "%s;", word);
  } while (take('|'));
  if (is('?')) fatal_at(peek()->loc, "Give it a normal value, like: = \"small\"", "One of a few words cannot be null");
  return all.data;
}

static bool is_places(const Type *t) { return t->is_parts || (t->kind == TY_OPTIONAL && t->item->is_parts); }

// They come from { }, and not from ( ). So they are kept after the others.
static void places_last(Fn *fn) {
  int count = 0;
  Input *all = mem(sizeof *all * (size_t)(fn->input_count + 1));
  for (int last = 0; last < 2; last++)
    for (int i = 0; i < fn->input_count; i++) if (is_places(fn->inputs[i].type) == last) all[count++] = fn->inputs[i];
  if (fn->is_view) fn->inputs = all;
}

static bool in_server_fn;

static void parse_inputs(Fn *fn) {
  int cap = 0;
  bool can_rest = allow_rest;
  allow_rest = false;
  next(); // (
  while (!is(')')) {
    Token *dots = is(T_SPREAD) ? next() : NULL;
    if (dots && !can_rest) fatal_at(dots->loc, "Only a normal `fn` can take any number of inputs. Use a list here, like: numbers: [int]", "`...` cannot be used here");
    bool flash = fn->is_page && !dots && is_word(peek(), "flash") && peek_after()->kind == T_NAME;
    if (flash) next();
    Token *t = expect_name("an input name");
    Input input = {.name = t->text, .loc = t->loc, .is_rest = dots != NULL, .is_flash = flash};
    if (is(T_SPREAD)) fatal_at(peek()->loc, text_format("Write it like: ...%s: int", t->text), "`...` comes before the name");
    static const char *const basic[] = {"int", "float", "decimal", "bool", "string"};
    for (size_t i = 0; is(T_NAME) && i < sizeof basic / sizeof *basic; i++)
      if (is_word(t, basic[i])) fatal_at(t->loc, text_format("Write it like: %s: %s", peek()->text, t->text), "The name of an input comes before its type");
    if (!take(':')) fatal_at(t->loc, text_format("Write it like: %s%s: int", dots ? "..." : "", t->text), "The input `%s` needs a type", t->text);
    Type *places = parse_places(fn);
    input.choices = places ? NULL : parse_choices(fn);
    input.type = places ? places : input.choices ? &type_string : parse_type();
    if (dots) {
      input.type = list_of(input.type);
      if (is('=')) fatal_at(peek()->loc, "Remove it. When nothing is given, it is an empty list.", "`...%s` cannot have a default value", t->text);
      LIST_ADD(fn->inputs, fn->input_count, cap, input);
      if (take(',') && !is(')')) fatal_at(dots->loc, "Move it to the end.", "`...%s` must be the last input", t->text);
      break;
    }
    if (fn->is_api || fn->is_page || in_server_fn) input.rules = parse_rules();
    if (take('=')) input.fallback = parse_default(t, input.type);
    else if (!fn->is_api && !fn->is_page && !places && fn->input_count && fn->inputs[fn->input_count - 1].fallback)
      fatal_at(t->loc, "Put inputs with default values at the end.", "An input without a default value cannot come after one with a default");
    LIST_ADD(fn->inputs, fn->input_count, cap, input);
    if (!take(',')) break;
  }
  expect_token(')', "`,` or `)`", NULL);
  places_last(fn);
}

#include "parse_own.h"

static Fn *parse_fn(bool has_body) {
  bool is_async = take_word("async");
  next();
  Type *on = starts_own() ? parse_own_type() : NULL;
  Token *sign = on ? NULL : parse_sign(), *name = sign ? sign : expect_name("a function name");
  allow_signs = SIGNS_NONE; // not in its body
  Fn *fn = mem(sizeof *fn);
  fn->on = on;
  fn->is_async = is_async;
  fn->name = name->text;
  fn->loc = name->loc;
  fn->result = &type_nothing;
  if (is('<')) {
    if (!allow_params) fatal_at(peek()->loc, "Make a normal `fn` outside the class or page, like: fn firstOr<T>(items: [T], other: T): T { }", "This kind of function cannot have types in < >");
    parse_params();
    fn->params = params;
    fn->param_count = param_count;
  }
  if (!is('(')) expect_token('(', "`(`", "Write it like: fn name() { }");
  allow_rest = !in_server_fn;
  parse_inputs(fn);
  if (is('-')) fatal_at(peek()->loc, "Write the result type after `:`, like: fn add(a: int): int { }", "`->` is not used here");
  if (take(':')) fn->result = starts_each() ? (next(), each_of(parse_type())) : parse_type();
  else if (is(T_NAME) && !is_word(peek(), "fails") && !is_word(peek(), "allow")) fatal_at(peek()->loc, text_format("Write it like: fn %s(): %s { }", fn->name, peek()->text), "The result type comes after `:`");
  if (is(',')) fatal_at(peek()->loc, "Write several results in ( ), like: fn minMax(): (int, int) { }", "Unexpected `,` after the result type");
  fn->fails = take_word("fails");
  if (fn->fails && is(':')) fatal_at(peek()->loc, text_format("Write it like: fn %s(): int fails { }", fn->name), "`fails` comes after the result type");
  bool outer = in_each;
  in_each = fn->result->kind == TY_EACH;
  if (sign) end_sign(fn);
  if (on) give_this(fn);
  if (has_body) fn->body = parse_block();
  in_each = outer;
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

// get area: int { return this.width * this.height }
static Fn *parse_getter(bool has_body) {
  static const char *const help = "Write it like: get area: int { return this.width * this.height }";
  next();
  Token *name = expect_name("a name");
  Fn *fn = mem(sizeof *fn);
  *fn = (Fn){.name = name->text, .loc = name->loc, .is_getter = true};
  if (is('(')) fatal_at(peek()->loc, text_format("%s. Or make it a function: fn %s(...)", help, fn->name), "A `get` has no inputs");
  expect_token(':', "`:` and a type", help);
  fn->result = parse_type();
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, text_format("Make it a function: fn %s(): %s fails { }", fn->name, fn->result->name), "A `get` cannot fail");
  if (has_body) fn->body = parse_block();
  return fn;
}

static Class *parse_class(void) {
  Class *c = mem(sizeof *c);
  Token *start_word = next();
  c->is_interface = is_word(start_word, "interface");
  c->is_error = is_word(start_word, "error");
  Name name = parse_class_name(c->is_interface ? "an interface name" : c->is_error ? "a name for the error" : "a class name");
  c->name = name.name;
  c->loc = name.loc;
  if (!is('<')) c->type = named_type(name.name, name.loc, file); // only the copies of a class with < > have a type
  c->make.name = name.name;
  c->make.loc = name.loc;
  int cap = 0;
  if (is('<')) {
    if (c->is_interface || c->is_error) fatal_at(peek()->loc, "Only a `fn` and a `class` can have them.", "%s cannot have types in < >", c->is_error ? "An error" : "An interface");
    parse_params();
    c->params = params;
    c->param_count = param_count;
  }
  if (c->is_error && (is_word(peek(), "extends") || is_word(peek(), "implements"))) fatal_at(peek()->loc, "Write only the fields: error OutOfStock { product: string }", "An error has no parent");
  if (is('(')) fatal_at(peek()->loc, "Write the fields inside { }, like: name: string", "A class has no list of inputs");
  if (!c->is_interface && take_word("extends")) {
    c->parent_name = parse_class_name("a class name");
    if (is(',')) fatal_at(peek()->loc, "Use interfaces for the others: class A extends B implements C, D", "A class can only have one parent");
    if (is('<')) fatal_at(peek()->loc, "Keep an object of it in a field, like: page: Page<string>", "A parent cannot have types in < >");
  }
  if (!c->is_interface && take_word("implements"))
    do LIST_ADD(c->interface_names, c->interface_count, cap, parse_class_name("an interface name")); while (take(','));
  Loc open = peek()->loc;
  expect_token('{', "`{`", NULL);
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add } where this part ends.", "This `{` has no matching `}`");
    Token *start = peek();
    bool is_secret = take_modifier("secret");
    bool is_private = take_modifier("private"), is_override = take_modifier("override");
    if (!is_private) is_private = take_modifier("private");
    const Token *word = is_word(peek(), "fn") ? peek_after() : peek();
    if (is_word(word, "constructor") || is_word(word, "__construct") || is_word(word, "__init__"))
      fatal_at(word->loc, text_format("Write only the fields, like: name: string. Then make an object with: %s(\"Ali\")", c->name), "A class has no constructor to write");
    if (is_word(peek(), "public") && peek_after()->kind != ':')
      fatal_at(peek()->loc, "Leave it out. Everything is public, unless you write `private`.", "`public` is not a word of this language");
    if (is_word(peek(), "static") && (is_word(peek_after(), "fn") || is_word(peek_after(), "async"))) {
      if (is_secret || is_override) fatal_at(start->loc, NULL, "`%s` cannot be used before `static`", start->text);
      if (c->is_interface) fatal_at(start->loc, "Put it in a class.", "An interface cannot have a `static fn`");
      if (c->param_count) fatal_at(start->loc, "Make a normal function outside the class, like: fn square<T>(...)", "A class with types in < > cannot have a `static fn`");
      next();
      allow_signs = SIGNS_STATIC;
      Fn *fn = parse_fn(true);
      fn->owner = c;
      fn->is_private = is_private;
      fn->name = text_format("%s.%s", c->name, fn->name);
      LIST_ADD(c->statics, c->static_count, c->static_cap, fn);
      LIST_ADD(program->fns, program->fn_count, program->fn_cap, fn);
    } else if (is_word(peek(), "static") && peek_after()->kind != ':')
      fatal_at(peek()->loc, "For a fixed value, write `const` outside the class, like: const maxSize = 50", "Only a function can be `static`");
    else if (is_word(peek(), "get") && peek_after()->kind == T_NAME) {
      if (is_secret) fatal_at(start->loc, NULL, "`secret` is only for fields");
      Fn *fn = parse_getter(!c->is_interface);
      if (c->is_interface && is('{')) fn->body = parse_block(); // ready code
      fn->class = c;
      fn->is_private = is_private;
      fn->is_override = is_override;
      if (c->is_interface && (is_private || is_override)) fatal_at(start->loc, NULL, "`%s` cannot be used in an interface", start->text);
      LIST_ADD(c->methods, c->method_count, c->method_cap, fn);
    } else
    if (is_word(peek(), "fn") || (is_word(peek(), "async") && is_word(peek_after(), "fn"))) {
      if (is_secret) fatal_at(start->loc, NULL, "`secret` is only for fields");
      allow_signs = SIGNS_CLASS;
      Fn *fn = parse_fn(!c->is_interface);
      if (c->is_interface && is('{')) fn->body = parse_block(); // ready code
      fn->class = c;
      fn->is_private = is_private;
      fn->is_override = is_override;
      if (is_private && is_sign(fn->name)) fatal_at(start->loc, "Remove `private`.", "A sign cannot be private");
      if (c->is_interface && (is_private || is_override)) fatal_at(start->loc, NULL, "`%s` cannot be used in an interface", start->text);
      LIST_ADD(c->methods, c->method_count, c->method_cap, fn);
    } else {
      if (c->is_interface) fatal_at(start->loc, "Write only functions, like: fn price(): decimal", "An interface lists functions, but this is %s", describe(start));
      if (is_override) fatal_at(start->loc, NULL, "`override` is only for functions");
      if (is_secret && is_private) fatal_at(start->loc, "Write only `secret`.", "A field cannot be `secret` and `private`");
      if (is_word(peek(), "let")) fatal_at(peek()->loc, "Write only the name and type, like: name: string", "`let` is not used for fields");
      Field *f = mem(sizeof *f);
      f->is_private = is_private;
      f->is_secret = is_secret;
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
  e->type = named_type(name.name, name.loc, file);
  if (is('<')) fatal_at(peek()->loc, "Only a `fn` and a `class` can have them.", "An enum cannot have types in < >");
  int cap = 0;
  Loc open = peek()->loc;
  expect_token('{', "`{`", NULL);
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add } where this part ends.", "This `{` has no matching `}`");
    if (is_word(peek(), "fn") || (is_word(peek(), "async") && is_word(peek_after(), "fn"))) {
      Fn *fn = parse_fn(true);
      Input *inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
      inputs[0] = (Input){.name = "this", .loc = fn->loc, .type = e->type};
      for (int i = 0; i < fn->input_count; i++) inputs[i + 1] = fn->inputs[i];
      fn->inputs = inputs;
      fn->input_count++;
      fn->of_enum = e;
      fn->name = text_format("%s.%s", e->name, fn->name);
      LIST_ADD(e->fns, e->fn_count, e->fn_cap, fn);
      LIST_ADD(program->fns, program->fn_count, program->fn_cap, fn);
      if (!is(T_NEWLINE) && !is('}') && !is(T_EOF)) fatal_at(peek()->loc, "Put each choice and function on its own line.", "Unexpected %s", describe(peek()));
      continue;
    }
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
  static const char *const help = "The choices are: auto, unique, max 255, references other_table, delete together, owner, company, company limit maxRows, member, now, changed, index, was oldName, removed";
  next();
  Table *table = mem(sizeof *table);
  Token *name = expect_name("a table name");
  table->name = name->text;
  table->loc = name->loc;
  if (!take_word("of")) fatal_at(peek()->loc, "Write it like: table notes of Note { id: auto }", "Expected `of`, but found %s", describe(peek()));
  table->class_name = parse_class_name("a class name");
  if (is_word(peek(), "on")) {
    table->on_phone = next()->loc;
    if (!take_word("phone")) fatal_at(peek()->loc, "Write it like: table notes of Note on phone { id: auto }", "Expected `phone`, but found %s", describe(peek()));
  }
  if (is_word(peek(), "in")) {
    next();
    const Token *base = expect_name("the name of a database");
    table->base_name = (Name){base->text, base->loc};
  }
  Loc open = peek()->loc;
  int cap = 0, index_cap = 0;
  expect_token('{', "`{`", "Write it like: table notes of Note { id: auto }");
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add } where this part ends.", "This `{` has no matching `}`");
    Token *t = expect_name("a field of the class");
    if (is('(') && (is_word(t, "index") || is_word(t, "unique"))) {
      TableIndex index = {.is_unique = is_word(t, "unique")};
      int name_cap = 0;
      next();
      do {
        Token *field = expect_name("a field of the class");
        LIST_ADD(index.names, index.count, name_cap, ((Name){field->text, field->loc}));
      } while (take(','));
      expect_token(')', "`)`", "Write it like: index(userId, createdAt)");
      LIST_ADD(table->indexes, table->index_count, index_cap, index);
      if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put each line of the table on its own line.", "Unexpected %s", describe(peek()));
      continue;
    }
    TableField f = {.name = t->text, .loc = t->loc};
    expect_token(':', "`:`", "Write it like: id: auto");
    bool trash = is_word(t, "trash") && is(T_STRING), history = is_word(t, "history") && (is(T_STRING) || is_word(peek(), "true"));
    if (trash || history) {
      if (trash ? table->trash : table->history) fatal_at(t->loc, NULL, "`%s` is written twice", t->text);
      if (trash) table->trash_loc = t->loc, table->trash = parse_seconds("Write it like: trash: \"30 days\"");
      else table->history_loc = t->loc, table->history = take_word("true") ? -1 : parse_seconds("Write it like: history: true, or: history: \"365 days\"");
      if (!take(',') && !is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put each line of the table on its own line.", "Unexpected %s", describe(peek()));
      continue;
    }
    do {
      Token *option = peek();
      if (take_word("auto")) f.is_auto = true;
      else if (take_word("unique")) f.is_unique = true;
      else if (take_word("owner")) f.is_owner = true;
      else if (take_word("company")) {
        f.is_owner = f.is_company = true;
        if (take_word("limit")) f.limit = expect_name("a field of the class Company, like: company limit maxInvoices")->text;
      } else if (take_word("member")) f.is_member = true;
      else if (take_word("now")) f.is_now = true;
      else if (take_word("changed")) f.is_changed = f.is_now = true;
      else if (take_word("index")) f.is_index = true;
      else if (take_word("removed")) f.is_removed = true;
      else if (take_word("was")) f.was = expect_name("the old name of the field")->text;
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
      } else if (is_word(option, "delete") && is_word(peek_after(), "together")) {
        next(), next();
        if (!f.references) fatal_at(option->loc, "Write it like: orderId: references orders, delete together", "`delete together` comes after `references`");
        f.together = true;
      } else {
        fatal_at(option->loc, help, "Expected what is special about `%s`, but found %s", f.name, describe(option));
      }
    } while (take(',') && !(peek()->kind == T_NAME && (peek_after()->kind == ':' || peek_after()->kind == '('))); // { id: auto, trash: "30 days" }
    LIST_ADD(table->fields, table->field_count, cap, f);
    if (!is(T_NEWLINE) && !is('}') && !(peek()->kind == T_NAME && (peek_after()->kind == ':' || peek_after()->kind == '('))) fatal_at(peek()->loc, "Put each field on its own line.", "Unexpected %s", describe(peek()));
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

static const char *in_group(const char *path) { return !group || !*group->path ? path : strcmp(path, "/") ? text_format("%s%s", group->path, path) : group->path; }

static void parse_allow(Fn *fn) {
  static const char *const help = "Write one of these before the `{`: allow public, allow user, allow role(\"admin\"), allow member(\"admin\")";
  if (group) {
    if (is_word(peek(), "allow")) fatal_at(peek()->loc, "Remove it. Or put this part outside the group, with its own `allow`.", "The group already says who can use this");
    if (group->allow.needs_token && fn->is_page) fatal_at(fn->loc, "Put the page outside the group. A browser signs in with a cookie, so a page needs `allow user`.", "A page cannot be in a group with `allow token`");
    fn->needs_user = group->allow.needs_user;
    fn->needs_token = group->allow.needs_token;
    fn->role = group->allow.role;
    fn->allow_loc = group->allow.allow_loc;
    return;
  }
  if (!is_word(peek(), "allow")) fatal_at(peek()->loc, help, "Say who can use this, with `allow`");
  next();
  fn->allow_loc = peek()->loc;
  if (take_word("user")) {
    fn->needs_user = true;
  } else if (is_word(peek(), "token")) {
    if (fn->is_page) fatal_at(peek()->loc, "Write: allow user", "A browser does not send a token when it opens a page");
    if (fn->is_server) fatal_at(peek()->loc, "Write: allow user", "A `server fn` is called by the pages of this website, and they have no token");
    next();
    fn->needs_user = fn->needs_token = true;
  } else if (is_word(peek(), "member") && peek_after()->kind != '(') { // everybody in the company
    next();
    fn->needs_user = true;
    fn->role = MEMBER_ROLE;
  } else if (is_word(peek(), "role") || is_word(peek(), "member")) {
    bool member = is_word(next(), "member");
    expect_token('(', "`(`", help);
    Token *t = peek();
    if (t->kind != T_STRING || t->part_count > 1 || (t->part_count && !t->parts[0].text)) fatal_at(t->loc, help, "Expected the name of a role as plain text, but found %s", describe(t));
    next();
    fn->needs_user = true;
    fn->role = t->part_count ? t->parts[0].text : "";
    if (!*fn->role) fatal_at(t->loc, help, "The name of the role is empty");
    if (member) fn->role = text_format(MEMBER_ROLE "%s", fn->role);
    else if (!strncmp(fn->role, MEMBER_ROLE, strlen(MEMBER_ROLE))) fatal_at(t->loc, "Choose another name.", "The name of a role cannot start with `member `");
    expect_token(')', "`)`", help);
  } else if (!take_word("public")) fatal_at(peek()->loc, help, "Expected who can use this, but found %s", describe(peek()));
}

// layout (content: html) { }   and   sitemap { return ["/notes/1"] }
static Route *parse_special(void) {
  Route *r = mem(sizeof *r);
  Fn *fn = r->fn = mem(sizeof *fn);
  Token *word = next();
  r->loc = r->path_loc = fn->loc = word->loc;
  r->method = "GET";
  r->path = "";
  r->special = is_word(word, "layout") ? ROUTE_LAYOUT : ROUTE_SITEMAP;
  fn->name = word->text;
  fn->fails = true;
  fn->is_page = fn->is_layout = r->special == ROUTE_LAYOUT;
  fn->is_api = !fn->is_page;
  fn->result = fn->is_page ? &type_nothing : list_of(&type_string);
  if (fn->is_page) parse_inputs(fn);
  if (!is('{')) expect_token('{', "`{`", fn->is_page ? "Write it like: layout (content: html) { raw(html\"<main>{content}</main>\") }" : "Write it like: sitemap { return [\"/notes/1\"] }");
  in_screen = fn->is_page;
  fn->body = parse_block();
  in_screen = false;
  uses_web = true;
  return r;
}

static bool is_static_page(void) { return is_word(peek(), "static") && is_word(peek_after(), "page"); }

// api GET "/notes/{id}" (id: int): Note fails allow public { }
// page "/" (search: string = "") allow public { }
// address state tab = "all": the page gets the input `tab: string = "all"`, and the state starts with its value.
static void address_states(Route *r) {
  Fn *fn = r->fn;
  for (int i = 0; i < fn->body->item_count; i++) {
    Node *n = fn->body->items[i];
    if (n->kind != N_LET || n->shared != SHARED_ADDRESS) continue;
    if (r->special || r->is_fixed) fatal_at(n->loc, "Use a normal `state`.", r->special ? "This page has no address of its own" : "A `static page` is the same for everybody, so it cannot read the address");
    for (int k = 0; k < fn->input_count; k++) if (!strcmp(fn->inputs[k].name, n->name)) fatal_at(n->loc, "Remove the input. The `address state` reads the address by itself.", "The page already has an input `%s`", n->name);
    Type *t = n->declared ? n->declared : n->a->kind == N_STRING ? &type_string : n->a->kind == N_INT ? &type_int : n->a->kind == N_FLOAT ? &type_float : n->a->kind == N_BOOL ? &type_bool : NULL;
    if (!t) fatal_at(n->loc, text_format("Write it, like: address state %s: string = \"all\"", n->name), "The type of `%s` is not known here", n->name);
    Default *d = mem(sizeof *d);
    *d = (Default){.value = n->a, .type = t, .loc = n->loc, .name = n->name, .id = program->default_count};
    LIST_ADD(program->defaults, program->default_count, program->default_cap, d);
    Input *all = mem(sizeof *all * (size_t)(fn->input_count + 1));
    if (fn->input_count) memcpy(all, fn->inputs, sizeof *all * (size_t)fn->input_count);
    all[fn->input_count++] = (Input){.name = n->name, .loc = n->loc, .type = t, .fallback = d, .of_state = true};
    fn->inputs = all;
    n->declared = t;
    n->a = node(N_NAME, n->loc);
    n->a->name = text_format("_%s_in_address", n->name);
  }
}

static Route *parse_route(void) {
  Route *r = mem(sizeof *r);
  Fn *fn = r->fn = mem(sizeof *fn);
  if (is_word(peek(), "static")) next(), r->is_fixed = true;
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
  if (r->is_fixed && is(T_INT)) fatal_at(peek()->loc, "Remove `static`.", "`page %s` is for a visit that went wrong, so it cannot be static", peek()->text);
  if (fn->is_page && is(T_INT)) { // page 404 (): what people see when something is wrong
    Token *t = next();
    static const char *const known[] = {"400", "403", "404", "500", "503"};
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
      if (!strcmp(t->text, known[i])) r->special = 100 * (known[i][0] - '0') + known[i][2] - '0';
    if (!r->special) fatal_at(t->loc, "Use 404 (not found), 500 (a mistake in the program), 400 (fail PublicError), 403 (not allowed) or 503 (asaan pause).", "There is no page for %s", t->text);
    r->path = "";
  } else r->path = in_group(parse_path());
  fn->name = r->special ? text_format("page %d", r->special) : text_format("%s %s", fn->is_page ? "page" : r->method, r->path);
  if (!is('(')) expect_token('(', "`(`", fn->is_page ? "Write it like: page \"/\" () allow public { }" : "Write it like: api GET \"/notes\" (): [Note] allow public { }");
  parse_inputs(fn);
  if (is(':') && fn->is_page) fatal_at(peek()->loc, "Remove the type. A page shows things with heading(...), text(...) and others.", "A page does not give a value back");
  parse_answer_type(r);
  fn->fails = take_word("fails") || fn->is_page;
  if (fn->is_api && is(':')) fatal_at(peek()->loc, "Write it like: (): [Note] fails allow public { }", "`fails` comes after the result type");
  parse_allow(fn);
  if (!r->special) r->group = group;
  if (r->is_fixed && fn->needs_user) fatal_at(fn->allow_loc, "Write: allow public. Or remove `static`.", "Everybody gets the same static page, so it cannot be only for some people");
  parse_route_options(r);
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Write it like: (): [Note] fails allow public { }", "`fails` comes before `allow`");
  in_screen = fn->is_page;
  fn->body = parse_block();
  in_screen = false;
  if (fn->is_page) address_states(r);
  uses_web = true;
  return r;
}

// server fn addNote(text: string) fails allow public { }
// offline fn save(note: Note) fails allow user { }: the same, and the change is sent later when there is no internet
static Route *parse_server_fn(void) {
  Route *r = mem(sizeof *r);
  Token *word = next();
  bool offline = is_word(word, "offline");
  in_server_fn = true;
  Fn *fn = r->fn = parse_fn(false);
  in_server_fn = false;
  *r = (Route){.is_call = true, .method = "POST", .path = "", .loc = word->loc, .path_loc = fn->loc, .fn = fn};
  fn->is_server = fn->is_async = true;
  fn->is_offline = offline;
  program->offline_fn_count += offline;
  if (offline && fn->result != &type_nothing) fatal_at(fn->loc, "Remove the type after `:`. The page can show the new value at once, before the server has it.", "An `offline fn` gives nothing back, because the server may get the change hours later");
  if (offline && !fn->fails) fatal_at(fn->loc, text_format("Write it like: offline fn %s(note: Note) fails allow user { }", fn->name), "An `offline fn` needs `fails`, because the server can refuse the change");
  if (fn->result->kind == TY_EACH) fatal_at(fn->loc, text_format("Give a list: [%s]", fn->result->item->name), "A `server fn` cannot give its values one by one");
  parse_allow(fn);
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Write it like: server fn save(text: string) fails allow public { }", "`fails` comes before `allow`");
  fn->body = parse_block();
  uses_web = program->uses_env = true;
  return r;
}

// plate: string check goodPlate. While the visitor writes, form.js asks this one what is wrong. check.c writes its body.
static void ask_routes(const Route *r) {
  for (int i = 0; i < r->fn->input_count; i++) {
    const Input *in = &r->fn->inputs[i];
    if (!in->rules || !in->rules->check) continue;
    Route *ask = mem(sizeof *ask);
    Fn *fn = mem(sizeof *fn);
    *ask = *r, *fn = *r->fn, ask->fn = fn;
    fn->name = text_format("%s_%s_ask_", r->fn->name, in->name);
    fn->inputs = mem(sizeof *fn->inputs), fn->inputs[0] = *in, fn->input_count = 1;
    fn->result = optional_of(&type_string);
    fn->body = node(N_BLOCK, fn->loc);
    fn->asks = true;
    LIST_ADD(program->routes, program->route_count, program->route_cap, ask);
    LIST_ADD(program->fns, program->fn_count, program->fn_cap, fn);
  }
}

#include "server_parse_more.h"
#include "group_parse.h"
#include "event_parse.h"

static bool is_view_word(const Token *t) { return is_word(t, "view") || is_word(t, "window") || is_word(t, "screen"); }

// view Card(title: string) { }, or: window Main() { }, or: screen Main() { }
static void window_lives(Node *body) {
  Node **all = NULL;
  int count = 0, cap = 0;
  for (int i = 0; i < body->item_count; i++) {
    Node *n = body->items[i];
    LIST_ADD(all, count, cap, n);
    if (n->kind == N_LET && n->is_live && n->c) LIST_ADD(all, count, cap, n->c);
    if (n->kind == N_LET && n->is_live) n->c = NULL;
  }
  body->items = all, body->item_count = count;
}

static Fn *parse_view(void) {
  const Token *word = next();
  bool screen = is_word(word, "screen"), window = screen || is_word(word, "window");
  if (screen) phone_words = true;
  const char *example = window ? "Write it like: window Main() { }" : "Write it like: view Card(title: string) { }";
  Token *name = expect_name(window ? "a name for the window" : "a name for the view");
  Fn *fn = mem(sizeof *fn);
  *fn = (Fn){.name = name->text, .loc = name->loc, .result = &type_nothing, .is_view = true, .is_window = window, .is_screen = screen};
  if (!is('(')) expect_token('(', "`(`", example);
  parse_inputs(fn);
  if (screen && is_word(peek(), "allow")) fatal_at(peek()->loc, "Write `allow user` at the `server fn` that gives the data. When nobody is signed in, `screen Login()` opens by itself.", "A screen has no `allow`, because the server decides who gets the data");
  if (!is('{')) fatal_at(peek()->loc, example, "Expected `{`, but found %s", describe(peek()));
  in_screen = true, in_window = window;
  fn->body = parse_block();
  in_screen = in_window = phone_words = false;
  if (window) window_lives(fn->body);
  if (window) {
    uses_window = uses_task = true;
    LIST_ADD(program->windows, program->window_count, program->window_cap, fn);
  }
  return fn;
}

// ---------- Styles ----------

// Reads `name: value` in a style or theme.
static Arg parse_look(const char *example) {
  Token *t = expect_name("a name");
  Arg arg = {.name = t->text, .loc = t->loc};
  expect_token(':', "`:`", example);
  skip_newlines();
  arg.value = parse_value();
  return arg;
}

static void end_look(void) {
  if (!take(',') && !is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put each one on its own line, or write a comma between them.", "Unexpected %s", describe(peek()));
}

static bool is_moment(const Token *t) {
  static const char *const all[] = {"hover", "press", "focus", "disabled", "first", "last", "even", "dark"};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (is_word(t, all[i])) return true;
  return false;
}

// `where`: the style, a piece of it such as title { }, or a moment, which cannot have others in it.
static void parse_style_part(Style *s, int *cap, StylePart where) {
  static const char *const help = "Write it like: style card { padding: 4 }";
  int at = s->part_count, arg_cap = 0;
  bool inside = where.moment || where.op;
  Loc open = peek()->loc;
  expect_token('{', "`{`", help);
  LIST_ADD(s->parts, s->part_count, *cap, where);
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add } where this part ends.", "This `{` has no matching `}`");
    Token *t = peek();
    if (is_moment(t) && peek_after()->kind == '{') {
      if (inside) fatal_at(t->loc, "Move it out, so that it is directly in the style.", "`%s` cannot be inside `%s`", t->text, where.moment ? where.moment : "when");
      next();
      parse_style_part(s, cap, (StylePart){.op = T_NAME, .moment = t->text, .piece = where.piece, .loc = t->loc});
    } else if (t->kind == T_NAME && !is_word(t, "when") && peek_after()->kind == '{') {
      if (inside || where.piece) fatal_at(t->loc, "Move it out, so that it is directly in the style.", "`%s { }` cannot be inside `%s`", t->text, where.moment ? where.moment : inside ? "when" : where.piece);
      next();
      parse_style_part(s, cap, (StylePart){.piece = t->text, .loc = t->loc});
    } else if (is_word(t, "when") && peek_after()->kind != ':') {
      static const char *const example = "Write it like: when width < 600 { padding: 2 }";
      if (inside) fatal_at(t->loc, "Move it out, so that it is directly in the style.", "`when` cannot be inside `%s`", where.moment ? where.moment : "when");
      next();
      if (!take_word("width")) fatal_at(peek()->loc, example, "Expected `width`, but found %s", describe(peek()));
      Token *compare = next(), *size = peek();
      if (compare->kind != '<' && compare->kind != '>' && compare->kind != T_LE && compare->kind != T_GE) fatal_at(compare->loc, example, "Expected `<` or `>`, but found %s", describe(compare));
      expect_token(T_INT, "a number of pixels", example);
      int n = 0;
      for (const char *c = size->text; *c && n <= 100000; c++) n = n * 10 + (*c - '0');
      if (n < 1 || n > 100000) fatal_at(size->loc, example, "The width must be from 1 to 100000 pixels");
      parse_style_part(s, cap, (StylePart){.op = compare->kind, .pixels = n, .piece = where.piece, .loc = t->loc});
    } else {
      Arg arg = parse_look(help);
      StylePart *part = &s->parts[at]; // the list can have moved
      LIST_ADD(part->args, part->arg_count, arg_cap, arg);
    }
    end_look();
  }
  next();
}

static Style *parse_style(void) {
  next();
  Style *s = mem(sizeof *s);
  Token *name = expect_name("a name for the style");
  int cap = 0;
  s->name = name->text;
  s->loc = name->loc;
  if (take_word("from")) {
    Token *from = expect_name("the name of the other style");
    s->from = from->text, s->from_loc = from->loc;
  }
  parse_style_part(s, &cap, (StylePart){.loc = name->loc});
  return s;
}

// theme { primary: "#2456e6", radius: 3 }
static void parse_theme(void) {
  Token *t = next();
  int cap = 0;
  if (program->theme_loc.len) fatal_at(t->loc, "Put everything in one `theme`.", "There is already a `theme`");
  program->theme_loc = t->loc;
  next(); // {
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(t->loc, "Add } where this part ends.", "This `{` has no matching `}`");
    LIST_ADD(program->theme, program->theme_count, cap, parse_look("Write it like: theme { primary: \"#2456e6\" }"));
    end_look();
  }
  next();
}

// The values of db.connect(...) and Database(...), from the ( on.
static void parse_address(Default **connect, const char *what, Loc loc, const char *help) {
  static const char *const names[] = {NULL, "host", "port", "user", "password", "name", "ca"};
  Loc open = next()->loc;
  for (skip_newlines(); !is(')'); skip_newlines()) {
    Token *name = peek();
    int at = 0;
    if (is(T_NAME) && peek_after()->kind == ':') {
      for (at = 6; at && strcmp(names[at], name->text); at--) {}
      if (!at) fatal_at(name->loc, "It has: host, port, user, password, name and ca.", "`%s` has no `%s`", what, name->text);
      next(), next();
    }
    if (connect[at]) fatal_at(name->loc, help, at ? "`%s` was given twice" : "Only the first value has no name", names[at]);
    skip_newlines();
    const Token *value = peek();
    // A password in the code is seen by everybody who gets the code.
    if (at == 4 && value->kind == T_STRING && !(value->part_count == 0 || (value->part_count == 1 && value->parts[0].text && !*value->parts[0].text)))
      fatal_at(value->loc, "Write it in the file .env, like DB_PASSWORD=..., and here: password: env(\"DB_PASSWORD\")", "Do not write a password in the code");
    Type *type = at == 2 && value->kind == T_INT ? &type_int : optional_of(&type_string);
    connect[at] = parse_default(&(Token){.loc = value->loc, .text = at ? names[at] : what}, type);
    skip_newlines();
    if (!take(',')) break;
  }
  expect_close(')', "`,` or `)`", open);
  if (!connect[0]) fatal_at(loc, help, "`%s` needs the kind of database first: \"mysql\", \"postgres\", or a whole address", what);
  program->uses_db = uses_web = true;
}

// db.connect("mysql", host: ..., user: ..., password: ..., name: ...) or db.connect(env("DATABASE_URL"))
static void parse_connect(void) {
  Token *t = next();
  if (program->connect_loc.len) fatal_at(t->loc, "For a second database, write: let oldShop = Database(\"mysql\", host: ...)", "`db` is already connected");
  program->connect_loc = t->loc;
  next(), next(); // . connect
  parse_address(program->connect, "db.connect", t->loc, "Write it like: db.connect(\"mysql\", host: env(\"DB_HOST\"), user: env(\"DB_USER\"), password: env(\"DB_PASSWORD\"), name: env(\"DB_NAME\"))");
}

// let oldShop = Database("mysql", host: ...). A program can have its own class with the name Database.
static bool starts_database(void) {
  const Token *t = peek();
  if (!(is_word(t, "let") || is_word(t, "var") || is_word(t, "const")) || tokens[now + 1].kind != T_NAME) return false;
  int at = now + 2;
  if (tokens[at].kind == ':' && is_word(&tokens[at + 1], "Database")) at += 2;
  if (tokens[at].kind != '=' || !is_word(&tokens[at + 1], "Database") || tokens[at + 2].kind != '(' || makes_type(tokens, token_count, "Database")) return false;
  for (int i = 0; i < program->import_count; i++) if (program->imports[i].file == file && !strcmp(program->imports[i].name, "Database")) return false;
  return true;
}

// Its name is used like a constant: everywhere in the program, and never changed.
static Constant *parse_database(void) {
  Token *first = next(), *name = next();
  if (in_package(file)) fatal_at(first->loc, "Take it from the program, as an input: fn countOrders(shop: Database)", "A package cannot make a `Database`");
  if (!is_word(first, "let")) fatal_at(first->loc, text_format("Write: let %s = Database(...)", name->text), "A database is made with `let`, because it never changes");
  if (!strcmp(name->text, "db")) fatal_at(name->loc, "Choose another name, or for the main database write: db.connect(\"mysql\", host: ...)", "`db` is already the name of the main database");
  while (!is('(')) next();
  struct { const char *name; Loc loc; Default *connect[7]; } made = {.name = name->text, .loc = name->loc};
  parse_address(made.connect, "Database", tokens[now - 1].loc, "Write it like: let oldShop = Database(\"mysql\", host: env(\"OLD_HOST\"), user: env(\"OLD_USER\"), password: env(\"OLD_PASSWORD\"), name: \"shop\")");
  if (program->database_count == program->database_cap) {
    program->database_cap = program->database_cap ? program->database_cap * 2 : 4;
    void *more = mem(sizeof *program->databases * (size_t)program->database_cap);
    if (program->database_count) memcpy(more, program->databases, sizeof *program->databases * (size_t)program->database_count);
    program->databases = more;
  }
  memcpy(&program->databases[program->database_count++], &made, sizeof made);
  Constant *c = mem(sizeof *c);
  c->name = name->text;
  c->loc = name->loc;
  c->value = node(N_DATABASE, span(first->loc, tokens[now - 1].loc));
  c->value->name = name->text;
  c->value->op = program->database_count;
  return c;
}

// A program can have a variable called `app`.
static bool has_own_app(void) {
  for (int i = 1; i < now; i++)
    if (is_word(&tokens[i], "app") && (is_word(&tokens[i - 1], "let") || is_word(&tokens[i - 1], "var") || is_word(&tokens[i - 1], "const"))) return true;
  return false;
}

#define PAGE_HELP "It has: head { }, body { }, title, description, canonical, language, shareImage, noIndex, jsonLd, meta, link, stylesheet and script."

// page.meta.themeColor is theme-color, ogType is og:type and twitterSite is twitter:site.
static const char *meta_name(const char *s) {
  static const char *const starts[] = {"og", "twitter", "article", "fb"};
  Buf b = {0};
  for (size_t i = 0; i < 4 && !b.len; i++) {
    size_t n = strlen(starts[i]);
    if (!strncmp(s, starts[i], n) && s[n] >= 'A' && s[n] <= 'Z') buf_format(&b, "%s:%c", starts[i], s[n] + 32), s += n + 1;
  }
  for (; *s; s++) {
    bool big = *s >= 'A' && *s <= 'Z';
    buf_format(&b, big ? "-%c" : "%c", big ? *s + 32 : *s);
  }
  return b.data;
}

// page.title("Home"), page.meta.author("Sara"), page.head { } and page.body { } are other ways to write
// title("Home"), meta("author", "Sara") and only what is between the { }. So they are changed before parsing.
static void simplify_page_words(void) {
  static const char *const same[] = {"title", "description", "canonical", "language", "shareImage", "noIndex", "jsonLd", "meta", "stylesheet", "script", "headLink"};
  for (int i = 1; i < token_count; i++) // a program can have its own `page`
    if (is_word(&tokens[i], "page") && (is_word(&tokens[i - 1], "let") || is_word(&tokens[i - 1], "var") || is_word(&tokens[i - 1], "const") || tokens[i + 1].kind == ':')) return;
  for (int i = 0; i + 3 < token_count; i++) {
    Token *t = &tokens[i];
    if (!is_word(t, "page") || t[1].kind != '.' || (t[2].kind != T_NAME && t[2].kind != T_KEYWORD)) continue;
    int before = i ? tokens[i - 1].kind : T_NEWLINE;
    if (before != T_NEWLINE && before != '{' && before != '}') continue;
    bool head = is_word(&t[2], "head"), body = is_word(&t[2], "body");
    if ((head || body) && t[3].kind == '{') {
      int level = 0, end = i + 3;
      for (; end < token_count; end++) if (tokens[end].kind == '{') level++; else if (tokens[end].kind == '}' && !--level) break;
      if (end == token_count) fatal_at(t[3].loc, "Add } where this part ends.", "This `{` has no matching `}`");
      t[0].kind = t[1].kind = t[2].kind = t[3].kind = tokens[end].kind = T_NEWLINE;
      continue;
    }
    if (body && t[3].kind == '(') { t[0].kind = t[1].kind = T_NEWLINE, t[2].text = "raw"; continue; }
    if (head) fatal_at(t[2].loc, "Write it like: page.head { title(\"Home\") }", "`page.head` needs { }");
    if (is_word(&t[2], "meta") && t[3].kind == '.' && i + 5 < token_count && t[4].text && t[5].kind == '(') {
      const char *name = t[4].text;
      Loc loc = t[4].loc;
      bool ready = !strcmp(name, "image");
      for (int k = 0; k < 7; k++) ready |= !strcmp(name, same[k]);
      if (ready) {
        t[0].kind = t[1].kind = t[2].kind = t[3].kind = T_NEWLINE;
        if (!strcmp(name, "image")) t[4].text = "shareImage";
        continue;
      }
      StrPart *part = mem(sizeof *part);
      part->text = meta_name(name);
      t[0].kind = t[1].kind = T_NEWLINE;
      t[3] = t[5];
      t[4] = (Token){.kind = T_STRING, .loc = loc, .parts = part, .part_count = 1};
      t[5].kind = ',', t[5].text = NULL;
      continue;
    }
    if (is_word(&t[2], "link")) t[2].text = "headLink";
    bool known = false;
    for (size_t k = 0; k < sizeof same / sizeof *same; k++) known |= is_word(&t[2], same[k]);
    if (!known) fatal_at(t[2].loc, PAGE_HELP, "`page` has nothing called `%s`", t[2].text);
    if (t[3].kind != '(') fatal_at(t[2].loc, "Write it like: page.meta(\"author\", \"Sara\"), or: page.meta.author(\"Sara\")", "`page.%s` needs ( )", t[2].text);
    t[0].kind = t[1].kind = T_NEWLINE;
  }
}

#define APP_HELP "Write it like: app.start(port: 3000, spa: true). It has: spa, port, host, name, about, siteUrl, logs, saveLogs, aiAgents, maxBodyMb, maxSeconds, maxConnections, connectionsPerVisitor, socketMessages, socketKb, dbConnections, apiDocs, install, cores, zone, trustedProxy, httpsCert, httpsKey, httpPort and http2. An app with windows has: name, version, icon and maker. A phone app has also: color, server, shortcut, takeShared, lock and update."

// app.version("1.2.0"), app.icon("logo.png"), app.maker("Sara"): the compiler puts these into the program, so they are fixed.
static void parse_app_text(const Token *name, const char **place, const char *example) {
  const char *help = text_format("Write it like: app.%s(\"%s\")", name->text, example);
  if (*place) fatal_at(name->loc, "Keep only one of them.", "`%s` was already chosen", name->text);
  const Token *t = next();
  if (t->kind != T_STRING || t->part_count != 1 || !t->parts[0].text) fatal_at(t->loc, help, "`app.%s` needs a fixed text", name->text);
  *place = t->parts[0].text;
  if (!program->app_window_loc.len) program->app_window_loc = name->loc;
  if (strcmp(name->text, "version")) return;
  int parts = 0;
  const char *c = *place;
  for (bool more = true; more && parts < 5; parts++) {
    int digits = 0;
    long value = 0;
    for (; isdigit((unsigned char)*c) && digits < 6; c++, digits++) value = value * 10 + (*c - '0');
    if (!digits || value > 65535) { parts = 9; break; }
    more = *c == '.';
    c += more;
  }
  if (*c || parts > 4) fatal_at(t->loc, help, "A version has 1 to 4 numbers with points between them");
}

// app.server("https://myshop.com"). Without https anyone on the way could read passwords, so that is only for the own network.
static void check_app_server(Loc loc) {
  const char *help = "Write it like: app.server(\"https://myshop.com\")", *all = program->app_server;
  bool safe = !strncmp(all, "https://", 8), other = !strncmp(all, "http://", 7);
  const char *host = all + (safe ? 8 : 7), *end = host;
  if (!safe && !other) fatal_at(loc, help, "\"%s\" is not the address of a server", all);
  while (isalnum((unsigned char)*end) || (*end && strchr(".-", *end))) end++;
  const char *rest = end;
  if (*rest == ':') for (rest++; isdigit((unsigned char)*rest); rest++) {}
  if (end == host || end[-1] == '.' || (*end == ':' && (rest == end + 1 || rest > end + 6)) || (*rest && strcmp(rest, "/"))) fatal_at(loc, help, "\"%s\" is not the address of a server", all);
  int a = -1, b = -1, c = -1, d = -1, used = 0;
  bool numbers = sscanf(host, "%3d.%3d.%3d.%3d%n", &a, &b, &c, &d, &used) == 4 && host + used == end;
  bool own = (end - host == 9 && !strncmp(host, "localhost", 9)) || (numbers && (a == 127 || a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31)));
  if (!safe && !own) fatal_at(loc, "Write https:// before it. http:// is only for trying, with an address of your own network, like: app.server(\"http://192.168.1.5:8080\")", "The app and its server need a safe connection");
  program->app_server = text_copy(all, (size_t)(rest - all));
}

// app.id("com.myshop.app"): two or more words with points between them. Android wants exactly this.
static void check_app_id(Loc loc) {
  const char *c = program->app_id;
  int words = 0;
  for (bool more = true; more; words++) {
    if (!isalpha((unsigned char)*c)) { words = -100; break; }
    while (isalnum((unsigned char)*c) || *c == '_') c++;
    more = *c == '.';
    c += more;
  }
  if (*c || words < 2 || strlen(program->app_id) > 150) fatal_at(loc, "Use letters, numbers and points. Best is the name of your website turned around, like: app.id(\"com.myshop.app\")", "\"%s\" cannot be the id of an app", program->app_id);
  if (!strncmp(program->app_id, "com.example", 11)) fatal_at(loc, "Write your own name, like: app.id(\"com.myshop.app\")", "The Play Store takes no id that starts with com.example");
}

// app.memory(needs: "3 gb", most: "4 gb"), or app.memory() to use what the last run needed
static uint64_t parse_memory_size(const char *what) {
  const char *help = text_format("Write it like: app.memory(%s: \"3 gb\")", what);
  const Token *t = next();
  if (t->kind != T_STRING || t->part_count != 1 || !t->parts[0].text) fatal_at(t->loc, help, "`%s` needs a size as a fixed text", what);
  char unit[4] = "";
  int whole = 0, tenth = 0, used = 0;
  const char *text = t->parts[0].text;
  if (sscanf(text, "%6d.%1d %2[a-zA-Z]%n", &whole, &tenth, unit, &used) != 3) used = tenth = 0, sscanf(text, "%6d %2[a-zA-Z]%n", &whole, unit, &used);
  bool gb = !strcmp(unit, "gb") || !strcmp(unit, "GB"), mb = !strcmp(unit, "mb") || !strcmp(unit, "MB");
  if (!used || text[used] || (!gb && !mb) || whole < 0) fatal_at(t->loc, help, "\"%s\" is not a size of memory", text);
  uint64_t bytes = ((uint64_t)whole * 10 + (uint64_t)tenth) * (gb ? 1 << 30 : 1 << 20) / 10;
  if (bytes < 32 << 20) fatal_at(t->loc, "The smallest is \"32 mb\".", "\"%s\" is too little for a program", text);
  if (bytes > 1ull << 44) fatal_at(t->loc, help, "\"%s\" is more than a computer has", text);
  return bytes;
}

static void parse_app_memory(const Token *name) {
  if (program->app_memory) fatal_at(name->loc, "Keep only one of them.", "`memory` was already chosen");
  program->app_memory = true, program->app_memory_loc = name->loc;
  for (skip_newlines(); !is(')'); skip_newlines()) {
    const Token *one = next();
    bool needs = is_word(one, "needs");
    if ((!needs && !is_word(one, "most")) || !take(':')) fatal_at(one->loc, "Write it like: app.memory(needs: \"3 gb\", most: \"4 gb\")", "`app.memory` has only `needs` and `most`");
    uint64_t *place = needs ? &program->memory_needs : &program->memory_most;
    if (*place) fatal_at(one->loc, "Keep only one of them.", "`%s` is written two times", one->text);
    *place = parse_memory_size(one->text);
    skip_newlines();
    if (!take(',')) break;
  }
  if (program->memory_needs && program->memory_most && program->memory_needs > program->memory_most)
    fatal_at(name->loc, "Make `most` larger than `needs`.", "This program needs more memory than it may use");
}

// One setting: the value after `app.port(` or `app.start(port:`. The name is that of the setting in .env.
static void parse_app_setting(const Token *name) {
  static const struct { const char *name, *setting; char type; } all[] = {
    {"port", "PORT", 'i'}, {"host", "HOST", 's'}, {"name", "APP_NAME", 's'}, {"about", "APP_ABOUT", 's'}, {"siteUrl", "SITE_URL", 's'},
    {"logs", "LOG_REQUESTS", 'b'}, {"saveLogs", "SAVE_LOGS", 'b'}, {"aiAgents", "AI_AGENTS", 'b'}, {"maxBodyMb", "MAX_BODY_MB", 'i'}, {"maxSeconds", "MAX_SECONDS", 'i'}, {"trustedProxy", "TRUSTED_PROXY", 's'},
    {"httpsCert", "HTTPS_CERT", 's'}, {"httpsKey", "HTTPS_KEY", 's'}, {"httpPort", "HTTP_PORT", 'i'}, {"http2", "HTTP2", 'b'}, {"cores", "CORES", 'i'}, {"maxConnections", "MAX_CONNECTIONS", 'i'}, {"dbConnections", "DB_CONNECTIONS", 'i'}, {"connectionsPerVisitor", "CONNECTIONS_PER_VISITOR", 'i'}, {"socketMessages", "SOCKET_MESSAGES", 'i'}, {"socketKb", "SOCKET_KB", 'i'}, {"apiDocs", "API_DOCS", 's'},
  };
  if (!strcmp(name->text, "spa") || !strcmp(name->text, "singlePage")) { // the compiler must know this one
    bool on = !is_word(peek(), "false");
    if (is_word(peek(), "true") || !on) next();
    else if (!is(')')) fatal_at(name->loc, "Write it like: app.spa()", "`%s` can only be true or false", name->text);
    program->single_page = on, program->single_page_loc = name->loc;
    return;
  }
  if (!strcmp(name->text, "ownJavaScript")) {
    if (!is_word(peek(), "false") && !is_word(peek(), "true")) fatal_at(name->loc, "Write: ownJavaScript: false", "`ownJavaScript` can only be true or false");
    program->no_js = is_word(next(), "false");
    return;
  }
  if (!strcmp(name->text, "companyDatabases")) {
    if (!is(')')) fatal_at(name->loc, "Write it like: app.companyDatabases()", "`companyDatabases` takes no value");
    program->company_bases = true, program->company_bases_loc = name->loc;
    return;
  }
  if (!strcmp(name->text, "companyAddress")) {
    const Loc window = program->app_window_loc;
    parse_app_text(name, &program->company_address, "myapp.com");
    program->app_window_loc = window, program->company_address_loc = name->loc;
    const char *a = program->company_address;
    if (!*a || strspn(a, "abcdefghijklmnopqrstuvwxyz0123456789.-") != strlen(a) || *a == '.' || a[strlen(a) - 1] == '.') fatal_at(name->loc, "Write only the name, in small letters: app.companyAddress(\"myapp.com\"). Then the company `ali` is at ali.myapp.com.", "\"%s\" is not the name of a website", a);
    return;
  }
  if (!strcmp(name->text, "traces")) {
    if (!is(')') && !is(',')) fatal_at(peek()->loc, "Write it like: app.traces(). The address of the service stands in .env, as OTEL_EXPORTER_OTLP_ENDPOINT", "`traces` takes no value");
    program->traces = true, program->traces_loc = name->loc;
    return;
  }
  if (!strcmp(name->text, "tokens")) {
    if (!is(T_NAME)) fatal_at(peek()->loc, "Write the name of your function: app.tokens(ownerOf)", "`app.tokens` needs a function");
    if (program->token_owner) fatal_at(name->loc, "Keep only one of them.", "`tokens` was already chosen");
    program->token_owner_loc = peek()->loc, program->token_owner = next()->text;
    return;
  }
  if (!strcmp(name->text, "version")) return parse_app_text(name, &program->app_version, "1.0.0");
  if (!strcmp(name->text, "maker")) return parse_app_text(name, &program->app_maker, "Sara Khan");
  if (!strcmp(name->text, "id")) {
    const Loc at = peek()->loc;
    parse_app_text(name, &program->app_id, "com.myshop.app");
    check_app_id(at);
    return;
  }
  if (!strcmp(name->text, "zone")) { // app.zone("+05:00")
    const Loc window = program->app_window_loc, at = peek()->loc;
    parse_app_text(name, &program->app_zone, "+05:00");
    program->app_window_loc = window; // every kind of program can have it
    const char *z = program->app_zone;
    bool number = strlen(z) == 6 && strchr("+-", *z) && isdigit((unsigned char)z[1]) && isdigit((unsigned char)z[2]) && z[3] == ':' && z[4] >= '0' && z[4] <= '5' && isdigit((unsigned char)z[5]) && atoi(z + 1) * 60 + atoi(z + 4) <= 840;
    if (!number && strcmp(z, "local") && strcmp(z, "utc")) fatal_at(at, "Write the difference to UTC, like: app.zone(\"+05:00\") for Pakistan. Also \"local\" (the clock of the computer or phone) and \"utc\".", "\"%s\" is not a time zone", z);
    return;
  }
  if (!strcmp(name->text, "memory")) fatal_at(name->loc, "Write it on its own line: app.memory(needs: \"3 gb\", most: \"4 gb\")", "`memory` cannot be in `app.start`");
  if (!strcmp(name->text, "server")) {
    const Loc window = program->app_window_loc;
    program->app_server_loc = peek()->loc;
    parse_app_text(name, &program->app_server, "https://myshop.com");
    program->app_window_loc = window; // the file has also a website
    return check_app_server(program->app_server_loc);
  }
  if (!strcmp(name->text, "takeShared") || !strcmp(name->text, "shortcut")) {
    bool takes = *name->text == 't';
    const char *help = takes ? "Write it like: app.takeShared(Save()), with: screen Save(shared: string = \"\") { }" : "Write it like: app.shortcut(\"New note\", open: Write())";
    if (!program->phone_only_loc.len) program->phone_only_loc = name->loc;
    if (takes) {
      if (program->takes_shared) fatal_at(name->loc, "Keep only one of them.", "`takeShared` is written twice");
      if (!is(T_NAME)) fatal_at(name->loc, help, "`takeShared` needs one of your screens");
      program->takes_shared = parse_value();
      return;
    }
    if (program->shortcut_count == 4) fatal_at(name->loc, "Keep the most important ones.", "An app can have at most 4 shortcuts");
    if (!is(T_STRING) || peek()->part_count != 1 || !*peek()->parts[0].text) fatal_at(name->loc, help, "`shortcut` needs its words");
    program->shortcuts[program->shortcut_count].name = next()->parts[0].text;
    if (!take(',') || !is_word(next(), "open") || !take(':')) fatal_at(name->loc, help, "`shortcut` needs the screen that it opens");
    program->shortcuts[program->shortcut_count++].screen = parse_value();
    return;
  }
  if (!strcmp(name->text, "update")) { // app.update("https://myshop.com/app.json")
    if (!program->phone_only_loc.len) program->phone_only_loc = name->loc;
    program->app_update_loc = peek()->loc;
    parse_app_text(name, &program->app_update, "https://myshop.com/app.json");
    const char *place = program->app_update;
    if (strncmp(place, "https://", 8) && strncmp(place, "http://127.0.0.1:", 17)) fatal_at(program->app_update_loc, "Write it like: app.update(\"https://myshop.com/app.json\")", "The address must start with https://, so that nobody can change the answer");
    uses_update = uses_task = true;
    return;
  }
  if (!strcmp(name->text, "login")) { // app.login(SignIn(signIn))
    if (program->login_screen) fatal_at(name->loc, "Keep only one of them.", "`login` is written twice");
    if (!program->phone_only_loc.len) program->phone_only_loc = name->loc;
    if (!is(T_NAME)) fatal_at(name->loc, "Write it like: app.login(SignIn(signIn))", "`app.login` needs one of your screens");
    program->login_screen = parse_value();
    return;
  }
  if (!strcmp(name->text, "lock")) { // app.lock() or app.lock(after: "5 minutes")
    int number = 0, used = 0;
    char unit[12] = "";
    if (program->lock_after) fatal_at(name->loc, "Keep only one of them.", "`lock` is written twice");
    if (!program->phone_only_loc.len) program->phone_only_loc = name->loc;
    program->lock_after = 1;
    if (is(')')) return;
    const Token *t = is_word(next(), "after") && take(':') && is(T_STRING) && peek()->part_count == 1 ? next() : NULL;
    if (t && sscanf(t->parts[0].text, "%4d %11[a-z]%n", &number, unit, &used) == 2 && !t->parts[0].text[used] && number > 0) {
      int each = !strcmp(unit, "seconds") ? 1 : !strcmp(unit, "minute") || !strcmp(unit, "minutes") ? 60 : !strcmp(unit, "hour") || !strcmp(unit, "hours") ? 3600 : 0;
      if (each) { program->lock_after = number * each + 1; return; }
    }
    fatal_at(name->loc, "Write it like: app.lock(after: \"5 minutes\"), or app.lock() for each time.", "`lock` needs a time");
  }
  if (!strcmp(name->text, "color")) return program->app_color_loc = peek()->loc, parse_app_text(name, &program->app_color, "#0a5c4c");
  if (!strcmp(name->text, "icon")) return program->app_icon_loc = peek()->loc, parse_app_text(name, &program->app_icon, "logo.png");
  if (!strcmp(name->text, "install")) { // app.install("icon.png"), or app.install(icon: "icon.png")
    if (is_word(peek(), "icon") && peek_after()->kind == ':') next(), next();
    program->app_install_loc = peek()->loc;
    if (!is(T_STRING) || peek()->part_count != 1) fatal_at(peek()->loc, "Write it like: app.start(name: \"My shop\", install: \"icon.png\")", "`install` needs the name of a picture in the folder public");
    program->app_install = next()->parts[0].text;
    return;
  }
  if (!strcmp(name->text, "name") && is(T_STRING) && peek()->part_count == 1) program->app_title = peek()->parts[0].text; // for windows
  size_t at = 0, count = sizeof all / sizeof *all;
  while (at < count && strcmp(all[at].name, name->text)) at++;
  if (at == count) fatal_at(name->loc, APP_HELP, "`app` has nothing called `%s`", name->text);
  const char *example = all[at].type == 'b' ? "true" : all[at].type == 's' ? "\"...\"" : !strcmp(name->text, "port") ? "3000" : !strcmp(name->text, "cores") ? "4" : "80";
  bool all_cores = all[at].type == 'i' && !strcmp(name->text, "cores") && is(')'); // app.cores()
  if (!all_cores && (is(')') || is(','))) fatal_at(name->loc, text_format("Write it like: app.%s(%s)", name->text, example), "`%s` needs a value", name->text);
  for (int i = 0; i < program->app_count; i++)
    if (!strcmp(program->app[i].name, all[at].setting)) fatal_at(name->loc, "Keep only one of them.", "`%s` was already chosen", name->text);
  Type *type = all[at].type == 'b' ? &type_bool : all[at].type == 'i' && is(T_INT) ? &type_int : optional_of(&type_string); // env("PORT") is text
  program->app[program->app_count].loc = name->loc;
  program->app[program->app_count].name = all[at].setting;
  program->app[program->app_count++].value = all_cores ? default_text(name, "all") : parse_default(name, type);
}

// app.port(3000), app.spa(), or many at once: app.start(port: 3000, spa: true)
static void parse_app(void) {
  next(), next();
  Token *name = next();
  Loc open = next()->loc;
  program->has_app = true;
  skip_newlines();
  if (!strcmp(name->text, "memory")) parse_app_memory(name), skip_newlines();
  else if (strcmp(name->text, "start")) parse_app_setting(name), skip_newlines();
  else for (; !is(')'); skip_newlines()) {
    Token *one = peek();
    if (!is(T_NAME) || peek_after()->kind != ':') fatal_at(one->loc, APP_HELP, "Write each setting of `app.start` with its name, like: app.start(port: 3000, spa: true)");
    next(), next();
    skip_newlines();
    parse_app_setting(one);
    skip_newlines();
    if (!take(',')) break;
  }
  expect_close(')', "`)`", open);
}

// translate "ur" { "Welcome" => "..." }
static void parse_translate(void) {
  static const char *const help = "Write it like: translate \"ur\" { \"Welcome\" => \"...\" }";
  Token *t = next(), *code = next();
  Language l = {.loc = code->loc};
  if (code->part_count != 1 || !code->parts[0].text) fatal_at(code->loc, help, "The code of a language cannot have values in it");
  l.code = code->parts[0].text;
  if (!is('{')) fatal_at(peek()->loc, help, "Expected `{`, but found %s", describe(peek()));
  next();
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Translation line = {0};
    if (is(T_EOF)) fatal_at(t->loc, "Add } where this part ends.", "This `{` has no matching `}`");
    if (!is(T_STRING)) fatal_at(peek()->loc, help, "Expected a text, but found %s", describe(peek()));
    line.from = parse_string(next(), N_STRING);
    if (!take(T_ARROW)) fatal_at(peek()->loc, help, "Expected `=>`, but found %s", describe(peek()));
    skip_newlines();
    if (!is(T_STRING)) fatal_at(peek()->loc, help, "Expected the translated text, but found %s", describe(peek()));
    line.to = parse_string(next(), N_STRING);
    LIST_ADD(l.texts, l.text_count, l.text_cap, line);
    if (!take(',') && !is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put each text on its own line.", "Unexpected %s", describe(peek()));
  }
  next();
  uses_web = true;
  LIST_ADD(program->languages, program->language_count, program->language_cap, l);
}

static void parse_offline(void) {
  next();
  Token *path = next();
  if (path->part_count != 1 || !path->parts[0].text) fatal_at(path->loc, "Write it like: offline \"/notes\"", "The address of an offline page cannot have values in it");
  LIST_ADD(program->offline, program->offline_count, program->offline_cap, ((Offline){path->parts[0].text, path->loc}));
}

// test "name" { }, or change "name" { }
static Fn *parse_test(bool is_test) {
  Token *t = (next(), next());
  if (t->part_count != 1 || !t->parts[0].text) fatal_at(t->loc, "Use plain text for the name.", "%s name cannot have values in it", is_test ? "A test" : "This");
  Fn *fn = mem(sizeof *fn);
  fn->name = t->parts[0].text;
  fn->loc = t->loc;
  fn->result = &type_nothing;
  fn->is_test = is_test;
  fn->is_change = !is_test;
  Node **random = NULL;
  int count = 0, cap = 0;
  if (is_test && is('(')) { // test "..." (orders: random [Order]) { }
    static const char *const help = "Write it like: test \"the total is never negative\" (orders: random [Order]) { }";
    next();
    for (skip_newlines(); !is(')'); skip_newlines()) {
      Token *name = expect_name("a name");
      expect_token(':', "`:` and a type", help);
      Node *line = node(N_LET, name->loc), *value = node(N_MORE, name->loc);
      if (!take_word("random")) fatal_at(peek()->loc, help, "The value of `%s` must be `random`, because nobody calls a test", name->text);
      line->name = value->name = name->text;
      line->a = value;
      value->op = MORE_RANDOM;
      line->declared = value->declared = parse_type();
      LIST_ADD(random, count, cap, line);
      skip_newlines();
      if (!take(',')) break;
    }
    if (!count) fatal_at(peek()->loc, help, "There is nothing between `(` and `)`");
    if (count > 20) fatal_at(random[20]->loc, "Put them in a class.", "A test can have at most 20 random values");
    expect_token(')', "`,` or `)`", help);
    fn->is_random = true;
  }
  fn->body = parse_block();
  if (count) {
    Node **all = mem(sizeof *all * (size_t)(count + fn->body->item_count));
    memcpy(all, random, sizeof *all * (size_t)count);
    if (fn->body->item_count) memcpy(all + count, fn->body->items, sizeof *all * (size_t)fn->body->item_count);
    fn->body->items = all;
    fn->body->item_count += count;
  }
  return fn;
}

#include "samples_parse.h"

// ---------- Files ----------

#define IMPORT_HELP "Write it like: import { total } from \"./shop.an\""

// The name of a file, seen from the folder of the main file. A program only uses files from
// that folder and the folders in it, so opening a program never reads other files of the computer.
static const char *own_path(const Token *t, const char *path, const char *help); // it starts with ./ or ../

static const char *import_name(const Token *t) {
  static const char *const help = "Write a path that starts with ./ or ../, like: \"./shop\" or \"./parts/shop" LANG_EXT "\". The ending " LANG_EXT " may be left out";
  const char *path = t->part_count == 1 ? t->parts[0].text : NULL;
  if (!path) fatal_at(t->loc, help, "The path of a file must be plain text");
  size_t len = strlen(path), ext = strlen(LANG_EXT);
  if (!strncmp(path, "asaan/", 6)) return text_format(OWN_FOLDER "%s" LANG_EXT, path + 6);
  if (package_name_ok(path, len)) return package_main(path, file, t->loc);
  if (strncmp(path, "./", 2) && strncmp(path, "../", 3)) fatal_at(t->loc, help, "The path of a file must start with `./` or `../`");
  if (!strchr(strrchr(path, '/'), '.')) path = text_format("%s" LANG_EXT, path); // "./shop" is "./shop.an"
  else if (len <= ext + 2 || strcmp(path + len - ext, LANG_EXT)) fatal_at(t->loc, help, "The path of a file must end with `" LANG_EXT "`, or have no ending");
  return own_path(t, path, help);
}

static const char *own_path(const Token *t, const char *path, const char *help) {
  static const char *const devices[] = {"con", "prn", "aux", "nul", "com", "lpt"};
  size_t len = strlen(path);
  if (len > 1000) fatal_at(t->loc, NULL, "This path is too long");
  for (const char *c = path; *c; c++)
    if ((unsigned char)*c < 32 || *c == 127 || strchr("\\:*?\"<>|", *c)) fatal_at(t->loc, help, "`%s` cannot be used in a path", *c < 32 || *c == 127 ? "A control letter" : text_copy(c, 1));
  const char *own = files[file].name, *slash = strrchr(own, '/');
  size_t used = slash ? (size_t)(slash + 1 - own) : 0, top = package_top(file);
  char *name = mem(used + len + 1);
  memcpy(name, own, used);
  for (const char *part = path[1] == '.' ? path : path + 2;; part++) {
    size_t n = strcspn(part, "/"), base = strcspn(part, "./"), k = 0;
    for (size_t i = 0; i < sizeof devices / sizeof *devices; i++) {
      for (k = 0; k < 3 && k < base && (part[k] | 32) == devices[i][k]; k++) {}
      if (k == 3 && (i < 4 ? base == 3 : base == 4 || (base == 5 && (unsigned char)part[3] >= 0x80))) fatal_at(t->loc, "Choose another name.", "Windows does not allow a file with this name");
    }
    if (n == 2 && !memcmp(part, "../", 3)) {
      if (top && used <= top) fatal_at(t->loc, "A package can only use its own files, and other packages by their name.", "This path leaves the folder of the package");
      if (!used) fatal_at(t->loc, "A program can only use files in the folder of its main file, and in the folders inside it.", "This path leaves the folder of the main file");
      for (used--; used && name[used - 1] != '/'; used--) {}
      part += n;
      continue;
    }
    if (!n || part[0] == '.' || part[0] == ' ' || part[n - 1] == '.' || part[n - 1] == ' ') fatal_at(t->loc, help, "This path is not correct");
    memcpy(name + used, part, n);
    used += n;
    if (!part[n]) break;
    name[used++] = '/';
    part += n;
  }
  name[used] = 0;
  check_own_path(name, file, t->loc);
  return name;
}

static bool same_letters(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if (*a != *b && ((*a | 32) != (*b | 32) || (*a | 32) < 'a' || (*a | 32) > 'z')) return false;
  return *a == *b;
}

extern const char big_an[], net_an[], storage_an[], pictures_an[], screens_an[], editor_an[], editor_js[], qr_reader_an[], qr_reader_js[], redis_an[], login_an[], supabase_an[], firebase_an[], notify_an[], markdown_an[], video_an[], ai_an[], service_an[], talk_an[], system_an[], work_an[], agent_an[], halt_an[], knows_an[], far_an[], mcp_an[], near_an[], logs_an[]; // made by tools/embed.c

bool is_own_file(int n) { return n > 0 && !strncmp(files[n].name, OWN_FOLDER, strlen(OWN_FOLDER)); }

// The JavaScript of these files, for `use browser library`
static const char *own_script(const char *name) { return !strcmp(name, "editor.js") ? editor_js : !strcmp(name, "qr_reader.js") ? qr_reader_js : NULL; }

static const char *own_file(const char *name) {
  static const struct { const char *name, *text; } all[] = {{"big", big_an}, {"net", net_an}, {"storage", storage_an}, {"pictures", pictures_an}, {"screens", screens_an}, {"editor", editor_an}, {"qr", qr_reader_an}, {"redis", redis_an}, {"login", login_an}, {"supabase", supabase_an}, {"firebase", firebase_an}, {"notify", notify_an}, {"markdown", markdown_an}, {"video", video_an}, {"ai", ai_an}, {"service", service_an}, {"talk", talk_an}, {"system", system_an}, {"work", work_an}, {"agent", agent_an}, {"halt", halt_an}, {"knows", knows_an}, {"far", far_an}, {"mcp", mcp_an}, {"near", near_an}, {"logs", logs_an}};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!strcmp(name, text_format("%s%s", all[i].name, LANG_EXT))) return all[i].text;
  return NULL;
}

// The number of the file. It is read when it is new.
static int find_file(const char *name, Loc loc) {
  if (same_letters(files[0].name, name)) return 0; // its name can be typed in another way in the terminal
  for (int i = 1; i < file_count; i++)
    if (!strcmp(files[i].name, name)) return i;
  if (!strncmp(name, OWN_FOLDER, strlen(OWN_FOLDER))) {
    const char *own = own_file(name + strlen(OWN_FOLDER));
    if (!own) fatal_at(loc, "The language itself has: asaan/big, asaan/net, asaan/storage, asaan/pictures, asaan/screens, asaan/editor, asaan/qr, asaan/redis, asaan/login, asaan/supabase, asaan/firebase and asaan/notify.", "There is no `%.*s`", (int)(strlen(name) - strlen(LANG_EXT) - 2), text_format("asaan/%s", name + strlen(OWN_FOLDER)));
    return add_file(name, name, own, (int)strlen(own));
  }
  int len = 0;
  file_tip = NULL;
  const char *problem = "Files cannot be imported here", *text = read_import ? read_import(name, &len, &problem) : NULL;
  if (!text) fatal_at(loc, file_tip ? file_tip : "Check the name and the folder. The path starts at the folder of this file.", "`%s`: %s", name, problem);
  if (file_count >= 1000 || len > 100000000 - source.len) fatal_at(loc, NULL, "This program has too much code");
  return add_file(text_format("%.*s%s", (int)(strlen(source.path) - strlen(files[0].name)), source.path, name), name, text, len);
}

// import { total, Product } from "./shop.an"
#define PASS_HELP "Write it like: export { Star } from \"./parts/star.an\". For a part of this file, write `export` before it, as in: export fn total()"

// import "./about.an": a file that has only pages, apis or tests
// export { Star } from "./parts/star.an": an import that others can import from this file too
static void parse_import(void) {
  bool passes = is_word(next(), "export");
  const char *help = passes ? PASS_HELP : IMPORT_HELP;
  if (is(T_STRING)) {
    Token *path = next();
    const char *name = import_name(path);
    if (!strncmp(name, OWN_FOLDER, strlen(OWN_FOLDER)) || package_name_ok(path->parts[0].text, strlen(path->parts[0].text))) fatal_at(path->loc, text_format("Write it like: import { name } from \"%s\"", path->parts[0].text), "Write what you use from `%s`", path->parts[0].text);
    if (find_file(name, path->loc) == file) fatal_at(path->loc, "Remove it. Everything in this file can already be used here.", "A file cannot import from itself");
    return;
  }
  if (!is('{')) fatal_at(peek()->loc, help, "Expected `{`, but found %s", describe(peek()));
  next();
  int first = program->import_count;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *own = expect_name("a name to import"), *t = own;
    if (take_word("as")) t = expect_name("a new name");
    for (int i = first; i < program->import_count; i++)
      if (!strcmp(program->imports[i].name, t->text)) fatal_at(t->loc, NULL, "`%s` is written twice", t->text);
    LIST_ADD(program->imports, program->import_count, program->import_cap, ((Import){.name = t->text, .own = own->text, .loc = own->loc, .as_loc = t->loc, .file = file, .passes = passes}));
    skip_newlines();
    if (!take(',') && !is('}')) fatal_at(peek()->loc, help, "Expected `,` or `}`, but found %s", describe(peek()));
  }
  if (program->import_count == first) fatal_at(peek()->loc, help, "There is no name to import");
  next();
  if (!take_word("from")) fatal_at(peek()->loc, help, "Expected `from`, but found %s", describe(peek()));
  Token *path = peek();
  if (path->kind != T_STRING) fatal_at(path->loc, help, "Expected the path of a file, but found %s", describe(path));
  next();
  int from = find_file(import_name(path), path->loc);
  if (from == file) fatal_at(path->loc, "Remove it. Everything in this file can already be used here.", "A file cannot import from itself");
  for (int i = first; i < program->import_count; i++) {
    const char *own = program->imports[i].own;
    int real = follow_export(from, &own);
    program->imports[i].door = from, program->imports[i].from = real, program->imports[i].own = own;
  }
}

// markdown.read(...) is a function of the class `Markdown` in runtime/markdown.an, which is imported by itself. A program can
// have its own `markdown` or `Markdown`. The same for `video`.
static void find_own_class(int k) {
  const char *word = own_classes[k].word, *class = own_classes[k].class;
  int len = (int)strlen(word);
  Loc loc = {0, len};
  own_classes[k].here = false;
  if (is_own_file(file) || makes_type(tokens, token_count, class)) return;
  for (int i = 0; i < token_count; i++) { // its own `markdown`? But video("/film.mp4") is the part of a page
    bool part = tokens[i + 1].kind == '(' && !(i && (is_word(&tokens[i - 1], "fn") || is_word(&tokens[i - 1], "view")));
    if (k == OWN_AI && is_word(&tokens[i], word) && (is_word(&tokens[i + 1], "models") || is_word(&tokens[i + 1], "app"))) continue;
    if (is_word(&tokens[i], word) && tokens[i + 1].kind != '.' && !part && (!i || tokens[i - 1].kind != '.')) return;
  }
  bool here = false;
  for (int i = files[file].start; i + len < files[file].end && !here; i++) { // also inside "{ }"
    const char *at = source.text + i;
    if ((*at != *word && *at != *class) || strncmp(at + 1, word + 1, (size_t)len - 1) || (i && (isalnum((unsigned char)at[-1]) || at[-1] == '_')) || isalnum((unsigned char)at[len]) || at[len] == '_') continue;
    here = *at == *class || at[len] == '.';
    loc.pos = i;
  }
  own_classes[k].here = here;
  for (int i = 0; i < program->import_count; i++) if (program->imports[i].file == file && !strcmp(program->imports[i].name, class)) return;
  if (!here) return;
  int from = find_file(text_format("%s%s%s", OWN_FOLDER, word, LANG_EXT), loc);
  static const char *const more[] = {"aiRead", "aiChoose"};
  LIST_ADD(program->imports, program->import_count, program->import_cap, ((Import){.name = class, .own = class, .loc = loc, .as_loc = loc, .file = file, .from = from}));
  for (int i = 0; k == OWN_AI && i < 2; i++) LIST_ADD(program->imports, program->import_count, program->import_cap, ((Import){.name = more[i], .own = more[i], .loc = loc, .as_loc = loc, .file = file, .from = from}));
}

#include "unsafe_parse.h"
#include "js_library.h"

// const taxRate: decimal = 0.17
static Constant *parse_constant(void) {
  next();
  Token *name = expect_name("a name");
  Constant *c = mem(sizeof *c);
  c->name = name->text;
  c->loc = name->loc;
  if (take(':')) c->type = parse_type();
  expect_token('=', "`=` and a value", "Write it like: const maxItems = 50");
  skip_newlines();
  operators = 0;
  c->value = parse_value();
  return c;
}

// First the route, and then its place: an action with `approve` and an `ai.config` with `knows` add another one while they are read
static void add_route(Route *r) { LIST_ADD(program->routes, program->route_count, program->route_cap, r); }
#include "talk_parse.h"
#include "work_parse.h"
#include "agent_parse.h"

static bool calls_main(const Fn *loose) {
  const Node *n = loose->body->items[0];
  return n->kind == N_EXPR && n->a->kind == N_CALL && !strcmp(n->a->name, "main");
}

// What says what the AI may do is kept as it is written, see an_ai_rules in runtime/ai.h
static bool is_ai_rule(void) {
  if (is_own_file(file)) return false;
  int at = now;
  if (is_word(&tokens[at], "export")) at++;
  const Token *t = &tokens[at];
  if ((is_word(t, "tool") || is_word(t, "action") || is_word(t, "task")) && t[1].kind == T_NAME && t[2].kind == T_STRING) return true;
  return is_word(t, "Ai") && t[1].kind == '.' && (is_word(t + 2, "config") || is_word(t + 2, "models") || is_word(t + 2, "agent") || is_word(t + 2, "team") || is_word(t + 2, "computer") || is_word(t + 2, "log"));
}
static void keep_ai_rule(int from, int to) {
  const char *text = source.text + from;
  for (int i = 0; i < to - from; i++) if (text[i] != '\r') buf_format(&program->ai_rules, "%c", text[i]);
  while (program->ai_rules.len && strchr(" \n\t", program->ai_rules.data[program->ai_rules.len - 1])) program->ai_rules.data[--program->ai_rules.len] = 0;
  buf_text(&program->ai_rules, "\n\n");
}

static void parse_file(void) {
  Program *p = program;
  static Fn *loose; // code outside functions becomes `main`
  static int loose_cap;
  if (!file) loose = NULL, loose_cap = 0, forget_parts();
  tokens = lex(files[file].start, files[file].end, false, &token_count);
  now = depth = height = operators = param_count = 0;
  simplify_page_words();
  for (int k = 0; k < OWN_CLASSES; k++) find_own_class(k);
  simplify_own_classes();
  simplify_chat();
  find_tasks();
  find_agents();
  in_js_library = in_screen = allow_params = in_server_fn = in_each = false;
  allow_signs = SIGNS_NONE;
  own_json = makes_type(tokens, token_count, "Json");
  own_picture = makes_type(tokens, token_count, "Picture");
  own_pdf = makes_type(tokens, token_count, "Pdf");
  group = NULL;
  bool only_imports = true;
  for (skip_newlines(); !is(T_EOF); skip_newlines()) {
    Token *t = peek();
    if (is_word(t, "import") || (is_word(t, "export") && peek_after()->kind == '{')) {
      if (!only_imports && is_word(t, "export")) fatal_at(t->loc, "Move this line to the top. For a part of this file, write `export` before it, as in: export fn total()", "`export { } from` must be at the top of the file, before all other code");
      if (!only_imports) fatal_at(t->loc, "Move this line to the top.", "`import` must be at the top of the file, before all other code");
      parse_import();
      add_top_part(t->loc.pos, peek()->loc.pos);
      if (!is(T_NEWLINE) && !is(T_EOF)) fatal_at(peek()->loc, "Put the next part on a new line.", "Unexpected %s", describe(peek()));
      continue;
    }
    if (is('}')) fatal_at(t->loc, "Remove it, or add the missing `{` before it.", "This `}` has no matching `{`");
    only_imports = false;
    const int begins = t->loc.pos;
    int rules = is_ai_rule() ? t->loc.pos : -1;
    if (starts_ai_call("computer")) parse_ai_computer(), t = peek();
    bool exported = is_word(t, "export");
    if (exported) {
      next();
      t = peek();
      bool can = (is_word(t, "style") && peek_after()->kind == T_NAME) || starts_database() || starts_event() || (is_word(t, "group") && peek_after()->kind == T_NAME && !is_word(peek_after(), "allow")) || is_word(t, "fn") || (is_word(t, "job") && peek_after()->kind == T_NAME) || starts_task() || is_word(t, "class") || is_word(t, "interface") || is_word(t, "enum") || (is_view_word(t) && peek_after()->kind == T_NAME) || (is_word(t, "server") && is_word(peek_after(), "fn")) || (is_word(t, "async") && is_word(peek_after(), "fn")) || ((is_word(t, "table") || is_word(t, "const") || is_word(t, "error") || is_word(t, "type")) && peek_after()->kind == T_NAME);
      if (!can) fatal_at(t->loc, t->kind == '*' ? "Write the names: export { Star, Badge } from \"./parts.an\"" : is_word(t, "group") ? "Give it a name, so that another file can import it: export group admin \"/admin\" allow role(\"admin\")" : is_word(t, "unsafe") ? "Remove `export`. Write your own function around each C function, and export that." : is_word(t, "page") || is_word(t, "api") ? "Remove `export`. Visitors can use it without that." : is_word(t, "theme") || is_word(t, "state") || is_word(t, "saved") ? "Remove `export`. All files of the program can use it." : "`export` can come before fn, async fn, server fn, view, window, screen, class, interface, enum, error, type, const and table.", "%s cannot be exported", describe(t));
    }
    int after = peek_after()->kind;
    if (in_package(file)) check_package_part(t);
    if (file && is_word(t, "test") && after == T_STRING && in_package(file)) { // the tests of a package are for its author
      int level = 0;
      do level += is('{') ? 1 : is('}') ? -1 : 0, next(); while (!is(T_EOF) && (level || !is(T_NEWLINE)));
      continue;
    }
    if (is_word(t, "unsafe") && (after == '{' || after == T_STRING || is_word(peek_after(), "library"))) parse_library();
    else if (is_word(t, "fn") || (is_word(t, "async") && is_word(peek_after(), "fn"))) {
      allow_params = true;
      Fn *fn = parse_fn(true);
      allow_params = false;
      param_count = 0;
      fn->is_exported = exported;
      if (fn->on) { LIST_ADD(p->own_fns, p->own_fn_count, p->own_fn_cap, fn); fn->own_number = p->own_fn_count; }
      if (fn->param_count) LIST_ADD(p->generic_fns, p->generic_fn_count, p->generic_fn_cap, fn); else LIST_ADD(p->fns, p->fn_count, p->fn_cap, fn);
    } else if (is_word(t, "class") || is_word(t, "interface") || (is_word(t, "error") && after == T_NAME)) {
      Class *c = parse_class();
      param_count = 0;
      c->is_exported = exported;
      if (c->param_count) LIST_ADD(p->generic_classes, p->generic_class_count, p->generic_class_cap, c); else LIST_ADD(p->classes, p->class_count, p->class_cap, c);
    } else if (is_word(t, "const") && after == T_NAME && !starts_database()) {
      Constant *c = parse_constant();
      c->is_exported = exported;
      LIST_ADD(p->constants, p->constant_count, p->constant_cap, c);
    }
    else if (starts_database()) {
      Constant *c = parse_database();
      c->is_exported = exported;
      LIST_ADD(p->constants, p->constant_count, p->constant_cap, c);
    }
    else if (is_word(t, "type") && after == T_NAME && tokens[now + 2].kind == '=') {
      Alias *alias = parse_alias();
      alias->is_exported = exported;
      LIST_ADD(p->aliases, p->alias_count, p->alias_cap, alias);
    }
    else if (is_word(t, "type") && after == T_NAME && tokens[now + 2].kind == '<') fatal_at(tokens[now + 2].loc, "Write a class with types in < >.", "Another name for a type cannot have types in < >");
    else if (is_word(t, "enum")) LIST_ADD(p->enums, p->enum_count, p->enum_cap, parse_enum());
    else if (is_word(t, "use") && is_word(peek_after(), "browser") && is_word(&tokens[now + 2], "library")) parse_js_library();
    else if (is_word(t, "test") && peek_after()->kind == T_STRING) LIST_ADD(p->tests, p->test_count, p->test_cap, parse_test(true));
    else if (is_word(t, "testData") && after == '{') {
      if (p->test_data) fatal_at(t->loc, "Put all lines with `add` in one.", "A program can have only one `testData`");
      if (file) fatal_at(t->loc, "Move it to the main file.", "`testData` can only be in the file that is started");
      LIST_ADD(p->fns, p->fn_count, p->fn_cap, p->test_data = parse_samples());
    }
    else if (starts_task()) parse_task(exported);
    else if (is_word(t, "job") && after == T_NAME) LIST_ADD(p->fns, p->fn_count, p->fn_cap, parse_job());
    else if (is_word(t, "every") && (after == T_INT || after == T_STRING)) {
      Fn *fn = parse_every();
      if (fn->on_phone) LIST_ADD(p->phone_jobs, p->phone_job_count, p->phone_job_cap, fn); else LIST_ADD(p->timed, p->timed_count, p->timed_cap, fn);
    }
    else if (is_word(t, "change") && after == T_STRING) {
      LIST_ADD(p->changes, p->change_count, p->change_cap, parse_test(false));
      p->uses_db = uses_web = true;
    }
    else if (is_word(t, "table") && after == T_NAME) LIST_ADD(p->tables, p->table_count, p->table_cap, parse_table());
    else if (is_word(t, "style") && after == T_NAME) LIST_ADD(p->styles, p->style_count, p->style_cap, parse_style());
    else if (is_word(t, "theme") && after == '{') parse_theme();
    else if (after == T_NAME && (is_word(t, "state") || ((is_word(t, "saved") || is_word(t, "page")) && is_word(peek_after(), "state") && tokens[now + 2].kind == T_NAME))) {
      int kind = is_word(t, "saved") ? SHARED_SAVED : is_word(t, "page") ? SHARED_PAGE : SHARED_ALL;
      if (kind != SHARED_ALL) next();
      Node *n = parse_let();
      n->shared = (char)kind;
      LIST_ADD(p->shared, p->shared_count, p->shared_cap, n);
    }
    else if (is_word(t, "translate") && after == T_STRING) parse_translate();
    else if (is_word(t, "db") && after == '.' && is_word(&tokens[now + 2], "connect") && tokens[now + 3].kind == '(') parse_connect();
    else if (is_word(t, "offline") && after == T_STRING) parse_offline();
    else if (is_word(t, "app") && after == '.' && tokens[now + 2].kind == T_NAME && tokens[now + 3].kind == '(' && !has_own_app()) parse_app();
    else if ((is_word(t, "sitemap") && after == '{') || (is_word(t, "layout") && after == '(' && tokens[now + 2].kind == T_NAME && tokens[now + 3].kind == ':'))
      LIST_ADD(p->routes, p->route_count, p->route_cap, parse_special());
    else if (is_static_page() || (is_word(t, "page") && (after == T_STRING || after == T_INT || after == T_NAME)) || (is_word(t, "api") && (after == T_NAME || after == T_STRING)))
      LIST_ADD(p->routes, p->route_count, p->route_cap, parse_route());
    else if (is_word(t, "tool") && after == T_NAME && tokens[now + 2].kind == T_STRING) add_route(parse_tool());
    else if (is_word(t, "action") && after == T_NAME && tokens[now + 2].kind == T_STRING) add_route(parse_tool());
    else if (check_ai_words(), starts_ai_call("models")) parse_ai_models();
    else if (starts_ai_call("agent")) parse_agent(false);
    else if (starts_ai_call("team")) parse_agent(true);
    else if (starts_ai_call("log")) parse_ai_log();
    else if (starts_ai_call("config")) add_route(parse_ai_app());
    else if (is_word(t, "webhook") && after == T_STRING) LIST_ADD(p->routes, p->route_count, p->route_cap, parse_webhook());
    else if (is_word(t, "socket") && after == T_STRING) LIST_ADD(p->routes, p->route_count, p->route_cap, parse_socket());
    else if (starts_group()) parse_group(exported);
    else if (starts_step()) parse_step();
    else if (starts_event()) {
      Event *e = parse_event();
      e->fn->is_exported = exported;
      LIST_ADD(p->events, p->event_count, p->event_cap, e);
      LIST_ADD(p->fns, p->fn_count, p->fn_cap, e->fn);
    } else if (starts_on()) LIST_ADD(p->fns, p->fn_count, p->fn_cap, parse_on());
    else if ((is_word(t, "server") || is_word(t, "offline")) && is_word(peek_after(), "fn")) {
      LIST_ADD(p->routes, p->route_count, p->route_cap, parse_server_fn());
      LIST_ADD(p->fns, p->fn_count, p->fn_cap, p->routes[p->route_count - 1]->fn);
      ask_routes(p->routes[p->route_count - 1]);
    } else if (is_view_word(t) && after == T_NAME) LIST_ADD(p->views, p->view_count, p->view_cap, parse_view());
    else {
      if (t->kind == T_KEYWORD || after == T_NAME || after == T_KEYWORD || after == T_STRING) check_stage(t);
      if (file) fatal_at(t->loc, "Put it inside a function, and call that from the main file.", "Only the file that is started can have code outside functions");
      if (!loose) {
        loose = mem(sizeof *loose);
        *loose = (Fn){.name = "main", .loc = t->loc, .result = &type_nothing, .body = node(N_BLOCK, t->loc), .is_loose = true};
      }
      operators = 0;
      add_line(loose->body, &loose_cap, parse_statement());
    }
    add_top_part(begins, peek()->loc.pos);
    if (rules >= 0) keep_ai_rule(rules, peek()->loc.pos);
    if (exported) {
      if (is_word(t, "enum")) p->enums[p->enum_count - 1]->is_exported = true;
      else if (is_word(t, "table")) p->tables[p->table_count - 1]->is_exported = true;
      else if (is_word(t, "style")) p->styles[p->style_count - 1]->is_exported = true;
      else if (is_view_word(t)) p->views[p->view_count - 1]->is_exported = true;
      else if (is_word(t, "server") || is_word(t, "offline") || is_word(t, "job")) p->fns[p->fn_count - 1]->is_exported = true;
    }
    if (!is(T_NEWLINE) && !is(T_EOF)) {
      const char *help = help_for_word(peek());
      fatal_at(peek()->loc, help ? help : "Put the next part on a new line.", "Unexpected %s", describe(peek()));
    }
  }
  if (!file && loose) {
    for (int i = 0; i < p->fn_count; i++)
      if (!strcmp(p->fns[i]->name, "main"))
        fatal_at(loose->loc, calls_main(loose) ? "Remove this line. `main` starts by itself." : "Move this code into `main`, or remove `fn main()`.", "This code is outside `main`, so it would never run");
    LIST_ADD(p->fns, p->fn_count, p->fn_cap, loose);
  }
}

// ---------- State that all pages and views can use ----------

static bool uses_name(const Node *n, const char *name) {
  if (!n) return false;
  if (n->kind == N_NAME && !strcmp(n->name, name)) return true;
  if (uses_name(n->a, name) || uses_name(n->b, name) || uses_name(n->c, name) || uses_name(n->by, name)) return true;
  for (int i = 0; i < n->item_count; i++) if (uses_name(n->items[i], name)) return true;
  for (int i = 0; i < n->arg_count; i++) if (uses_name(n->args[i].value, name)) return true;
  for (int i = 0; i < n->arm_count; i++) {
    const Arm *arm = &n->arms[i];
    if (uses_name(arm->test, name) || uses_name(arm->guard, name) || uses_name(arm->body, name)) return true;
    for (int k = 0; k < arm->value_count; k++) if (uses_name(arm->values[k], name)) return true;
  }
  return n->fn && uses_name(n->fn->body, name);
}

// A page or view gets its own line `state cart = ...` for each one that it uses. In the browser they are all the same value.
static void add_shared(Fn *fn) {
  if (!fn->body) return;
  Node **items = NULL;
  int count = 0, cap = 0;
  for (int i = 0; i < program->shared_count; i++)
    if (uses_name(fn->body, program->shared[i]->name)) LIST_ADD(items, count, cap, copy_node(program->shared[i], NULL));
  if (!count) return;
  for (int i = 0; i < fn->body->item_count; i++) LIST_ADD(items, count, cap, fn->body->items[i]);
  fn->body->items = items;
  fn->body->item_count = count;
}

#include "sides.h"
#include "records_parse.h"

Program *parse(void) {
  Program *p = program = mem(sizeof *p);
  types_start();
  forget_aliases();
  imported_from = NULL;
  in_guard = allow_rest = false;
  pending = NULL; // the memory of the last program is gone
  pending_count = pending_cap = taken_count = made_count = 0;
  // An import adds a file to the end, so this also reads the files that other files need.
  ai_start(), talk_parse_start(), agent_parse_start();
  for (file = 0; file < file_count; file++) parse_file();
  records_finish();
  for (; file < file_count; file++) parse_file();
  ai_finish(), talk_finish(), agent_finish();
  join_events();
  choose_side();
  for (int i = 0; i < p->table_count; i++) p->uses_trash |= p->tables[i]->trash > 0, p->uses_history |= p->tables[i]->history != 0;
  for (int i = 0; i < p->shared_count; i++)
    for (int k = 0; k < i; k++)
      if (!strcmp(p->shared[i]->name, p->shared[k]->name)) fatal_at(p->shared[i]->loc, "Give it another name. All files of the program share these.", "There are two `state` called `%s`", p->shared[i]->name);
  for (int i = 0; i < p->route_count; i++) if (p->routes[i]->fn->is_page) add_shared(p->routes[i]->fn);
  for (int i = 0; i < p->view_count; i++) add_shared(p->views[i]);
  if ((p->view_count || p->has_app) && !p->window_count) uses_web = true;
  if (!p->window_count && p->app_window_loc.len) fatal_at(p->app_window_loc, "Leave it out. A website has its icon in the page: page.link(rel: \"icon\", href: \"/logo.png\")", "`app.%.*s` is only for apps with `window`", p->app_window_loc.len, source.text + p->app_window_loc.pos);
  if (p->window_count && p->app_install) fatal_at(p->app_install_loc, "Leave it out. The picture of a program with windows is: app.icon(\"logo.png\")", "`install` is only for websites");
  if (p->window_count && p->single_page_loc.len) fatal_at(p->single_page_loc, "Leave it out.", "This setting of `app` is only for websites");
  for (int i = 0; p->window_count && i < p->app_count; i++) {
    if (strcmp(p->app[i].name, "APP_NAME")) fatal_at(p->app[i].loc, "An app with windows has: app.name, app.version, app.icon and app.maker.", "This setting of `app` is only for websites");
    if (!p->app_title) fatal_at(p->app[i].loc, "Write it like: app.name(\"My shop\")", "In an app with windows, `app.name` needs a fixed text");
  }
  stream_is_class(p);
  sort_steps();
  for (int i = 0; i < p->table_count; i++) p->tables[i]->id = i;
  for (int i = 0; i < p->route_count; i++) p->routes[i]->fn->id = i;
  for (int i = 0; i < p->step_count; i++) p->steps[i]->fn->id = i;
  for (int i = 0; i < p->route_count; i++) {
    if (p->routes[i]->open) p->routes[i]->open->id = i;
    if (p->routes[i]->close) p->routes[i]->close->id = i;
  }
  return p;
}
