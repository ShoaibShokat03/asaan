// unsafe library "./lib/shapes.dll" { }: functions that are written in C. Part of parser.c.
// The names and types stand here as in the C code. Everywhere else they are normal types: an int32 is an `int`.

#define UNSAFE_HELP "Write it like: unsafe library \"./lib/shapes.dll\" { fn area(width: int32, height: int32): int32 }"
#define C_MOST_ROOM 65536 // of text and bytes inside a struct, because a struct is on the stack

static const struct { const char *name; CType type; Type *is; } c_types[] = {
  {"int8", C_INT8, &type_int}, {"int16", C_INT16, &type_int}, {"int32", C_INT32, &type_int}, {"int64", C_INT64, &type_int},
  {"uint8", C_UINT8, &type_int}, {"uint16", C_UINT16, &type_int}, {"uint32", C_UINT32, &type_int}, {"uint64", C_UINT64, &type_int},
  {"float32", C_FLOAT32, &type_float}, {"float64", C_FLOAT64, &type_float}, {"bool", C_BOOL, &type_bool},
  {"string", C_STRING, &type_string}, {"string16", C_TEXT16, &type_string}, {"bytes", C_BYTES, &type_bytes},
};

// Where a type of C stands: an input, a field of a struct, a result, and the input or result of a function that C calls.
typedef enum { C_AS_INPUT, C_AS_FIELD, C_AS_RESULT, C_AS_CALL_INPUT, C_AS_CALL_RESULT } CPlace;

static bool ends_with(const char *s, const char *end) {
  size_t n = strlen(s), m = strlen(end);
  return n > m && same_letters(s + n - m, end);
}

// A `handle` or `struct` of a library above, in this file.
static Class *c_class(const char *name) {
  for (int i = program->class_count - 1; i >= 0; i--) {
    Class *c = program->classes[i];
    if ((c->is_handle || c->is_struct) && c->type->file == file && !strcmp(c->name, name)) return c;
  }
  return NULL;
}

static bool is_c_number(CType t) { return t >= C_INT8 && t <= C_UINT64; }

// Can C keep a value of this struct after a function of the program ended? Text and handles would be gone then.
static bool c_needs_care(const Class *c) {
  for (int i = 0; i < c->field_count; i++) {
    const CShape *s = c->fields[i]->shape;
    if (s->type->kind == TY_OPTIONAL || s->kind == C_HANDLE || (!s->size && (s->kind == C_STRING || s->kind == C_TEXT16))) return true;
    if (s->kind == C_STRUCT && c_needs_care(c_class(s->type->name))) return true;
  }
  return false;
}

// The (32) of string(32), or the (length) of bytes(length)
static void parse_c_size(CShape *s, CPlace place) {
  next();
  Token *t = next();
  s->size_loc = t->loc;
  if (t->kind == T_INT) {
    s->size = strtoll(t->text, NULL, 10);
    if (s->size < 1 || s->size > (place == C_AS_FIELD ? C_MOST_ROOM : 1 << 30)) fatal_at(t->loc, place == C_AS_FIELD ? "In a `struct` it is from 1 to 65536." : NULL, "This size cannot be used");
  } else if (t->kind == T_NAME && place != C_AS_FIELD) s->size_name = t->text;
  else fatal_at(t->loc, place == C_AS_FIELD ? "Write the number that the C code has, like: name: string(32)" : "Write a number, or the name of an input that says it, like: out data: bytes(length)", "Expected a size, but found %s", describe(t));
  expect_token(')', "`)`", NULL);
}

static Type *parse_c_type(CShape *s, CPlace place);

// bytes(length): finds the input with this name.
static void find_c_size(CShape *s, const CShape *inputs, int count, bool before) {
  if (!s->size_name) return;
  for (int i = 0; i < count; i++) {
    if (strcmp(inputs[i].name, s->size_name)) continue;
    if (!is_c_number(inputs[i].kind) || inputs[i].is_list) fatal_at(s->size_loc, "Use an input that is a whole number, like: length: int32", "`%s` is not a size", s->size_name);
    if (before && inputs[i].way == C_OUT) fatal_at(s->size_loc, "The room must be known before the call. Use a number, or an input without `out`.", "`%s` is only known after the call", s->size_name);
    s->size_from = i + 1;
    return;
  }
  fatal_at(s->size_loc, "Use the name of an input that says how long it is, like: fn read(out data: bytes(length), length: int32): int32", "There is no input called `%s`", s->size_name);
}

// fn(window: Window, extra: int64): bool, for a function of the program that C calls
static Type *parse_c_call(CShape *s) {
  static const char *const help = "Write it like: fn compare(a: int32, b: int32): int32 in C is compare: fn(a: int32, b: int32): int32";
  next();
  expect_token('(', "`(`", help);
  int cap = 0;
  for (skip_newlines(); !is(')'); skip_newlines()) {
    CShape in = {.loc = peek()->loc, .name = ""};
    if (is(T_SPREAD)) fatal_at(peek()->loc, NULL, "`...` cannot be used for a C function");
    if (is_word(peek(), "in") && peek_after()->kind == T_NAME) next(), in.way = C_IN;
    else if ((is_word(peek(), "out") || is_word(peek(), "var")) && peek_after()->kind == T_NAME)
      fatal_at(peek()->loc, "Let your function give the value back, or use a C function that does not need it.", "`%s` cannot be used in a function that C calls", peek()->text);
    if (is(T_NAME) && peek_after()->kind == ':') in.name = next()->text, next();
    else if (in.way) fatal_at(peek()->loc, "Write it like: fn(in point: Point): bool", "This input needs a name");
    parse_c_type(&in, C_AS_CALL_INPUT);
    LIST_ADD(s->inputs, s->input_count, cap, in);
    skip_newlines();
    if (!take(',')) break;
  }
  skip_newlines();
  expect_token(')', "`,` or `)`", help);
  for (int i = 0; i < s->input_count; i++) find_c_size(&s->inputs[i], s->inputs, s->input_count, false);
  Type *result = &type_nothing, **types = mem(sizeof *types * (size_t)(s->input_count + 1));
  if (take(':')) {
    s->result = mem(sizeof *s->result);
    *s->result = (CShape){.loc = peek()->loc, .name = ""};
    result = parse_c_type(s->result, C_AS_CALL_RESULT);
  }
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Handle the error inside your function, with `catch`.", "A function that C calls cannot use `fails`");
  for (int i = 0; i < s->input_count; i++) types[i] = s->inputs[i].type;
  return fn_type(types, s->input_count, result, false);
}

static Type *parse_c_list(CShape *s, CPlace place);
static Type *parse_c_rest(CShape *s, CPlace place, const Token *t, const Class *c);

// The type of an input or result, as the C code has it.
static Type *parse_c_type(CShape *s, CPlace place) {
  static const char *const help = "Types here are int8, int16, int32, int64, uint8, uint16, uint32, uint64, float32, float64, bool, string, string16, bytes, a list like [float32], fn( ), and a `handle` or `struct` of this library.";
  static const char *const no_pointers = "Pointers are not a part of Asaan. For something that only the C code may open, write `handle Shape` in this library, and use `Shape` as the type. For a value that C fills in, write: out width: int32";
  Token *t = peek();
  Type *found = NULL;
  if (t->kind == '*' || (t->kind == T_NAME && peek_after()->kind == '*')) fatal_at(t->kind == '*' ? t->loc : peek_after()->loc, no_pointers, "`*` cannot be used in a type");
  if (is_word(t, "pointer") || is_word(t, "ptr") || is_word(t, "void")) fatal_at(t->loc, is_word(t, "void") ? "Leave the `:` and the type out when the C function gives nothing back." : no_pointers, "`%s` is not a type", t->text);
  if (is_word(t, "int")) fatal_at(t->loc, "Write `int32` for `int` in C, and `int64` for `long long` in C.", "The size of this number must be known");
  if (is_word(t, "float") || is_word(t, "double")) fatal_at(t->loc, "Write `float32` for `float` in C, and `float64` for `double` in C.", "The size of this number must be known");
  if (is_word(t, "char")) fatal_at(t->loc, "Write `string` for text, `bytes` for data, and `int8` for one small number.", "`char` is not a type");
  if (is_word(t, "fn")) {
    if (place != C_AS_INPUT) fatal_at(t->loc, "C may call a function only while the C function that got it is running, so it must be an input.", "A function cannot be used here");
    if (s->way) fatal_at(t->loc, "Leave out the word before the name.", "A function that C calls is only given to C");
    s->kind = C_CALL;
    return s->type = parse_c_call(s);
  }
  if (t->kind == '[') return parse_c_list(s, place);
  if (t->kind != T_NAME) fatal_at(t->loc, help, "Expected a type of C, but found %s", describe(t));
  next();
  for (size_t i = 0; i < sizeof c_types / sizeof *c_types; i++) if (is_word(t, c_types[i].name)) s->kind = c_types[i].type, found = c_types[i].is;
  const Class *c = found ? NULL : c_class(t->text);
  if (c) s->kind = c->is_struct ? C_STRUCT : C_HANDLE, found = c->type;
  if (!found) fatal_at(t->loc, text_format("%s For a new one, write `handle %s` or `struct %s { }` above this line.", help, t->text, t->text), "`%s` cannot be used here", t->text);
  s->type = found;
  return parse_c_rest(s, place, t, c);
}

// [float32]: a list of numbers. In C it is an array.
static Type *parse_c_list(CShape *s, CPlace place) {
  static const char *const help = "Write it like: points: [float32]. Numbers of C can be in a list: int8 to int64, uint8 to uint64, float32 and float64.";
  next();
  Token *t = next();
  Type *item = NULL;
  for (size_t i = 0; t->kind == T_NAME && i < sizeof c_types / sizeof *c_types; i++)
    if (is_word(t, c_types[i].name) && (is_c_number(c_types[i].type) || c_types[i].type == C_FLOAT32 || c_types[i].type == C_FLOAT64)) s->kind = c_types[i].type, item = c_types[i].is;
  if (!item) fatal_at(t->loc, help, "A list for C cannot hold %s", describe(t));
  expect_token(']', "`]`", help);
  s->is_list = true;
  s->type = list_of(item);
  return parse_c_rest(s, place, t, NULL);
}

// The size, the `?`, and what is not possible at this place. `t`: the name of the type
static Type *parse_c_rest(CShape *s, CPlace place, const Token *t, const Class *c) {
  Type *found = s->type;
  bool is_text = s->kind == C_STRING || s->kind == C_TEXT16, is_block = s->kind == C_BYTES || s->is_list;
  const char *word = s->is_list ? text_format("[%s]", t->text) : t->text;
  if (is('(')) {
    if (!is_text && !is_block) fatal_at(peek()->loc, "Only `string`, `string16`, `bytes` and a list can have a size.", "`%s` has no size", t->text);
    if (place == C_AS_INPUT && s->way != C_OUT) fatal_at(peek()->loc, text_format("Write only `%s`. A size is for `out`, where C fills it in.", word), "This input needs no size");
    if (place == C_AS_CALL_RESULT || (is_text && place != C_AS_INPUT && place != C_AS_FIELD)) fatal_at(peek()->loc, is_text ? text_format("Write only `%s`.", t->text) : NULL, "A size cannot be used here");
    parse_c_size(s, place);
    if (is('?')) fatal_at(peek()->loc, "Remove the `?`.", "Something with a size is never empty");
    return found;
  }
  if (is_block) {
    if (place == C_AS_FIELD) fatal_at(t->loc, text_format("Write how many are inside the struct, like: %s: %s(16)", s->name, word), "The size of this `%s` must be known", word);
    if (place == C_AS_RESULT || place == C_AS_CALL_INPUT) fatal_at(t->loc, text_format("Say how long it is, with a number or an input: fn read(file: File, out length: int64): %s(length)", word), "C does not say how long this `%s` is", word);
    if (place == C_AS_CALL_RESULT) fatal_at(t->loc, "Let your function give a number, a bool or a small struct.", "A function that C calls cannot give `%s` back", word);
    if (s->way == C_OUT) fatal_at(t->loc, text_format("Say how much room C gets, like: out %s: %s(100). To let C change what you have: var %s: %s", s->name, word, s->name, word), "The size of this `%s` must be known", word);
    if (s->way == C_VAR && !s->is_list) uses_library = true;
  }
  if (s->way == C_IN && (is_text || is_block || s->kind == C_HANDLE)) fatal_at(t->loc, "Remove `in`. It is for a struct or a number of which C wants the address.", "`%s` needs no `in`", word);
  if (s->way == C_VAR && (is_text || s->kind == C_HANDLE)) fatal_at(t->loc, is_text ? text_format("For text that C fills in: out %s: %s(100)", s->name, t->text) : text_format("To get one from C: out %s: %s?", s->name, t->text), "`var` cannot be used with `%s`", t->text);
  if (place == C_AS_CALL_RESULT && (is_text || s->kind == C_HANDLE || (c && c->is_struct && c_needs_care(c))))
    fatal_at(t->loc, "Let your function give a number, a bool, or a struct with only those.", "C would keep this `%s` after your function ended", t->text);
  if (!is('?')) return found;
  if (!is_text && s->kind != C_HANDLE && !(s->kind == C_STRUCT && s->way == C_IN))
    fatal_at(peek()->loc, s->kind == C_STRUCT ? "Remove the `?`. Only `in point: Point?` can be `null`." : "Remove the `?`.", "In C, a `%s` cannot be empty", word);
  next();
  return s->type = optional_of(found);
}

static Fn *parse_c_fn(CLibrary *library) {
  static const char *const help = "Write it as the C code has it, like: fn area(width: int32, height: int32): int32";
  next();
  Token *name = expect_name("the name of a C function");
  Fn *fn = mem(sizeof *fn);
  *fn = (Fn){.name = name->text, .loc = name->loc, .result = &type_nothing, .library = library};
  if (!is('(')) fatal_at(peek()->loc, help, "Expected `(`, but found %s", describe(peek()));
  next();
  int cap = 0, input_cap = 0;
  for (skip_newlines(); !is(')'); skip_newlines()) {
    if (is(T_SPREAD)) fatal_at(peek()->loc, "Write a C function that takes a fixed number of inputs, and use that.", "`...` cannot be used for a C function");
    CShape s = {.way = C_COPY};
    if (peek_after()->kind == T_NAME) {
      s.way = is_word(peek(), "out") ? C_OUT : is_word(peek(), "var") ? C_VAR : is_word(peek(), "in") ? C_IN : C_COPY;
      if (s.way) next();
    }
    Token *t = expect_name("an input name");
    s.name = t->text;
    s.loc = t->loc;
    if (!take(':')) fatal_at(t->loc, text_format("Write it like: %s: int32", t->text), "The input `%s` needs a type", t->text);
    parse_c_type(&s, C_AS_INPUT);
    if (is('=')) fatal_at(peek()->loc, "Give the value in the call, or in your own function around it.", "The input of a C function cannot have a default value");
    if (s.way != C_OUT) {
      s.place = fn->input_count;
      LIST_ADD(fn->inputs, fn->input_count, input_cap, ((Input){.name = t->text, .loc = t->loc, .type = s.type}));
    }
    LIST_ADD(fn->shapes, fn->shape_count, cap, s);
    skip_newlines();
    if (!take(',')) break;
  }
  skip_newlines();
  expect_token(')', "`,` or `)`", help);
  for (int i = 0; i < fn->shape_count; i++) find_c_size(&fn->shapes[i], fn->shapes, fn->shape_count, true);
  if (is('-')) fatal_at(peek()->loc, "Write the result type after `:`, like: fn area(width: int32): int32", "`->` is not used here");
  if (take(':')) {
    fn->gives = mem(sizeof *fn->gives);
    *fn->gives = (CShape){.loc = peek()->loc, .name = ""};
    parse_c_type(fn->gives, C_AS_RESULT);
    find_c_size(fn->gives, fn->shapes, fn->shape_count, false);
  }
  // What the call gives in Asaan: the result, and then each `out`.
  Type *types[MOST_VALUES];
  int count = 0;
  if (fn->gives) types[count++] = fn->gives->type;
  for (int i = 0; i < fn->shape_count; i++) {
    if (fn->shapes[i].way != C_OUT) continue;
    if (count == MOST_VALUES) fatal_at(fn->shapes[i].loc, "Write a small C function around it, that fills in a struct.", "A call can give at most %d values, with the result", MOST_VALUES);
    fn->shapes[i].place = count;
    types[count++] = fn->shapes[i].type;
  }
  if (count == 1) fn->result = types[0];
  if (count > 1) {
    Type **all = mem(sizeof *all * (size_t)count);
    memcpy(all, types, sizeof *all * (size_t)count);
    fn->result = many_of(program, all, count, name->loc);
  }
  if (is_word(peek(), "fails")) fatal_at(peek()->loc, "Let it give a number or `null` back, and write `fail` in your own function around it.", "A C function cannot use `fails`");
  if (is('{')) fatal_at(peek()->loc, "Its code is in the library. Write only the first line.", "A C function has no `{ }` here");
  return fn;
}

static CLibrary *parse_library_name(void) {
  Token *t = peek();
  CLibrary *library = mem(sizeof *library);
  *library = (CLibrary){.loc = t->loc, .file = file};
  if (t->kind != T_STRING) fatal_at(t->loc, UNSAFE_HELP, "Expected the file of the library, but found %s", describe(t));
  next();
  const char *path = t->part_count == 1 ? t->parts[0].text : NULL;
  static const char *const help = "For your own file, write a path that starts with ./, like: \"./lib/shapes.dll\". For one of Windows, write only its name, like: \"user32.dll\"";
  if (!path) fatal_at(t->loc, help, "The path of a library must be plain text");
  bool own = !strncmp(path, "./", 2) || !strncmp(path, "../", 3);
#ifndef _WIN32
#ifdef __APPLE__
#define C_LIBRARY_END ".dylib"
#else
#define C_LIBRARY_END ".so"
#endif
  // One line for all systems: "./lib/shapes.dll" means shapes.so on Linux and shapes.dylib on macOS.
  size_t cut = ends_with(path, ".dll") ? 4 : ends_with(path, ".so") ? 3 : ends_with(path, ".dylib") ? 6 : 0;
  if (own && cut) path = text_format("%.*s" C_LIBRARY_END, (int)(strlen(path) - cut), path);
  if (!own && ends_with(path, ".dll")) fatal_at(t->loc, "Write the name that it has here, like: \"libm" C_LIBRARY_END "\"", "`%s` is a library of Windows", path);
  bool is_library = ends_with(path, C_LIBRARY_END) || strstr(path, ".so.");
  if (!ends_with(path, ".a") && !is_library) fatal_at(t->loc, "Make one of the C code, like: cc -shared -fPIC -o shapes" C_LIBRARY_END " shapes.c", "The name of a library must end with `" C_LIBRARY_END "` or `.a`");
#else
  library->is_archive = ends_with(path, ".a");
  if (ends_with(path, ".so") || ends_with(path, ".dylib") || ends_with(path, ".lib") || ends_with(path, ".c") || ends_with(path, ".h"))
    fatal_at(t->loc, "Make a .dll or .a file of the C code, like: gcc -shared -o shapes.dll shapes.c", "Only .dll and .a files can be used here");
  if (!library->is_archive && !ends_with(path, ".dll")) fatal_at(t->loc, help, "The name of a library must end with `.dll` or `.a`");
#endif
  library->is_system = !own;
  if (own) library->name = own_path(t, path, help);
  else {
    for (const char *c = path; *c; c++)
      if (strchr("/\\:", *c)) fatal_at(t->loc, help, "`%c` cannot be used here", *c);
      else if (!strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-", *c)) fatal_at(t->loc, help, "This name is not correct");
    if (library->is_archive) fatal_at(t->loc, text_format("Write: \"./%s\"", path), "A .a file is always your own file, so its path starts with `./`");
    library->name = path;
  }
  if (library_exists && !library_exists(library->name, library->is_system)) {
    if (own) fatal_at(t->loc, "Check the name and the folder. The path starts at the folder of this file.", "There is no file `%s`", library->name);
    fatal_at(t->loc, text_format("For your own file, write: \"./%s\"", path), "This computer has no library called `%s`", path);
  }
  return library;
}

static Class *new_c_class(const Token *name) {
  if (name->text[0] < 'A' || name->text[0] > 'Z') fatal_at(name->loc, "Write it like: handle Shape, or: struct Point { x: int32 }", "The name `%s` must start with a capital letter", name->text);
  Class *c = mem(sizeof *c);
  *c = (Class){.name = name->text, .loc = name->loc};
  c->type = named_type(name->text, name->loc, file);
  c->make = (Fn){.name = name->text, .loc = name->loc};
  return c;
}

static void add_hidden_field(Class *c, const char *name) {
  Field *f = mem(sizeof *f);
  *f = (Field){.name = name, .loc = c->loc, .type = &type_int, .is_private = true, .class = c};
  LIST_ADD(c->fields, c->field_count, c->field_cap, f);
}

// handle Shape, or: handle Shape closed by shape_close
static void parse_handle(void) {
  next();
  Class *c = new_c_class(next());
  c->is_handle = true;
  if (is('{') || is(':')) fatal_at(peek()->loc, text_format("Write only: handle %s. What is inside is only for the C code.", c->name), "A handle has no fields");
  add_hidden_field(c, "address");
  if (is_word(peek(), "closed") || is_word(peek(), "close") || is_word(peek(), "closes")) {
    next();
    take_word("by");
    Token *t = expect_name("the name of a C function");
    c->close_name = t->text;
    c->close_loc = t->loc;
    add_hidden_field(c, "next"); // see an_c_box in c_library.h
    add_hidden_field(c, "shut");
  }
  LIST_ADD(program->classes, program->class_count, program->class_cap, c);
}

// The value of a field that is left out: 0, false, empty text, or null.
static Default *c_nothing(const Token *name, const CShape *s) {
  if (s->kind == C_HANDLE && s->type->kind != TY_OPTIONAL) return NULL;
  Default *d = mem(sizeof *d);
  *d = (Default){.type = s->type, .loc = name->loc, .name = name->text, .id = program->default_count};
  if (s->type->kind == TY_OPTIONAL) d->value = node(N_NULL, name->loc);
  else if (s->is_list) d->value = node(N_LIST, name->loc);
  else if (s->kind == C_BOOL) d->value = node(N_BOOL, name->loc);
  else if (s->kind == C_FLOAT32 || s->kind == C_FLOAT64) d->value = node(N_FLOAT, name->loc), d->value->name = "0.0";
  else if (s->kind == C_BYTES || s->kind == C_STRUCT) d->value = node(N_CALL, name->loc), d->value->name = s->kind == C_BYTES ? "Bytes" : s->type->name;
  else if (s->kind == C_STRING || s->kind == C_TEXT16) {
    d->value = node(N_STRING, name->loc);
    d->value->items = mem(sizeof *d->value->items);
    d->value->items[0] = node(N_TEXT, name->loc);
    d->value->items[0]->name = "";
    d->value->item_count = 1;
  } else d->value = node(N_INT, name->loc), d->value->name = "0";
  LIST_ADD(program->defaults, program->default_count, program->default_cap, d);
  return d;
}

static bool find_in_struct(const Class *c, const char *name) {
  for (int i = 0; i < c->field_count; i++) if (!strcmp(c->fields[i]->name, name)) return true;
  return false;
}

// struct Point { x: int32 }: like a class with `var` fields. In C it has the same places in memory as the struct of the library.
static void parse_struct(void) {
  next();
  Class *c = new_c_class(next());
  c->is_struct = true;
  Loc open = peek()->loc;
  if (!is('{')) fatal_at(open, text_format("Write it like: struct %s { x: int32 }. When the fields are not known, write: handle %s", c->name, c->name), "Expected `{`, but found %s", describe(peek()));
  next();
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add `}` after the last field.", "This `{` has no matching `}`");
    if (is_word(peek(), "fn")) fatal_at(peek()->loc, "Write a normal function outside the library, like: fn area(shape: Shape): int { }", "A struct of C has only fields");
    if (is_word(peek(), "var") || is_word(peek(), "let")) fatal_at(peek()->loc, "Write only the name and type, like: x: int32. All fields of a struct can change.", "`%s` is not used in a struct", peek()->text);
    Token *t = expect_name("a field");
    if (!take(':')) fatal_at(t->loc, text_format("Write it like: %s: int32", t->text), "The field `%s` needs a type", t->text);
    if (find_in_struct(c, t->text)) fatal_at(t->loc, "Choose another name. The names are only for you, but their order must be the same as in C.", "The struct `%s` has two fields called `%s`", c->name, t->text);
    CShape *s = mem(sizeof *s);
    *s = (CShape){.name = t->text, .loc = t->loc};
    Field *f = mem(sizeof *f);
    *f = (Field){.name = t->text, .loc = t->loc, .is_var = true, .class = c, .shape = s};
    f->type = parse_c_type(s, C_AS_FIELD);
    f->fallback = c_nothing(t, s);
    LIST_ADD(c->fields, c->field_count, c->field_cap, f);
    if (!take(',') && !is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put each field on its own line.", "Unexpected %s", describe(peek()));
  }
  next();
  if (!c->field_count) fatal_at(c->loc, text_format("When the fields are not known, write: handle %s", c->name), "The struct `%s` has no fields", c->name);
  LIST_ADD(program->classes, program->class_count, program->class_cap, c);
}

// Finds the functions of `closed by`, when all lines of the library are known.
static void find_closers(int first_class, int first_fn) {
  for (int i = first_class; i < program->class_count; i++) {
    Class *c = program->classes[i];
    if (!c->close_name) continue;
    for (int k = first_fn; k < program->fn_count; k++) if (!strcmp(program->fns[k]->name, c->close_name)) c->close = program->fns[k];
    if (!c->close) fatal_at(c->close_loc, text_format("Add it to this library, like: fn %s(shape: %s)", c->close_name, c->name), "There is no function `%s` in this library", c->close_name);
    const CShape *s = c->close->shapes;
    if (c->close->shape_count != 1 || s->kind != C_HANDLE || s->way || (s->type->kind == TY_OPTIONAL ? s->type->item : s->type) != c->type)
      fatal_at(c->close_loc, text_format("Use a function like: fn %s(shape: %s). When it needs more, write a small C function around it.", c->close_name, c->name), "`%s` cannot close it, because it must take one `%s` and nothing else", c->close_name, c->name);
  }
}

static void parse_library(void) {
  Program *p = program;
  Token *start = next();
  if (is('{')) fatal_at(start->loc, "Write `unsafe` before each call of a C function, like: let size = unsafe area(3, 4)", "There is no `unsafe { }`");
  if (!is_word(peek(), "library")) fatal_at(start->loc, UNSAFE_HELP, "`unsafe` is not used correctly");
  next();
  CLibrary *library = parse_library_name();
  if (!is('{')) fatal_at(peek()->loc, UNSAFE_HELP, "Expected `{`, but found %s", describe(peek()));
  Loc open = next()->loc;
  int first_class = p->class_count, first_fn = p->fn_count;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = peek();
    if (t->kind == T_EOF) fatal_at(open, "Add `}` at the end of the library.", "This `{` has no matching `}`");
    if (is_word(t, "handle") && peek_after()->kind == T_NAME) parse_handle();
    else if (is_word(t, "struct") && peek_after()->kind == T_NAME) parse_struct();
    else if (is_word(t, "fn")) {
      Fn *fn = parse_c_fn(library);
      LIST_ADD(p->fns, p->fn_count, p->fn_cap, fn);
    } else if (is_word(t, "export")) {
      fatal_at(t->loc, "Write your own function around it, and export that.", "What is inside `unsafe library` cannot be exported");
    } else fatal_at(t->loc, "A library has lines such as `handle Shape`, `struct Point { x: int32 }` and `fn area(width: int32): int32`.", "%s cannot be used inside `unsafe library`", describe(t));
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put the next part on a new line.", "Unexpected %s", describe(peek()));
  }
  next();
  if (p->fn_count == first_fn) fatal_at(library->loc, "Write the C functions that you need, like: fn area(width: int32, height: int32): int32", "This library has no functions");
  find_closers(first_class, first_fn);
  library->number = p->library_count;
  LIST_ADD(p->libraries, p->library_count, p->library_cap, library);
  uses_c = true;
}

// unsafe area(3, 4)
static bool starts_unsafe(void) { return is(T_NAME) && is_word(peek(), "unsafe") && (peek_after()->kind == T_NAME || peek_after()->kind == '{' || is_word(peek_after(), "await") || is_word(peek_after(), "try")); }

static Node *parse_unsafe(void) {
  Token *t = next();
  static const char *const help = "Write `unsafe` directly before the call of a C function, like: let size = unsafe area(3, 4)";
  if (is('{')) fatal_at(t->loc, help, "There is no `unsafe { }`");
  if (is_word(peek(), "library")) fatal_at(t->loc, "Move it to the top of the file, outside all functions.", "`unsafe library` cannot be used here");
  if (!is(T_NAME) || peek_after()->kind != '(') fatal_at(t->loc, help, "`unsafe` is not used correctly");
  Node *n = parse_simple();
  if (n->kind != N_CALL) fatal_at(t->loc, help, "`unsafe` is not used correctly");
  n->is_unsafe = true;
  return n;
}
