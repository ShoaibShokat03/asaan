// use browser library "./map.js" { fn showMap(part: Part, latitude: float) }: ready JavaScript, with types. Part of parser.c.
// The file is a module: export function showMap(element, latitude) { }

Type type_part = {.kind = TY_BOOL, .name = "Part"}; // a part with `as`. Only here, see parse_type
static bool in_js_library;

#define JS_LIBRARY_HELP "Write it like: use browser library \"./map.js\" { fn showMap(part: Part, latitude: float) }"

static bool is_js_letter(char c) { return isalnum((unsigned char)c) || c == '_' || c == '$'; }

// Does the module give this name? export function a, export const a, export { b as a }
static bool js_exports(const char *js, const char *name) {
  size_t n = strlen(name);
  for (const char *s = js; (s = strstr(s, "export")); s += 6) {
    const char *p = s + 6 + strspn(s + 6, " \t\r\n");
    if (*p == '{') {
      const char *end = strchr(p, '}');
      for (const char *at = p; end && (at = strstr(at, name)) && at < end; at++) {
        const char *after = at + n + strspn(at + n, " \t\r\n");
        if (!is_js_letter(at[-1]) && !is_js_letter(at[n]) && (*after == ',' || *after == '}')) return true;
      }
      continue;
    }
    static const char *const words[] = {"async", "function", "const", "let", "var"};
    for (size_t i = 0; i < sizeof words / sizeof *words; i++)
      if (!strncmp(p, words[i], strlen(words[i])) && !is_js_letter(p[strlen(words[i])])) p += strlen(words[i]), p += strspn(p, " \t\r\n*");
    if (!strncmp(p, name, n) && !is_js_letter(p[n])) return true;
  }
  return false;
}

// What can go from Asaan to the library, and back.
static void check_js_type(Loc loc, const Type *t, bool back) {
  const Type *inner = t->kind == TY_OPTIONAL ? t->item : t;
  if (t == &type_part && !back) return;
  if (inner->kind == TY_FN) {
    if (back || t != inner) fatal_at(loc, "Take the function as an input, like: onPick: fn(string)", "The library cannot give a function");
    for (int i = 0; i < inner->input_count; i++) {
      const int k = inner->inputs[i]->kind;
      if (k != TY_STRING && k != TY_FLOAT && k != TY_BOOL && k != TY_INT) fatal_at(loc, "Use string, int, float or bool.", "A function for the library can only take simple values");
    }
    if (inner->result && inner->result->kind != TY_NOTHING) fatal_at(loc, "Write it like: onPick: fn(string)", "A function for the library gives nothing back");
    return;
  }
  if (t == &type_part) fatal_at(loc, "Give text or numbers.", "The library cannot give a `Part`");
}

static void parse_js_library(void) {
  Program *p = program;
  next(), next(), next(); // use browser library
  Token *t = peek();
  if (t->kind != T_STRING || t->part_count != 1) fatal_at(t->loc, JS_LIBRARY_HELP, "Expected the file of the library, but found %s", describe(t));
  next();
  const char *path = t->parts[0].text;
  if ((strncmp(path, "./", 2) && strncmp(path, "../", 3)) || !ends_with(path, ".js")) fatal_at(t->loc, "Put the file next to this one, and write: \"./map.js\". A library from another website is not possible, because it could change at any time.", "The path of a browser library starts with `./` and ends with `.js`");
  JsLibrary *library = mem(sizeof *library);
  *library = (JsLibrary){.loc = t->loc, .name = own_path(t, path, JS_LIBRARY_HELP), .number = p->js_library_count + 1};
  for (int i = 0; i < p->js_library_count; i++) if (!strcmp(p->js_libraries[i]->name, library->name)) fatal_at(t->loc, "Put all functions of this file in one `use browser library`.", "This library is used twice");
  int len = 0;
  const char *problem = NULL;
  bool own = !strncmp(library->name, OWN_FOLDER, strlen(OWN_FOLDER)); // asaan/editor and asaan/qr
  library->text = own ? own_script(library->name + strlen(OWN_FOLDER)) : read_import ? read_import(library->name, &len, &problem) : NULL;
  if (own && library->text) len = (int)strlen(library->text);
  if (!library->text) fatal_at(t->loc, "Check the name and the folder. The path starts at the folder of this file.", "There is no file `%s`", library->name);
  if (strlen(library->text) != (size_t)len) fatal_at(t->loc, NULL, "`%s` is not a text file", library->name);
  if (!is('{')) fatal_at(peek()->loc, JS_LIBRARY_HELP, "Expected `{`, but found %s", describe(peek()));
  Loc open = next()->loc;
  int first = p->fn_count;
  for (skip_newlines(); !is('}'); skip_newlines()) {
    if (is(T_EOF)) fatal_at(open, "Add `}` at the end of the library.", "This `{` has no matching `}`");
    bool is_async = is_word(peek(), "async");
    if (is_word(peek(), "export")) fatal_at(peek()->loc, "Write your own function or view around it, and export that.", "What is inside `use browser library` cannot be exported");
    if (!is_word(is_async ? peek_after() : peek(), "fn")) fatal_at(peek()->loc, JS_LIBRARY_HELP, "%s cannot be used inside `use browser library`", describe(peek()));
    in_js_library = true;
    Fn *fn = parse_fn(false);
    in_js_library = false;
    if (is('{')) fatal_at(peek()->loc, "Its code is in the library. Write only the first line.", "This function has no `{ }` here");
    if (fn->fails) fatal_at(fn->loc, "Remove `fails`. A mistake in the library is shown like any other mistake in the page.", "A function of a browser library cannot use `fails`");
    if (fn->on || fn->param_count) fatal_at(fn->loc, JS_LIBRARY_HELP, "This is not possible for a browser library");
    if (!js_exports(library->text, fn->name)) fatal_at(fn->loc, text_format("The file must have: export function %s(...) { }", fn->name), "`%s` gives no function `%s`", library->name, fn->name);
    for (int i = 0; i < fn->input_count; i++) check_js_type(fn->inputs[i].loc, fn->inputs[i].type, false);
    check_js_type(fn->loc, fn->result, true);
    fn->js_library = library;
    LIST_ADD(p->fns, p->fn_count, p->fn_cap, fn);
    if (!is(T_NEWLINE) && !is('}')) fatal_at(peek()->loc, "Put the next function on a new line.", "Unexpected %s", describe(peek()));
  }
  next();
  if (p->fn_count == first) fatal_at(library->loc, JS_LIBRARY_HELP, "This library has no functions");
  LIST_ADD(p->js_libraries, p->js_library_count, p->js_library_cap, library);
  uses_web = true;
}
