// unsafe library "./lib/shapes.dll" { }: functions that are written in C. Part of parser.c.
// The names and types stand here as in the C code. Everywhere else they are normal types: an int32 is an `int`.

#define UNSAFE_HELP "Write it like: unsafe library \"./lib/shapes.dll\" { fn area(width: int32, height: int32): int32 }"

static const struct { const char *name; CType type; Type *is; } c_types[] = {
  {"int8", C_INT8, &type_int}, {"int16", C_INT16, &type_int}, {"int32", C_INT32, &type_int}, {"int64", C_INT64, &type_int},
  {"uint8", C_UINT8, &type_int}, {"uint16", C_UINT16, &type_int}, {"uint32", C_UINT32, &type_int}, {"uint64", C_UINT64, &type_int},
  {"float32", C_FLOAT32, &type_float}, {"float64", C_FLOAT64, &type_float}, {"bool", C_BOOL, &type_bool},
  {"string", C_STRING, &type_string}, {"bytes", C_BYTES, &type_bytes},
};

static bool ends_with(const char *s, const char *end) {
  size_t n = strlen(s), m = strlen(end);
  return n > m && same_letters(s + n - m, end);
}

// The type of an input or result, as the C code has it. `handles`: the ones of this library.
static Type *parse_c_type(CType *type, const Name *handles, int handle_count, bool is_result) {
  static const char *const help = "Types here are int8, int16, int32, int64, uint8, uint16, uint32, uint64, float32, float64, bool, string, bytes, and a `handle` of this library.";
  static const char *const no_pointers = "Pointers are not a part of Asaan. For something that only the C code may open, write `handle Shape` in this library, and use `Shape` as the type.";
  Token *t = peek();
  Type *found = NULL;
  if (t->kind == '*' || (t->kind == T_NAME && peek_after()->kind == '*')) fatal_at(t->kind == '*' ? t->loc : peek_after()->loc, no_pointers, "`*` cannot be used in a type");
  if (is_word(t, "pointer") || is_word(t, "ptr") || is_word(t, "void")) fatal_at(t->loc, is_word(t, "void") ? "Leave the `:` and the type out when the C function gives nothing back." : no_pointers, "`%s` is not a type", t->text);
  if (is_word(t, "int")) fatal_at(t->loc, "Write `int32` for `int` in C, and `int64` for `long long` in C.", "The size of this number must be known");
  if (is_word(t, "float") || is_word(t, "double")) fatal_at(t->loc, "Write `float32` for `float` in C, and `float64` for `double` in C.", "The size of this number must be known");
  if (is_word(t, "char")) fatal_at(t->loc, "Write `string` for text, `bytes` for data, and `int8` for one small number.", "`char` is not a type");
  if (t->kind != T_NAME) fatal_at(t->loc, help, "Expected a type of C, but found %s", describe(t));
  next();
  for (size_t i = 0; i < sizeof c_types / sizeof *c_types; i++) if (is_word(t, c_types[i].name)) *type = c_types[i].type, found = c_types[i].is;
  for (int i = 0; i < handle_count && !found; i++) if (is_word(t, handles[i].name)) *type = C_HANDLE, found = named_type(t->text, t->loc, file);
  if (!found) fatal_at(t->loc, text_format("%s For a new handle, write `handle %s` above this line.", help, t->text), "`%s` cannot be used here", t->text);
  if (is_result && *type == C_BYTES) fatal_at(t->loc, "Let the C function give text, a number or a handle.", "A C function cannot give `bytes` back, because their length is not known");
  if (!is('?')) return found;
  if (*type != C_STRING && *type != C_HANDLE) fatal_at(peek()->loc, "Remove the `?`.", "In C, a `%s` cannot be empty", t->text);
  next();
  return optional_of(found);
}

static Fn *parse_c_fn(CLibrary *library, const Name *handles, int handle_count) {
  static const char *const help = "Write it as the C code has it, like: fn area(width: int32, height: int32): int32";
  next();
  Token *name = expect_name("the name of a C function");
  Fn *fn = mem(sizeof *fn);
  *fn = (Fn){.name = name->text, .loc = name->loc, .result = &type_nothing, .library = library};
  if (!is('(')) fatal_at(peek()->loc, help, "Expected `(`, but found %s", describe(peek()));
  next();
  int cap = 0;
  for (skip_newlines(); !is(')'); skip_newlines()) {
    if (is(T_SPREAD)) fatal_at(peek()->loc, "Write a C function that takes a fixed number of inputs, and use that.", "`...` cannot be used for a C function");
    Token *t = expect_name("an input name");
    Input input = {.name = t->text, .loc = t->loc};
    if (!take(':')) fatal_at(t->loc, text_format("Write it like: %s: int32", t->text), "The input `%s` needs a type", t->text);
    input.type = parse_c_type(&input.c_type, handles, handle_count, false);
    if (is('=')) fatal_at(peek()->loc, "Give the value in the call, or in your own function around it.", "The input of a C function cannot have a default value");
    LIST_ADD(fn->inputs, fn->input_count, cap, input);
    skip_newlines();
    if (!take(',')) break;
  }
  skip_newlines();
  expect_token(')', "`,` or `)`", help);
  if (is('-')) fatal_at(peek()->loc, "Write the result type after `:`, like: fn area(width: int32): int32", "`->` is not used here");
  if (take(':')) fn->result = parse_c_type(&fn->c_result, handles, handle_count, true);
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

static void parse_library(void) {
  Program *p = program;
  Token *start = next();
  if (is('{')) fatal_at(start->loc, "Write `unsafe` before each call of a C function, like: let size = unsafe area(3, 4)", "There is no `unsafe { }`");
  if (!is_word(peek(), "library")) fatal_at(start->loc, UNSAFE_HELP, "`unsafe` is not used correctly");
  next();
  CLibrary *library = parse_library_name();
  if (!is('{')) fatal_at(peek()->loc, UNSAFE_HELP, "Expected `{`, but found %s", describe(peek()));
  Loc open = next()->loc;
  Name *handles = NULL;
  int handle_count = 0, handle_cap = 0, fn_count = 0;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = peek();
    if (t->kind == T_EOF) fatal_at(open, "Add `}` at the end of the library.", "This `{` has no matching `}`");
    if (is_word(t, "handle") && peek_after()->kind == T_NAME) {
      next();
      Token *name = next();
      if (name->text[0] < 'A' || name->text[0] > 'Z') fatal_at(name->loc, "Write it like: handle Shape", "The name of a handle starts with a capital letter");
      if (is('{') || is(':')) fatal_at(peek()->loc, text_format("Write only: handle %s. What is inside is only for the C code.", name->text), "A handle has no fields");
      Class *c = mem(sizeof *c);
      *c = (Class){.name = name->text, .loc = name->loc, .is_handle = true};
      c->type = named_type(name->text, name->loc, file);
      c->make = (Fn){.name = name->text, .loc = name->loc};
      Field *address = mem(sizeof *address);
      *address = (Field){.name = "address", .loc = name->loc, .type = &type_int, .is_private = true, .class = c};
      int cap = 0;
      LIST_ADD(c->fields, c->field_count, cap, address);
      LIST_ADD(p->classes, p->class_count, p->class_cap, c);
      LIST_ADD(handles, handle_count, handle_cap, ((Name){name->text, name->loc}));
    } else if (is_word(t, "fn")) {
      LIST_ADD(p->fns, p->fn_count, p->fn_cap, parse_c_fn(library, handles, handle_count));
      fn_count++;
    } else if (is_word(t, "export")) {
      fatal_at(t->loc, "Write your own function around it, and export that.", "A C function and a handle cannot be exported");
    } else fatal_at(t->loc, "A library has lines such as `handle Shape` and `fn area(width: int32): int32`.", "%s cannot be used inside `unsafe library`", describe(t));
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put the next part on a new line.", "Unexpected %s", describe(peek()));
  }
  next();
  if (!fn_count) fatal_at(library->loc, "Write the C functions that you need, like: fn area(width: int32, height: int32): int32", "This library has no functions");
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
