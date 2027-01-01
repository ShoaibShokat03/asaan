// Checks names and types, and records what each part of the program means.
#include "asaan.h"
#include "html.h"
#include "library.h"
#include "packages.h"
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

typedef enum { NOT_HANDLED, BY_TRY, BY_CATCH, BY_BLOCK } Handler;

static Program *program;
static Fn *current; // NULL while checking a default value
static Class *current_class;
static Node *current_loop;
static Var **names;
static int name_count, name_cap, next_id;
static Handler handler; // what happens when the call being checked fails
static bool in_try;     // inside try { }: its `catch` gets every error of this function
static bool fail_seen;  // something inside the `try` or `catch` can fail
static Default *current_default; // the default value that is being checked
static int here;      // the file of the code that is being checked
static Node *awaited; // the call that `await` was written for
static Node *whole; // all of a + b + c, so that a message can show it
static bool calling; // the name that is checked now has ( ) after it
static const char *being_made; // the name of the `let` whose value is being checked
static const char **unknown;   // names that were already reported, as many as `unknown_count`
static int unknown_count, unknown_cap;
static Node loop_header;         // stands for a loop while its first line is checked

Class error_class, upload_class;
static Field upload_name = {.name = "name", .type = &type_string, .class = &upload_class}, upload_size = {.name = "size", .type = &type_int, .class = &upload_class}, upload_bytes = {.name = "bytes", .type = &type_bytes, .is_private = true, .class = &upload_class};
static Field *upload_fields[] = {&upload_name, &upload_size, &upload_bytes};
static Field error_message = {.name = "message", .type = &type_string, .class = &error_class};
Class reply_class;
static Field reply_status = {.name = "status", .type = &type_int, .class = &reply_class};
static Field reply_text = {.name = "text", .type = &type_string, .class = &reply_class};
static Field reply_headers = {.name = "headers", .class = &reply_class};
static Field reply_bytes = {.name = "bytes", .type = &type_bytes, .class = &reply_class};
static Field *reply_fields[] = {&reply_status, &reply_text, &reply_headers, &reply_bytes};
static Field error_kind = {.name = "kind", .type = &type_string, .class = &error_class};
static Field *error_fields[] = {&error_message, &error_kind};

static const struct { const char *name; Builtin builtin; } builtins[] = {
  {"print", B_PRINT}, {"div", B_DIV}, {"int", B_TO_INT}, {"float", B_TO_FLOAT}, {"decimal", B_TO_DECIMAL}, {"expect", B_EXPECT},
};

static const struct {
  TypeKind on;
  const char *name;
  Method method;
  int least, most; // inputs. -1: used without ( )
  bool changes;
  const char *usage;
} methods[] = {
  {TY_STRING, "length", M_TEXT_LENGTH, -1, -1, false, "text.length"},
  {TY_STRING, "trim", M_TRIM, 0, 0, false, "text.trim()"},
  {TY_STRING, "contains", M_TEXT_CONTAINS, 1, 1, false, "text.contains(part)"},
  {TY_STRING, "split", M_SPLIT, 1, 1, false, "text.split(\",\")"},
  {TY_STRING, "replace", M_REPLACE, 2, 2, false, "text.replace(old, new)"},
  {TY_STRING, "upper", M_UPPER, 0, 0, false, "text.upper()"},
  {TY_STRING, "lower", M_LOWER, 0, 0, false, "text.lower()"},
  {TY_STRING, "startsWith", M_STARTS_WITH, 1, 1, false, "text.startsWith(part)"},
  {TY_STRING, "endsWith", M_ENDS_WITH, 1, 1, false, "text.endsWith(part)"},
  {TY_BYTES, "length", M_BYTES_LENGTH, -1, -1, false, "bytes.length"},
  {TY_LIST, "length", M_LIST_LENGTH, -1, -1, false, "list.length"},
  {TY_LIST, "add", M_ADD, 1, 1, true, "list.add(item)"},
  {TY_LIST, "remove", M_LIST_REMOVE, 1, 1, true, "list.remove(position)"},
  {TY_LIST, "get", M_LIST_GET, 1, 1, false, "list.get(position)"},
  {TY_LIST, "map", M_EACH, 1, 1, false, "list.map((item) => item * 2)"},
  {TY_LIST, "filter", M_FILTER, 1, 1, false, "list.filter((item) => item > 2)"},
  {TY_LIST, "contains", M_LIST_CONTAINS, 1, 1, false, "list.contains(item)"},
  {TY_LIST, "join", M_JOIN, 1, 1, false, "list.join(\", \")"},
  {TY_MAP, "length", M_MAP_LENGTH, -1, -1, false, "map.length"},
  {TY_MAP, "get", M_MAP_GET, 1, 1, false, "map.get(key)"},
  {TY_MAP, "set", M_SET, 2, 2, true, "map.set(key, value)"},
  {TY_MAP, "remove", M_MAP_REMOVE, 1, 1, true, "map.remove(key)"},
  {TY_MAP, "has", M_HAS, 1, 1, false, "map.has(key)"},
  {TY_MAP, "keys", M_KEYS, 0, 0, false, "map.keys()"},
  {TY_SET, "length", M_MAP_LENGTH, -1, -1, false, "set.length"},
  {TY_SET, "add", M_SET_ADD, 1, 1, true, "set.add(value)"},
  {TY_SET, "remove", M_SET_REMOVE, 1, 1, true, "set.remove(value)"},
  {TY_SET, "has", M_HAS, 1, 1, false, "set.has(value)"},
};
#define METHOD_COUNT (int)(sizeof methods / sizeof *methods)

static const struct { const char *name; Builtin builtin; const char *usage; } page_parts[] = {
  {"title", B_TITLE, "title(\"My page\")"}, 
  {"raw", B_RAW, "raw(html\"<hr>\")"}, {"goTo", B_GO_TO, "goTo(\"/shop\", page: 2, flash: \"Saved\"), or for an address that has moved: goTo(\"/new\", permanent: true)"},
  {"description", B_DESCRIPTION, "description(\"What people read in Google\")"}, {"canonical", B_CANONICAL, "canonical(\"/shoes\")"},
  {"shareImage", B_SHARE_IMAGE, "shareImage(\"/cover.jpg\")"}, {"noIndex", B_NO_INDEX, "noIndex()"},
  {"jsonLd", B_JSON_LD, "jsonLd(Product(type: \"Product\", name: \"Shoes\"))"},
  {"stylesheet", B_STYLESHEET, "stylesheet(css\".note { color: red }\"), or for a file in the folder `public`: stylesheet(\"/site.css\")"},
  {"script", B_SCRIPT, "script(js\"alert('Hello')\"), or for a file in the folder `public`: script(\"/app.js\")"},
  {"meta", B_META, "meta(\"author\", \"Sara Khan\"), or: meta(\"og:type\", \"article\")"}, {"headLink", B_HEAD_LINK, "headLink(\"alternate\", to: \"/ur\", language: \"ur\")"},
};
#define PAGE_PART_COUNT (int)(sizeof page_parts / sizeof *page_parts)

static Type *check_value(Node *n, Type *want);
static bool is_in(bool page_only);
static Type *check_data_table(Node *n); // see table_check.h
static void phone_field(Node *n); // see form_more_check.h
static Type *check_form_word(Node *n);
static bool in_cell; // in a cell of a `dataTable`: this code runs for each row
static void check_company_name(const Node *n, const char *what); // see check_login.h
static void check_company_file(const Node *folder, const Node *name);
static void not_made_company(Loc loc, const Class *c);
static void not_sent_company(Type *t, Loc loc);
static void not_set_company(const Node *place);
static void not_with_company(const Arg *arg, const Class *c);
static Node *secret_ok; // the value that may be a `secret` field, because it goes to a safe place
static Type *check_pdf_new(Node *n);
static Type *check_env(Node *n);
static Type *check_all(Node *n);
static Type *check_first(Node *n);
static Type *check_within(Node *n);
static Type *check_sleep(Node *n);
static Type *check_input(Node *n);
static Type *check_visit(Node *n);
#define ASK_HELP "Write: let name = input(\"Your name? \"). The word `ask` is kept for asking an AI, in a later version"
static Type *check_http(Node *n);
static Type *check_reply_json(Node *n);
static void check_block(Node *block);
static void require_change(Node *n);
static void check_input_names(const Fn *fn);
static void give_user(Node *n, const Fn *fn);
static void check_args_only(Node *n);
static const Type *not_for_json(Type *t);
static Type *check_random(Node *n);
static unsigned rights_of(const Node *n);
static void use_rights(const Node *n, unsigned rights);
static const char *json_help(const Type *bad, const char *help);
static void check_statement(Node *n);
static void check_guard(Node *guard);
static Type *check_with(Node *n);
static Type *check_library(Node *n, const LibFn *f, Type *self, Type *want);
static Type *from_text(Node *n, Type *t, Enum *e);
static Type *check_member(Node *n, Type *want);
static Type *check_taken(Node *n, Type *t);
#define DATABASE_HELP "Write it at the top of a file, outside of { }: let oldShop = Database(\"mysql\", host: env(\"OLD_HOST\"), user: env(\"OLD_USER\"), password: env(\"OLD_PASSWORD\"), name: \"shop\")"
static const Constant *find_constant(const char *name);
static Type *use_constant(const Constant *found, Node *n, Type *want);
static const char *given_names(Type **given, int count);
static Fn *fn_for_call(Node *n, Fn *fn);
static Type *check_parallel(Node *n);
static Type *check_background(Node *n);
static Type *check_shared(Node *n);
static Type *check_core_part(Node *n, Class *c);
static bool wait_for_job(Node *n);
static void check_core_captures(void);
static Class *class_for_call(Node *n, Class *c);
static void pack_rest(Node *n, const Fn *fn);
static void check_rest_items(Node *n, Type *item);
static Type *check_many_here(const Node *n, Type *t, const Type *want);

// What `let (a, b) = ` wants: any number of values. See check_many.h
static Class any_many_class = {.name = "(...)", .is_many = true};
static Type any_many = {.kind = TY_CLASS, .name = "(...)", .class = &any_many_class};

// "a `string`" or "an `int`", for messages.
static const char *a_type(const Type *t) { return text_format("%s `%s`", strchr("aeioAEIO", t->name[0]) ? "an" : "a", t->name); }

static bool is_other_size(const Type *a, const Type *b);
static bool is_number(const Type *t) { return t->kind == TY_INT || t->kind == TY_FLOAT || t->kind == TY_DECIMAL; }

// The type without `?`.
static Type *plain(Type *t) { return t && t->kind == TY_OPTIONAL ? t->item : t; }

static Node *new_node(NodeKind kind, Loc loc) {
  Node *n = mem(sizeof *n);
  n->kind = kind;
  n->loc = loc;
  return n;
}

static Builtin find_builtin(const char *name) {
  for (size_t i = 0; i < sizeof builtins / sizeof *builtins; i++)
    if (!strcmp(builtins[i].name, name)) return builtins[i].builtin;
  return B_NONE;
}

bool builtin_name(TypeKind on, int i, const char **name, const char **usage) {
  static const char *const others[] = {"print(value)", "div(a, b)", "int(text)", "float(text)", "decimal(text)", "expect(condition)"};
  const int count = (int)(sizeof builtins / sizeof *builtins);
  if (on != TY_NOTHING) {
    for (int k = 0; k < METHOD_COUNT; k++)
      if (methods[k].on == on && !i--) return *name = methods[k].name, *usage = methods[k].usage, true;
    const Type type = {.kind = on};
    for (int k = 0; library_on(&type) && library_at(k); k++)
      if (!strcmp(library_at(k)->on, library_on(&type)) && library_on_value(library_at(k)) && !i--) return *name = library_at(k)->name, *usage = library_usage(library_at(k)), true;
    return false;
  }
  static const char *const waiting[][2] = {{"all", "let (a, b) = try await all(f(), g())"}, {"first", "let a = try await first(f(), g())"}, {"within", "let a = try await within(\"2 seconds\", f())"}, {"sleep", "await sleep(milliseconds)"}, {"parallel", "let results = await parallel(items, work)"}, {"background", "let job = background(() => work())"}, {"shared", "let total = shared(0)"}, {"input", "input(\"Your name? \")"}, {"bool", "bool(text)"}, {"string", "string(value)"}, {"round", "round(number, 2)"}, {"abs", "abs(number)"}, {"min", "min(a, b)"}, {"max", "max(a, b)"}};
  const int waiting_count = (int)(sizeof waiting / sizeof *waiting);
  if (i >= count + PAGE_PART_COUNT && i < count + PAGE_PART_COUNT + waiting_count) {
    i -= count + PAGE_PART_COUNT;
    return *name = waiting[i][0], *usage = waiting[i][1], true;
  }
  if (i < count) return *name = builtins[i].name, *usage = i < (int)(sizeof others / sizeof *others) ? others[i] : builtins[i].name, true;
  if (i >= count + PAGE_PART_COUNT) return false;
  return *name = page_parts[i - count].name, *usage = page_parts[i - count].usage, true;
}

// All functions, classes and enums, by name.
typedef struct Global Global;
struct Global {
  const char *name;
  Loc loc;
  int file; // where this name can be used. An imported name is also here for its new file
  Fn *fn;
  Class *class;
  Enum *choices;
  const Constant *constant;
  const Alias *alias;
  Global *next;
};
#define TABLE_SIZE 16384
static Global *globals[TABLE_SIZE];
static Var *variables[TABLE_SIZE];

static Global *find_global_in(int file, const char *name) {
  for (Global *g = globals[hash_text(name) % TABLE_SIZE]; g; g = g->next)
    if (g->file == file && !strcmp(g->name, name)) return g;
  return NULL;
}
static Global *find_global(const char *name) { return find_global_in(here, name); }

// Such as "line 5", or "line 5 of shop.an" for another file.
static const char *line_text(int pos) {
  int file = file_of(pos);
  return text_format(file == here ? "line %d" : "line %d of %s", line_of(pos), files[file].name);
}

// All errors, with the ones that are not shown because the same name was already reported.
static int repeated;
static int mistakes(void) { return error_count + repeated; }

// Is this the first time that this unknown name is found?
static bool is_new_mistake(const char *name) {
  for (int i = 0; i < unknown_count; i++)
    if (!strcmp(unknown[i], name)) return repeated++, false;
  LIST_ADD(unknown, unknown_count, unknown_cap, name);
  return true;
}

static bool is_places(const Type *t);
static void check_word(const Node *n, const Input *in);
static bool is_asking;      // in `buttons != null`
static Node *in_place_loop; // the loop around the { } of a view, for its `continue`
static Fn **locals; // the functions inside the page or view that is checked now
static int local_count, local_cap;

static Fn *find_fn(const char *name) {
  for (int i = 0; i < local_count; i++)
    if (!strcmp(locals[i]->name, name)) return locals[i];
  Global *g = find_global(name);
  return g ? g->fn : NULL;
}
// Code outside functions is kept in a function called `main`, but the program cannot call it.
static Fn *find_fn_to_use(const char *name) { Fn *fn = find_fn(name); return fn && fn->is_loose ? NULL : fn; }
static Class *find_class(const char *name) { Global *g = find_global(name); return g ? g->class : NULL; }
static Enum *find_enum(const char *name) { Global *g = find_global(name); return g ? g->choices : NULL; }

static Field *find_field(const Class *c, const char *name) {
  for (int i = 0; i < c->field_count; i++)
    if (!strcmp(c->fields[i]->name, name)) return c->fields[i];
  return NULL;
}

// Ready code that an interface of this class has for a function. `not_in` is skipped.
static Fn *find_ready(const Class *c, const char *name, const Class *not_in) {
  for (; c; c = c->parent)
    for (int i = 0; c->interfaces && i < c->interface_count; i++)
      for (int k = 0; c->interfaces[i] != not_in && k < c->interfaces[i]->method_count; k++)
        if (c->interfaces[i]->methods[k]->body && !strcmp(c->interfaces[i]->methods[k]->name, name)) return c->interfaces[i]->methods[k];
  return NULL;
}

Fn *find_method(const Class *c, const char *name) {
  for (const Class *from = c; from; from = from->parent)
    for (int i = 0; i < from->method_count; i++)
      if (!strcmp(from->methods[i]->name, name)) return from->methods[i];
  return find_ready(c, name, NULL);
}

// Is this a name from code outside all functions, used inside a function?
static bool is_loose_name(const char *name) {
  Fn *start = find_fn("main");
  if (!start || !start->is_loose || start == current) return false;
  for (int i = 0; i < start->body->item_count; i++) {
    const Node *line = start->body->items[i];
    if (line->kind == N_LET && !strcmp(line->name, name)) return true;
    for (int k = 0; line->kind == N_LET_GROUP && k < line->item_count; k++)
      if (!strcmp(line->items[k]->name, name)) return true;
  }
  return false;
}

#define LOOSE_HELP "It is made outside all functions. Give it to this function as an input, or, if it never changes, make it with `const` instead of `let`."

static bool no_variables; // set while the value of a constant is checked
static Var *find_var(const char *name) {
  if (no_variables) return NULL;
  for (Var *v = variables[hash_text(name) % TABLE_SIZE]; v; v = v->next)
    if (!strcmp(v->name, name)) return v;
  return NULL;
}

// Forgets the names that were made after there were `count`.
static void end_names(int count) {
  while (name_count > count) {
    Var *v = names[--name_count];
    if (!v->used && v->name[0] != '_' && (v->kind == VAR_LET || v->kind == VAR_VAR) && !v->is_optional_name)
      warn_at(v->loc, "Remove it, or start its name with `_` to keep it.", "`%s` is never used", v->name);
    variables[v->place] = v->next;
  }
}

// ---------- "Did you mean" ----------

static int distance(const char *a, const char *b) {
  int la = (int)strlen(a), lb = (int)strlen(b), row[32], above[32] = {0}; // above: two rows back, for two letters that changed places
  if (la > 30 || lb > 30) return 99;
  for (int j = 0; j <= lb; j++) row[j] = j;
  for (int i = 1; i <= la; i++) {
    int corner = row[0], older[32];
    memcpy(older, row, sizeof older);
    row[0] = i;
    for (int j = 1; j <= lb; j++) {
      int change = corner + (a[i - 1] != b[j - 1]), best = row[j] < row[j - 1] ? row[j] + 1 : row[j - 1] + 1;
      corner = row[j];
      row[j] = change < best ? change : best;
      if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && above[j - 2] + 1 < row[j]) row[j] = above[j - 2] + 1;
    }
    memcpy(above, older, sizeof above);
  }
  return row[lb];
}

void closer(const char *name, const char *candidate, const char **best, int *best_distance) {
  int d = distance(name, candidate);
  if (*best && d == *best_distance && strcmp(*best, candidate)) closest_is_alone = false;
  if (d < *best_distance) *best = candidate, *best_distance = d, closest_is_alone = true;
}

static const Fn *top_level; // set while the lines directly inside this function are checked

static bool is_here(Loc loc) { return file_of(loc.pos) == here; }

// Can this file import something from there? Inside a package, only from its main file.
static bool is_offered(Loc loc) {
  int file = file_of(loc.pos);
  if (file == here || !in_package(file)) return file != here;
  for (int i = 0; i < program->import_count; i++)
    if (program->imports[i].file == here && program->imports[i].door == file) return true;
  return package_top(here) == package_top(file) && package_top(file) && !strncmp(files[here].name, files[file].name, package_top(file));
}

// Another file has this name, but this file did not import it.
static const char *import_help(const char *name) {
  for (int i = 0; i < program->import_count; i++)
    if (program->imports[i].file == here && !strcmp(program->imports[i].own, name) && strcmp(program->imports[i].name, name)) return text_format("This file imports it with another name: %s", program->imports[i].name);
  for (int i = 0; i < program->fn_count; i++)
    if (is_offered(program->fns[i]->loc) && program->fns[i]->is_exported && !strcmp(program->fns[i]->name, name)) return text_format("It is in %s. Add it to an `import` at the top of this file.", package_called(file_of(program->fns[i]->loc.pos)));
  for (int i = 0; i < program->class_count; i++)
    if (is_offered(program->classes[i]->loc) && program->classes[i]->is_exported && !strcmp(program->classes[i]->name, name)) return text_format("It is in %s. Add it to an `import` at the top of this file.", package_called(file_of(program->classes[i]->loc.pos)));
  for (int i = 0; i < program->enum_count; i++)
    if (is_offered(program->enums[i]->loc) && program->enums[i]->is_exported && !strcmp(program->enums[i]->name, name)) return text_format("It is in %s. Add it to an `import` at the top of this file.", package_called(file_of(program->enums[i]->loc.pos)));
  for (int i = 0; i < program->group_count; i++) {
    const Group *g = program->groups[i];
    bool known = g->file == here && !strcmp(g->name, name);
    for (int k = 0; k < program->import_count; k++) known |= program->imports[k].file == here && program->imports[k].from == g->file && !strcmp(program->imports[k].name, name) && !strcmp(program->imports[k].own, g->name);
    if (known) return text_format("It is a group of addresses, not a value. Use it like: group %s { page \"/\" () { } }", name);
  }
  Loc loc = {0};
  for (int i = 0; i < program->alias_count; i++) if (program->aliases[i]->is_exported && !strcmp(program->aliases[i]->name, name)) loc = program->aliases[i]->loc;
  for (int i = 0; i < program->constant_count; i++) if (program->constants[i]->is_exported && !strcmp(program->constants[i]->name, name)) loc = program->constants[i]->loc;
  for (int i = 0; i < program->generic_fn_count; i++) if (program->generic_fns[i]->is_exported && !strcmp(program->generic_fns[i]->name, name)) loc = program->generic_fns[i]->loc;
  for (int i = 0; i < program->generic_class_count; i++) if (program->generic_classes[i]->is_exported && !strcmp(program->generic_classes[i]->name, name)) loc = program->generic_classes[i]->loc;
  if (loc.len && is_offered(loc)) return text_format("It is in %s. Add it to an `import` at the top of this file.", package_called(file_of(loc.pos)));
  return NULL;
}

static const char *own_help(const char *name, const Type *t); // check_methods.h
static void closer_own(const char *name, const Type *t, const char **best, int *limit);

static const char *did_you_mean(const char *name, bool function) {
  const char *best = import_help(name), *word = function ? help_for_call(name) : help_for_name(name);
  int limit = strlen(name) <= 3 ? 2 : 3;
  if (best) return best;
  if (!best) best = own_help(name, NULL);
  if (best) return best;
  if (function && other_name_help(NULL, name)) return other_name_help(NULL, name);
  if (word) return word;
  for (int i = 0; i < program->import_count; i++)
    if (program->imports[i].file == here) closer(name, program->imports[i].name, &best, &limit);
  if (function) {
    for (int i = 0; is_in(true) && screen_parts[i].name; i++) closer(name, screen_parts[i].name, &best, &limit);
    for (size_t i = 0; i < sizeof builtins / sizeof *builtins; i++) closer(name, builtins[i].name, &best, &limit);
    for (int i = 0; i < program->fn_count; i++) if (is_here(program->fns[i]->loc)) closer(name, program->fns[i]->name, &best, &limit);
    for (int i = 0; i < program->class_count; i++) if (is_here(program->classes[i]->loc)) closer(name, program->classes[i]->name, &best, &limit);
    for (int i = 0; i < program->generic_fn_count; i++) if (is_here(program->generic_fns[i]->loc)) closer(name, program->generic_fns[i]->name, &best, &limit);
    for (int i = 0; i < program->generic_class_count; i++) if (is_here(program->generic_classes[i]->loc)) closer(name, program->generic_classes[i]->name, &best, &limit);
  } else {
    for (int i = 0; i < name_count; i++) closer(name, names[i]->name, &best, &limit);
    for (int i = 0; i < program->constant_count; i++) if (is_here(program->constants[i]->loc)) closer(name, program->constants[i]->name, &best, &limit);
    for (int i = 0; i < program->enum_count; i++) if (is_here(program->enums[i]->loc)) closer(name, program->enums[i]->name, &best, &limit);
  }
  return best ? text_format("Did you mean `%s`?", best) : NULL;
}

// `let x = x + 1`, or a short function that calls itself.
static const char *being_made_help(const char *name) {
  if (!being_made || strcmp(being_made, name)) return NULL;
  if (current && current->inner_name) return "A function inside another function cannot use its own name. Move it outside.";
  return current && current->is_short ? "A short function cannot use its own name. Make a normal function with `fn`." : "It is made on this line, so its own value cannot be used yet.";
}

// The same, for what comes after a `.`
static const char *did_you_mean_member(const char *name, const Type *t) {
  const char *best = NULL;
  int limit = strlen(name) <= 3 ? 2 : 3;
  if (own_help(name, t)) return own_help(name, t);
  if (other_name_help(library_on(t), name)) return other_name_help(library_on(t), name);
  if (help_for_member(name, t)) return help_for_member(name, t);
  for (int i = 0; i < METHOD_COUNT; i++)
    if (methods[i].on == t->kind) closer(name, methods[i].name, &best, &limit);
  for (int i = 0; library_at(i); i++)
    if (library_on(t) && !strcmp(library_at(i)->on, library_on(t)) && library_on_value(library_at(i))) closer(name, library_at(i)->name, &best, &limit);
  for (const Class *c = t->kind == TY_CLASS ? t->class : NULL; c; c = c->parent) {
    for (int i = 0; i < c->field_count; i++) closer(name, c->fields[i]->name, &best, &limit);
    for (int i = 0; i < c->method_count; i++) closer(name, c->methods[i]->name, &best, &limit);
  }
  closer_own(name, t, &best, &limit);
  if (!best) return own_help(name, t);
  return text_format("Did you mean `%s`?", best);
}

// ---------- Names ----------

static const Node *each_loop; // the loop over a function with `yield` that is checked now

static Var *declare(const char *name, Loc loc, Type *type, VarKind kind) {
  Var *old = find_var(name);
  if (old) error_at(loc, kind == VAR_LET || kind == VAR_VAR ? text_format("Choose another name. To change a `var`, write: %s = ...", name) : "Choose another name.",
                    "`%s` already exists. It was made on %s", name, line_text(old->loc.pos));
  else if (find_builtin(name) || find_fn(name)) error_at(loc, "Choose another name.", "`%s` is already the name of a function", name);
  else if (find_class(name) || find_enum(name)) error_at(loc, "Choose another name.", "`%s` is already the name of %s", name, find_enum(name) ? "an enum" : "a class");
  else if (find_global(name) && find_global(name)->constant) error_at(loc, "Choose another name.", "`%s` is already the name of a constant", name);
  Var *var = mem(sizeof *var);
  int place = (int)(hash_text(name) % TABLE_SIZE);
  *var = (Var){.name = name, .type = type, .kind = kind, .id = next_id++, .loc = loc, .owner = current, .in = each_loop, .next = variables[place], .place = place};
  variables[place] = var;
  LIST_ADD(names, name_count, name_cap, var);
  return var;
}

// Remembers that every short function between here and the variable needs it.
static void use_kept(Var *var); // these are in work_check.h
static void check_step(Node *n);
static const Node *now_step; // the step of a task that is checked now
static const Fn *step_fn;
static void use_var(Var *var) {
  use_kept(var);
  if (var->window) var = var->window->this_var;
  for (Fn *fn = current; fn && fn != var->owner; fn = fn->outer) {
    bool known = false;
    for (int i = 0; i < fn->capture_count; i++) known |= fn->captures[i] == var;
    if (!known) LIST_ADD(fn->captures, fn->capture_count, fn->capture_cap, var);
  }
}

// ---------- What is known to be not null ----------
// `if x != null` makes x safe. Setting x can make it unsafe again. When two ways through the
// program meet, a name is only safe when it was safe on both.

// `if x is Circle` is kept in the same list: then `as` is what x is known to be. Each name has at most one of those.

typedef struct Safe Safe;
struct Safe {
  Var *var;
  Type *as; // NULL: only known to be not null
  Safe *next;
};
static Safe *safe_names; // never changed in place, so it can be kept and put back

static bool is_safe(const Var *var) {
  if (var->type->kind == TY_OPTIONAL)
    for (Safe *s = safe_names; s; s = s->next)
      if (s->var == var && !s->as) return true;
  return false;
}

// The type that a name has here.
static Type *known_type(const Var *var) {
  for (Safe *s = safe_names; s; s = s->next)
    if (s->var == var && s->as) return s->as;
  return is_safe(var) ? var->type->item : var->type;
}

static Safe *add_safe(Var *var, Type *as, Safe *next) {
  Safe *s = mem(sizeof *s);
  *s = (Safe){var, as, next};
  return s;
}

static void make_safe(Var *var) {
  if (var->type->kind == TY_OPTIONAL && !is_safe(var)) safe_names = add_safe(var, NULL, safe_names);
}

// After `x is Circle`.
static void make_known(Var *var, Type *as) {
  make_safe(var);
  Type *known = known_type(var);
  if (known == as || fits_type(known, as)) return; // it says nothing new
  Safe *left = NULL;
  for (Safe *s = safe_names; s; s = s->next)
    if (s->var != var || !s->as) left = add_safe(s->var, s->as, left);
  safe_names = add_safe(var, as, left);
}

static void make_unsafe(const Var *var) {
  bool found = false;
  for (Safe *s = safe_names; s && !found; s = s->next) found = s->var == var;
  if (!found) return;
  Safe *left = NULL;
  for (Safe *s = safe_names; s; s = s->next)
    if (s->var != var) left = add_safe(s->var, s->as, left);
  safe_names = left;
}

// Keeps only what is also safe in `other`.
static void safe_in_both(Safe *other) {
  if (safe_names == other) return;
  Safe *both = NULL;
  for (Safe *s = other; s; s = s->next) if (!s->as) s->var->marked = true;
  for (Safe *s = safe_names; s; s = s->next) {
    bool same = !s->as && s->var->marked;
    for (Safe *o = other; s->as && o && !same; o = o->next) same = o->var == s->var && o->as == s->as;
    if (same) both = add_safe(s->var, s->as, both);
  }
  for (Safe *s = other; s; s = s->next) s->var->marked = false;
  safe_names = both;
}

// Setting a name anywhere inside `n` makes it unsafe.
static void forget_changed(Node *n) {
  if (!n || !safe_names) return;
  Var *var = n->kind == N_SET && n->b->kind == N_NAME ? find_var(n->b->name) : NULL;
  if (var) make_unsafe(var);
  forget_changed(n->a);
  forget_changed(n->b);
  forget_changed(n->c);
  for (int i = 0; i < n->item_count; i++) forget_changed(n->items[i]);
  for (int i = 0; i < n->arg_count; i++) forget_changed(n->args[i].value);
  for (int i = 0; i < n->arm_count; i++) forget_changed(n->arms[i].body);
}

static bool is_null(const Node *n) { return n->kind == N_NULL || (n->kind == N_CONVERT && n->a->kind == N_NULL); }

static void learn_union(const Node *condition, bool result);

static void learn_part(Node *condition, bool result) {
  if (condition->kind == N_NOT) learn_part(condition->a, !result);
  if (condition->kind == N_IS && result && condition->class && condition->a->kind == N_NAME && condition->a->var) make_known(condition->a->var, condition->class->type);
  if (condition->kind == N_IS && condition->flag) learn_union(condition, result);
  if (condition->kind != N_BINARY) return;
  if (condition->op == (result ? T_AND : T_OR)) {
    learn_part(condition->a, result);
    learn_part(condition->b, result);
  } else if (condition->op == (result ? T_NE : T_EQ)) {
    Node *other = is_null(condition->b) ? condition->a : is_null(condition->a) ? condition->b : NULL;
    if (other && other->kind == N_NAME && other->var) make_safe(other->var);
  }
}

static void learn(Node *condition, bool result) {
  learn_part(condition, result);
  forget_changed(condition);
}

// ---------- Values ----------

static const char *source_of(const Node *n) {
  if (n->loc.len > 30 || memchr(source.text + n->loc.pos, '\n', (size_t)n->loc.len)) return "value";
  return text_copy(source.text + n->loc.pos, (size_t)n->loc.len);
}

static const char *null_help(const Node *n) {
  if (n->kind == N_NAME) return text_format("Check it first: if %s != null { ... }. Or give another value: %s ?? ...", n->name, n->name);
  return "Save it with `let` and check it: if value != null { ... }. Or give another value with `??`.";
}

static void may_be_null(const Node *n) {
  if (n->type->kind == TY_NULL) error_at(n->loc, NULL, "This is always `null`");
  else error_at(n->loc, null_help(n), "This may be `null`, so it cannot be used like this");
}

#include "check_union.h"

// Makes sure `n` can be used as `want`, and changes its type when needed.
// ---------- type Percent = int min 0 max 100 ----------

static Type *check_needed(Node *n, Type *want);
static void require(Node *n, Type *want);
static void can_fail(Node *n, const char *what);

static bool is_email(const char *text, int64_t len) {
  const char *p = text, *end = p + len, *at = memchr(p, '@', (size_t)len);
  if (!at || at == p || at - p > 64 || len > 254 || *p == '.' || at[-1] == '.') return false;
  for (const char *q = p; q < at; q++) {
    char low = (char)(*q >= 'A' && *q <= 'Z' ? *q + 32 : *q);
    if (!((low >= 'a' && low <= 'z') || (*q >= '0' && *q <= '9') || (*q && strchr(".!#$%&'*+/=?^_`{|}~-", *q))) || (*q == '.' && q[1] == '.')) return false;
  }
  int parts = 0;
  for (const char *start = at + 1, *q = start;; q++) {
    if (q == end || *q == '.') {
      if (q == start || q - start > 63 || *start == '-' || q[-1] == '-') return false;
      parts++;
      if (q == end) return parts > 1;
      start = q + 1;
      continue;
    }
    char low = (char)(*q >= 'A' && *q <= 'Z' ? *q + 32 : *q);
    if (!((low >= 'a' && low <= 'z') || (*q >= '0' && *q <= '9') || *q == '-')) return false;
  }
}


// Is it written in the code? Then the compiler can check the rules.
static const Node *written_value(const Node *n, bool *minus) {
  *minus = false;
  while (n->kind == N_CONVERT || n->kind == N_NEGATE) *minus ^= n->kind == N_NEGATE, n = n->a;
  if (n->kind == N_STRING && !*minus) return !n->item_count ? n : n->item_count == 1 && n->items[0]->kind == N_TEXT ? n->items[0] : NULL;
  return n->kind == N_INT || n->kind == N_FLOAT || (n->kind == N_TEXT && !*minus) ? n : NULL;
}

// What the value must be, or NULL when it follows the rules.
static const char *broken_rule(const Node *v, bool minus, const Rules *r, bool is_text) {
  unsigned __int128 digits = 0;
  __int128 n;
  const char *text = v->kind == N_TEXT ? v->name : "";
  if (is_text) {
    if (r->email && !is_email(text, (int64_t)strlen(text))) return "must be an email address, such as name@example.com";
    n = 0;
    for (const char *p = text; *p; p++) n += ((unsigned char)*p & 0xC0) != 0x80;
    n *= 1000000000000;
    static char room[400];
    const char *wrong = an_rule_text(r->text, r->words, r->from, r->until, text, (int64_t)strlen(text), room, sizeof room);
    if (wrong) return text_format("%s", wrong);
    if (r->min && !text[strspn(text, " \t\r\n\v\f")] && strspn(r->min, "0") != strlen(r->min)) return "cannot be empty";
  } else {
    if (!parse_decimal(v->name, &digits)) return NULL; // there is a message already
    n = minus ? -(__int128)digits : (__int128)digits;
  }
  if (r->step && !is_text) {
    unsigned __int128 step, low = 0;
    if (parse_decimal(r->step, &step) && (!r->min || parse_decimal(r->min, &low)) && (n - (r->min_minus ? -(__int128)low : (__int128)low)) % (__int128)step) return text_format("must go in steps of %s", r->step);
  }
  for (int i = 0; i < 2; i++) {
    const char *limit = i ? r->max : r->min;
    unsigned __int128 d;
    if (!limit || !parse_decimal(limit, &d)) continue;
    __int128 most = (i ? r->max_minus : r->min_minus) ? -(__int128)d : (__int128)d;
    if (i ? n > most : n < most) return text_format(is_text ? "must have at %s %s%s letters" : "must be at %s %s%s", i ? "most" : "least", (i ? r->max_minus : r->min_minus) ? "-" : "", limit);
  }
  return NULL;
}

// A number or text in the code, where a type with rules is wanted. False: it is not written there.
static bool fits_rules(Node *n, Type *ruled) {
  bool minus;
  const Node *v = written_value(n, &minus);
  if (!v || !n->type || n->type->kind != ruled->kind) return false;
  const char *problem = broken_rule(v, minus, ruled->rules, ruled->kind == TY_STRING);
  if (problem) error_at(n->loc, NULL, "This %s, because it is `%s`", problem, ruled->name);
  return true;
}

// order.percent ?? -1: the other value may also be one that breaks the rules. Then all of it is a plain number.
static Type *or_bare(const Node *n, Type *t) {
  bool minus;
  Type *ruled = plain(t);
  const Node *v = ruled && ruled->rules ? written_value(n, &minus) : NULL;
  return v && (v->kind == N_TEXT || v->kind == N_STRING) == (ruled->kind == TY_STRING) && !broken_rule(v, minus, ruled->rules, ruled->kind == TY_STRING) ? t : without_rules(t);
}

// After a calculation it is a plain number again: Percent + Percent can be more than 100.
static Type *after_rules(const Node *n, Type *t) {
  if (without_rules(t) == t) return t;
  if (n->kind == N_BINARY || n->kind == N_NEGATE || (n->kind == N_CALL && n->builtin) || (n->kind == N_DB && n->op != DB_ONE)) return without_rules(t);
  bool holds = n->kind == N_LIBRARY && n->lib && (!strcmp(n->lib->on, "list") || !strcmp(n->lib->on, "map") || !strcmp(n->lib->on, "set")) && strcmp(n->lib->name, "sum") && strcmp(n->lib->name, "average");
  return n->kind == N_LIBRARY && !holds ? without_rules(t) : t;
}

// Percent.from(n)
static Type *check_ruled(Node *n) {
  Type *want = n->declared->bare;
  check_needed(n->a, want);
  require(n->a, want);
  can_fail(n, text_format("`%s.from`", n->declared->name));
  return n->declared;
}

static void require(Node *n, Type *want) {
  Type *is = n->type;
  if (is == want || has_error(is) || has_error(want)) return;
  if (fits_type(is, want) || goes_into(is, want)) {
    Node *inner = mem(sizeof *inner);
    *inner = *n;
    *n = (Node){.kind = N_CONVERT, .loc = inner->loc, .type = want, .a = inner};
    return;
  }
  const char *help = NULL;
  Type *ruled = plain(want);
  if (ruled->rules && fits_rules(n, ruled)) {
    n->type = ruled;
    require(n, want);
    return;
  }
  if (ruled->rules && fits_type(is, ruled->bare)) {
    error_at(n->loc, text_format("Check it first, because it can be any `%s`: try %s.from(%s)", ruled->bare->name, ruled->name, source_of(n)), "This must be `%s`, but it is `%s`", want->name, is->name);
    return;
  }
  if (is->kind == TY_NULL) {
    error_at(n->loc, is_union(want) ? text_format("Add `null` to its type: %s | null", want->name) : text_format("Only a type with `?` can be null, like `%s?`.", want->name), "This must be `%s`, so it cannot be `null`", want->name);
    return;
  }
  if (is->kind == TY_OPTIONAL && fits_type(is->item, want)) {
    error_at(n->loc, null_help(n), "This must be `%s`, but it may be `null`", want->name);
    return;
  }
  if (need_one_type(n, want)) return;
  Type *simple = plain(want);
  if (is_many(want) && !is_many(is)) help = text_format("Write all values, like: (%.*s)", want->class->field_count * 3 - 2, "a, b, c, d, e");
  else if (simple->kind == TY_INT && n->kind == N_BINARY && n->op == '/') help = "`/` can give a part after the point. For whole numbers, use div(a, b).";
  else if (is_number(simple) && is_number(is)) help = text_format("Convert it: %s(%s)", simple->name, source_of(n));
  else if (is_number(simple) && is->kind == TY_STRING) help = text_format("Read the number from the text: %s(%s)", simple->name, source_of(n));
  else if (simple->kind == TY_HTML && (is_number(is) || is->kind == TY_STRING || is->kind == TY_BOOL)) help = text_format("Put it inside html: html\"{%s}\". This also makes it safe.", source_of(n));
  else if (simple->kind == TY_BOOL && is->kind == TY_STRING) help = text_format("Compare it, like: %s != \"\"", source_of(n));
  else if (simple->kind == TY_BOOL && is_number(is)) help = text_format("Compare it, like: %s != 0", source_of(n));
  else if (simple->kind == TY_SET && is->kind == TY_LIST && is->item == simple->item) help = text_format("Make a set of it: Set(%s)", source_of(n));
  else if (is_other_size(is, simple)) help = text_format("Make a new list of it: [...%s]", source_of(n));
  else if (simple->kind == TY_LIST && is->kind == TY_SET && is->item == simple->item) help = text_format("Make a list of it: %s.toList()", source_of(n));
  else if (simple->kind == TY_BOOL && (is->kind == TY_LIST || is->kind == TY_MAP || is->kind == TY_SET)) help = text_format("Compare its length, like: %s.length > 0", source_of(n));
  else if (simple->kind == TY_BOOL && is->kind == TY_OPTIONAL) help = text_format("To see if there is a value, write: %s != null. To use another value, write: %s ?? ...", source_of(n), source_of(n));
  else if (simple->kind == TY_STRING && is->kind == TY_BYTES) help = text_format("If it holds text, write: try %s.toText()", source_of(n));
  else if (simple->kind == TY_BYTES && is->kind == TY_STRING) help = text_format("Turn the text into bytes: %s.toBytes()", source_of(n));
  else if (simple->kind == TY_STRING && can_show(is) && is->kind != TY_NOTHING) help = text_format("Turn it into text: \"{%s}\"", source_of(n));
  else if (simple->kind == TY_FN && is->kind == TY_FN && is->is_async && !simple->is_async) help = text_format("This function takes time, so the type must start with `async`: async %s", simple->name);
  else if (simple->kind == TY_FN && is->kind == TY_FN && is->fails && !simple->fails) help = text_format("This function can fail, so the type must end with `fails`: %s fails. Or handle the error inside the function with `catch`.", simple->name);
  else if (simple->kind == TY_FN && is->kind != TY_FN) help = n->kind == N_CALL || n->kind == N_METHOD || n->kind == N_CALL_VALUE ? text_format("This calls the function right now. To call it later, write: () => %s", source_of(n)) : NULL;
  else if (is->kind == TY_FN && n->kind == N_FN_VALUE) help = text_format("To call it, write: %s(...)", n->name);
  else if (simple->kind == TY_CLASS && simple->class->is_interface && is->kind == TY_CLASS) help = text_format("Write: class %s implements %s", is->name, simple->name);
  error_at(n->loc, help, "This must be `%s`, but it is `%s`", want->name, is->name);
}

// Checks something that must give a value.
static Type *check_needed(Node *n, Type *want) {
  Type *t = check_value(n, want);
  if (t->kind == TY_NOTHING) {
    bool wants_fn = want && plain(want)->kind == TY_FN;
    error_at(n->loc, wants_fn ? text_format("This calls the function right now. To call it later, write: () => %s", source_of(n)) : n->kind == N_CALL && n->name && !strcmp(n->name, "input") ? "On a page, `input` only shows a text box. The answer comes as an input of an `api`, or with `bind` in a live screen. Only a program in the terminal can write: let name = input(\"Your name? \")" : NULL, "This gives nothing back, so it cannot be used as a value");
    n->type = t = &type_error;
  }
  return t;
}

static bool leaves(const Node *n) {
  switch (n->kind) {
    case N_RETURN: case N_BREAK: case N_CONTINUE: case N_FAIL: return true;
    case N_STEP: return leaves(n->b);
    case N_EXPR: return (n->a->kind == N_IF || n->a->kind == N_MATCH) && leaves(n->a);
    case N_IF: return n->c && leaves(n->b) && leaves(n->c);
    case N_MATCH:
      for (int i = 0; i < n->arm_count; i++)
        if (!leaves(n->arms[i].body)) return false;
      return n->arm_count > 0;
    case N_WHILE: return n->a->kind == N_BOOL && n->a->flag && !n->flag;
    case N_TRY_BLOCK: return leaves(n->b) && leaves(n->c);
    case N_BLOCK:
      for (int i = 0; i < n->item_count; i++)
        if (leaves(n->items[i])) return true;
      return false;
    default: return false;
  }
}

static void warn_never_runs(const Node *block) {
  for (int i = 0; i + 1 < block->item_count; i++)
    if (leaves(block->items[i])) {
      warn_at(block->items[i + 1]->loc, "Remove it, or move it up.", "This line never runs, because the code before it always leaves");
      return;
    }
}

// The parts of an `if` or `match` are blocks.
static int part_count(const Node *n) { return n->kind == N_MATCH ? n->arm_count : n->c ? 2 : 1; }
static Node *part(const Node *n, int i) { return n->kind == N_MATCH ? n->arms[i].body : i ? n->c : n->b; }

// The value that a block gives, or NULL.
static Node *part_end(const Node *block) {
  const Node *last = block->item_count ? block->items[block->item_count - 1] : NULL;
  return last && last->kind == N_EXPR && !leaves(last) ? last->a : NULL;
}

// Numbers written in the code can take the type that is needed around them.
// 1: not a written number. 2: a whole number. 3: a number with a point.
static int written(Node *n) {
  if (n->written) return n->written;
  int a, b;
  Node *end;
  const Constant *constant;
  switch (n->kind) {
    case N_NAME: // a constant without a type is like the number itself
      a = n->written = 1; // also the end for a constant that needs itself
      if ((constant = find_constant(n->name)) && !constant->type) {
        int file = here;
        here = file_of(constant->loc.pos);
        a = written(constant->value);
        here = file;
      }
      break;
    case N_IF: case N_MATCH: // every part that gives a value must end with a written number
      a = 0;
      for (int i = 0; i < part_count(n) && a != 1; i++) {
        if (leaves(part(n, i))) continue;
        end = part_end(part(n, i));
        b = end ? written(end) : 1;
        a = b == 1 ? 1 : a > b ? a : b;
      }
      if (!a || (n->kind == N_IF && !n->c)) a = 1;
      break;
    case N_INT: a = 2; break;
    case N_FLOAT: a = 3; break;
    case N_NEGATE: a = written(n->a); break;
    case N_BINARY:
      // `%` is only for ints, so it cannot take another type.
      a = strchr("+-*/", n->op < 128 ? n->op : '=') ? written(n->a) : 1;
      b = a > 1 ? written(n->b) : 1;
      a = b == 1 ? 1 : a > b ? a : b;
      if (a == 2 && n->op == '/') a = 3;
      break;
    default: a = 1;
  }
  return n->written = (signed char)a;
}

static bool is_written_number(Node *n) { return written(n) > 1; }
static bool has_point(Node *n) { return written(n) == 3; }

// Gives another type to a written number that was already checked.
static void change_written(Node *n, Type *type) {
  switch (n->kind) {
    case N_INT: case N_FLOAT: check_value(n, type); return;
    case N_NEGATE: change_written(n->a, type); break;
    case N_BINARY:
      change_written(n->a, type);
      change_written(n->b, type);
      break;
    default:
      for (int i = 0; i < part_count(n); i++) {
        Node *block = part(n, i);
        if (leaves(block)) continue;
        change_written(part_end(block), type);
        block->items[block->item_count - 1]->type = block->type = type;
      }
  }
  n->type = type;
}

// The type that written numbers get when the code around them does not decide it.
static Type *written_type(Node *n, Type *want) {
  Type *simple = is_union(plain(want)) ? type_for_value(n, plain(want)) : plain(want);
  if (!is_written_number(n) || (simple && (simple->rules || simple->kind == TY_FLOAT || simple->kind == TY_DECIMAL))) return simple ? simple : want;
  return has_point(n) ? &type_float : &type_int;
}

// Turning a value into text.
static void require_text(Node *n) {
  Type *t = n->type;
  if (has_error(t) || can_show(t)) return;
  if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) {
    error_at(n->loc, "Choose what to show instead, like: name ?? \"nobody\"", "This may be `null`, so it cannot be shown as text");
  } else if (t->kind == TY_HTML) {
    error_at(n->loc, "Write html before the text: html\"...\". In a page, show it with raw(...).", "`html` cannot be used in plain text");
  } else if (t->kind == TY_FN) {
    error_at(n->loc, n->kind == N_FN_VALUE ? text_format("To call it, write: %s(...)", n->name) : NULL, "A function cannot be shown as text");
  } else if (t->kind == TY_BYTES) {
    error_at(n->loc, text_format("If it holds text, write: try %s.toText(). To see its size, write: %s.length", source_of(n), source_of(n)), "`bytes` cannot be shown as text");
  } else {
    const char *field = t->kind == TY_CLASS && t->class == &json_class ? "text ?? \"none\"" : NULL;
    for (int i = 0; t->kind == TY_CLASS && !field && i < t->class->field_count; i++)
      if (!t->class->fields[i]->is_private && !t->class->fields[i]->is_secret) field = t->class->fields[i]->name;
    error_at(n->loc, field ? text_format("Show one of its fields, like: %s.%s", n->kind == N_NAME ? n->name : "it", field) : NULL, "`%s` cannot be shown as text", t->name);
  }
}

static Fn *find_sign(const Type *t, int op); // check_methods.h
static Type *use_sign(Node *n, Type *t, bool compares);
static Type *wrong_side(Node *n, bool compares);

static void check_pair(Node *n, Type *want) {
  if (n->op == '%') want = &type_int;
  bool a = is_written_number(n->a), b = is_written_number(n->b);
  if (a && b) {
    Type *simple = plain(want);
    Type *both = simple && (simple->kind == TY_FLOAT || simple->kind == TY_DECIMAL) ? simple : has_point(n->a) || has_point(n->b) ? &type_float : &type_int;
    check_needed(n->a, both);
    check_needed(n->b, both);
  } else if (a) {
    Type *t = without_rules(check_needed(n->b, want));
    check_needed(n->a, t);
  } else {
    Type *t = without_rules(check_needed(n->a, want));
    Fn *sign = find_sign(t, n->op);
    check_needed(n->b, sign ? sign->inputs[0].type : b || !want ? t : want);
  }
}

static const char *op_text(int op) {
  switch (op) {
    case T_EQ: return "==";
    case T_NE: return "!=";
    case T_LE: return "<=";
    case T_GE: return ">=";
    case T_AND: return "&&";
    case T_OR: return "||";
    case T_SHL: return "<<";
    case T_SHR: return ">>";
    default: return text_format("%c", op);
  }
}

static void check_condition(Node *n) {
  check_needed(n, &type_bool);
  require(n, &type_bool);
}

static void check_equality(Node *n) {
  Node *a = n->a, *b = n->b;
  if (is_null(a) && is_null(b)) {
    error_at(n->loc, NULL, "This compares `null` with `null`");
    return;
  }
  if (is_null(a) || is_null(b)) {
    Node *other = is_null(a) ? b : a;
    // A name that is known to be safe may be checked again.
    if (other->kind == N_NAME && other->var) other->type = other->var->type;
    if (other->type->kind == TY_OPTIONAL) require(is_null(a) ? a : b, other->type);
    else if (!has_error(other->type)) error_at(n->loc, "Only a type with `?` can be null.", "This is `%s`, so it is never `null`", other->type->name);
    return;
  }
  for (int i = 0; i < 2; i++) { // kind == "smal"
    const Node *name = i ? b : a;
    if (name->kind == N_NAME && name->var && name->var->choices) check_choice(i ? a : b, name->name, name->var->choices);
  }
  Type *t = shared_type(a->type, b->type);
  if (!t) {
    const char *help = NULL;
    Type *x = plain(a->type), *y = plain(b->type);
    if (is_number(x) && is_number(y)) {
      bool change_a = x->kind == TY_INT || (x->kind == TY_FLOAT && y->kind == TY_DECIMAL);
      help = text_format("Convert one side: %s(%s)", (change_a ? y : x)->name, source_of(change_a ? a : b));
    }
    error_at(n->loc, help, "`%s` needs both sides to have the same type, but they are `%s` and `%s`", op_text(n->op), a->type->name, b->type->name);
    return;
  }
  if (!can_compare(t)) error_at(n->loc, NULL, "Functions cannot be compared");
  require(a, t);
  require(b, t);
}

// "Total: " + price  becomes  "Total: {price}". False when it would not be readable.
static bool joined_text(const Node *n, Buf *out) {
  if (n->kind == N_BINARY && n->op == '+') return joined_text(n->a, out) && joined_text(n->b, out);
  const char *start = source.text + n->loc.pos;
  if (memchr(start, '\n', (size_t)n->loc.len) || n->loc.len > 60) return false;
  if (n->constant) buf_format(out, "{%.*s}", n->loc.len, start);
  else if (n->kind == N_STRING && *start == '"' && strncmp(start, "\"\"\"", 3)) buf_add(out, start + 1, (size_t)n->loc.len - 2);
  else if (n->kind == N_NAME || n->kind == N_FIELD || n->kind == N_METHOD || n->kind == N_CALL || n->kind == N_INDEX || (n->kind == N_STRING && *start != '"')) buf_format(out, "{%.*s}", n->loc.len, start);
  else return false;
  return out->len < 90;
}

static const char *join_help(const Node *n) {
  Buf b = {0};
  return joined_text(n, &b) ? text_format("Join text by putting values inside it: \"%s\"", b.data) : "Join text by putting values inside it, like: \"{first} {last}\"";
}

static bool is_bit_sign(int op) { return op == '&' || op == '|' || op == '^' || op == T_SHL || op == T_SHR; }

// a & b, a | b, a ^ b, a << b, a >> b, and ~a, which the parser writes as a ^ -1
static Type *check_bits(Node *n) {
  const char *sign = n->flag ? "~" : op_text(n->op);
  check_needed(n->a, &type_int);
  check_needed(n->b, &type_int);
  for (int i = 0; i < 2; i++) {
    Node *side = i ? n->b : n->a;
    Type *t = side->type;
    if (has_error(t)) return &type_int;
    if (t->kind == TY_INT) continue;
    if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) return may_be_null(side), &type_int;
    if (is_union(t)) return needs_one_type(side), &type_int;
    const char *help = t->kind == TY_BOOL ? n->flag ? "For \"not\", write !" : n->op == '&' ? "For \"and\", write &&" : n->op == '|' ? "For \"or\", write ||" : n->op == '^' ? "To see if two values are different, write !=" : NULL
      : t->kind == TY_FLOAT || t->kind == TY_DECIMAL ? text_format("Convert it: int(%s)", source_of(side)) : NULL;
    error_at(n->loc, help, "`%s` is only for whole numbers, but this is `%s`", sign, t->name);
    return &type_int;
  }
  return &type_int;
}

static Type *check_binary(Node *n, Type *want) {
  if (is_bit_sign(n->op)) return check_bits(n);
  if (n->op == T_AND || n->op == T_OR) {
    check_condition(n->a);
    Safe *before = safe_names;
    learn(n->a, n->op == T_AND);
    check_condition(n->b);
    safe_in_both(before);
    return &type_bool;
  }
  bool equality = n->op == T_EQ || n->op == T_NE;
  bool compares = equality || n->op == '<' || n->op == '>' || n->op == T_LE || n->op == T_GE;
  Node *outer = whole;
  if (n->op != '+') whole = NULL;
  else if (!whole) whole = n;
  Node *shown = whole;
  bool asking = is_asking;
  is_asking = equality && (n->a->kind == N_NULL || n->b->kind == N_NULL);
  check_pair(n, compares ? NULL : want);
  for (int i = 0; i < 2; i++) {
    Node *side = i ? n->b : n->a;
    if (without_rules(side->type) != side->type) require(side, without_rules(side->type));
  }
  is_asking = asking;
  whole = outer;
  if (equality) {
    check_equality(n);
    return &type_bool;
  }
  Type *a = n->a->type, *b = n->b->type, *failed = compares ? &type_bool : &type_error;
  if (a->kind == TY_CLASS) return use_sign(n, a, compares);
  if (has_error(a) || has_error(b)) return failed;
  if (b->kind == TY_CLASS && a->kind != TY_OPTIONAL && a->kind != TY_NULL) return wrong_side(n, compares);
  if (!compares && (a->kind == TY_TIME || b->kind == TY_TIME)) {
    error_at(n->loc, "Use functions, like: start.addDays(7), or: start.daysUntil(end)", "`%s` cannot be used with `time`", op_text(n->op));
    return failed;
  }
  if (is_union(a) || is_union(b)) {
    needs_one_type(is_union(a) ? n->a : n->b);
    return failed;
  }
  if (a->kind == TY_BYTES || b->kind == TY_BYTES) {
    error_at(n->loc, compares ? "To see if they are the same, use `==`." : "Add one to the other: first.addBytes(second). The first one must be a `var`", "`%s` cannot be used with `bytes`", op_text(n->op));
    return failed;
  }
  if (n->op == '+' && (a->kind == TY_STRING || b->kind == TY_STRING)) {
    error_at(shown ? shown->loc : n->loc, join_help(shown ? shown : n), "`+` is only for numbers");
    return &type_error; // so that the next `+` of the same text is not reported too
  }
  if (a->kind == TY_OPTIONAL || a->kind == TY_NULL || b->kind == TY_OPTIONAL || b->kind == TY_NULL) {
    may_be_null(a->kind == TY_OPTIONAL || a->kind == TY_NULL ? n->a : n->b);
    return failed;
  }
  if (a != b) {
    const char *help = NULL;
    if (is_number(a) && is_number(b)) {
      bool change_a = a->kind == TY_INT || (a->kind == TY_FLOAT && b->kind == TY_DECIMAL);
      help = text_format("Convert one side: %s(%s)", (change_a ? b : a)->name, source_of(change_a ? n->a : n->b));
    } else if (is_number(a->kind == TY_STRING ? b : a) && (a->kind == TY_STRING || b->kind == TY_STRING))
      help = text_format("To read a number from text, write: %s(%s)", (a->kind == TY_STRING ? b : a)->name, source_of(a->kind == TY_STRING ? n->a : n->b));
    error_at(n->loc, help, "`%s` needs both sides to have the same type, but they are `%s` and `%s`", op_text(n->op), a->name, b->name);
    return failed;
  }
  if (a->kind == TY_TIME) return failed;
  if (!is_number(a)) {
    const char *help = a->kind != TY_STRING ? NULL : compares ? "To put texts in order, use: names.sort()" : "To read a number from text, write: int(text)";
    error_at(n->loc, help, "`%s` is only for numbers, but this is `%s`", op_text(n->op), a->name);
    return failed;
  }
  if (n->op == '%' && a->kind != TY_INT) {
    error_at(n->loc, NULL, "`%%` is only for whole numbers, but this is `%s`", a->name);
    return &type_error;
  }
  if (compares) return &type_bool;
  return n->op == '/' && a->kind == TY_INT ? &type_float : a;
}

// shape is Circle, err is OutOfStock
static Type *check_is(Node *n) {
  Type *t = check_needed(n->a, NULL), *in = plain(t), *wanted = n->declared;
  if (has_error(wanted) || has_error(t)) return &type_bool;
  if (is_union(in)) return check_is_member(n, in);
  if (is_known_member(n, t)) return &type_bool;
  if (wanted->kind != TY_CLASS) {
    const char *help = wanted->kind == TY_ENUM ? "Compare it with `==`, or use `match`." : "The type of every other value is already known.";
    error_at(n->loc2, help, "`is` is for classes and errors, but `%s` is not one", wanted->name);
    return &type_bool;
  }
  if (in->kind != TY_CLASS) {
    error_at(n->a->loc, in->kind == TY_ENUM ? "To see which choice it is, use `match`." : NULL, "`is` is for objects of a class and for errors, but this is `%s`", t->name);
    return &type_bool;
  }
  Class *from = in->class, *to = n->class = wanted->class;
  if (is_same_class(from, to)) {
    if (t->kind != TY_OPTIONAL && !error_note) warn_at(n->loc, "Remove this check.", "This is `%s`, so `is %s` is always true", in->name, to->name);
    return &type_bool;
  }
  bool possible = false;
  for (int i = 0; i < program->class_count && !possible; i++) {
    const Class *c = program->classes[i];
    possible = !c->is_interface && is_same_class(c, from) && is_same_class(c, to);
  }
  if (possible || error_note) return &type_bool; // with another type in < > it can be different
  if (from->is_interface || to->is_interface) warn_at(n->loc, NULL, "No class is both `%s` and `%s`, so this is never true", from->name, to->name);
  else error_at(n->loc, to->is_error ? NULL : text_format("It can only be true for a class that extends `%s`.", from->name), "This is `%s`, so it is never `%s`", in->name, to->name);
  return &type_bool;
}

static Type *check_default(Node *n, Type *want) {
  Type *t = check_needed(n->a, want ? optional_of(want) : NULL);
  Safe *before = safe_names;
  if (t->kind != TY_OPTIONAL) {
    if (!has_error(t)) error_at(n->a->loc, "Remove the `??` part.", t->kind == TY_NULL ? "This is always `null`" : "This is never `null`, so `??` is not needed");
    check_needed(n->b, t);
    return t->kind == TY_NULL ? &type_error : t;
  }
  Type *other = check_needed(n->b, want && plain(want)->rules ? t->item : or_bare(n->b, t->item));
  safe_in_both(before);
  if (is_union(plain(want)) && goes_into(t, optional_of(want)) && goes_into(other, optional_of(want))) t = optional_of(want);
  Type *result = other->kind == TY_OPTIONAL || other->kind == TY_NULL ? shared_type(t, other) : shared_type(t->item, other);
  if (!result) {
    require(n->b, t->item);
    return &type_error;
  }
  require(n->a, optional_of(result));
  require(n->b, result);
  return result;
}

// Checks a block whose last line gives a value.
static Type *check_value_block(Node *block, Type *want, const char *word) {
  int start = name_count;
  Type *type = &type_never;
  block->flag = true;
  for (int i = 0; i < block->item_count; i++) {
    Node *n = block->items[i];
    if (i == block->item_count - 1 && n->kind == N_EXPR && !leaves(n)) {
      type = n->type = check_needed(n->a, want);
    } else {
      check_statement(n);
    }
  }
  warn_never_runs(block);
  end_names(start);
  if (type->kind == TY_NEVER && !leaves(block)) {
    error_at(block->loc, "End it with the value to use, like: if ready { 1 } else { 2 }", "This part of the `%s` gives no value", word);
    type = &type_error;
  }
  return block->type = type;
}

// Finds one type for all parts of an `if` or `match`, and turns every part into it.
static bool fits_union(const Type *t, const Type *want) { return is_union(plain((Type *)want)) && (goes_into(t, want) || (t->kind == TY_NULL && want->kind == TY_OPTIONAL)); }

static Type *join_blocks(Node *n, Node **blocks, int count, Type *want, const char *word) {
  Type *type = NULL;
  bool error = false, all_fit = want != NULL;
  for (int i = 0; is_union(want) && i < count; i++) if (blocks[i]->type->kind == TY_NULL || blocks[i]->type->kind == TY_OPTIONAL) want = optional_of(want);
  if (!want) { // written numbers take the type of the other parts
    Type *other = NULL;
    for (int i = 0; i < count && !other; i++)
      if (is_number(plain(blocks[i]->type)) && !is_written_number(part_end(blocks[i]))) other = plain(blocks[i]->type);
    for (int i = 0; i < count && other; i++) {
      Node *end = part_end(blocks[i]);
      if (blocks[i]->type->kind == TY_NEVER || !end || !is_written_number(end) || end->type == other || has_error(end->type)) continue;
      if (other->kind == TY_INT && has_point(end)) continue;
      change_written(end, other);
      blocks[i]->type = blocks[i]->items[blocks[i]->item_count - 1]->type = other;
    }
  }
  for (int i = 0; i < count; i++) {
    Type *t = blocks[i]->type;
    if (t->kind == TY_NEVER) continue;
    error |= t->kind == TY_ERROR;
    if (want && !fits_type(t, want) && !goes_into(t, want)) all_fit = false;
    Type *both = !type ? t : want && fits_union(t, want) && fits_union(type, want) ? want : shared_type(type, t);
    if (!both) {
      error_at(n->loc, "All parts must give the same type.", "One part of this `%s` gives `%s` and the other gives `%s`", word, type->name, t->name);
      return &type_error;
    }
    type = both;
  }
  if (!type) {
    error_at(n->loc, NULL, "This `%s` never gives a value", word);
    return &type_error;
  }
  if (error) return &type_error;
  if (all_fit) type = want;
  for (int i = 0; i < count; i++)
    if (blocks[i]->type->kind != TY_NEVER) require(blocks[i]->items[blocks[i]->item_count - 1]->a, type), blocks[i]->type = type;
  return type;
}

static Type *hint(Type *want, Node *first) {
  Node *end = part_end(first);
  if (!want && end && is_written_number(end)) return NULL; // the other parts may decide its type
  return want ? want : first->type->kind == TY_NEVER || first->type->kind == TY_NULL ? NULL : without_rules(first->type);
}

// Joins what is known after the two ways through an `if`.
static void meet(Safe *other, bool other_leaves, bool this_leaves) {
  if (other_leaves) return;
  if (this_leaves) safe_names = other; else safe_in_both(other);
}

static Type *check_if(Node *n, Type *want, bool as_value) {
  if (as_value) want = written_type(n, want);
  check_condition(n->a);
  Safe *before = safe_names;
  learn(n->a, true);
  if (as_value) check_value_block(n->b, want, "if"); else check_block(n->b);
  Safe *after = safe_names;
  safe_names = before;
  learn(n->a, false);
  if (as_value && !n->c) {
    error_at(n->loc, "Add an `else` part.", "This `if` is used as a value, so it needs an `else`");
    return &type_error;
  }
  if (as_value) check_value_block(n->c, hint(want, n->b), "if"); else if (n->c) check_block(n->c);
  meet(after, leaves(n->b), n->c && leaves(n->c));
  return as_value ? join_blocks(n, (Node *[]){n->b, n->c}, 2, want, "if") : &type_nothing;
}

// ---------- match on values ----------

// The values that a line of a `match` stands for, to find lines that can never be used.
typedef struct { NodeKind kind; __int128 from, to; const char *text; } Handled;

static bool number_of(const Node *n, __int128 *result) {
  while (n->kind == N_CONVERT) n = n->a;
  if (n->kind == N_NEGATE) return number_of(n->a, result) && (*result = -*result, true);
  unsigned __int128 digits;
  if ((n->kind != N_INT && n->kind != N_FLOAT) || !parse_decimal(n->name, &digits)) return false;
  *result = (__int128)digits;
  return true;
}

static bool handled_by(const Node *n, Handled *h) {
  while (n->kind == N_CONVERT) n = n->a;
  *h = (Handled){.kind = n->kind};
  if (n->kind == N_NULL) return true;
  if (n->kind == N_BOOL) return h->from = h->to = n->flag, true;
  if (n->kind == N_STRING) return h->text = n->item_count ? n->items[0]->name : "", n->item_count < 2;
  h->kind = N_INT;
  if (n->kind == N_BINARY) return number_of(n->a, &h->from) && number_of(n->b, &h->to);
  if (!number_of(n, &h->from)) return false;
  h->to = h->from;
  return true;
}

static bool is_covered(const Handled *h, const Handled *by) {
  return h->kind == by->kind && (h->text ? !strcmp(h->text, by->text) : h->from >= by->from && h->to <= by->to);
}

// One value of a line, such as 200 or an end of 400..499.
static bool check_match_value(Node *value, Type *t, bool in_range) {
  const char *name = value->kind == N_NAME ? value->name : NULL;
  Type *is = check_needed(value, plain(t));
  if (has_error(is)) return false;
  if (value->kind == N_NAME) {
    error_at(value->loc, text_format("Make it a constant at the top of the file: const %s = ... Or use `if` and `else if`.", name), "`%s` is not a constant, so it cannot start a line of a `match`", name);
    return false;
  }
  if (is->kind == TY_NULL && !in_range && t->kind != TY_OPTIONAL) {
    error_at(value->loc, "Only a type with `?` can be null.", "This `match` is on `%s`, so it is never `null`", t->name);
    return false;
  }
  if (is->kind == TY_NULL ? in_range : is != plain(t)) {
    error_at(value->loc, NULL, "This `match` is on `%s`, so it cannot have `%s` here", t->name, is->name);
    return false;
  }
  if (in_range && !is_number(is)) {
    error_at(value->loc, "Write every value, like: \"a\", \"b\" => ...", "`..` is only for numbers, but this is `%s`", is->name);
    return false;
  }
  return true;
}

static Node *match_test(Loc loc, int op, Node *a, Node *b) {
  Node *n = new_node(N_BINARY, loc);
  n->op = op;
  n->a = a;
  n->b = b;
  n->type = &type_bool;
  return n;
}

// Makes `value` into a test of the match, such as: it >= 400 && it <= 499
static Node *check_match_test(Node *value, Node *it) {
  Type *t = it->type;
  if (value->kind != N_BINARY) {
    if (!check_match_value(value, t, false)) return NULL;
    require(value, t);
    return match_test(value->loc, T_EQ, it, value);
  }
  bool first = check_match_value(value->a, t, true), second = check_match_value(value->b, t, true);
  if (!first || !second) return NULL;
  value->type = plain(t);
  __int128 from, to;
  if (number_of(value->a, &from) && number_of(value->b, &to) && from > to) {
    error_at(value->loc, "Write the lower number first, like: 400..499", "This goes from high to low, so it can never fit");
    return NULL;
  }
  Node *number = it;
  if (t->kind == TY_OPTIONAL) {
    number = new_node(N_TEMP, value->loc);
    number->c = it;
    number->type = t->item;
  }
  Node *test = match_test(value->loc, T_AND, match_test(value->loc, T_GE, number, value->a), match_test(value->loc, T_LE, number, value->b));
  if (number == it) return test;
  Node *null = new_node(N_NULL, value->loc);
  null->type = &type_null;
  require(null, t);
  return match_test(value->loc, T_AND, match_test(value->loc, T_NE, it, null), test);
}

static Type *check_match_values(Node *n, Type *t, Type *want, bool as_value) {
  Type *simple = plain(t);
  for (int i = 0; i < n->arm_count; i++)
    if (n->arms[i].name && n->arms[i].values[0]->declared && !has_error(t)) {
      error_at(n->arms[i].loc, NULL, "This is always `%s`, so a line cannot start with a type", t->name);
      return &type_error;
    }
  bool good = is_number(simple) || simple->kind == TY_STRING || simple->kind == TY_BOOL;
  if (!good) error_at(n->a->loc, "Use `if` and `else if`.", "`match` cannot be used with `%s`", t->name);
  Node *it = n->c = new_node(N_TEMP, n->a->loc);
  it->type = t;
  Var *name = n->a->kind == N_NAME && t->kind == TY_OPTIONAL ? n->a->var : NULL;
  Node **blocks = mem(sizeof *blocks * (size_t)(n->arm_count + 1));
  Handled *all = NULL;
  int count = 0, cap = 0;
  Safe *before = safe_names, *after = NULL;
  bool reached = false, has_else = false, has_null = false, has_true = false, has_false = false;
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    int start = name_count;
    bool null_here = false;
    safe_names = before;
    has_else |= arm->is_else;
    if (arm->has_names) {
      error_at(arm->loc, "Write only the value, like: 200 => ...", "`%s(...)` is only for a choice of an enum, but this is `%s`", arm->name, t->name);
      arm->vars = mem(sizeof *arm->vars * (size_t)(arm->name_count + 1));
      for (int k = 0; k < arm->name_count; k++)
        if (strcmp(arm->names[k], "_")) arm->vars[k] = declare(arm->names[k], arm->name_locs[k], &type_error, VAR_LET), arm->vars[k]->is_optional_name = true;
    }
    for (int k = 0; good && !arm->has_names && k < arm->value_count; k++) {
      Node *value = arm->values[k], *test = check_match_test(value, it);
      if (!test) continue;
      arm->test = arm->test ? match_test(arm->loc, T_OR, arm->test, test) : test;
      Handled h;
      if (!handled_by(value, &h)) continue;
      null_here |= h.kind == N_NULL;
      has_true |= h.kind == N_BOOL && h.from && !arm->guard;
      has_false |= h.kind == N_BOOL && !h.from && !arm->guard;
      bool twice = false;
      for (int j = 0; j < count && !twice; j++) twice = is_covered(&h, &all[j]);
      if (twice) error_at(value->loc, "Only the first line that fits is used. Remove this one.", "`%s` is handled twice", source_of(value));
      if (!arm->guard) LIST_ADD(all, count, cap, h); // with a condition, another line can still get this value
    }
    if (name && (arm->is_else ? has_null : arm->test && !null_here)) make_safe(name);
    if (arm->guard) {
      check_guard(arm->guard);
      if (arm->test) arm->test = match_test(arm->loc, T_AND, arm->test, arm->guard);
    }
    has_null |= null_here && !arm->guard;
    if (as_value) check_value_block(arm->body, i ? hint(want, blocks[0]) : want, "match"); else check_block(arm->body);
    blocks[i] = arm->body;
    end_names(start);
    if (!leaves(arm->body)) {
      if (reached) safe_in_both(after);
      reached = true;
      after = safe_names;
    }
  }
  if (reached) safe_names = after;
  bool every = simple->kind == TY_BOOL && has_true && has_false && (has_null || t->kind != TY_OPTIONAL);
  if (every && !has_else) n->arms[n->arm_count - 1].test = NULL; // nothing else is left for the last line
  if (good && !every && !has_else) error_at(n->loc, "Add a last line, like: else => ...", "This `match` needs an `else` for all other values");
  if (!as_value) return &type_nothing;
  return good && n->arm_count ? join_blocks(n, blocks, n->arm_count, want, "match") : &type_error;
}

#include "match_union.h"

static Type *check_match(Node *n, Type *want, bool as_value) {
  if (as_value) want = written_type(n, want);
  Type *t = check_needed(n->a, NULL);
  if (is_union(plain(t))) return check_match_union(n, t, want, as_value);
  Enum *e = t->kind == TY_ENUM ? t->choices : NULL;
  if (t->kind == TY_OPTIONAL && t->item->kind != TY_ENUM) return check_match_values(n, t, want, as_value);
  if (t->kind == TY_OPTIONAL) may_be_null(n->a);
  else if (!e && !has_error(t)) {
    const char *choices = n->a->kind == N_NAME && n->a->var ? n->a->var->choices : NULL;
    for (int i = 0; i < n->arm_count && choices; i++) for (int k = 0; k < n->arms[i].value_count; k++) check_choice(n->arms[i].values[k], n->a->name, choices);
    return check_match_values(n, t, want, as_value);
  }
  bool *seen = mem((size_t)(e ? e->choice_count : 0) + 1);
  Node **blocks = mem(sizeof *blocks * (size_t)(n->arm_count + 1));
  Safe *before = safe_names, *after = NULL;
  bool reached = false;
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    int start = name_count;
    Choice *choice = NULL;
    safe_names = before;
    arm->choice = -1;
    if (e && arm->is_else)
      error_at(arm->loc, "Write one line for each choice. Then a new choice shows you every place to update.", "A `match` on an enum has no `else`");
    else if (e && !arm->name)
      error_at(arm->loc, arm->value_count > 1 ? "Write one line for each choice." : text_format("Write a choice, like: %s => ...", e->choices[0].name), arm->value_count > 1 ? "A line of a `match` on an enum has one choice" : "This `match` is on the enum `%s`, so it cannot have this value", e->name);
    else if (e) {
      const char *best = NULL;
      int limit = 3;
      for (int k = 0; k < e->choice_count; k++) {
        closer(arm->name, e->choices[k].name, &best, &limit);
        if (!strcmp(e->choices[k].name, arm->name)) choice = &e->choices[k], arm->choice = k;
      }
      if (!choice) error_at(arm->loc, best ? text_format("Did you mean `%s`?", best) : NULL, "`%s` has no choice called `%s`", e->name, arm->name);
      else if (seen[arm->choice]) error_at(arm->loc, NULL, "The choice `%s` is handled twice", arm->name);
      else if (!arm->guard) seen[arm->choice] = true; // with a condition, the choice still needs a line of its own
    }
    int count = choice ? choice->make.input_count : arm->name_count;
    if (choice && (arm->name_count != count || arm->has_names != (count > 0))) {
      Buf use = {0};
      buf_format(&use, "Write it like: %s%s", arm->name, count ? "(" : "");
      for (int k = 0; k < count; k++) buf_format(&use, "%s%s", k ? ", " : "", choice->make.inputs[k].name);
      buf_format(&use, "%s => ...", count ? ")" : "");
      error_at(arm->loc, use.data, "`%s` holds %d value%s, but %d %s written here", arm->name, count, count == 1 ? "" : "s", arm->name_count, arm->name_count == 1 ? "is" : "are");
    }
    arm->vars = mem(sizeof *arm->vars * (size_t)(arm->name_count + 1));
    for (int k = 0; k < arm->name_count; k++)
      if (strcmp(arm->names[k], "_")) arm->vars[k] = declare(arm->names[k], arm->name_locs[k], choice && k < count ? choice->make.inputs[k].type : &type_error, VAR_LET), arm->vars[k]->is_optional_name = true;
    if (arm->guard) check_guard(arm->guard);
    if (as_value) check_value_block(arm->body, i ? hint(want, blocks[0]) : want, "match"); else check_block(arm->body);
    blocks[i] = arm->body;
    end_names(start);
    if (!leaves(arm->body)) {
      if (reached) safe_in_both(after);
      reached = true;
      after = safe_names;
    }
  }
  if (reached) safe_names = after;
  if (e) {
    Buf missing = {0};
    bool odd = false; // such a line already has its own message
    for (int i = 0; i < n->arm_count; i++) odd |= !n->arms[i].name;
    for (int k = 0; k < e->choice_count; k++)
      if (!seen[k] && !odd) buf_format(&missing, "%s`%s`", missing.len ? ", " : "", e->choices[k].name);
    bool guarded = false;
    for (int i = 0; i < n->arm_count; i++) guarded |= n->arms[i].guard && n->arms[i].choice >= 0 && !seen[n->arms[i].choice];
    if (missing.len) error_at(n->loc, guarded ? "Add a line for each choice. A line with `if` does not always fit, so also write one without it." : "Add a line for each choice.", "This `match` does not handle %s", missing.data);
  }
  if (!as_value) return &type_nothing;
  if (!e || !n->arm_count) return &type_error;
  return join_blocks(n, blocks, n->arm_count, want, "match");
}

static Type *wrong_item(const Node *n, const Type *t, const Type *before, bool in_map) {
  const char *help = in_map ? "A map holds one kind of value. For different kinds, make a class with fixed fields: class Person { ... }" : "Put different kinds in different lists, or make a class with fixed fields.";
  error_at(n->loc, help, "All items must have the same type, but this is `%s` and the items before it are `%s`", t->name, before->name);
  return &type_error;
}

// An item that is not `...items`. That is already checked, and its type is that of the items in it.
static Type *check_item(Node *n, Type *want) { return n->kind == N_SPREAD ? n->type : check_needed(n, want); }

// Checks the values after `...` in a list or map.
static void check_spreads(Node *n, Type *want) {
  bool map = n->kind == N_MAP;
  for (int i = 0; i < n->item_count; i += map ? 2 : 1) {
    Node *s = n->items[i];
    if (s->kind != N_SPREAD) continue;
    uses_library = true;
    Type *t = check_needed(s->a, want);
    bool right = t->kind == (map ? TY_MAP : TY_LIST);
    if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) may_be_null(s->a);
    else if (!right && !has_error(t))
      error_at(s->loc, map ? t->kind == TY_CLASS ? "An object has fixed fields, so it is not a map." : NULL : t->kind == TY_SET ? text_format("Write: ...%s.toList()", source_of(s->a)) : t->kind == TY_MAP ? text_format("Write: ...%s.keys(), or: ...%s.values()", source_of(s->a), source_of(s->a)) : text_format("To add one item, write only: %s", source_of(s->a)),
               map ? "`...` inside { } needs a map, but this is `%s`" : n->flag ? "`...` needs a list here, but this is `%s`" : "`...` inside [ ] needs a list, but this is `%s`", t->name);
    s->type = !right ? &type_error : map ? t->key : t->item;
    if (map) n->items[i + 1]->type = right ? t->item : &type_error;
  }
}

// When the type of the whole list or map is known.
// [...numbers] also makes a [uint16] of an [int], and back
static bool is_other_size(const Type *a, const Type *b) { return a->kind == TY_LIST && b->kind == TY_LIST && a->item == b->item && a->small != b->small; }

static void require_spreads(Node *n, Type *type) {
  for (int i = 0; i < n->item_count; i++)
    if (n->items[i]->kind == N_SPREAD && n->items[i]->a && !has_error(n->items[i]->type) && !is_other_size(n->items[i]->a->type, type)) require(n->items[i]->a, type);
}

// Checks the items of a list, or every second item of a map, and gives their type.
static Type *check_items(Node **items, int count, int step, int first, Type *want) {
  Type *type = NULL;
  bool point = false;
  for (int i = first; i < count; i += step) point |= is_written_number(items[i]) && has_point(items[i]);
  if (want) {
    for (int i = first; i < count; i += step)
      if (items[i]->kind != N_SPREAD) check_needed(items[i], want), require(items[i], want);
    return want;
  }
  // Written numbers wait, because the other items may decide their type.
  for (int i = first; i < count; i += step) {
    if (is_written_number(items[i])) continue;
    Type *t = check_item(items[i], type), *both = type ? shared_type(type, t) : t;
    bool after_number = first < i && is_written_number(items[first]) && !has_error(t) && t->kind != TY_NULL && !is_number(plain(t));
    if (after_number) return wrong_item(items[i], t, has_point(items[first]) ? &type_float : &type_int, step == 2 && first);
    if (!both) return wrong_item(items[i], t, type, step == 2 && first);
    type = both;
  }
  if (!type || type->kind == TY_NULL) {
    bool has_null = type != NULL, any = false;
    for (int i = first; i < count; i += step) any |= is_written_number(items[i]);
    if (!any) return type;
    type = point ? &type_float : &type_int;
    if (has_null) type = optional_of(type);
  }
  for (int i = first; i < count; i += step) {
    if (is_written_number(items[i])) {
      Type *t = check_needed(items[i], type);
      if (!has_error(type) && !is_number(plain(type))) return wrong_item(items[i], t, type, step == 2 && first);
    }
    if (items[i]->kind != N_SPREAD) require(items[i], type);
  }
  return type;
}

#define SET_ERROR "A set can hold `string`, `int`, `bool`, or an enum without data, not `%s`"
#define KEY_ERROR "The keys of a map must be `string`, `int`, `bool`, or an enum without data, not `%s`"

static const char *key_help(const Type *t) { return t->kind == TY_BYTES ? "Use text as the key, like: photo.toBase64()" : NULL; }

static bool can_be_key(const Type *t) {
  if (t->kind == TY_ENUM)
    for (int i = 0; i < t->choices->choice_count; i++)
      if (t->choices->choices[i].make.input_count) return false;
  return t->kind == TY_STRING || t->kind == TY_INT || t->kind == TY_BOOL || t->kind == TY_ENUM || t->kind == TY_ERROR;
}

static Type *check_list(Node *n, Type *want) {
  Type *item = want && want->kind == TY_LIST ? want->item : NULL;
  if (!item && !n->item_count) {
    if (!want || !has_error(want)) error_at(n->loc, "Write the type, like: var names: [string] = []", "An empty list does not say what it holds");
    return &type_error;
  }
  check_spreads(n, item ? want : NULL);
  if (n->flag && item) check_rest_items(n, item);
  else item = check_items(n->items, n->item_count, 1, 0, item);
  if (item->kind == TY_NULL) error_at(n->loc, "Write the type, like: let names: [string?] = [null]", "This list does not say what it holds");
  if (item->kind == TY_NULL || item->kind == TY_ERROR) return &type_error;
  Type *type = want && want->kind == TY_LIST && want->small ? want : list_of(item);
  require_spreads(n, type);
  return type;
}

static Type *check_map(Node *n, Type *want) {
  Type *key = want && want->kind == TY_MAP ? want->key : NULL, *item = key ? want->item : NULL;
  if (!item && !n->item_count) {
    if (!want || !has_error(want)) error_at(n->loc, "Write the type, like: var ages: {string: int} = {}", "An empty map does not say what it holds");
    return &type_error;
  }
  // { name: "Ali" } is an object in JavaScript.
  for (int i = 0; i < n->item_count; i += 2)
    if (n->items[i]->kind == N_NAME && !find_var(n->items[i]->name) && !find_enum(n->items[i]->name)) {
      error_at(n->items[i]->loc, text_format("A map with text keys looks like: { \"%s\": ... }. For something with fixed fields, make a `class`.", n->items[i]->name), "`%s` does not exist here", n->items[i]->name);
      return &type_error;
    }
  check_spreads(n, key ? want : NULL);
  key = check_items(n->items, n->item_count, 2, 0, key);
  item = check_items(n->items, n->item_count, 2, 1, item);
  if (item->kind == TY_NULL) error_at(n->loc, "Write the type, like: let names: {string: string?} = ...", "This map does not say what it holds");
  if (key->kind == TY_ERROR || item->kind == TY_ERROR || item->kind == TY_NULL) return &type_error;
  if (!can_be_key(key)) {
    error_at(n->item_count ? n->items[0]->loc : n->loc, key_help(key), KEY_ERROR, key->name);
    return &type_error;
  }
  require_spreads(n, map_of(key, item));
  return map_of(key, item);
}

// Set([1, 2]) is only a call of a function or class when the program has one with that name.
static bool is_new(const Node *n, const char *name) { return !strcmp(n->name, name) && !find_fn(n->name) && !find_class(n->name) && !find_enum(n->name) && !find_var(n->name); }

static Node *already_checked;
static Type *check_new_bytes(Node *n) {
  int kind = 0;
  bool right = n->arg_count < 2 && !n->type_count && !n->b && !(n->arg_count && n->args[0].name);
  if (right && n->arg_count) {
    Node *given = n->args[0].value;
    Type *t = check_needed(given, given->kind == N_LIST ? list_of(&type_int) : NULL);
    kind = t->kind == TY_LIST ? 2 : 1;
    if (has_error(t)) return &type_error;
    right = kind == 2 || t->kind == TY_INT;
    if (t->kind == TY_OPTIONAL) return may_be_null(given), &type_error;
  } else if (!right) check_args_only(n);
  if (!right) {
    error_at(n->loc, "Write: Bytes(), or Bytes(100) for 100 zeros, or Bytes([1, 2, 3]). For text, write: text.toBytes()", "`Bytes` is not used correctly");
    return &type_error;
  }
  n->kind = N_METHOD;
  n->a = NULL;
  if (n->arg_count) already_checked = n->args[0].value;
  return check_library(n, library_new_bytes(kind), NULL, NULL);
}

static Type *check_new_set(Node *n, Type *want) {
  Type *known = want && want->kind == TY_SET ? want->item : NULL, *item = n->type_count == 1 ? n->types[0] : known;
  if (n->type_count > 1 || n->arg_count > 1 || (n->arg_count && n->args[0].name) || n->b) {
    check_args_only(n);
    error_at(n->loc, "Write it like: Set([1, 2]), or for an empty one: Set<int>()", "`Set` is not used correctly");
    return &type_error;
  }
  Node *list = n->arg_count ? n->args[0].value : NULL;
  if (!item && (!list || (list->kind == N_LIST && !list->item_count))) {
    if (!want || !has_error(want)) error_at(n->loc, "Write the type, like: Set<string>()", "An empty set does not say what it holds");
    return &type_error;
  }
  if (list) {
    Type *t = check_needed(list, item ? list_of(item) : NULL);
    if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) may_be_null(list);
    else if (t->kind == TY_SET) error_at(n->loc, "Use the set itself. A change to one never changes the other.", "This is already a set");
    else if (t->kind != TY_LIST && !has_error(t)) error_at(list->loc, "Write the values in a list, like: Set([1, 2])", "`Set` needs a list, but this is `%s`", t->name);
    if (t->kind != TY_LIST || has_error(t)) return &type_error;
    if (item) require(list, list_of(item)); else item = t->item;
  }
  if (has_error(item)) return &type_error;
  if (!can_be_key(item)) {
    if (item != known) error_at(n->loc, key_help(item), SET_ERROR, item->name);
    return &type_error;
  }
  n->kind = N_NEW_SET;
  n->a = list;
  n->arg_count = 0;
  uses_library = true;
  return set_of(item);
}

// ---------- Things that can fail ----------

static void can_fail(Node *n, const char *what) {
  n->fails = true;
  fail_seen = true;
  if (handler == NOT_HANDLED)
    error_at(n->loc, current && current->is_loose ? "Write `try` before it to stop the program when it fails, or `catch` after it to handle it." : "Write `try` before it to pass the error on, or `catch` after it to handle it.", "%s can fail, and that is not handled here", what);
}

static const Fn *in_transaction; // the function with the `db.transaction` that is being checked

static const Fn *in_defer; // the function with the `defer` that is being checked

static Var *made_from; // collects the names that the first value of a `let`, `state` or `computed` of a window reads
static const Node *starting; // the `state` or `load` of a window that gets its first value now
static void forget_window_state(void);

static void must_say_fails(Loc loc, const char *what) {
  if (in_try) {
    fail_seen = true;
    return;
  }
  if (current && current == in_defer) {
    error_at(loc, "Handle the error there, like: defer { save() catch err { print(err.message) } }", "%s cannot be used inside `defer`, because the function is already ending", what);
    return;
  }
  if (current && current == in_transaction) return; // the transaction gets the error
  if (!current) {
    error_at(loc, NULL, "%s cannot be used in a default value", what);
  } else if (starting || (program->window_count && current->is_event)) {
    return; // the person sees the message
  } else if (current->open_fails || current->is_loose) { // an error in loose code stops the program
    current->fails = true;
  } else if (!current->fails && !current->is_test && !current->is_change) {
    if (current->is_view) error_at(loc, current->is_window ? "Load it at the top of the window, like: load notes = getNotes(). Or handle the error with `catch`." : "Handle the error with `catch`.", "A `%s` cannot pass an error on", current->is_window ? "window" : "view");
    else if (current->is_getter) error_at(loc, "Handle the error with `catch`, or make it a `fn`.", "A `get` cannot fail");
    else if (current->is_server) error_at(loc, "Write `fails` before `allow`.", "%s passes an error on, so this `server fn` must say `fails`", what);
    else if (current->is_api) error_at(loc, "Write `fails` before `allow`.", "%s passes an error on, so this `api` must say `fails`", what);
    else if (current->inner_name) error_at(loc, text_format("Write: fn %s(...)%s%s fails", current->inner_name, current->result->kind == TY_NOTHING ? "" : ": ", current->result->kind == TY_NOTHING ? "" : current->result->name), "%s passes an error on, so `%s` must say `fails`", what, current->inner_name);
    else if (current->is_short) error_at(loc, "Handle the error inside it with `catch`, or use a loop.", "This short function is not allowed to fail");
    else error_at(loc, text_format("Write: fn %s(...)%s%s fails", current->name, current->result->kind == TY_NOTHING ? "" : ": ", current->result->kind == TY_NOTHING ? "" : current->result->name),
                  "%s passes an error on, so `%s` must say `fails`", what, current->name);
  }
}

// Async work must be waited for. Forgetting it is easy, so it is an error.
static void takes_time(Node *n, const char *what) {
  if (current && current == in_transaction && (!strncmp(what, "http.", 5) || !strcmp(what, "email.send") || !strcmp(what, "sleep") || !strcmp(what, "program.run")))
    warn_at(n->loc, "Do it before the transaction, or after it.", "Others may have to wait for this transaction, and `%s` can take long", what);
  if (awaited == n) awaited = NULL;
  else if (current && current->is_event && current->is_line && current->body->items[0]->a == n) return; // onClick: () => save()
  else error_at(n->loc, text_format("Write: await %s(...)%s", what, handler == BY_TRY ? ". With `try`, write: try await" : ""), "`%s` takes time, so it needs `await`", what);
}

// Is this code for a click or another event? It runs in the browser, and never while a page is made.
static bool in_event(void) {
  if (program->window_count) return false; // a Windows app has no browser
  for (const Fn *fn = current; fn; fn = fn->outer)
    if (fn->is_event || (fn->is_local && fn->is_async)) return true;
  return false;
}

static bool is_testing(void) {
  const Fn *fn = current;
  while (fn && fn->outer) fn = fn->outer;
  return fn && fn->is_test;
}

static bool can_await(void) { return current && (starting || current->is_event || current->is_async || current->is_job || current->is_test || current->is_change || current->is_loose || current->is_api || current->is_page || (!current->class && !strcmp(current->name, "main"))); }

static Type *check_await(Node *n, Type *want) {
  Node *outer = awaited, *inside = n->a;
  int errors = mistakes();
  if (in_cell) error_at(n->loc, "Use a class with the data of both tables, like: class OrderView extends Order { customer: User }. Then all rows come at once.", "`await` cannot be used in a cell of a table, because each row would ask again");
  if (current && current == in_defer) error_at(n->loc, "Do that work before the function ends.", "`await` cannot be used inside `defer`");
  else if (current && current->is_getter) error_at(n->loc, text_format("Make it a function: async fn %s(): %s { }", current->name, current->result->name), "A `get` cannot wait, so `await` cannot be used in it");
  else if (!can_await())
    error_at(n->loc, current && current->is_place ? "Do it in the page, before this part, like: let notes = await getNotes()" : current && current->is_window ? "Load it at the top of the window, like: load notes = getNotes()" : !current || current->is_view ? NULL : current->is_short && !current->inner_name ? "Write `async` before it, like: async () => ..." : text_format("Write: async fn %s(...)", current->inner_name ? current->inner_name : current->name),
             current && current->is_short && !current->inner_name ? "`await` can only be used in a short function that is `async`" : "`await` can only be used in an `async fn`, `api`, `page` or `test`");
  if (inside->kind == N_TRY) error_at(n->loc, "Write: try await ...", "Write `try` first, and then `await`");
  awaited = inside->kind == N_TRY ? inside->a : inside;
  check_value(inside, want);
  if (mistakes() == errors && awaited && awaited == inside && wait_for_job(inside)) awaited = NULL;
  if (awaited && mistakes() == errors && !has_error(inside->type))
    error_at(n->loc, "Remove the `await`.", "Nothing here takes time, so `await` is not needed");
  awaited = outer;
  forget_window_state();
  *n = *inside;
  return n->type;
}

static Type *check_try(Node *n, Type *want) {
  Handler outer = handler;
  bool seen = fail_seen;
  int errors = mistakes();
  if (handler == BY_CATCH) error_at(n->loc, "`catch` already handles everything on its left. Remove the `try`.", "Use `try` or `catch`, not both");
  must_say_fails(n->loc, "`try`");
  handler = BY_TRY;
  fail_seen = false;
  Type *t = check_value(n->a, want);
  if (!fail_seen && mistakes() == errors) error_at(n->loc, "Remove the `try`.", "Nothing here can fail");
  handler = outer;
  fail_seen |= seen;
  return t;
}

static Type *check_catch(Node *n, Type *want, bool as_value) {
  Handler outer = handler;
  bool seen = fail_seen;
  int errors = mistakes();
  handler = BY_CATCH;
  fail_seen = false;
  Type *t = check_value(n->a, want);
  if (!fail_seen && mistakes() == errors) error_at(n->loc, "Remove the `catch` part.", "Nothing here can fail");
  handler = outer;
  fail_seen = seen;
  Safe *after = safe_names;
  forget_changed(n->a);
  if (n->flag) {
    int start = name_count;
    n->var = declare(n->name, n->loc2, error_class.type, VAR_LET);
    n->var->is_optional_name = true;
    check_block(n->b);
    end_names(start);
    if (as_value && t->kind != TY_NOTHING && !leaves(n->b))
      error_at(n->b->loc, "Or give another value: ... catch 0", "A value is needed here, so this block must end with `return`, `fail`, `break` or `continue`");
    if (!as_value) t = &type_nothing;
    meet(after, false, leaves(n->b));
    return t;
  }
  if (t->kind == TY_NOTHING) {
    error_at(n->loc, "Write it like: ... catch err { ... }", "This gives nothing back, so there is no value to replace");
    check_value(n->b, NULL);
    return t;
  }
  Type *other = check_needed(n->b, want && want != &any_many ? want : or_bare(n->b, t)), *both = shared_type(t, other);
  safe_in_both(after);
  if (is_union(plain(want)) && goes_into(t, want) && goes_into(other, want)) both = want;
  if (!both) {
    require(n->b, t);
    return &type_error;
  }
  if (want && fits_type(both, want)) both = want;
  require(n->a, both);
  require(n->b, both);
  return both;
}

// ---------- Calls ----------

static Type *check_window_word(Node *n);
static bool runs_later(const Fn *fn);
static const Fn *window_around(void);

static void check_args_only(Node *n) {
  for (int i = 0; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
}

static bool is_in(bool page_only) {
  const Fn *fn = current;
  if (!page_only && fn && fn->class && is_own_file(file_of(fn->loc.pos)) && !strcmp(fn->class->name, "LoginWith")) return true; // only an `api` can call it, see check_member
  if (page_only) return fn && (fn->is_page || fn->is_view);
  while (fn && fn->outer) fn = fn->outer;
  return fn && (fn->is_page || fn->is_api || fn->is_view);
}

// goTo("/thanks") in a `server fn`.
static bool in_call_fn(void) {
  const Fn *fn = current;
  while (fn && fn->outer) fn = fn->outer;
  return fn && fn->is_server;
}

static const Type *not_for_json(Type *t);

// What goes in stylesheet(...) or script(...): code, or the plain address of a file in `public`.
#include "own_js.h"

static void check_own_js(const Node *n) {
  const char *js = program->no_js ? own_js(n) : NULL, *word = js ? asaan_for_js(js) : NULL;
  if (js) error_at(n->loc, word ? text_format("In Asaan: %s", word) : "Write it with the parts and events of Asaan. Or remove `ownJavaScript: false`.", "This program allows no JavaScript of its own, because of `ownJavaScript: false`");
}

static bool check_code(Node *part, Node *n) {
  if (part->builtin == B_SCRIPT) check_own_js(part);
  bool css = part->builtin == B_STYLESHEET;
  if (n->kind == N_STRING && n->item_count == 1 && n->items[0]->kind == N_TEXT) {
    const char *s = n->items[0]->name;
    n->type = &type_string;
    if (s[0] != '/' || s[1] == '/' || s[1] == '\\') error_at(n->loc, "Put the file in the folder `public`, and write its address, like: \"/site.css\"", "A page can only load files of this website");
    return true;
  }
  if (n->kind != N_CODE || n->flag != css) return check_value(n, NULL), false;
  n->type = &type_nothing;
  bool *is_unit = mem((size_t)n->item_count + 1);
  int errors = error_count;
  if (css) check_css(n, is_unit); else check_js(n);
  for (int i = 0, k = 0; i < n->item_count; i++) {
    Node *value = n->items[i];
    if (value->kind == N_TEXT) continue;
    Type *t = check_needed(value, NULL);
    bool unit = is_unit[k++];
    if (has_error(t) || error_count > errors) continue;
    if (css && t->kind == TY_OPTIONAL) may_be_null(value);
    else if (css && !is_number(t) && (unit || t->kind != TY_STRING)) error_at(value->loc, unit ? "The unit is written in the css, so use an int, float or decimal." : "Use a number, or a string with a number, size or color.", "`%s` cannot be used here in css", t->name);
    else if (!css && not_for_json(t)) error_at(value->loc, json_help(not_for_json(t), "Use values, lists, maps, classes and enums."), "`%s` cannot be sent to the browser", not_for_json(t)->name);
  }
  return true;
}

#include "check_head.h"
#include "check_address.h"

static bool check_new_part(Node *n) {
  Node *first = n->arg_count ? n->args[0].value : NULL;
  if (n->builtin == B_NO_INDEX) {
    check_args_only(n);
    for (Fn *fn = (Fn *)current; fn; fn = fn->outer)
      for (int i = 0; !fn->outer && i < program->route_count; i++)
        if (program->routes[i]->fn == fn) program->routes[i]->no_index = true;
    return !n->arg_count;
  }
  bool right = n->arg_count == 1 && !n->args[0].name;
  if (n->builtin == B_GO_TO) return check_go_to(n);
  if (n->builtin == B_META || n->builtin == B_HEAD_LINK) return check_head(n);
  if (!right) return check_args_only(n), false;
  if (n->builtin != B_JSON_LD) return check_code(n, first);
  Type *t = check_needed(first, NULL);
  if (has_error(t)) return true;
  if ((t->kind != TY_CLASS && t->kind != TY_MAP) || (t->kind == TY_MAP && t->key->kind != TY_STRING) || not_for_json(t)) return false;
  return true;
}

static Type *check_page_part(Node *n) {
  if (n->builtin == B_GO_TO || n->builtin == B_NO_INDEX || (n->builtin >= B_JSON_LD && n->builtin != B_PART)) {
    int errors = error_count;
    bool ok = check_new_part(n);
    for (int i = 0; i < PAGE_PART_COUNT && !ok && errors == error_count; i++)
      if (page_parts[i].builtin == n->builtin) error_at(n->loc, text_format("Use it like: %s", page_parts[i].usage), "`%s` is not used correctly", n->name);
    return &type_nothing;
  }
  bool right = n->arg_count == 1 && !n->args[0].name;
  for (int i = 0; i < n->arg_count; i++) {
    Type *want = n->builtin == B_RAW ? &type_html : &type_string;
    check_needed(n->args[i].value, want);
    if (right) require(n->args[i].value, want);
  }
  for (int i = 0; i < PAGE_PART_COUNT && !right; i++)
    if (page_parts[i].builtin == n->builtin) error_at(n->loc, text_format("Use it like: %s", page_parts[i].usage), "`%s` is not used correctly", n->name);
  return &type_nothing;
}

static void form_part(Node *n), form_part_over(const Node *n); // see form_check.h

// row(gap: 2) { ... } and others. style.c knows what they can have.
static Type *check_part(Node *n) {
  static Node part_block = {.kind = N_BLOCK}; // stands for the loop that is around it
  form_part(n);
  check_screen_part(n);
  if (n->b) {
    Node *outer = current_loop;
    current_loop = outer ? &part_block : NULL;
    screen_enter(n);
    check_block(n->b);
    screen_leave();
    if (part_block.flag) {
      part_block.flag = false;
      error_at(n->loc, "Use `if` around the parts that you want to leave out.", "`break` and `continue` cannot leave the { } of `%s`", n->name);
    }
    current_loop = outer;
  }
  form_part_over(n);
  return &type_nothing;
}

void check_as(Node *n, Type *want) {
  check_needed(n, want);
  if (want) require(n, want);
}

static Type *check_builtin(Node *n) {
  if (n->builtin > B_EXPECT) return check_page_part(n);
  static const char *const usage[] = {[B_PRINT] = "print(value)", [B_DIV] = "div(a, b)", [B_TO_INT] = "int(text), int(text, 0) or int(number)", [B_TO_FLOAT] = "float(text), float(text, 0.0) or float(number)", [B_TO_DECIMAL] = "decimal(text), decimal(text, 0) or decimal(number)", [B_EXPECT] = "expect(condition)"};
  int count = n->builtin == B_DIV ? 2 : 1;
  Type *result = n->builtin == B_DIV || n->builtin == B_TO_INT ? &type_int : n->builtin == B_TO_FLOAT ? &type_float : n->builtin == B_TO_DECIMAL ? &type_decimal : &type_nothing;
  bool named = false;
  for (int i = 0; i < n->arg_count; i++) named |= n->args[i].name != NULL;
  bool can_be_text = n->builtin == B_TO_INT || n->builtin == B_TO_FLOAT || n->builtin == B_TO_DECIMAL;
  if ((n->arg_count != count && !(can_be_text && n->arg_count == 2)) || named) {
    check_args_only(n);
    bool many = n->builtin == B_PRINT && n->arg_count > 1 && !named;
    error_at(n->loc, many ? "Put all values in one text, like: print(\"{name} {age}\")" : text_format("Use it like: %s", usage[n->builtin]), "`%s` is not used correctly", n->name);
    return result;
  }
  Node *arg = n->args[0].value;
  switch (n->builtin) {
    case B_DIV:
      for (int i = 0; i < 2; i++) check_needed(n->args[i].value, &type_int), require(n->args[i].value, &type_int);
      break;
    case B_EXPECT:
      if (!current || !current->is_test) error_at(n->loc, "Write it like: test \"name\" { expect(1 + 1 == 2) }", "`expect` can only be used directly inside a test");
      check_condition(arg);
      break;
    case B_TO_INT: case B_TO_FLOAT: case B_TO_DECIMAL: {
      Type *t = check_needed(arg, n->builtin == B_TO_INT ? NULL : result);
      if (t->kind == TY_STRING) return from_text(n, result, NULL);
      if (t->kind == TY_OPTIONAL) may_be_null(arg);
      else if (!has_error(t) && !is_number(t)) error_at(arg->loc, NULL, "`%s` converts text and numbers, but this is `%s`", n->name, t->name);
      else if (n->arg_count == 2 && !has_error(t)) error_at(n->args[1].loc, "Remove it.", "The second value is for a wrong text, but this is `%s`", t->name);
      n->arg_count = 1;
      break;
    }
    default:
      check_needed(arg, NULL);
      require_text(arg);
  }
  return result;
}

// A short function that calls `name` with the same inputs.
static void call_later(Node *n, int count, Type **types) {
  Node *call = new_node(N_CALL, n->loc), *line = new_node(N_EXPR, n->loc), *body = new_node(N_BLOCK, n->loc);
  Fn *fn = mem(sizeof *fn);
  *fn = (Fn){.name = "", .loc = n->loc, .inputs = mem(sizeof(Input) * (size_t)(count + 1)), .input_count = count, .body = body, .is_short = true, .is_line = true};
  call->name = n->name;
  call->args = mem(sizeof *call->args * (size_t)(count + 1));
  call->arg_count = count;
  for (int i = 0; i < count; i++) {
    Node *value = new_node(N_NAME, n->loc);
    fn->inputs[i] = (Input){.name = value->name = text_format("%s_%d", n->name, i + 1), .loc = n->loc, .type = types[i]};
    call->args[i] = (Arg){.value = value, .loc = n->loc};
  }
  line->a = call;
  const Fn *later = program->window_count ? find_fn(n->name) : NULL;
  if (later && later->fails) { // onClick: save. In a Windows app, the person sees the message
    if (later->is_async) line->a = new_node(N_AWAIT, n->loc), line->a->a = call;
    Node *tried = new_node(N_TRY, n->loc);
    tried->a = line->a;
    line->a = tried;
  }
  LIST_ADD(body->items, body->item_count, (int){0}, line);
  *n = (Node){.kind = N_LAMBDA, .loc = n->loc, .fn = fn};
}

// Something to do later, in the browser: a function, or its name.
// The input with this name, or else the one at this place.
Type *input_type_of(const char *name, const char *input, int at) {
  const Var *var = find_var(name);
  if (var) return var->type->kind == TY_FN && !input && at < var->type->input_count ? var->type->inputs[at] : NULL;
  const Fn *fn = find_fn(name);
  if (!fn || fn->param_count) return NULL;
  for (int i = 0; input && i < fn->input_count; i++) if (!strcmp(fn->inputs[i].name, input)) at = i;
  if (fn->input_count && at >= fn->input_count - 1 && fn->inputs[fn->input_count - 1].is_rest) return fn->inputs[fn->input_count - 1].type->item;
  return at < fn->input_count ? fn->inputs[at].type : NULL;
}

Type *asked_type(const Node *n, const char *name) {
  Type *t = NULL;
  if (!n) return NULL;
  for (int i = 0; i < n->arg_count && !t; i++) {
    const Node *v = n->args[i].value;
    t = n->kind == N_CALL && v->kind == N_NAME && !strcmp(v->name, name) ? input_type_of(n->name, n->args[i].name, i) : asked_type(v, name);
  }
  if (!t) t = asked_type(n->a, name);
  if (!t) t = asked_type(n->b, name);
  if (!t) t = asked_type(n->c, name);
  for (int i = 0; i < n->item_count && !t; i++) t = asked_type(n->items[i], name);
  for (int i = 0; i < n->arm_count && !t; i++) t = asked_type(n->arms[i].body, name);
  return t;
}

void check_event(Node *n, Type *want) {
  Fn *fn = n->kind == N_NAME && !find_var(n->name) ? find_fn(n->name) : NULL;
  if (fn && fn->param_count) fn = NULL;
  if (fn && fn->input_count != want->input_count) {
    error_at(n->loc, text_format("Write it like: () => %s(...)", n->name), "`%s` takes %d input%s, so its name alone is not enough here", n->name, fn->input_count, fn->input_count == 1 ? "" : "s");
    n->type = &type_error;
    return;
  }
  if (fn) call_later(n, want->input_count, want->inputs);
  if (n->kind == N_LAMBDA) n->fn->is_event = true, n->fn->is_async = false; // it can always wait
  if (n->kind == N_CALL) {
    error_at(n->loc, text_format("Write it like: () => %s", source_of(n)), "This would run now, and not when something happens");
    n->type = &type_error;
    return;
  }
  check_needed(n, want);
  require(n, want);
}

// How many inputs does this function of an event have? -1: not known.
int inputs_of_event(const Node *f) {
  const Fn *fn = f->kind == N_LAMBDA ? f->fn : f->kind == N_NAME && !find_var(f->name) ? find_fn_to_use(f->name) : NULL;
  return fn ? fn->input_count : -1;
}

// The state or field that an input shows and changes.
void check_bind(Node *n, Type *want) {
  static Fn typing = {.name = "", .is_short = true, .is_event = true};
  check_needed(n, want);
  if (!has_error(n->type) && n->type != want) error_at(n->loc, want->kind == TY_BOOL ? NULL : want->kind == TY_LIST && want->item->kind == TY_INT ? "Bind a list of two numbers, like: state price = [0, 500]" : want->kind == TY_LIST ? "Bind a list of text, like: state extras: [string] = []" : want->kind == TY_OPTIONAL ? text_format("Write it like: state chosen: %s = null", want->name) : "Bind text, and read the number from it later: int(text, 0)", "`bind` needs a `%s` here, but this is `%s`", want->name, n->type->name);
  if (n->kind != N_NAME && n->kind != N_FIELD && n->kind != N_INDEX) {
    error_at(n->loc, "Write the name of a `state`, like: bind: email", "`bind` needs something that can change");
    return;
  }
  Fn *outer = current;
  typing.outer = outer;
  current = &typing;
  require_change(n);
  current = outer;
}

static void use_default(Default *d) {
  // Inside a short function it is only needed later, when that function is called.
  if (current_default && !current) LIST_ADD(current_default->uses, current_default->use_count, current_default->use_cap, d);
}

// Matches what is given with the inputs of a function, class or choice.
static Type *check_lambda(Node *n, Type *want);
static void empty_places(Node *n, const Fn *fn, const bool *given);
static void check_place_block(Node *n, const Node *view, Type *want);
// showMap(place, 31.5): the name of a part, for a browser library
static bool gives_part(Node *n, const Type *want) {
  if (want != &type_part) return false;
  Var *var = n->kind == N_NAME ? find_var(n->name) : NULL;
  n->type = &type_part;
  if (!var || !var->part) error_at(n->loc, "Give a part a name, like: box(height: 60, as: place), and write that name here.", "This must be the name of a part");
  else n->var = var, var->used = true, use_var(var);
  return true;
}

static void check_js_call(const Node *n, const Fn *fn) {
  bool later = in_event();
  for (Fn *f = current; f; f = f->outer) if (f->is_local) f->changes = later = true;
  if (!later) error_at(n->loc, text_format("Use it in an event, or when the page is there: onMount { %s(...) }", fn->name), "`%s` runs in the browser, so it cannot be used here", fn->name);
}

static void check_inputs(Node *n, Fn *fn) {
  pack_rest(n, fn);
  bool *given = mem((size_t)fn->input_count + 1);
  bool too_many = false;
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    arg->input = -1;
    if (arg->is_packed) arg->input = fn->input_count - 1;
    else if (!arg->name) {
      if (i < fn->input_count && !is_places(fn->inputs[i].type) && !fn->inputs[i].is_look) arg->input = i; else too_many = true; // the first one can be `this`
    } else {
      for (int k = 0; k < fn->input_count; k++)
        if (!strcmp(fn->inputs[k].name, arg->name)) arg->input = k;
      const char *help = program->window_count && fn->is_view && (!strcmp(arg->name, "style") || !strcmp(arg->name, "class")) ? "`style` and `class` work on websites. In an app, give the view an input for it, such as a color." : NULL;
      if (arg->input < 0) error_at(arg->loc, help, "`%s` has no input called `%s`", fn->name, arg->name);
    }
    if (arg->input < 0) {
      check_value(arg->value, NULL);
      continue;
    }
    if (given[arg->input]) error_at(arg->loc, NULL, "The input `%s` is given twice", fn->inputs[arg->input].name);
    given[arg->input] = true;
    if (gives_part(arg->value, fn->inputs[arg->input].type)) continue;
    if (is_places(fn->inputs[arg->input].type)) check_place_block(arg->value, n, fn->inputs[arg->input].type);
    else if (fn->is_view && plain(fn->inputs[arg->input].type)->kind == TY_FN && arg->value->kind != N_NULL) check_event(arg->value, plain(fn->inputs[arg->input].type));
    else if (!arg->checked) check_needed(arg->value, fn->inputs[arg->input].type);
    require(arg->value, fn->inputs[arg->input].type);
    if (fn->inputs[arg->input].choices) check_word(arg->value, &fn->inputs[arg->input]);
  }
  int self = fn->of_enum || fn->on, own = fn->input_count - self, places = 0;
  for (int k = 0; k < fn->input_count; k++) if (is_places(fn->inputs[k].type) || fn->inputs[k].is_look) own--, places += given[k];
  if (too_many) error_at(n->loc, NULL, "`%s` takes %d input%s, but %d were given", fn->name, own, own == 1 ? "" : "s", n->arg_count - self - places);
  if (fn->is_view) empty_places(n, fn, given);
  for (int k = 0; k < fn->input_count; k++)
    if (is_places(fn->inputs[k].type)) continue;
    else if (!given[k] && fn->inputs[k].fallback) use_default(fn->inputs[k].fallback);
    else if (!given[k])
      error_at(n->loc, NULL, "`%s` needs the input `%s` (%s)", fn->name, fn->inputs[k].name, fn->inputs[k].type->name);
}

static Type *check_value_call(Node *n) {
  Type *t = n->a->type;
  const Fn *made = n->a->kind == N_NAME && n->a->var ? n->a->var->made : NULL;
  if (made) pack_rest(n, made);
  if (t->kind != TY_FN) {
    check_args_only(n);
    if (t->kind == TY_OPTIONAL) may_be_null(n->a);
    else if (!has_error(t)) error_at(n->loc, NULL, "`%s` is not a function", source_of(n->a));
    return &type_error;
  }
  if (n->arg_count < t->input_count && made && made->inputs[t->input_count - 1].is_rest) error_at(n->loc, NULL, "This function needs %d input%s before `...%s`", t->input_count - 1, t->input_count == 2 ? "" : "s", made->inputs[t->input_count - 1].name);
  else if (n->arg_count != t->input_count) error_at(n->loc, NULL, "This function takes %d input%s, but %d were given", t->input_count, t->input_count == 1 ? "" : "s", n->arg_count);
  for (int i = 0; i < n->arg_count; i++) {
    if (n->args[i].name) error_at(n->args[i].loc, "Give the values in order.", "Names cannot be used when calling a function value");
    int at = n->args[i].is_packed ? t->input_count - 1 : i;
    check_needed(n->args[i].value, at < t->input_count ? t->inputs[at] : NULL);
    if (at < t->input_count) require(n->args[i].value, t->inputs[at]);
  }
  if (t->is_async) takes_time(n, source_of(n->a));
  if (t->fails) can_fail(n, "This call");
  return t->result;
}

#include "check_many.h"
#include "server_check.h"
#include "translate.h"
#include "members.h"
#include "check_methods.h"
#include "check_socket.h"
static bool may_be_left_out(const Input *in);
#include "check_rooms.h"
#include "part_names.h"
#include "browser_words.h"
// A function inside a page also needs what the functions that it calls need.
static void use_local(Node *n, Fn *fn) {
  const char *place = program->window_count ? "window" : "page";
  if (starting) error_at(n->loc, "Move the function out of the window, and give it what it needs as inputs.", "`%s` cannot run yet, because the window has no values at this place", fn->name);
  else if (in_event() || (program->window_count && runs_later(current))) {
  } else if (fn->is_async) error_at(n->loc, program->window_count ? "Use `load` for what the window needs at the start." : "Use `load` or `let` for what the page needs at the start.", "`%s` is an `async fn` inside a %s, so only an event can use it", fn->name, place);
  else if (!current->is_local && !fn->ready) error_at(n->loc, "Move it up.", "`%s` is made below this line", fn->name);
  LIST_ADD(program->local_calls, program->local_call_count, program->local_call_cap, ((LocalCall){current, fn, n->loc}));
}

// An error in the middle would leave half of the part on the page.
static void not_in_try(const Node *n) {
  if (in_try) error_at(n->loc, "Get the values in `try { }`, and show them after it.", "`%s` cannot be inside `try { }`, because it shows something on the page", n->name);
}

// isLoading(price), errorOf(price) and reload(price), for: computed price = await getPrice(size)
static Builtin answer_word(const char *name) {
  return !strcmp(name, "isLoading") ? B_IS_LOADING : !strcmp(name, "errorOf") ? B_ERROR_OF : !strcmp(name, "reload") ? B_RELOAD : B_NONE;
}

static Type *check_answer_word(Node *n, Builtin word) {
  Node *a = n->arg_count == 1 && !n->args[0].name ? n->args[0].value : NULL;
  Var *var = a && a->kind == N_NAME ? find_var(a->name) : NULL;
  if (!var || !var->is_answer) {
    check_args_only(n);
    error_at(n->loc, text_format("Give it the name of a value such as: computed price = await getPrice(size). Then write: %s(price)", n->name), "`%s` is not used correctly", n->name);
    return &type_error;
  }
  if (word == B_RELOAD && is_in(true)) error_at(n->loc, text_format("Do it in an event, like: onClick: () => reload(%s)", var->name), "`reload` cannot run while the page is made");
  use_var(var);
  a->var = var;
  a->type = var->type;
  n->builtin = word;
  return word == B_IS_LOADING ? &type_bool : word == B_ERROR_OF ? &type_string : &type_nothing;
}

static Type *check_html(Node *n);
#include "check_view.h"
#include "form_check.h"

// div({class: "card"}, p("Hello")): is this call a tag, and not something of the program?
static const char *only_text(const Node *n);
static const Node *sent_header; // header("Cache-Control", "no-store") on its own line, which is not the tag
static bool is_tag(const Node *n) {
  return n != sent_header && n->kind == N_CALL && !n->builtin && !n->a && !n->b && is_html_tag(n->name) && !find_fn(n->name) && !find_class(n->name) && !find_var(n->name);
}

// `header` is also the name of a tag. On its own line outside a page a tag does nothing, so there it always sends a header.
// In a page it is the tag, but not with the name of a header with a `-`, or with the names of the inputs.
static bool is_sent_header(const Node *n) {
  if (!is_tag(n) || strcmp(n->name, "header")) return false;
  if (!is_in(true)) return true;
  if (n->arg_count != 2) return false;
  if (n->args[0].name || n->args[1].name) return true;
  const char *name = only_text(n->args[0].value);
  if (!name || !strchr(name, '-') || *name == '-') return false;
  for (const char *p = name; *p; p++) if (!isalnum((unsigned char)*p) && *p != '-') return false;
  return true;
}

// `div` is also the name of a tag. div(7, 2) with two numbers divides them, and everything else is the tag.
static bool may_divide(const Node *n) {
  if (!is_tag(n) || strcmp(n->name, "div") || n->arg_count != 2) return false;
  for (int i = 0; i < 2; i++) {
    const Node *v = n->args[i].value;
    if (n->args[i].name || v->kind == N_STRING || v->kind == N_TEXT || v->kind == N_HTML || v->kind == N_MAP || v->kind == N_LIST || v->kind == N_NULL || v->kind == N_BOOL || (is_tag(v) && !may_divide(v))) return false;
  }
  return true;
}

// Checks both values. Gives the type when this divides, or NULL when it is the tag.
static Type *check_divide(Node *n) {
  bool numbers = true, error = false;
  for (int i = 0; i < 2; i++) {
    Node *v = n->args[i].value;
    const Type *t = check_needed(v, NULL);
    v->is_checked = true;
    error |= has_error(t);
    numbers &= is_number(plain((Type *)t));
  }
  if (error) return &type_error;
  if (!numbers) return NULL;
  for (int i = 0; i < 2; i++) require(n->args[i].value, &type_int);
  n->builtin = B_DIV;
  return &type_int;
}

static Node *piece(Loc loc, const char *text) {
  Node *n = new_node(N_TEXT, loc);
  n->name = text;
  return n;
}

// Two texts next to each other become one, because each value of html has one text before it and one after it.
static Node **add_piece(Node **items, int *count, int *cap, Loc loc, const char *text) {
  Node *last = *count ? items[*count - 1] : NULL;
  if (last && last->kind == N_TEXT) {
    Buf b = {0};
    buf_text(&b, last->name);
    buf_text(&b, text);
    last->name = b.data;
  } else LIST_ADD(items, *count, *cap, piece(loc, text));
  return items;
}

static const char *only_text(const Node *n) {
  return n->kind != N_STRING || n->item_count > 1 || (n->item_count && n->items[0]->kind != N_TEXT) ? NULL : n->item_count ? n->items[0]->name : "";
}

// Makes html"<div class=\"card\">...</div>" of it. check_html then makes every value safe for its place.
static void make_tag(Node *n) {
  static const char *const empty = " br col hr img input source track wbr ";
  const char *tag = n->name;
  Node **items = NULL;
  int count = 0, cap = 0, first = 0;
  bool alone = strstr(empty, text_format(" %s ", tag)) != NULL;
  for (int i = 0; i < n->arg_count; i++)
    if (n->args[i].name) error_at(n->args[i].loc, text_format("Write attributes like: %s({%s: ...})", tag, n->args[i].name), "`%s` is a tag, and its attributes go in { }", tag);
  LIST_ADD(items, count, cap, piece(n->loc, text_format("<%s", tag)));
  if (n->arg_count) {
    const Node *a = n->args[0].value;
    const char *text = only_text(a);
    if (a->kind == N_MAP) {
      first = 1;
      for (int i = 0; i + 1 < a->item_count; i += 2) {
        const char *name = only_text(a->items[i]);
        Node *v = a->items[i + 1];
        bool good = name && *name && v->kind != N_SPREAD;
        for (const char *p = name; good && *p; p++) good = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr("-_:", *p);
        if (!good) { error_at(a->items[i]->loc, "Write it in the code, like: {class: \"card\", \"data-id\": id}", "This is not the name of an attribute"); continue; }
        if (v->kind == N_NULL || (v->kind == N_BOOL && !v->flag && strncmp(name, "aria-", 5))) continue;
        if (v->kind == N_BOOL && v->flag && strncmp(name, "aria-", 5)) { items = add_piece(items, &count, &cap, v->loc, text_format(" %s", name)); continue; }
        bool quoted = v->kind == N_STRING;
        items = add_piece(items, &count, &cap, v->loc, text_format(quoted ? " %s=\"" : " %s=", name));
        if (quoted) for (int k = 0; k < v->item_count; k++) { // text and values, each made safe
          Node *part = v->items[k];
          if (part->kind != N_TEXT) { LIST_ADD(items, count, cap, part); continue; }
          Buf b = {0};
          for (const char *p = part->name; *p; p++) if (*p == '"') buf_text(&b, "&quot;"); else if (*p == '&') buf_text(&b, "&amp;"); else buf_add(&b, p, 1);
          if (b.len) items = add_piece(items, &count, &cap, part->loc, b.data);
        } else LIST_ADD(items, count, cap, v);
        if (quoted) items = add_piece(items, &count, &cap, v->loc, "\"");
      }
    } else if (a->kind == N_NULL || (text && !*text && n->arg_count > 1)) first = 1; // no attributes
  }
  items = add_piece(items, &count, &cap, n->loc, ">");
  if (alone && n->arg_count > first) error_at(n->loc, text_format("Write only its attributes, like: %s({class: \"wide\"})", tag), "`%s` can have nothing inside", tag);
  for (int i = first; i < n->arg_count; i++) {
    Node *v = n->args[i].value;
    if (v->kind == N_NULL) continue;
    if (is_tag(v) && !may_divide(v)) make_tag(v); // also button("Save"), which is a part of the screen on its own line
    LIST_ADD(items, count, cap, v);
  }
  if (!alone) items = add_piece(items, &count, &cap, n->loc, text_format("</%s>", tag));
  n->kind = N_HTML;
  n->items = items;
  n->item_count = count;
  n->args = NULL;
  n->arg_count = 0;
}

static bool starts_with_attributes(const Node *n) { return n->arg_count && !n->args[0].name && n->args[0].value->kind == N_MAP; }

#include "unsafe_check.h"
#include "place_check.h"
#include "window_check.h"

#include "convert_check.h"

// toast("Saved"), in the browser. On phones: check_notify.
static Type *check_toast(Node *n) {
  if (n->arg_count != 1 || n->args[0].name) return error_at(n->loc, "Write it like: toast(\"Saved\")", "`toast` is not used correctly"), check_args_only(n), &type_nothing;
  if (!in_event()) error_at(n->loc, "Use it in an event, like: button(\"Save\", onClick: () => toast(\"Saved\")). After a form, write: goTo(\"/\", flash: \"Saved\")", "`toast` shows a message in the browser, so it cannot be used here");
  check_arg(n, 0, &type_string);
  n->builtin = B_TOAST;
  screen_need_toast();
  return &type_nothing;
}

static Type *check_call(Node *n) {
  if (n->fn && n->fn->on_event) { // in the body of an event
    if (n->fn->queue) n->kind = N_QUEUE;
    check_inputs(n, n->fn);
    return &type_nothing;
  }
  if (!check_unsafe(n)) return &type_error;
  Var *place = find_var(n->name);
  if (place && is_places(place->type)) return check_content(n, place);
  Type *divided = may_divide(n) ? check_divide(n) : NULL;
  if (divided) return divided;
  if (program->window_count) {
    Type *word = check_window_word(n);
    if (word) return word;
    if (current && (current->is_view || current->outer) && is_for_websites(n)) {
      error_at(n->loc, WINDOW_PARTS, "`%s` is only for websites", n->name);
      check_args_only(n);
      if (n->b) check_block(n->b);
      return &type_nothing;
    }
  }
  if (is_tag(n) && (starts_with_attributes(n) || find_screen_part(n->name) < 0)) return make_tag(n), check_html(n);
  if (!program->window_count && is_in(true) && !find_fn(n->name) && !find_class(n->name) && !find_var(n->name)) phone_field(n);
  int screen_part = find_fn(n->name) || find_class(n->name) ? -1 : find_screen_part(n->name);
  if (screen_part >= 0 && strstr(" checkboxes dropdown tooltip empty dateRange dataTable rows step showWhen ", text_format(" %s ", n->name)) && find_var(n->name)) screen_part = -1; // a name in a program from before this part
  if (screen_part >= 0 && is_in(true)) {
    not_in_try(n);
    n->builtin = B_PART;
    n->op = screen_part;
    if (!program->window_count && !strcmp(n->name, "dataTable")) return check_data_table(n);
    return check_part(n);
  }
  const Fn *view = screen_part < 0 ? find_fn(n->name) : NULL;
  if (view && view->is_view && !view->is_window) take_look(n, view), take_places(n, view);
  if (n->b && screen_part < 0) {
    const char *help = !strcmp(n->name, "switch") ? "Use `match` for an enum, or `if` and `else if`." : find_fn(n->name) || find_var(n->name) ? "Remove the { }, or put the code on its own line." : did_you_mean(n->name, true);
    error_at(n->loc, help, "`%s` cannot have { } after it", n->name);
    check_args_only(n);
    return &type_error;
  }
  n->builtin = find_builtin(n->name);
  if (n->builtin) return check_builtin(n);
  if (!strcmp(n->name, "inLanguage") && !find_fn(n->name) && !find_class(n->name) && !place) return check_in_language(n);
  Fn *fn = n->fn = find_fn_to_use(n->name);
  Class *c = fn ? NULL : find_class(n->name);
  if (n->types && !(fn && fn->param_count) && !(c && c->param_count) && (fn || c || find_var(n->name))) error_at(n->loc, text_format("Write only: %s(...)", n->name), "`%s` has no types in < >", n->name);
  if (fn && fn->param_count && !(fn = n->fn = fn_for_call(n, fn))) return &type_error;
  if (c && c->param_count && !(c = class_for_call(n, c))) return &type_error;
  if (fn && fn->is_window) {
    error_at(n->loc, text_format("To open it, write: %s(...).open()", fn->name), "`%s` is a window, so it cannot be inside another window", fn->name);
    check_args_only(n);
    return &type_nothing;
  }
  if (fn && fn->is_view) {
    if (form_now) form_now->not_known = true; // it can have fields
    not_in_try(n);
    if (!is_in(true)) error_at(n->loc, NULL, "The view `%s` can only be used inside a `page` or another `view`", fn->name);
    check_inputs(n, fn);
    return &type_nothing;
  }
  if (fn) {
    if (fn->queue && current && !current->is_test) {
      if (fn->starts) return check_args_only(n), error_at(n->loc, text_format("Start it like: let work = try await %s.start(...)", fn->name), "`%s` is a task, so it runs in the background", fn->name), &type_error;
      error_at(n->loc, text_format("Put it in the queue: %s.add(...)", fn->name), "`%s` is a job, so it runs in the background", fn->name);
      check_inputs(n, fn);
      return &type_nothing;
    }
    if (fn->is_test_data && !is_testing()) error_at(n->loc, "To fill the database, run: asaan testdata, with the name of your file.", "`testData` can only be used in a `test`");
    if (fn->is_local) use_local(n, fn), forget_window_state();
    if (fn->is_async) takes_time(n, fn->name);
    if (is_notify(fn)) check_message(n, fn); else check_inputs(n, fn);
    if (fn->library) check_c_places(n, fn);
    if (fn->js_library) check_js_call(n, fn);
    if (fn->needs_user && !in_event()) give_user(n, fn);
    if (fn->is_remote || (fn->is_server && in_event())) can_fail(n, text_format("`%s` asks the server, so it", fn->name));
    else if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
    return fn->result;
  }
  if (c) {
    n->kind = N_NEW;
    n->class = c;
    if (c->is_handle) {
      check_args_only(n);
      error_at(n->loc, "It comes from a function of its `unsafe library`.", "`%s` is a handle, so it cannot be made here", c->name);
      return c->type;
    }
    if (c->is_interface) {
      check_args_only(n);
      error_at(n->loc, "Make an object of a class that has this interface.", "`%s` is an interface, so it cannot be made", c->name);
      return c->type;
    }
    check_inputs(n, &c->make);
    not_made_company(n->loc, c);
    for (int i = 0; i < c->field_count; i++)
      if (c->fields[i]->is_private && c->fields[i]->fallback) use_default(c->fields[i]->fallback);
    return c->type;
  }
  Type *short_word = check_short_word(n);
  if (short_word) return short_word;
  Builtin answer = answer_word(n->name);
  if (answer && is_in(false) && !find_var(n->name)) return check_answer_word(n, answer);
  int part = PAGE_PART_COUNT;
  while (--part >= 0 && strcmp(page_parts[part].name, n->name)) {}
  bool is_go_to = part >= 0 && page_parts[part].builtin == B_GO_TO;
  if (is_go_to && has_no_answer(n, "goTo", "go_to")) return check_args_only(n), &type_nothing;
  if (part >= 0 && page_parts[part].builtin >= B_META && find_var(n->name)) part = -1; // a name in a program from before these parts
  if (is_go_to && in_call_fn() && current->is_offline) return error_at(n->loc, "Use goTo in the page, after the call.", "An `offline fn` cannot go to another page, because it may run hours later"), &type_error;
  if (part >= 0 && (is_in(!is_go_to) || (is_go_to && in_call_fn()))) {
    n->builtin = page_parts[part].builtin;
    return check_page_part(n);
  }
  if (is_send(n)) return check_send(n);
  if (is_room_word(n)) return check_room_word(n);
  if (!strcmp(n->name, "connect") && is_in(true) && !find_var(n->name)) {
    check_args_only(n);
    error_at(n->loc, CONNECT_HELP, "`connect` needs a `let`, directly in the page");
    return &type_error;
  }
  bool is_server = find_server_call(NULL, n->name) != NULL;
  Var *var = find_var(n->name);
  if (is_server && (is_in(false) || (current && !in_event() && !var && !strcmp(n->name, "remake"))) && !(var && (!strcmp(n->name, "setLanguage") || !strcmp(n->name, "sentAll")))) return check_server(n, NULL);
  if (var) {
    Node *name = new_node(N_NAME, (Loc){n->loc.pos, (int)strlen(n->name)});
    name->name = n->name;
    n->kind = N_CALL_VALUE;
    n->a = name;
    calling = true;
    check_value(name, NULL);
    return check_value_call(n);
  }
  if (!strcmp(n->name, "env")) return check_env(n);
  if (!strcmp(n->name, "Pdf")) return check_pdf_new(n);
  if (!strcmp(n->name, "Database")) {
    check_args_only(n);
    error_at(n->loc, DATABASE_HELP, "A `Database` cannot be made inside a function, because every visit would connect again");
    return database_class.type;
  }
  if (is_server) return check_server(n, NULL);
  if (!strcmp(n->name, "json") && is_in(false)) {
    error_at(n->loc, "Write only the object, with the result type `json`: api GET \"/test\" (): json allow public { return { \"text\": \"hello\" } }", "`json(...)` is not needed. Write `return { ... }`");
    return &type_error;
  }
  if (!strcmp(n->name, "toast") && program->route_count) return check_toast(n);
  Type *browser_word = is_free_word(n->name) ? check_browser_word(n, n->name) : NULL;
  if (browser_word) return browser_word;
  if (!strcmp(n->name, "all")) return check_all(n);
  if (!strcmp(n->name, "first")) return check_first(n);
  if (!strcmp(n->name, "within")) return check_within(n);
  if (!strcmp(n->name, "sleep")) return check_sleep(n);
  if (!strcmp(n->name, "visit")) return check_visit(n);
  if (!strcmp(n->name, "parallel")) return check_parallel(n);
  if (!strcmp(n->name, "background")) return check_background(n);
  if (!strcmp(n->name, "shared")) return check_shared(n);
  if (!strcmp(n->name, "input")) return check_input(n);
  if (!strcmp(n->name, "ask") && is_new_mistake("ask")) {
    check_args_only(n);
    error_at(n->loc, ASK_HELP, "`ask` does not exist. To read the keyboard, use `input`");
    return &type_error;
  }
  if ((!strcmp(n->name, "send") || !strcmp(n->name, "sendAll")) && is_new_mistake(n->name)) {
    check_args_only(n);
    error_at(n->loc, "Use it directly in a `socket`, or in an `api` with the result `stream`. For other pages that listen, use: messages.send(\"news\", \"Hello\")", "`%s` cannot be used here", n->name);
    return &type_error;
  }
  check_args_only(n);
  if (!is_new_mistake(n->name)) return &type_error;
  int stage = planned_stage(n->name);
  if (screen_part >= 0) error_at(n->loc, "Write it in a page: page \"/\" () allow public { ... }. A function can give html: fn card(name: string): html { return html\"<b>{name}</b>\" }", "`%s` can only be used inside a `page`", n->name);
  else if (part >= 0) error_at(n->loc, is_go_to ? "Give the result back, and let the page or api go there." : "Write it in a page: page \"/\" () allow public { ... }. A function can give html: fn card(name: string): html { return html\"<b>{name}</b>\" }", is_go_to ? "`%s` can only be used inside an `api` or a `page`" : "`%s` can only be used inside a `page`", n->name);
  else if (!strcmp(n->name, "PublicError")) error_at(n->loc, "Write it like: fail PublicError(\"message\")", "`PublicError` can only be used with `fail`");
  else if (stage) error_at(n->loc, help_for_planned(n->name), "`%s` does not exist yet", n->name);
  else if (find_enum(n->name)) error_at(n->loc, text_format("Pick one of its choices, like: %s.%s", n->name, find_enum(n->name)->choices[0].name), "`%s` is an enum, not a function", n->name);
  else if (current_class && find_method(current_class, n->name)) error_at(n->loc, text_format("Write: this.%s(...)", n->name), "There is no function called `%s`", n->name);
  else if (find_global(n->name) && find_global(n->name)->alias) error_at(n->loc, "To make an object, use the name of the class itself.", "`%s` is another name for a type, not a function", n->name);
  else if (!strcmp(n->name, "records") && n->types) error_at(n->loc, "Write it in the screen itself: screen Main() { records<Note>() }. It is only for phone apps.", "`records` belongs directly into a `screen`");
  else error_at(n->loc, being_made_help(n->name) ? being_made_help(n->name) : did_you_mean(n->name, true), "There is no function called `%s`", n->name);
  return &type_error;
}

static Type *check_super(Node *n) {
  Fn *fn = current_class && current_class->parent ? find_method(current_class->parent, n->name) : NULL;
  Var *self = find_var("this");
  if (!current_class) self = NULL; // `this` of an enum or of a ready type
  if (!fn || !self || fn->is_private) {
    check_args_only(n);
    if (!self) error_at(n->loc, NULL, "`super` can only be used inside a class");
    else if (!current_class->parent) error_at(n->loc, NULL, "`%s` has no parent, so `super` cannot be used", current_class->name);
    else if (!fn) error_at(n->loc, NULL, "The parent `%s` has no function called `%s`", current_class->parent->name, n->name);
    else error_at(n->loc, NULL, "`%s` is private in `%s`", n->name, fn->class->name);
    return &type_error;
  }
  use_var(self);
  n->fn = fn;
  n->var = self;
  if (fn->is_async) takes_time(n, text_format("super.%s", fn->name));
  check_inputs(n, fn);
  if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
  return fn->result;
}

// ---------- Text for the database and for pages ----------

#define DB_HELP "Write it like: try await db.all<Note>(sql\"select id, text from notes\")"

#define BYTES_IN_DATABASE "Save them in a file, and keep its name in the database. Small ones can be saved as text: photo.toBase64()"

static bool is_simple_value(const Type *t) { return t->kind == TY_STRING || t->kind == TY_BOOL || t->kind == TY_TIME || is_number(t); }

// Values are sent to the database apart from the command, so they can never act as SQL.
// That only works outside quotes and comments.
static bool is_sql_value(Type *t);
static bool is_sql_list(const Type *t) { return t->kind == TY_LIST && !t->small && t->item->kind != TY_OPTIONAL && is_sql_value(t->item); }

static void check_sql(Node *n) {
  char in = 0; // inside ' " or `, or - for a line comment, * for a block comment
  bool ended = false, any = false;
  for (int i = 0; i < n->item_count; i++) {
    Node *part = n->items[i];
    if (part->kind != N_TEXT) {
      secret_ok = part;
      Type *t = check_needed(part, NULL);
      if (in == '-' || in == '*') error_at(part->loc, NULL, "A value cannot be inside a comment in SQL");
      else if (in) error_at(part->loc, "Remove the quotes around { }. For `like`, put the % in the value.", "A value in SQL must not have quotes around it");
      else if (ended) error_at(part->loc, "Remove what comes after `;`.", "Only one command can run at a time");
      else if (!has_error(t) && is_sql_list(t)) {
        const char *before = i ? n->items[i - 1]->name : "";
        size_t len = strlen(before);
        while (len && (before[len - 1] == ' ' || before[len - 1] == '\n')) len--;
        if (len < 3 || (before[len - 1] | 32) != 'n' || (before[len - 2] | 32) != 'i' || !strchr(" \n)", before[len - 3])) error_at(part->loc, "Write it like: where id in {ids}", "A list in SQL can only come after `in`");
      } else if (!has_error(t) && !is_sql_value(plain(t))) error_at(part->loc, plain(t)->kind == TY_BYTES ? BYTES_IN_DATABASE : "Use a bool, int, float, decimal, string or simple enum, or a list of them after `in`.", "`%s` cannot be sent to the database", t->name);
      any = true;
      continue;
    }
    for (const char *p = part->name; *p; p++) {
      if (in) {
        if (in == '-') { if (*p == '\n') in = 0; }
        else if (in == '*') { if (*p == '*' && p[1] == '/') in = 0, p++; }
        else if (*p == in) in = 0;
      } else if (*p == '-' && p[1] == '-') in = '-', p++;
      else if (*p == '/' && p[1] == '*') in = '*', p++;
      else if (*p == ';') ended = true;
      else if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
        if (ended) {
          error_at(n->loc, "Remove what comes after `;`.", "Only one command can run at a time");
          return;
        }
        any = true;
        if (*p == '\'' || *p == '"' || *p == '`') in = *p;
      }
    }
  }
  if (in && in != '-') error_at(n->loc, NULL, in == '*' ? "This SQL has a comment that is not closed" : "This SQL has a quote that is not closed");
  else if (!any) error_at(n->loc, DB_HELP, "This SQL command is empty");
  uses_web = true;
}

// In <script> and <style>, { } are normal. But {name} without spaces, where `name` is a name of the program, is
// surely meant as a value.
static void find_value_in_code(Node *n, const char *text) {
  for (const char *p = strchr(text, '{'); p; p = strchr(p + 1, '{')) {
    size_t len = 0;
    while ((p[1 + len] >= '0' && p[1 + len] <= '9') || p[1 + len] == '_' || ((p[1 + len] | 32) >= 'a' && (p[1 + len] | 32) <= 'z')) len++;
    const char *end = p + 1 + len;
    while (*end == '.' || *end == '_' || (*end >= '0' && *end <= '9') || ((*end | 32) >= 'a' && (*end | 32) <= 'z')) end++;
    if (!len || *end != '}') continue;
    const char *name = text_copy(p + 1, len), *code = NULL;
    for (const char *t = text; t < p; t++) {
      if (!strncmp(t, "<script", 7)) code = "script";
      else if (!strncmp(t, "<style", 6)) code = "style";
      else if (!strncmp(t, "</", 2)) code = NULL;
    }
    if (!code || !find_var(name)) continue;
    const char *all = text_copy(p + 1, (size_t)(end - p - 1));
    const char *help = !strcmp(code, "script")
      ? text_format("Use script(js\"let a = {{%s}}\"), or an attribute such as data-a=\"{%s}\". For real brackets, put spaces: { %s }", all, all, all)
      : text_format("Use stylesheet(css\".note { color: {{%s}} }\"). For real brackets, put spaces: { %s }", all, all);
    error_at(n->loc, help, "`{%s}` is not a value inside <%s>", all, code);
    return;
  }
}

static Type *check_html(Node *n) {
  Html html = {0};
  Buf places = {0};
  const char *problem = NULL, *help = NULL;
  uses_web = true;
  check_own_js(n);
  for (int i = 0; i < n->item_count; i++) {
    Node *part = n->items[i];
    if (part->kind == N_TEXT) {
      if (strchr(part->name, '{')) find_value_in_code(n, part->name);
      part->name = html_read(&html, part->name);
      continue;
    }
    Type *t = part->is_checked ? part->type : check_needed(part, NULL); // see check_divide
    if (problem) continue;
    char place = html_place(&html, &problem, &help);
    bool is_html = t->kind == TY_HTML || (t->kind == TY_LIST && t->item->kind == TY_HTML);
    if (!place) {
      problem = problem ? problem : "A value cannot go here";
      error_at(part->loc, help, "%s", problem);
      continue;
    }
    bool whole_one = strchr("AUW", place) != NULL;
    if (is_html && place != 't') error_at(part->loc, "Only plain values, such as a string, can go inside a tag.", "`html` can only go between tags");
    else if ((t->kind == TY_OPTIONAL && !whole_one) || t->kind == TY_NULL) {
      if (place == 't') may_be_null(part);
      else error_at(part->loc, "Without quotes, the attribute is left out when there is nothing: <a title={name}>", "This may be `null`, so it cannot be used inside quotes");
    } else if (!has_error(t) && !is_html && !is_simple_value(whole_one ? plain(t) : t)) error_at(part->loc, plain(t)->kind == TY_BYTES ? text_format("If it holds text, write: try %s.toText()", source_of(part)) : "Use a string, a number, a bool, `html` or a list of `html`.", "`%s` cannot be shown in html", t->name);
    buf_add(&places, is_html ? "h" : &place, 1);
  }
  if (!problem && !html_done(&html, &problem, &help)) error_at(n->loc, help, "%s", problem ? problem : "This html is not complete");
  n->name = places.len ? places.data : "";
  return &type_html;
}

static const Type *not_for_json(Type *t);
static void check_arg(Node *n, int i, Type *want);
static bool can_come_from_json(Type *t, Loc loc);
#include "store-check.h"
#include "table_check.h"

// ---------- Files and JSON ----------

static Type *check_file(Node *n) {
  static const struct { const char *name; int inputs; bool fails; const char *usage; } calls[] = {
    {NULL, 0, false, NULL},
    {"read", 1, true, "let text = try await file.read(path)"}, {"write", 2, true, "try await file.write(path, text)"},
    {"append", 2, true, "try await file.append(path, text)"}, {"exists", 1, false, "await file.exists(path)"},
    {"list", 1, true, "let names = try await file.list(path)"}, {"remove", 1, true, "try await file.remove(path)"},
    {"makeFolder", 1, true, "try await file.makeFolder(path)"},
    {"readBytes", 1, true, "let photo = try await file.readBytes(path)"}, {"writeBytes", 2, true, "try await file.writeBytes(path, bytes)"},
  };
  int call = sizeof calls / sizeof *calls - 1;
  while (call && strcmp(calls[call].name, n->name)) call--;
  bool right = call && n->kind == N_METHOD && !n->flag && n->arg_count == calls[call].inputs;
  for (int i = 0; i < n->arg_count; i++) right &= !n->args[i].name;
  if (!right) {
    check_args_only(n);
    if (call) error_at(n->loc, text_format("Use it like: %s", calls[call].usage), "`file.%s` is not used correctly", n->name);
    else error_at(n->loc2, "`file` has: read, write, append, readBytes, writeBytes, exists, list, remove and makeFolder.", "`file` has nothing called `%s`", n->name);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  uses_std = true;
  takes_time(n, text_format("file.%s", n->name));
  check_arg(n, 0, &type_string);
  check_company_file(NULL, n->args[0].value);
  if (n->arg_count > 1) {
    Node *data = n->args[1].value;
    Type *want = call == FILE_WRITE_BYTES ? &type_bytes : &type_string, *t = check_needed(data, want);
    if (t->kind == TY_BYTES && call == FILE_WRITE) error_at(data->loc, text_format("Write: try await file.writeBytes(%s, %s)", source_of(n->args[0].value), source_of(data)), "`file.write` is for text, but this is `bytes`");
    else if (t->kind == TY_STRING && call == FILE_WRITE_BYTES) error_at(data->loc, text_format("Write: try await file.write(%s, %s)", source_of(n->args[0].value), source_of(data)), "`file.writeBytes` is for bytes, but this is `string`");
    else require(data, want);
  }
  n->kind = N_FILE;
  n->op = call;
  n->a = NULL;
  if (calls[call].fails) can_fail(n, text_format("`file.%s`", n->name));
  return call == FILE_READ ? &type_string : call == FILE_READ_BYTES ? &type_bytes : call == FILE_EXISTS ? &type_bool : call == FILE_LIST ? list_of(&type_string) : &type_nothing;
}

// json.parse makes objects without calling the class, so it must be able to fill every field.
static bool can_come_from_json(Type *t, Loc loc) {
  bool ok = true;
  if (t->visiting || (t->kind == TY_CLASS && t->class->from_json)) return true;
  if (t->kind == TY_CLASS && (t->class == &error_class || t->class->is_error || t->class->is_handle || t->class == &reply_class || t->class == &run_class || t->class == &visit_class || t->class == &place_class || t->class == &database_class || t->class == &status_class || t->class == &change_class || t->class == &upload_class || t->class == &json_class || t->class == &picture_class || t->class == &pdf_class || t->class->core)) return error_at(loc, NULL, "`%s` cannot be made from JSON", t->name), false;
  t->visiting = true;
  if (t->item) ok = can_come_from_json(t->item, loc);
  if (t->kind == TY_CLASS) {
    t->class->from_json = true;
    for (int i = 0; ok && i < t->class->field_count; i++) {
      const Field *f = t->class->fields[i];
      if ((f->is_private || f->is_secret) && !f->fallback && f->type->kind != TY_OPTIONAL) {
        error_at(loc, "Give that field a default value.", "`%s` cannot be made from JSON, because its field `%s` is %s", t->name, f->name, f->is_secret ? "secret" : "private");
        ok = false;
      } else {
        if (f->fallback) use_default(f->fallback);
        ok = can_come_from_json(f->type, loc);
      }
    }
  }
  for (int i = 0; t->kind == TY_ENUM && ok && i < t->choices->choice_count; i++)
    for (int k = 0; ok && k < t->choices->choices[i].make.input_count; k++) ok = can_come_from_json(t->choices->choices[i].make.inputs[k].type, loc);
  t->visiting = false;
  return ok;
}

static Type *check_json_read(Node *n);

// What an AI cannot promise to give back. NULL when all of the type can be asked for. See an_json_shape in json.h
static const char *not_for_shape(Type *t) {
  if (has_error(t)) return NULL;
  if (t->visiting) return text_format("`%s` has itself inside", t->name);
  if (t->kind == TY_MAP || t->kind == TY_SET) return text_format("`%s` can have any names", t->name);
  if (is_union(t)) return text_format("`%s` is one of several types", t->name);
  if (t->kind == TY_ENUM) for (int i = 0; i < t->choices->choice_count; i++) if (t->choices->choices[i].make.input_count) return text_format("the choice `%s` of `%s` has values", t->choices->choices[i].name, t->name);
  const char *why = NULL;
  t->visiting = true;
  if (t->item) why = not_for_shape(t->item);
  if (t->kind == TY_CLASS) for (int i = 0; !why && i < t->class->field_count; i++) if (!t->class->fields[i]->is_private && !t->class->fields[i]->is_secret) why = not_for_shape(t->class->fields[i]->type);
  t->visiting = false;
  return why;
}

// json.shape<Bill>(): how the JSON of this type looks, as a JSON Schema. For asaan/ai
static Type *check_json_shape(Node *n) {
  Type *t = n->declared;
  if (n->kind != N_METHOD || n->flag || !t || n->arg_count) {
    check_args_only(n);
    error_at(n->loc, NULL, "Write it like: json.shape<Bill>()");
    return &type_string;
  }
  uses_json = true;
  n->kind = N_JSON;
  n->op = 1;
  n->a = NULL;
  const Type *bad = has_error(t) ? NULL : not_for_json(t);
  const char *why = bad || has_error(t) ? NULL : not_for_shape(t);
  if (bad) error_at(n->loc, json_help(bad, "Use values, lists, classes and enums."), "`%s` cannot be made from JSON", bad->name);
  else if (t->kind == TY_NULL || t->kind == TY_NOTHING) error_at(n->loc, NULL, "There is no type here");
  else if (why) error_at(n->loc, "Use a class, a list of a class, or an enum with plain choices.", "An AI cannot give back a `%s`: %s", t->name, why);
  return &type_string;
}

static Type *check_json(Node *n) {
  if (!strcmp(n->name, "shape")) return check_json_shape(n);
  bool parse = !strcmp(n->name, "parse"), text = !strcmp(n->name, "text");
  bool one = n->kind == N_METHOD && !n->flag && n->arg_count == 1 && !n->args[0].name;
  if (!strcmp(n->name, "read")) return check_json_read(n);
  if (!(parse || text) || !one || parse != (n->declared != NULL)) {
    check_args_only(n);
    if (parse) error_at(n->loc, "Write it like: try json.parse<Settings>(text)", n->declared ? "`json.parse` is not used correctly" : "`json.parse` needs a type between `<` and `>`");
    else if (text) error_at(n->loc, "Use it like: json.text(value)", "`json.text` is not used correctly");
    else error_at(n->loc2, "`json` has: text, parse and read.", "`json` has nothing called `%s`", n->name);
    fail_seen = true;
    return &type_error;
  }
  Type *t = n->declared;
  if (parse && !n->args[0].value->type) check_arg(n, 0, &type_string); // reply.json has checked it already
  else if (!parse) t = check_value(n->args[0].value, NULL);
  uses_json = true;
  n->kind = N_JSON;
  n->flag = parse;
  n->a = NULL;
  const Type *bad = has_error(t) ? NULL : not_for_json(t);
  if (bad) error_at(n->loc, json_help(bad, "JSON can have values, lists, maps, classes and enums."), parse ? "`%s` cannot be made from JSON" : "`%s` cannot become JSON", bad->name);
  else if (t->kind == TY_NULL || t->kind == TY_NOTHING) error_at(n->loc, NULL, "There is no value here to change to JSON");
  else if (parse && !has_error(t)) { if (can_come_from_json(t, n->loc)) not_sent_company(t, n->loc); }
  if (!parse) return &type_string;
  can_fail(n, "`json.parse`");
  return t;
}

// ---------- Waiting ----------

static int group_count;
static Node *group_place; // the one call of `all` that may give more than one value

// The call inside `try`, `await` and `catch`.
static Node *inside_try(Node *n) {
  while (n->kind == N_TRY || n->kind == N_CATCH || n->kind == N_AWAIT) n = n->a;
  return n;
}

// Can the program change something inside a value of this type, while someone else also uses it?
static bool can_change(Type *t) {
  if (!t || t->visiting) return false;
  t->visiting = true;
  bool can = can_change(t->item);
  if (t->kind == TY_CLASS)
    for (int i = 0; !can && i < t->class->field_count; i++) can = t->class->fields[i]->is_var || can_change(t->class->fields[i]->type);
  for (int i = 0; t->kind == TY_ENUM && !can && i < t->choices->choice_count; i++)
    for (int k = 0; !can && k < t->choices->choices[i].make.input_count; k++) can = can_change(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return can;
}

// Each call becomes a short function without inputs. It gets copies of the names that it uses.
// `group` is `all`, `first` or `within`: each call must wait for something. NULL: it can be any value, as in cache.get.
static Node *check_job(Node *call, bool *fails, const char *group) {
  Fn *fn = mem(sizeof *fn);
  Node *n = new_node(N_LAMBDA, call->loc), *body = new_node(N_BLOCK, call->loc), *line = new_node(N_EXPR, call->loc);
  *fn = (Fn){.name = "", .loc = call->loc, .is_short = true, .is_job = true, .is_line = true, .open_fails = true, .outer = current, .body = body};
  n->fn = fn;
  line->a = call;
  body->items = mem(sizeof *body->items);
  body->items[0] = line;
  body->item_count = 1;
  LIST_ADD(program->lambdas, program->lambda_count, program->lambda_cap, fn);

  Node *outer_loop = current_loop, *outer_awaited = awaited;
  Handler outer_handler = handler;
  Safe *before = safe_names;
  bool seen = fail_seen, outer_try = in_try;
  int start = name_count, errors = mistakes();
  current = fn;
  current_loop = NULL;
  handler = BY_TRY;
  in_try = false;
  fail_seen = false;
  awaited = call;
  if (!group) {
    fn->result = check_value(call, NULL);
  } else if (call->kind == N_AWAIT || call->kind == N_TRY || call->kind == N_CATCH) {
    error_at(call->loc, text_format("Write it like: try await %s(%s)", group, !strcmp(group, "within") ? "\"2 seconds\", f()" : "f(), g()"), "Write only the call here, without `try`, `await` or `catch`");
    awaited = NULL;
    fn->result = check_value(call->kind == N_AWAIT ? call : inside_try(call), NULL);
  } else fn->result = check_value(call, NULL);
  if (group && awaited && mistakes() == errors) error_at(call->loc, text_format("Do it before or after `%s`.", group), "This does not wait for anything, so it does not belong in `%s`", group);
  *fails |= fn->fails |= fail_seen;
  if (fn->result->kind != TY_NOTHING) line->kind = N_RETURN;
  end_names(start);
  safe_names = before;
  fail_seen = seen;
  handler = outer_handler;
  in_try = outer_try;
  current_loop = outer_loop;
  awaited = outer_awaited;
  current = fn->outer;
  n->type = fn_type(NULL, 0, fn->result, fn->fails);
  return n;
}

// The calls take turns, so one could change an object while another is in the middle of using it.
static void not_the_same_object(Node *n, const char *group) {
  for (int i = 1; i < n->item_count; i++) {
    const Fn *fn = n->items[i]->fn;
    for (int k = 0; k < fn->capture_count; k++)
      for (int j = 0; j < i; j++)
        for (int m = 0; m < n->items[j]->fn->capture_count; m++)
          if (n->items[j]->fn->captures[m] == fn->captures[k] && can_change(fn->captures[k]->type)) {
            error_at(n->args[i].loc, "Give each call its own object, or make the calls after each other.", "Two calls in one `%s` cannot use the same `%s`, because it has `var` fields", group, fn->captures[k]->name);
            j = i, k = fn->capture_count;
            break;
          }
  }
}

// await all(f(), g())
static Type *check_all(Node *n) {
  static const char *const help = "Write it like: let (a, b) = try await all(f(), g())";
  bool fails = false, right = n->arg_count > 1, gives = false, may = group_place == n;
  group_place = NULL;
  for (int i = 0; i < n->arg_count; i++) right &= !n->args[i].name;
  takes_time(n, "all");
  if (!right) {
    check_args_only(n);
    error_at(n->loc, help, "`all` needs two or more calls");
    fail_seen = true;
    return &type_error;
  }
  if (!current) return error_at(n->loc, NULL, "`all` cannot be used in a default value"), &type_error;
  uses_task = true;
  Type *t = mem(sizeof *t);
  Buf name = {0};
  *t = (Type){.kind = TY_GROUP, .id = ++group_count, .inputs = mem(sizeof *t->inputs * (size_t)n->arg_count), .input_count = n->arg_count};
  n->items = mem(sizeof *n->items * (size_t)n->arg_count);
  for (int i = 0; i < n->arg_count; i++) {
    n->items[i] = check_job(n->args[i].value, &fails, "all");
    t->inputs[i] = n->items[i]->fn->result;
    gives |= t->inputs[i]->kind != TY_NOTHING;
    buf_format(&name, "%s%s", i ? ", " : "(", t->inputs[i]->name);
  }
  n->item_count = n->arg_count;
  t->name = text_format("%s)", name.data);
  not_the_same_object(n, "all");
  n->kind = N_ALL;
  n->op = GROUP_ALL;
  if (fails) can_fail(n, "`all`");
  if (!gives) return &type_nothing;
  if (may || has_error(t)) return t;
  error_at(n->loc, help, "`all` gives more than one value, so each needs a name");
  return &type_error;
}

static Node **firsts; // every `first` of the program, see check_firsts
static int first_count, first_cap;

// await first(f(), g()): the first good answer. It fails only when all of them fail.
static Type *check_first(Node *n) {
  static const char *const help = "Write it like: let rate = try await first(rateFrom(\"one\"), rateFrom(\"two\"))";
  bool all_fail = true, right = n->arg_count > 1;
  for (int i = 0; i < n->arg_count; i++) right &= !n->args[i].name;
  group_place = NULL;
  if (!right) {
    if (awaited == n) awaited = NULL;
    check_args_only(n);
    error_at(n->loc, help, "`first` needs two or more calls. The first good answer counts");
    fail_seen = true;
    return &type_error;
  }
  takes_time(n, "first");
  if (!current) return error_at(n->loc, NULL, "`first` cannot be used in a default value"), &type_error;
  uses_task = true;
  Type *t = NULL;
  bool bad = false;
  n->items = mem(sizeof *n->items * (size_t)n->arg_count);
  for (int i = 0; i < n->arg_count; i++) {
    bool fails = false;
    n->items[i] = check_job(n->args[i].value, &fails, "first");
    all_fail &= fails;
    Type *result = n->items[i]->fn->result;
    if (has_error(result)) bad = true;
    else if (!t) t = result;
    else if (t != result) error_at(n->args[i].loc, "Let all of them give the same type.", "`first` gives one value, but these calls give `%s` and `%s`", t->name, result->name), bad = true;
  }
  n->item_count = n->arg_count;
  not_the_same_object(n, "first");
  n->kind = N_ALL;
  n->op = GROUP_FIRST;
  if (all_fail) can_fail(n, "`first`");
  LIST_ADD(firsts, first_count, first_cap, n);
  return bad ? &type_error : t;
}

// The milliseconds of a time as text, such as "2 seconds". 0: it is not one.
static int milliseconds_of(const char *text) {
  static const struct { const char *name; int ms; } times[] = {{"millisecond", 1}, {"second", 1000}, {"minute", 60000}, {"hour", 3600000}};
  size_t digits = strspn(text, "0123456789");
  if (!digits || digits > 6 || text[digits] != ' ') return 0;
  const char *unit = text + digits + 1;
  for (size_t i = 0; i < sizeof times / sizeof *times; i++) {
    size_t len = strlen(times[i].name);
    if (strncmp(unit, times[i].name, len) || (unit[len] && strcmp(unit + len, "s"))) continue;
    long long ms = (long long)atoi(text) * times[i].ms;
    return ms > 24 * 3600000 ? 0 : (int)ms;
  }
  return 0;
}

// await within("2 seconds", f()): an error when it takes longer.
static Type *check_within(Node *n) {
  static const char *const help = "Write it like: let weather = try await within(\"2 seconds\", loadWeather())";
  group_place = NULL;
  if (n->arg_count != 2 || n->args[0].name || n->args[1].name) {
    if (awaited == n) awaited = NULL;
    check_args_only(n);
    error_at(n->loc, help, "`within` needs a time and one call");
    fail_seen = true;
    return &type_error;
  }
  takes_time(n, "within");
  if (!current) return error_at(n->loc, NULL, "`within` cannot be used in a default value"), &type_error;
  const Node *time = n->args[0].value;
  if (time->kind == N_STRING && time->item_count == 1) time = time->items[0];
  n->ms = time->kind == N_TEXT ? milliseconds_of(time->name) : 0;
  if (!n->ms) error_at(n->args[0].loc, "Write a number and milliseconds, seconds, minutes or hours, up to 24 hours. Like: within(\"2 seconds\", loadWeather())", time->kind == N_TEXT ? "`%s` is not a time" : "`within` needs the time as plain text", time->kind == N_TEXT ? time->name : "");
  uses_task = true;
  bool fails = false;
  n->name2 = time->kind == N_TEXT ? time->name : "";
  n->items = mem(sizeof *n->items);
  n->items[0] = check_job(n->args[1].value, &fails, "within");
  n->item_count = 1;
  n->kind = N_ALL;
  n->op = GROUP_WITHIN;
  can_fail(n, "`within`");
  return n->items[0]->fn->result;
}

// A line with only `await all(...)`: the results are not needed.
static void drop_group(Node *a) {
  for (; a->kind != N_ALL; a = a->a) a->type = &type_nothing;
  a->type = &type_nothing;
  a->flag = true;
}

static void check_let_group(Node *n) {
  Node *all = inside_try(n->a);
  if (all->kind != N_CALL || strcmp(all->name, "all") || find_fn("all")) {
    check_let_many(n);
    return;
  }
  group_place = all;
  Type *t = check_needed(n->a, NULL);
  group_place = NULL;
  bool good = t->kind == TY_GROUP;
  if (good && t->input_count != n->item_count) {
    error_at(n->loc, "Use `_` for a result that you do not need.", "`all` has %d calls, but there are %d names", t->input_count, n->item_count);
    good = false;
  }
  for (int i = 0; i < n->item_count; i++) {
    Node *name = n->items[i];
    if (!strcmp(name->name, "_")) continue;
    Type *type = good ? t->inputs[i] : &type_error;
    if (type->kind == TY_NOTHING) error_at(name->loc, "Write `_` here.", "This call gives nothing back, so it cannot have a name"), type = &type_error;
    name->var = declare(name->name, name->loc, type, n->flag ? VAR_VAR : VAR_LET);
    if (type->kind != TY_OPTIONAL && !has_error(type)) make_safe(name->var);
  }
}

static Type *check_input(Node *n) {
  static const char *const help = "Write it like: let name = input(\"Your name? \")";
  const Fn *fn = current;
  bool is_visit = is_in(false), is_test = false;
  for (; fn; fn = fn->outer) is_test |= fn->is_test;
  if (n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, help, "`input` needs one question");
    return &type_string;
  }
  check_arg(n, 0, &type_string);
  if (is_visit) error_at(n->loc, "Visitors answer with a form. Its answers are the inputs of an `api` or a `page`.", "`input` reads the keyboard of this computer, so it cannot be used in a `page` or an `api`");
  if (is_test) error_at(n->loc, "Give the answer to a function as an input, and test that function.", "`input` cannot be used in a test, because nobody is there to answer");
  n->builtin = B_ASK;
  uses_ask = true;
  return &type_string;
}

static Type *check_sleep(Node *n) {
  takes_time(n, "sleep");
  if (n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, "Write it like: await sleep(500)", "`sleep` needs the time in milliseconds");
    return &type_nothing;
  }
  check_arg(n, 0, &type_int);
  uses_task = true;
  n->kind = N_SLEEP;
  return &type_nothing;
}

// ---------- Asking other servers ----------

// Is the name of the server written in the code, like "https://example.com/{path}"?
static bool has_known_host(const Node *n) {
  bool all = n->kind == N_TEXT || (n->kind == N_STRING && n->item_count == 1 && n->items[0]->kind == N_TEXT);
  const Node *first = n->kind == N_STRING && n->item_count ? n->items[0] : n;
  if (first->kind != N_TEXT) return false;
  const char *host = strstr(first->name, "://");
  return host && host[3] && (all || strpbrk(host + 3, "/?#"));
}

static Type *check_http(Node *n) {
  static const char *const inputs_of[] = {"url", "body", "query", "headers", "timeoutMs"};
  bool post = !strcmp(n->name, "post") || !strcmp(n->name, "put") || !strcmp(n->name, "patch"); // sends a body
  bool get = !strcmp(n->name, "get") || !strcmp(n->name, "delete"), right = (get || post) && n->kind == N_METHOD && !n->flag;
  Arg *inputs = mem(sizeof *inputs * HTTP_INPUTS);
  for (int i = 0; i < n->arg_count && right; i++) {
    int k = 0;
    if (!n->args[i].name) k = i;
    else while (k < HTTP_INPUTS && strcmp(inputs_of[k], n->args[i].name)) k++;
    right = k < HTTP_INPUTS && (n->args[i].name ? k != HTTP_URL && k != HTTP_BODY : k <= (post ? HTTP_BODY : HTTP_URL)) && !inputs[k].value;
    if (right) inputs[k] = n->args[i];
  }
  right = right && inputs[HTTP_URL].value && (get || inputs[HTTP_BODY].value);
  takes_time(n, text_format("http.%s", n->name));
  if (!right) {
    check_args_only(n);
    if (get) error_at(n->loc, text_format("Use it like: try await http.%s(url, query: {\"city\": city}, headers: {\"X-Key\": key}, timeoutMs: 5000)", n->name), "`http.%s` is not used correctly", n->name);
    else if (post) error_at(n->loc, text_format("Use it like: try await http.%s(url, value). It can also have query, headers and timeoutMs", n->name), "`http.%s` is not used correctly", n->name);
    else error_at(n->loc2, "`http` has: get, post, put, patch and delete.", "`http` has nothing called `%s`", n->name);
    fail_seen = true;
    return reply_class.type;
  }
  n->args = inputs;
  n->arg_count = HTTP_INPUTS;
  Type *map = map_of(&type_string, &type_string), *const types[] = {&type_string, NULL, map, map, &type_int};
  for (int i = 0; i < HTTP_INPUTS; i++)
    if (inputs[i].value && types[i]) check_arg(n, i, types[i]);
  if (post) {
    Type *t = check_needed(inputs[HTTP_BODY].value, NULL);
    const Type *bad = has_error(t) || t->kind == TY_STRING || t->kind == TY_BYTES ? NULL : not_for_json(t);
    if (bad || t->kind == TY_NULL) error_at(inputs[HTTP_BODY].loc, json_help(bad, "Text is sent as it is. Values, lists, maps, classes and enums are sent as JSON."), "`%s` cannot be sent", bad ? bad->name : "null");
    else if (t->kind != TY_STRING && t->kind != TY_BYTES) uses_json = true;
  }
  n->flag = is_own_file(here) || has_known_host(inputs[HTTP_URL].value); // the parts of Asaan itself never take an address from a visitor
  n->kind = N_HTTP;
  n->a = NULL;
  uses_task = uses_http = true;
  can_fail(n, text_format("`http.%s`", n->name));
  return reply_class.type;
}

// reply.json<Weather>() is the same as json.parse<Weather>(reply.text).
static Type *check_reply_json(Node *n) {
  if (n->kind != N_METHOD || !n->declared || n->arg_count) {
    check_args_only(n);
    error_at(n->loc, "Write it like: try reply.json<Weather>()", "`json` is not used correctly");
    fail_seen = true;
    return &type_error;
  }
  Node *text = new_node(N_FIELD, n->loc);
  text->name = "text";
  text->loc2 = n->loc2;
  text->a = n->a;
  text->type = &type_string;
  n->args = mem(sizeof *n->args);
  n->args[0] = (Arg){.loc = n->loc, .value = text};
  n->arg_count = 1;
  n->name = "parse";
  return check_json(n);
}

static Type *check_env(Node *n) {
  if (n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, "Use it like: env(\"SITE_NAME\") ?? \"My site\"", "`env` is not used correctly");
    return optional_of(&type_string);
  }
  check_arg(n, 0, &type_string);
  n->builtin = B_ENV;
  uses_std = program->uses_env = true;
  return optional_of(&type_string);
}

// ---------- After a `.` ----------

// Is this place allowed to change? It was already checked as a value.
static void require_change(Node *n) {
  if (n->constant) {
    error_at(n->loc, text_format("Copy it first: var copy = %s", n->constant->name), "`%s` is a constant, so it cannot change", n->constant->name);
    return;
  }
  switch (n->kind) {
    case N_NAME: {
      Var *var = n->var;
      if (!var) return;
      if (var->kind == VAR_STATE) {
        bool later = in_event() || (program->window_count && runs_later(current));
        for (Fn *fn = current; fn; fn = fn->outer) if (fn->is_local) fn->changes = later = true;
        if (!later) error_at(n->loc, "Change it in a function, like: button(\"Add\", onClick: () => count += 1)", "`%s` cannot change while the %s is made", n->name, program->window_count ? "window" : "page");
        return;
      }
      if (var->kind == VAR_COMPUTED) {
        error_at(n->loc, "Change what it is made from.", "`%s` is `computed`, so it cannot be set", n->name);
        return;
      }
      if (var->kind == VAR_VAR) {
        if (var->owner != current)
          error_at(n->loc, "It has its own copy of the value. Use a loop, or keep the value in a `var` field of an object, which is shared.", "A short function cannot change `%s`, which is outside it", n->name);
        return;
      }
      const char *help = var->kind == VAR_LET ? text_format("Use `var` instead of `let` on %s.", line_text(var->loc.pos)) : text_format("Copy it first: var copy = %s", n->name);
      error_at(n->loc, help, "`%s` cannot change", n->name);
      return;
    }
    case N_FIELD: {
      if (!n->a->type) { // the name of an enum or class, such as Kind.cash = 1
        if (!has_error(n->type)) error_at(n->loc, NULL, "`%s` cannot be set", n->name);
        return;
      }
      Field *f = n->a->type->kind == TY_CLASS ? find_field(n->a->type->class, n->name) : NULL;
      if (f && !f->is_var) error_at(n->loc2, f->class == &error_class || f->class == &reply_class || f->class == &run_class || f->class == &visit_class || f->class == &place_class || f->class == &status_class || f->class == &change_class || f->class == &upload_class || f->class == &picture_class ? NULL : text_format("Write `var %s` on %s.", f->name, line_text(f->loc.pos)), "The field `%s` cannot change", f->name);
      else if (!f && !has_error(n->a->type)) error_at(n->loc, NULL, "`%s` cannot be set", n->name);
      return;
    }
    case N_INDEX:
      if (n->a->type->kind == TY_LIST || n->a->type->kind == TY_MAP || n->a->type->kind == TY_BYTES) require_change(n->a);
      return;
    default:
      if (!has_error(n->type)) error_at(n->loc, "Save it in a `var` first, then change that.", "This is a temporary value, so changing it would do nothing");
  }
}

static Type *wanted_fn(Type *input, Type *result) {
  Type *t = mem(sizeof *t);
  *t = (Type){.kind = TY_FN, .name = "fn", .inputs = mem(sizeof(Type *)), .input_count = 1, .result = result};
  t->inputs[0] = input;
  return t;
}

// Checks a function that is given to map, filter or sort, and returns what it gives.
static Type *check_item_fn(Node *n, Type *item, Type *result, const char *usage) {
  Node *arg = n->args[0].value;
  Type *t = check_needed(arg, wanted_fn(item, result));
  if (has_error(t)) return &type_error;
  if (t->kind != TY_FN || (!result && t->result->kind == TY_NOTHING)) {
    error_at(arg->loc, text_format("Use it like: %s", usage), "`%s` needs a function%s", n->name, t->kind == TY_FN ? " that gives a value back" : "");
    return &type_error;
  }
  if (t->is_async || t->fails) {
    error_at(arg->loc, "Use a loop: for item in list { ... }", t->is_async ? "`%s` cannot wait, so its function cannot be `async`" : "`%s` needs a function that cannot fail", n->name);
    return &type_error;
  }
  if (!result) result = t->result;
  Type **inputs = mem(sizeof *inputs);
  inputs[0] = item;
  require(arg, fn_type(inputs, 1, result, false));
  return result;
}

static void check_arg(Node *n, int i, Type *want) {
  check_needed(n->args[i].value, want);
  require(n->args[i].value, want);
}

// ---------- Ready functions, see library.h ----------

static Type *check_library_error(Node *n, const char *help, const char *what, const Type *t) {
  error_at(n->loc, help, what, n->name, t->name);
  return &type_error;
}

// The one number type of all inputs of type N, such as in math.max(a, b).
static Type *check_numbers(const Arg *given, const LibInput *inputs, int count, Type *want) {
  Type *type = NULL;
  bool point = false;
  want = plain(want);
  if (want && !is_number(want)) want = NULL;
  for (int i = 0; i < count; i++) {
    if (strcmp(inputs[i].type, "N") || !given[i].value) continue;
    if (is_written_number(given[i].value)) {
      point |= has_point(given[i].value);
      continue;
    }
    Type *t = check_needed(given[i].value, want);
    if (is_number(t)) type = type ? type : t;
    else if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) may_be_null(given[i].value);
    else if (!has_error(t)) error_at(given[i].value->loc, NULL, "This must be a number, but it is `%s`", t->name);
    if (!is_number(t)) return &type_error;
  }
  if (type) return type;
  return want && (want->kind != TY_INT || !point) ? want : point ? &type_float : &type_int;
}

static void check_size(const Node *n);
static Node *already_checked; // the first input of start.year(2027), see check_set_time

// The value of an input that was not given.
static Node *library_default(Node *call, const char *text) {
  bool is_text = *text == '"', is_word = *text >= 'a' && *text <= 'z';
  Node *n = new_node(!strcmp(text, "null") ? N_NULL : is_text ? N_TEXT : is_word ? N_BOOL : N_INT, call->loc);
  n->name = is_text ? text_copy(text + 1, strlen(text) - 2) : text;
  n->flag = !strcmp(text, "true");
  return n;
}

static Type *check_library(Node *n, const LibFn *f, Type *self, Type *want) {
  if (f->flags & L_WAITS) takes_time(n, text_format("%s.%s", f->on, f->name));
  bool is_fake = !strcmp(f->on, "a fake");
  if (is_fake || !strcmp(f->on, "clock") || !strcmp(f->on, "network") || (!strcmp(f->on, "email") && !self)) {
    if (!is_testing()) error_at(n->loc, is_fake ? "Write it like: test \"a bill is late\" { use fake clock }" : NULL, is_fake ? "`use fake` can only be used in a test" : "`%s.%s` can only be used in a test", f->on, f->name);
    uses_fakes = uses_std = true;
  }
  int count;
  LibInput *inputs = library_inputs(f, &count);
  if (n->kind == N_FIELD && library_without_brackets(f)) n->kind = N_METHOD;
  Arg *given = mem(sizeof *given * (size_t)(count + 1)), *args = mem(sizeof *args * (size_t)(count + 1));
  bool right = n->kind == N_METHOD && n->arg_count <= count;
  for (int i = 0; right && i < n->arg_count; i++) {
    int k = i;
    if (n->args[i].name) for (k = 0; k < count && strcmp(inputs[k].name, n->args[i].name);) k++;
    right = k < count && !given[k].value;
    if (right) n->args[i].input = k, given[k] = args[i] = n->args[i];
  }
  for (int k = 0; right && k < count; k++) right = given[k].value || inputs[k].fallback;
  if (!right) {
    check_args_only(n);
    if (f->flags & L_FAILS) fail_seen = true;
    error_at(n->loc, text_format("Use it like: %s", library_usage(f)), "`%s` is not used correctly", n->name);
    return &type_error;
  }
  if (f->flags & L_CHANGES) require_change(n->a);
  LibTypes types = {.t = self ? self->item : NULL, .k = self ? self->key : NULL, .list = self && self->small ? self : NULL};
  if (types.list && f->result && *f->result == '{') return error_at(n->loc, text_format("Make a normal list first: let all: [%s] = [...%s]", self->item->name, source_of(n->a)), "`%s` does not work with a `%s`", n->name, self->name), &type_error;
  for (int k = 0; k < count; k++)
    if (!strcmp(inputs[k].type, "N") && !types.n) types.n = check_numbers(given, inputs, count, want);
  if (types.n && has_error(types.n)) return &type_error;
  types.u = types.t;
  int total = n->arg_count;
  for (int k = 0; k < count; k++) {
    if (!given[k].value) {
      if (!strcmp(inputs[k].fallback, "item")) continue;
      args[total++] = given[k] = (Arg){.loc = n->loc, .input = k, .value = library_default(n, !strcmp(f->on, "zip") && !strcmp(inputs[k].fallback, "\"\"") ? "\"\n\"" /* no password: "" is a mistake, see zip.h */ : !strcmp(inputs[k].fallback, "\"utc\"") ? text_format("\"%s\"", program->app_zone ? program->app_zone : program->is_phone ? "local" : "utc") : inputs[k].fallback)};
    }
    Node *value = given[k].value;
    if (!strncmp(inputs[k].type, "fn", 2)) {
      Node call = *n;
      call.args = &given[k];
      types.u = check_item_fn(&call, types.t, strstr(inputs[k].type, "bool") ? &type_bool : NULL, library_usage(f));
      if (has_error(types.u)) return &type_error;
    } else if (!types.t && strchr(inputs[k].type, 'T')) {
      Type *t = check_needed(value, NULL);
      if (t->kind == TY_LIST) types.t = t->item, types.list = t->small ? t : NULL;
      else if (t->kind == TY_OPTIONAL) may_be_null(value);
      else if (!has_error(t)) error_at(value->loc, text_format("Use it like: %s", library_usage(f)), "This must be a list, but it is `%s`", t->name);
      if (!types.t) return &type_error;
    } else {
      Type *type = library_type(inputs[k].type, &types);
      if (strcmp(inputs[k].type, "N") || (is_written_number(value) && value != already_checked)) if (value != already_checked) check_needed(value, type); // others were checked in check_numbers
      require(value, type);
    }
  }
  const Type *u = types.u;
  if (u && !has_error(u)) {
    if (f->needs == NEEDS_NUMBER && !is_number(u)) return check_library_error(n, text_format("Say what to use, like: %s", library_usage(f)), "`%s` needs numbers, but this is `%s`", u);
    if (f->needs == NEEDS_ORDER && !is_number(u) && u->kind != TY_STRING && u->kind != TY_TIME)
      return error_at(n->loc, text_format("Say what to use, like: people.%s((person) => person.name)", n->name), "Only numbers, text and times can be put in order, but this is `%s`", u->name), &type_error;
    if (f->needs == NEEDS_EQUAL && !can_compare(types.u)) return check_library_error(n, NULL, "`%s` cannot be used here, because functions cannot be compared", u);
    if (f->needs == NEEDS_LIST && u->kind != TY_LIST) return check_library_error(n, NULL, "`%s` is for a list of lists, but its items are `%s`", u);
    if (f->needs == NEEDS_KEY && !can_be_key(u)) return check_library_error(n, "Give a string, int, bool, or an enum without data.", "`%s` cannot make groups by `%s`", u);
  }
  n->kind = N_LIBRARY;
  n->lib = f;
  n->args = args;
  n->arg_count = total;
  if (!self) n->a = NULL;
  uses_library = true;
  if (f->flags & L_STD) uses_std = true;
  if (!strcmp(f->on, "mark")) uses_web = uses_std = uses_markdown = true;
  if (!strcmp(f->on, "aicore")) uses_ai = uses_std = true;
  if (!strcmp(f->on, "talker")) uses_talk = uses_ai = uses_web = uses_std = uses_http = uses_task = true;
  if (!strcmp(f->on, "worker")) uses_work = uses_ai = uses_web = uses_std = uses_http = uses_task = true;
  if (!strcmp(f->on, "ground")) uses_system = uses_talk = uses_ai = uses_web = uses_std = uses_http = uses_task = uses_zip = uses_run = true;
  if (!strcmp(f->on, "sock")) uses_std = uses_task = uses_http = uses_sock = true;
  if (!strcmp(f->on, "disk")) uses_std = uses_task = uses_disk = true;
  if (!strcmp(f->c, "an_compress") || !strcmp(f->c, "an_expand_bytes")) uses_expand = true;
  if (!strcmp(f->on, "zip")) uses_task = uses_zip = true;
  if (!strcmp(f->on, "excel")) uses_task = uses_excel = true;
  if (!strcmp(f->on, "word")) uses_task = uses_word = true;
  if (!strcmp(f->on, "pdf")) uses_task = uses_pdf = uses_pdf_read = true; // a PDF file is read with the widths and letters of `Pdf`
  if (!strcmp(f->c, "an_pdf_shrink")) uses_image = uses_pdf_small = true;
  for (int k = 0; k < count; k++) if (!strcmp(inputs[k].name, "max") && inputs[k].fallback && *inputs[k].fallback == '"') check_size(given[k].value);
  if (f->flags & L_FAILS) can_fail(n, text_format("`%s.%s`", f->on, f->name));
  if (!strcmp(f->name, "average") && types.u && types.u->kind == TY_DECIMAL) return library_type("decimal?", &types); // money stays exact
  return library_type(f->result, &types);
}

// log.info("Saved", user: user.id)
static Type *check_log(Node *n) {
  static const char *const levels[] = {"info", "warn", "error"};
  int level = 2;
  while (level >= 0 && strcmp(levels[level], n->name)) level--;
  if (level < 0) {
    check_args_only(n);
    error_at(n->loc2, other_name_help("log", n->name) ? other_name_help("log", n->name) : "`log` has: info, warn and error.", "`log` has nothing called `%s`", n->name);
    return &type_error;
  }
  bool right = n->kind == N_METHOD && n->arg_count && !n->args[0].name;
  for (int i = 1; i < n->arg_count; i++) right &= n->args[i].name != NULL;
  if (!right) {
    check_args_only(n);
    error_at(n->loc, text_format("Use it like: log.%s(\"Order saved\", order: 15, total: 99.5)", n->name), "`log.%s` is not used correctly", n->name);
    return &type_nothing;
  }
  check_arg(n, 0, &type_string);
  for (int i = 1; i < n->arg_count; i++) {
    Node *value = n->args[i].value;
    Type *t = check_needed(value, NULL);
    for (int k = 1; k < i; k++) if (!strcmp(n->args[k].name, n->args[i].name)) error_at(n->args[i].loc, NULL, "`%s` is given twice", n->args[i].name);
    if (t->kind != TY_NULL && !(t->kind == TY_OPTIONAL && can_show(t->item))) require_text(value);
    else if (t->kind == TY_NULL) may_be_null(value);
  }
  n->kind = N_LOG;
  n->op = level;
  n->a = NULL;
  uses_library = uses_std = true;
  return &type_nothing;
}

// math.round(x), time.now() and others.
static Type *check_group(Node *n, Type *want) {
  const char *group = n->a->name;
  if (!strcmp(group, "log")) return check_log(n);
  const LibFn *f = find_library(group, n->name);
  if (f && library_on_value(f)) { // time.year is time.now.year
    Node *moment = new_node(N_METHOD, n->a->loc);
    moment->name = "now", moment->loc2 = n->a->loc, moment->a = n->a;
    n->a = moment;
    return check_member(n, want);
  }
  if (f) return check_library(n, f, NULL, want);
  check_args_only(n);
  const char *help = other_name_help(group, n->name);
  error_at(n->loc2, help ? help : text_format("`%s` has: %s.", group, library_names(group)), "`%s` has nothing called `%s`", group, n->name);
  fail_seen = true;
  return &type_error;
}

static bool is_group_here(const char *name) { return is_library_group(name) && ((strcmp(name, "sock") && strcmp(name, "disk") && strcmp(name, "mark") && strcmp(name, "aicore") && strcmp(name, "talker") && strcmp(name, "ground") && strcmp(name, "worker")) || is_own_file(here)) && !find_fn(name) && !find_class(name) && !find_enum(name); }

// A number in the brackets sets a part, and gives a new time: start.year(2027), start.date(2026, 12, 31), start.clock(9, 30)
static Type *check_set_time(Node *n, const LibFn *f, Type *t, Type *want) {
  static const char *const day_parts[] = {"year", "month", "day"}, *const clock_parts[] = {"hour", "minute", "second"};
  Node *first = n->kind == N_METHOD && n->arg_count && !n->args[0].name ? n->args[0].value : NULL;
  Type *type = first ? check_needed(first, NULL) : NULL;
  if (!type || type->kind == TY_STRING || has_error(type)) {
    already_checked = first;
    return check_library(n, f, t, want);
  }
  const char *usage = library_set_usage(f);
  if (!usage) {
    for (int i = 1; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
    error_at(n->loc, "Set one of these: year, month, day, hour, minute, second, date or clock. Like: start.day(1)", "`%s` can only be read, not set", n->name);
    return &type_error;
  }
  bool is_date = !strcmp(f->name, "date"), is_clock = !strcmp(f->name, "clock");
  int most = is_date || is_clock ? 3 : 1, least = is_date ? 3 : 1, numbers = 0;
  while (numbers < n->arg_count && !n->args[numbers].name) numbers++;
  bool right = numbers >= least && numbers <= most && n->arg_count <= numbers + 1 && (n->arg_count == numbers || !strcmp(n->args[numbers].name, "zone"));
  if (!right) {
    for (int i = 1; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
    error_at(n->loc, text_format("Write it like: %s", usage), "`%s` is not used correctly", n->name);
    return &type_error;
  }
  Arg *args = mem(sizeof *args * 5);
  memcpy(args, n->args, sizeof *args * (size_t)n->arg_count);
  for (int i = 0; i < numbers; i++) args[i].name = is_date ? day_parts[i] : is_clock ? clock_parts[i] : f->name;
  for (int i = numbers; is_clock && i < 3; i++) { // start.clock(9) is 09:00:00
    Node *zero = new_node(N_INT, n->loc);
    zero->name = "0";
    args[n->arg_count++] = (Arg){.name = clock_parts[i], .loc = n->loc, .value = zero};
  }
  n->args = args;
  n->name = "with";
  already_checked = first;
  return check_library(n, library_with(), t, want);
}

static Type *check_builtin_member(Node *n, Type *t, Type *want) {
  if (t->kind == TY_TIME && n->a->kind == N_LIBRARY && !strcmp(n->a->lib->name, "now") && find_library("time", n->name) && !library_on_value(find_library("time", n->name)) && strcmp(n->name, "now"))
    return check_library(n, find_library("time", n->name), NULL, want); // time.now.today is time.today
  const LibFn *f = find_library(library_on(t), n->name);
  if (f && library_on_value(f) && t->kind == TY_TIME && library_without_brackets(f) && strcmp(f->inputs, "()")) return check_set_time(n, f, t, want);
  if (f && library_on_value(f)) return check_library(n, f, t, want);
  int m = 0;
  while (m < METHOD_COUNT && (methods[m].on != t->kind || strcmp(methods[m].name, n->name))) m++;
  if (m == METHOD_COUNT) {
    check_args_only(n);
    const char *help = did_you_mean_member(n->name, t);
    if (!help && t->kind == TY_MAP && t->key->kind == TY_STRING && n->kind == N_FIELD) help = text_format("To read a key of a map, write: %s[\"%s\"]", source_of(n->a), n->name);
    if (n->a->kind == N_NAME && find_library(n->a->name, n->name)) help = text_format("Here, `%s` is your own name, made on %s. Give that another name to use %s.%s(...).", n->a->name, line_text(n->a->var->loc.pos), n->a->name, n->name);
    error_at(n->loc2, help, "`%s` has nothing called `%s`", t->name, n->name);
    return &type_error;
  }
  bool named = false;
  for (int i = 0; i < n->arg_count; i++) named |= n->args[i].name != NULL;
  bool is_call = n->kind == N_METHOD;
  if (named || is_call != (methods[m].least >= 0) || (is_call && (n->arg_count < methods[m].least || n->arg_count > methods[m].most))) {
    check_args_only(n);
    error_at(n->loc, text_format("Use it like: %s", methods[m].usage), "`%s` is not used correctly", n->name);
    return &type_error;
  }
  n->method = methods[m].method;
  if (methods[m].changes) require_change(n->a);
  switch (n->method) {
    case M_TEXT_LENGTH: case M_BYTES_LENGTH: case M_LIST_LENGTH: case M_MAP_LENGTH: return &type_int;
    case M_TRIM: case M_UPPER: case M_LOWER: return &type_string;
    case M_TEXT_CONTAINS: case M_STARTS_WITH: case M_ENDS_WITH: check_arg(n, 0, &type_string); return &type_bool;
    case M_SPLIT: check_arg(n, 0, &type_string); return list_of(&type_string);
    case M_REPLACE:
      check_arg(n, 0, &type_string);
      check_arg(n, 1, &type_string);
      return &type_string;
    case M_ADD: check_arg(n, 0, t->item); return &type_nothing;
    case M_LIST_REMOVE: check_arg(n, 0, &type_int); return &type_nothing;
    case M_LIST_GET: check_arg(n, 0, &type_int); return optional_of(t->item);
    case M_LIST_CONTAINS:
      check_arg(n, 0, t->item);
      if (!can_compare(t->item)) error_at(n->loc, NULL, "Functions cannot be compared");
      return &type_bool;
    case M_EACH: {
      Type *simple = plain(want), *result = check_item_fn(n, t->item, simple && simple->kind == TY_LIST ? simple->item : NULL, methods[m].usage);
      return result->kind == TY_ERROR ? result : list_of(result);
    }
    case M_FILTER: check_item_fn(n, t->item, &type_bool, methods[m].usage); return t;
    case M_JOIN:
      if (t->item->kind == TY_HTML) { // cards.join(html"<hr>")
        check_arg(n, 0, &type_html);
        return &type_html;
      }
      if (t->item->kind != TY_STRING) error_at(n->loc, "Turn the items into text first: list.map((item) => \"{item}\").join(\", \")", "`join` is for a list of text, but this is `%s`", t->name);
      check_arg(n, 0, &type_string);
      return &type_string;
    case M_MAP_GET: check_arg(n, 0, t->key); return optional_of(t->item);
    case M_SET:
      check_arg(n, 0, t->key);
      check_arg(n, 1, t->item);
      return &type_nothing;
    case M_MAP_REMOVE: check_arg(n, 0, t->key); return &type_nothing;
    case M_HAS: check_arg(n, 0, t->kind == TY_SET ? t->item : t->key); return &type_bool;
    case M_SET_ADD: case M_SET_REMOVE: check_arg(n, 0, t->item); return &type_nothing;
    default: return list_of(t->key);
  }
}

static Type *check_json_part(Node *n);
static Type *check_picture_part(Node *n);
static Type *check_pdf_part(Node *n);

static Type *check_class_member(Node *n, Class *c) {
  if (c == &upload_class && !strcmp(n->name, "save")) return check_upload_save(n);
  if (c == &reply_class && !strcmp(n->name, "json")) return check_reply_json(n);
  if (c == &json_class) return check_json_part(n);
  if (c->core) return check_core_part(n, c);
  if (c == &picture_class) {
    Type *part = check_picture_part(n);
    if (part) return part;
  }
  if (c == &pdf_class) return check_pdf_part(n);
  Field *f = find_field(c, n->name);
  Fn *fn = find_method(c, n->name);
  uses_reply_bytes |= f == &reply_bytes;
  // Another website cannot make a browser do this: the secret word of `start` must be there. See login.an
  if (fn && !f && !is_own_file(here) && !strcmp(c->name, "LoginWith") && is_own_file(file_of(fn->loc.pos))) {
    if (!current || current != outer_fn() || !current->is_api || current->is_socket) error_at(n->loc2, "Write it in an api: api GET \"/login/google\" () fails allow public { try await google().start() }", "`%s` of a login can only be used directly in an `api`", fn->name);
    else if (!strcmp(fn->name, "finish")) current->finishes_login = true;
  }
  if (f) {
    if (f->is_private && f->class != current_class && f != &upload_bytes) error_at(n->loc2, NULL, "`%s` is private, so it can only be used inside `%s`", f->name, f->class->name);
    if (f->is_secret && secret_ok != n && !is_own_file(here)) error_at(n->loc2, "A secret can go to `auth.check` and to the database. It is never shown, sent or compared.", "`%s` is secret, so it cannot be used here", f->name);
    if (n->kind == N_FIELD) return f->type;
    Node *field = new_node(N_FIELD, (Loc){n->loc.pos, n->loc2.pos + n->loc2.len - n->loc.pos});
    field->name = n->name;
    field->loc2 = n->loc2;
    field->a = n->a;
    field->type = f->type;
    n->kind = N_CALL_VALUE;
    n->a = field;
    return check_value_call(n);
  }
  if (!fn) {
    Fn *of_class = find_static(c, n->name);
    Type *related = of_class ? NULL : check_related_name(n, c, NULL);
    if (related) return related;
    check_args_only(n);
    if (of_class) error_at(n->loc, text_format("Write: %s(...)", of_class->name), "`%s` is a `static fn`, so it is called on the name of the class", n->name);
    else error_at(n->loc2, did_you_mean_member(n->name, c->type), "`%s` has nothing called `%s`", c->name, n->name);
    return &type_error;
  }
  if (fn->is_getter && n->kind == N_METHOD) {
    check_args_only(n);
    error_at(n->loc, text_format("Write it without ( ): %s", source_of(&(Node){.loc = {n->loc.pos, n->loc2.pos + n->loc2.len - n->loc.pos}})), "`%s` is read like a field", n->name);
    return fn->result;
  }
  if (fn->is_getter) n->kind = N_METHOD;
  if (n->kind == N_FIELD) {
    error_at(n->loc, text_format("To call it, write: %s(...). To give it to other code, write: () => %s(...)", source_of(n), source_of(n)), "`%s` is a function, not a value", n->name);
    return &type_error;
  }
  if (fn->is_private && fn->class != current_class) error_at(n->loc2, NULL, "`%s` is private, so it can only be used inside `%s`", fn->name, fn->class->name);
  n->fn = fn;
  n->class = c;
  if (fn->is_async) takes_time(n, source_of(&(Node){.loc = {n->loc.pos, n->loc2.pos + n->loc2.len - n->loc.pos}}));
  check_inputs(n, fn);
  if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
  return fn->result;
}

#include "check_more.h"
#include "pdf_check.h"
#include "excel_check.h"
static Type *check_db(Node *n, Type *want, Node *base);
static Type *check_related_name(Node *n, Class *c, Type *want); // see table_model.h
static Type *check_related_call(Node *n, Type *want, Type **t);
static Type *check_model(Node *n, Type *want);

// int.parse, Payment.cash and other names that are not values themselves.
// sendWelcome.add("ali@example.com")
static Type *check_task_start(Node *n, Fn *job); // see work_check.h
static Type *check_queue(Node *n, Fn *fn) {
  if (fn->starts) return check_task_start(n, fn);
  if (strcmp(n->name, "add") || n->kind != N_METHOD || n->flag) {
    check_args_only(n);
    error_at(n->loc, text_format("Put it in the queue like: %s.add(...)", fn->name), "`%s` is a job. It has only `add`", fn->name);
    return &type_error;
  }
  if (!current) error_at(n->loc, NULL, "A job cannot be added in a default value");
  n->kind = N_QUEUE;
  n->a = NULL;
  n->fn = fn;
  check_inputs(n, fn);
  return &type_nothing;
}

static Type *check_named_member(Node *n, Type *want) {
  const char *name = n->a->name;
  Type *number = !strcmp(name, "int") ? &type_int : !strcmp(name, "float") ? &type_float : !strcmp(name, "decimal") ? &type_decimal : NULL;
  Enum *e = find_enum(name);
  Type *excel = is_group_here(name) && !strcmp(name, "excel") ? check_excel(n) : NULL;
  if (excel) return excel;
  if (is_group_here(name)) return check_group(n, want);
  if (is_more_group(name)) return check_more(n);
  if (!strcmp(name, "db")) return check_db(n, want, NULL);
  if (!strcmp(name, "file")) return check_file(n);
  if (!strcmp(name, "auth")) return check_auth(n);
  if (!strcmp(name, "json")) return check_json(n);
  if (is_server_group(name) && !e && !find_class(name)) return check_server(n, name);
  if (!strcmp(name, "http")) return check_http(n);
  if (number) {
    if (strcmp(n->name, "parse") || n->kind != N_METHOD || n->arg_count != 1 || n->args[0].name) {
      check_args_only(n);
      error_at(n->loc, text_format("To read a number from text, write: %s.parse(text)", name), "`%s.%s` is not used correctly", name, n->name);
      return number;
    }
    n->method = M_PARSE;
    n->a = NULL;
    check_arg(n, 0, &type_string);
    can_fail(n, text_format("`%s.parse`", name));
    return number;
  }
  if (e) {
    const char *best = NULL;
    int limit = 3, k = 0;
    for (; k < e->choice_count && strcmp(e->choices[k].name, n->name); k++) closer(n->name, e->choices[k].name, &best, &limit);
    if (k == e->choice_count && n->kind == N_FIELD && !strcmp(n->name, "all")) return check_all_choices(n, e);
    if (k == e->choice_count) {
      check_args_only(n);
      if (find_enum_fn(e, n->name)) {
        error_at(n->loc, text_format("Call it on a choice, like: %s.%s.%s(...)", name, e->choices[0].name, n->name), "`%s` is a function of the choices of `%s`", n->name, name);
        return &type_error;
      }
      error_at(n->loc2, best ? text_format("Did you mean `%s`?", best) : NULL, "`%s` has no choice called `%s`", name, n->name);
      return e->type;
    }
    Fn *make = &e->choices[k].make;
    if (n->kind == N_METHOD && !make->input_count) {
      check_args_only(n);
      error_at(n->loc, text_format("Write only: %s.%s", name, n->name), "`%s` holds no values", n->name);
      return e->type;
    }
    if (n->kind == N_FIELD && make->input_count) {
      error_at(n->loc, text_format("Write it like: %s.%s(%s: ...)", name, n->name, make->inputs[0].name), "`%s` needs its values", n->name);
      return e->type;
    }
    n->kind = N_CHOICE;
    n->a = NULL;
    n->op = k;
    n->fn = make;
    check_inputs(n, make);
    return e->type;
  }
  Class *c = find_class(name);
  Fn *of_class = c ? find_static(c, n->name) : NULL;
  if (of_class) {
    if (of_class->is_private && of_class->owner != current_class) error_at(n->loc2, NULL, "`%s` is private, so it can only be used inside `%s`", n->name, of_class->owner->name);
    return call_member(n, of_class, NULL);
  }
  check_args_only(n);
  int stage = planned_stage(name);
  if (stage) error_at(n->a->loc, help_for_planned(name), "`%s` does not exist yet", name);
  else if (c && c->static_count && is_own_file(file_of(c->loc.pos)) && !strcmp(name, "Markdown")) error_at(n->loc2, "Use markdown.read(\"posts/a.md\"), markdown.all(\"posts\") or markdown.toHtml(text).", "`markdown` has nothing called `%s`", n->name);
  else if (c && c->static_count && is_own_file(file_of(c->loc.pos)) && !strcmp(name, "Video")) error_at(n->loc2, "`video` has: read, convert, picture and sound.", "`video` has nothing called `%s`", n->name);
  else if (c && c->static_count) error_at(n->loc2, text_format("Its `static fn` is: %s(...). For other things, make an object first.", c->statics[0]->name), "`%s` has no `static fn` called `%s`", name, n->name);
  else error_at(n->a->loc, text_format("Make an object first, like: let item = %s(...)", name), "`%s` is a class, not an object", name);
  return &type_error;
}

static bool is_take(const Node *n);
static void start_take(Node *n);
static Type *check_take(Node *n, Type *t);

static Type *check_member(Node *n, Type *want) {
  if (program->window_count && n->kind == N_METHOD && opens_window(n)) return open_window(n);
  if (is_device(n, "sound")) return check_sound(n);
  if (is_device(n, "phone")) return check_phone(n);
  Type *asked = check_browser_member(n);
  if (!asked) asked = check_form_word(n);
  if (!asked) asked = check_model(n, want);
  if (asked) return asked;
  Node *a = n->a;
  Fn *job = a->kind == N_NAME && !find_var(a->name) ? find_fn_to_use(a->name) : NULL;
  if (job && job->queue) return check_queue(n, job);
  if (a->kind == N_NAME && !find_var(a->name) && !n->flag &&
      (is_group_here(a->name) || is_more_group(a->name) || find_enum(a->name) || find_class(a->name) || !strcmp(a->name, "int") || !strcmp(a->name, "float") || !strcmp(a->name, "decimal") || ((planned_stage(a->name) || !strcmp(a->name, "file") || !strcmp(a->name, "json") || !strcmp(a->name, "http") || !strcmp(a->name, "auth") || is_server_group(a->name)) && !find_fn(a->name))))
    return check_named_member(n, want);
  Var *line = a->kind == N_NAME ? find_var(a->name) : NULL;
  if (line && line->line) return check_line(n, line);
  if (line && line->part) return check_part_work(n, line);
  if (is_take(n)) start_take(n);
  Type *t = NULL, *related = check_related_call(n, want, &t);
  if (related) return related;
  if (!t) t = check_needed(a, NULL);
  if (t->kind == TY_EACH) return check_take(n, t);
  if (n->flag && t->kind == TY_OPTIONAL) {
    // Checks `.name` on a value that stands for the part that is not null.
    Node *safe = new_node(N_TEMP, a->loc), *member = new_node(n->kind, n->loc);
    safe->type = t->item;
    *member = *n;
    member->flag = false;
    member->a = safe;
    if (awaited == n) awaited = member;
    if (secret_ok == n) secret_ok = member;
    *n = (Node){.kind = N_SAFE, .loc = n->loc, .a = a, .b = member, .c = safe};
    Safe *before = safe_names;
    t = member->type = check_member(member, want);
    safe_in_both(before);
    return t->kind == TY_NOTHING ? t : optional_of(t);
  }
  if (n->flag && !has_error(t) && t->kind != TY_NULL) error_at(n->loc, "Use `.` instead.", "This is never `null` here, so `?.` is not needed");
  if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) {
    may_be_null(a);
    t = &type_error;
  }
  bool wrong;
  Fn *own = find_own(n, t, &wrong);
  if (own) return call_member(n, own, a);
  if (wrong) return check_args_only(n), &type_error;
  if (is_union(t)) {
    needs_one_type(a);
    t = &type_error;
  }
  if (t->kind == TY_CLASS && t->class == &database_class) return check_db(n, want, a);
  if (n->kind == N_METHOD && n->declared && !has_error(t) && strcmp(n->name, "json")) {
    check_args_only(n);
    error_at(n->loc, "Remove the part between `<` and `>`.", "`%s` needs no type, because `%s` is not a database", n->name, source_of(a));
    return &type_error;
  }
  if (t->kind == TY_CLASS) return check_class_member(n, t->class);
  if (t->kind == TY_ENUM && find_enum_fn(t->choices, n->name)) return call_member(n, find_enum_fn(t->choices, n->name), a);
  if (t->kind == TY_STRING || t->kind == TY_BYTES || t->kind == TY_LIST || t->kind == TY_MAP || t->kind == TY_SET || t->kind == TY_TIME || is_number(t)) return check_builtin_member(n, t, want);
  check_args_only(n);
  if (!has_error(t)) error_at(n->loc2, a->kind == N_FN_VALUE ? text_format("To call it, write: %s(...)", a->name) : own_help(n->name, t), "`%s` has nothing called `%s`", t->name, n->name);
  return &type_error;
}

// items[1..3], with the last one, as in a loop
static Type *check_slice(Node *n) {
  Type *t = check_needed(n->a, NULL);
  const LibFn *f = library_part(t);
  Arg *args = mem(sizeof *args * 2);
  args[0] = (Arg){.loc = n->b->loc, .value = n->b};
  args[1] = (Arg){.loc = n->c->loc, .value = n->c};
  n->args = args;
  n->arg_count = 2;
  n->b = n->c = NULL;
  if (f) {
    n->kind = N_METHOD;
    n->name = "..";
    return check_library(n, f, t, NULL);
  }
  check_args_only(n);
  if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) may_be_null(n->a);
  else if (is_union(t)) needs_one_type(n->a);
  else if (!has_error(t)) error_at(n->loc, NULL, "`[ .. ]` is for lists and text, but this is `%s`", t->name);
  return &type_error;
}

static Type *check_index(Node *n) {
  if (n->c) return check_slice(n);
  Type *t = check_needed(n->a, NULL);
  Type *key = t->kind == TY_MAP ? t->key : t->kind == TY_LIST || t->kind == TY_BYTES ? &type_int : NULL;
  if (t->kind == TY_CLASS && t->class == &json_class) return check_json_at(n);
  check_needed(n->b, key);
  if (key) {
    require(n->b, key);
    if (t->kind == TY_BYTES) return uses_library = true, &type_int;
    return t->kind == TY_MAP ? optional_of(t->item) : t->item;
  }
  if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) may_be_null(n->a);
  else if (is_union(t)) needs_one_type(n->a);
  else if (!has_error(t))
    error_at(n->loc, t->kind == TY_STRING ? "To get the letters, write: text.split(\"\")" : t->kind == TY_SET ? text_format("To see if a value is in it, write: %s.has(value)", source_of(n->a)) : NULL, "`[ ]` is for lists and maps, but this is `%s`", t->name);
  return &type_error;
}

// ---------- Short functions ----------

static void check_input_names(const Fn *fn);

static Type *check_lambda(Node *n, Type *want) {
  Fn *fn = n->fn;
  Type *w = want && want->kind == TY_FN && !fn->inner_name ? want : NULL;
  if (w && w->input_count != fn->input_count) {
    error_at(n->loc, NULL, "This function should take %d input%s, but it takes %d", w->input_count, w->input_count == 1 ? "" : "s", fn->input_count);
    w = NULL;
  }
  Fn *outer = current;
  Node *outer_loop = current_loop;
  Handler outer_handler = handler;
  Node *place_loop = in_place_loop;
  bool seen = fail_seen, outer_try = in_try;
  int start = name_count;
  Safe *before = safe_names;
  fn->outer = outer;
  if (fn->inner_name) check_input_names(fn);
  else {
    fn->result = w ? w->result : NULL;
    fn->open_fails = !w;
    fn->fails = w && w->fails;
  }
  current = fn;
  current_loop = fn->is_place ? place_loop : NULL;
  in_place_loop = NULL;
  handler = NOT_HANDLED;
  in_try = false;
  LIST_ADD(program->lambdas, program->lambda_count, program->lambda_cap, fn);

  Type **inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
  for (int i = 0; i < fn->input_count; i++) {
    Input *input = &fn->inputs[i];
    if (!input->type && w) input->type = w->inputs[i];
    if (!input->type) {
      error_at(input->loc, text_format("Write it like: (%s: int) => ...", input->name), "The type of `%s` is not known here", input->name);
      input->type = &type_error;
    }
    inputs[i] = input->type;
    input->var = declare(input->name, input->loc, input->type, VAR_INPUT);
  }
  Node *line = fn->is_line ? fn->body->items[0] : NULL;
  if (line && line->kind == N_EXPR && (!fn->result || fn->result->kind != TY_NOTHING)) {
    Type *t = check_value(line->a, fn->result);
    if (!fn->result && t->kind == TY_NULL) {
      error_at(line->loc, NULL, "This function only gives `null`, so its type is not known");
      t = &type_error;
    }
    if (!fn->result) fn->result = t;
    if (t->kind != TY_NOTHING) line->kind = N_RETURN, require(line->a, fn->result);
    else if (fn->result->kind != TY_NOTHING) error_at(line->loc, NULL, "This function must give back %s, but this gives nothing", a_type(fn->result));
  } else {
    check_block(fn->body);
    if (!fn->result) fn->result = &type_nothing;
    if (fn->result->kind != TY_NOTHING && !has_error(fn->result) && !leaves(fn->body))
      error_at(n->loc, "Make sure every path ends with `return`.", "This function must give back %s, but it can end without `return`", a_type(fn->result));
  }
  end_names(start);
  safe_names = before;
  current = outer;
  current_loop = outer_loop;
  handler = outer_handler;
  in_try = outer_try;
  fail_seen = seen;
  return fn->is_async ? async_fn_type(inputs, fn->input_count, fn->result, fn->fails) : fn_type(inputs, fn->input_count, fn->result, fn->fails);
}

static Type *check_name(Node *n, Type *want) {
  calling = false;
  Var *var = n->var = find_var(n->name);
  if (var) {
    if (var->line) error_at(n->loc, text_format("Write: %s.send(\"Hello\"), %s.isConnected or %s.close()", var->name, var->name, var->name), "`%s` is a connection, not a value", var->name);
    if (var->part) error_at(n->loc, text_format("Write what to do with it, like: %s.focus()", var->name), "`%s` is the name of a part, not a value", var->name);
    if (is_places(var->type) && !is_asking) error_at(n->loc, text_format("To show it, write: %s()%s", var->name, var->type->is_parts ? "" : text_format(". To ask if it is there: if %s != null { }", var->name)), "`%s` holds parts, so it is not a value", var->name);
    use_var(var);
    var->used = true;
    if (made_from) {
      LIST_ADD(made_from->needs, made_from->need_count, made_from->need_cap, var);
      made_from->is_loose |= var->is_loose;
    }
    return known_type(var);
  }
  const Constant *constant = find_constant(n->name);
  if (constant) return use_constant(constant, n, want);
  Fn *fn = find_fn_to_use(n->name);
  if (fn && fn->param_count) {
    error_at(n->loc, text_format("Call it in a short function, like: (value) => %s(value)", n->name), "`%s` has types in < >, so it is not a value by itself", n->name);
    return &type_error;
  }
  if (fn && fn->result && fn->result->kind == TY_EACH) {
    error_at(n->loc, text_format("Call it in a loop: for value in %s(...) { }", n->name), "`%s` gives its values one by one, so it is not a value itself", n->name);
    return &type_error;
  }
  if (fn) {
    n->kind = N_FN_VALUE;
    if (fn->is_view) {
      error_at(n->loc, text_format("To show it, write: %s(...)", fn->name), "`%s` is a view, not a value", fn->name);
      return &type_error;
    }
    if (fn->is_local) {
      Type **types = mem(sizeof *types * (size_t)(fn->input_count + 1));
      for (int i = 0; i < fn->input_count; i++) types[i] = fn->inputs[i].type;
      call_later(n, fn->input_count, types);
      if (has_rest(fn)) { // it has the list already
        Arg *last = &n->fn->body->items[0]->a->args[fn->input_count - 1];
        Node *spread = new_node(N_SPREAD, n->loc);
        spread->a = last->value;
        last->value = spread;
      }
      return check_lambda(n, NULL);
    }
    if (fn->js_library) {
      error_at(n->loc, text_format("Write a function around it, like: () => %s(...)", fn->name), "`%s` is a function of a browser library, so it is not a value", fn->name);
      return &type_error;
    }
    if (fn->library) {
      error_at(n->loc, text_format("Write a function around it, like: () => unsafe %s(...)", fn->name), "`%s` is a C function, so it is not a value", fn->name);
      return &type_error;
    }
    if (fn->needs_user && !in_event()) error_at(n->loc, "Call it, inside `allow user`.", "`%s` needs a signed-in user, so it is not a value here", fn->name);
    n->fn = fn;
    fn->used_as_value = true;
    Type **inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
    for (int i = 0; i < fn->input_count; i++) inputs[i] = fn->inputs[i].type;
    return fn->is_async ? async_fn_type(inputs, fn->input_count, fn->result, fn->fails) : fn_type(inputs, fn->input_count, fn->result, fn->fails);
  }
  if (!strcmp(n->name, "db")) return n->op = 0, database_value(n);
  if (!is_new_mistake(n->name)) return &type_error;
  for (int i = 0; i < program->shared_count; i++)
    if (!strcmp(program->shared[i]->name, n->name)) return error_at(n->loc, "It lives in the browser. Give its value to the server as an input of a `server fn`.", "The `state` `%s` can only be used in a `page` or `view`", n->name), &type_error;
  int stage = planned_stage(n->name);
  Enum *e = find_enum(n->name);
  if (find_builtin(n->name)) error_at(n->loc, text_format("To call it, write: %s(...)", n->name), "`%s` is a function, not a value", n->name);
  else if (!strcmp(n->name, "this")) error_at(n->loc, current && current->owner ? "Give the object to it as an input, or remove `static`." : NULL, current && current->owner ? "A `static fn` has no `this`" : "`this` can only be used inside a class");
  else if (find_global(n->name) && find_global(n->name)->alias) error_at(n->loc, NULL, "`%s` is a type, not a value", n->name);
  else if (find_class(n->name)) error_at(n->loc, text_format("To make an object, write: %s(...)", n->name), "`%s` is a class, not a value", n->name);
  else if (e) error_at(n->loc, text_format("Pick one of its choices, like: %s.%s", n->name, e->choices[0].name), "`%s` is an enum, not a value", n->name);
  else if (!strcmp(n->name, "file")) error_at(n->loc, "Write it like: try await file.read(path)", "`file` is not a value");
  else if (!strcmp(n->name, "http")) error_at(n->loc, "Write it like: try await http.get(url)", "`http` is not a value");
  else if (!strcmp(n->name, "json")) error_at(n->loc, "Write it like: json.text(value)", "`json` is not a value");
  else if (is_more_group(n->name)) error_at(n->loc, more_help(n->name), "`%s` is not a value", n->name);
  else if (!strcmp(n->name, "auth")) error_at(n->loc, "Write it like: try await auth.hash(password)", "`auth` is not a value");
  else if (!strcmp(n->name, "input")) error_at(n->loc, "Write it like: let name = input(\"Your name? \")", "`input` is a function, not a value");
  else if (!strcmp(n->name, "ask")) error_at(n->loc, ASK_HELP, "`ask` does not exist. To read the keyboard, use `input`");
  else if (!strcmp(n->name, "env")) error_at(n->loc, "Write it like: env(\"SITE_NAME\")", "`env` is not a value");
  else if (is_group_here(n->name)) error_at(n->loc, strcmp(n->name, "log") ? text_format("It has: %s. Like: %s.%s(...)", library_names(n->name), n->name, !strcmp(n->name, "time") ? "now" : text_copy(library_names(n->name), strcspn(library_names(n->name), ", "))) : "Write it like: log.info(\"message\")", "`%s` is not a value", n->name);
  else if (!strcmp(n->name, "Set")) error_at(n->loc, "Write it like: Set([1, 2])", "`Set` is not a value");
  else if (!strcmp(n->name, "Bytes")) error_at(n->loc, "Write it like: var data = Bytes()", "`Bytes` is not a value");
  else if (stage) error_at(n->loc, help_for_planned(n->name), "`%s` does not exist yet", n->name);
  else if (current_class && find_field(current_class, n->name)) error_at(n->loc, text_format("Write: this.%s", n->name), "`%s` does not exist here", n->name);
  else error_at(n->loc, being_made_help(n->name) ? being_made_help(n->name) : is_loose_name(n->name) ? LOOSE_HELP : did_you_mean(n->name, false), "`%s` does not exist here", n->name);
  return &type_error;
}

#include "check_each.h"

static Type *check_value(Node *n, Type *want) {
  const Type *asked = want;
  Type *ruled = want && plain(want)->rules ? plain(want) : NULL;
  if (ruled && n->kind != N_IF && n->kind != N_MATCH && n->kind != N_TRY && n->kind != N_AWAIT && n->kind != N_CATCH && n->kind != N_DEFAULT) want = without_rules(want);
  if (want == &any_many && n->kind != N_TRY && n->kind != N_AWAIT && n->kind != N_CATCH && n->kind != N_MANY) want = NULL;
  Type *t = &type_error, *simple = plain(want);
  if (is_union(simple)) simple = type_for_value(n, simple);
  unsigned __int128 digits;
  switch (n->kind) {
    case N_INT:
      t = simple && is_number(simple) ? simple : &type_int;
      // -9223372036854775808 is handled together with its minus sign below.
      if (t->kind == TY_INT && (!parse_decimal(n->name, &digits) || digits / 1000000000000u > INT64_MAX))
        error_at(n->loc, "The largest int is 9223372036854775807.", "This number is too big for `int`");
      if (t->kind == TY_DECIMAL && !parse_decimal(n->name, &digits)) error_at(n->loc, NULL, "This number is too big for `decimal`");
      break;
    case N_FLOAT:
      t = simple && simple->kind == TY_DECIMAL ? simple : &type_float;
      if (t->kind == TY_DECIMAL && !parse_decimal(n->name, &digits))
        error_at(n->loc, "A decimal keeps up to 12 digits after the point.", "This number does not fit in `decimal`");
      break;
    case N_BOOL: t = &type_bool; break;
    case N_NULL: t = &type_null; break;
    case N_TEXT: t = &type_string; break;
    case N_TEMP: t = n->type; break;
    case N_DATABASE: t = database_value(n); break;
    case N_STRING:
      for (int i = 0; i < n->item_count; i++) check_needed(n->items[i], NULL), require_text(n->items[i]);
      t = &type_string;
      break;
    case N_TRANSLATE: t = check_translated(n); break;
    case N_AWAIT: t = check_await(n, want); break;
    case N_HTML: t = check_html(n); break;
    case N_CODE:
      error_at(n->loc, text_format("Write it like: %s", n->flag ? "stylesheet(css\"...\")" : "script(js\"...\")"), "`%s` can only be used inside %s", n->flag ? "css" : "js", n->flag ? "stylesheet(...)" : "script(...)");
      break;
    case N_SQL:
      check_sql(n);
      error_at(n->loc, DB_HELP, "`sql` can only be used inside a call of `db`");
      break;
    case N_LIST: t = check_list(n, simple); break;
    case N_MAP: t = check_map(n, simple); break;
    case N_NAME: t = check_name(n, want); break;
    case N_CALL: t = is_new(n, "Set") ? check_new_set(n, simple) : is_new(n, "Bytes") ? check_new_bytes(n) : check_call(n); break;
    case N_CALL_VALUE:
      check_needed(n->a, NULL);
      t = check_value_call(n);
      break;
    case N_SUPER: t = check_super(n); break;
    case N_FIELD: case N_METHOD: t = check_member(n, want); break;
    case N_INDEX: t = check_index(n); break;
    case N_LAMBDA: t = check_lambda(n, simple); break;
    case N_TRY: t = check_try(n, want); break;
    case N_CATCH: t = check_catch(n, want, true); break;
    case N_NOT:
      check_condition(n->a);
      t = &type_bool;
      break;
    case N_NEGATE:
      if (n->a->kind == N_INT && !strcmp(n->a->name, "9223372036854775808") && (!simple || !is_number(simple) || simple->kind == TY_INT)) {
        n->a->type = t = &type_int;
        break;
      }
      t = check_needed(n->a, simple);
      if (t->kind == TY_CLASS) {
        t = use_minus(n, t);
        break;
      }
      if (!has_error(t) && !is_number(t)) {
        if (t->kind == TY_OPTIONAL) may_be_null(n->a);
        else if (is_union(t)) needs_one_type(n->a);
        else error_at(n->loc, NULL, "`-` is only for numbers, but this is `%s`", t->name);
        t = &type_error;
      }
      break;
    case N_IS: t = check_is(n); break;
    case N_RULED: t = check_ruled(n); break;
    case N_MORE: t = n->op == MORE_RANDOM ? check_random(n) : n->type; break;
    case N_WITH: t = check_with(n); break;
    case N_BINARY: t = check_binary(n, simple); break;
    case N_DEFAULT: t = check_default(n, simple); break;
    case N_IF: t = check_if(n, want, true); break;
    case N_MATCH: t = check_match(n, want, true); break;
    case N_MANY: t = check_many(n, want); break;
    case N_SPREAD: check_lost_spread(n); break;
    default: break;
  }
  if (t->kind == TY_EACH) t = check_each_place(n, t);
  t = after_rules(n, t);
  n->type = t;
  if (used_package_count) use_rights(n, rights_of(n));
  if (ruled && !t->rules && fits_rules(n, ruled)) t = ruled;
  return n->type = check_many_here(n, t, asked);
}

// ---------- Statements ----------

static void check_set(Node *n) {
  Node *place = n->b;
  Type *type;
  if (place->kind == N_NAME) {
    Var *var = place->var = find_var(place->name);
    if (!var && find_constant(place->name)) {
      bool base = find_constant(place->name)->value->kind == N_DATABASE;
      error_at(place->loc, base ? "Use a new variable: let shop = ..." : "Use a `var` inside a function for a value that changes.", "`%s` is a %s, so it cannot change", place->name, base ? "database" : "constant");
      check_value(n->a, NULL);
      return;
    }
    if (!var) {
      const char *help = did_you_mean(place->name, false);
      if (current_class && find_field(current_class, place->name)) help = text_format("Write: this.%s = ...", place->name);
      else if (is_loose_name(place->name)) help = LOOSE_HELP;
      if (is_new_mistake(place->name)) error_at(place->loc, help ? help : text_format("To make it, write: var %s = ...", place->name), "`%s` does not exist here", place->name);
      check_value(n->a, NULL);
      return;
    }
    use_var(var);
    type = place->type = n->op == '=' ? var->type : known_type(var);
    require_change(place);
  } else {
    if (place->kind == N_FIELD && place->flag) error_at(place->loc, "Check it first: if user != null { ... }", "`?.` cannot be used on the left of `=`");
    type = check_value(place, NULL);
    if (place->kind == N_FIELD || place->kind == N_INDEX) {
      require_change(place);
      if (place->kind == N_FIELD) not_set_company(place);
    }
    else if (!has_error(type)) error_at(place->loc, place->kind == N_METHOD && place->fn && place->fn->is_getter ? "Change the fields that it is worked out from." : place->kind == N_WITH ? "Write: user = user with { ... }" : place->kind == N_LIBRARY && !strcmp(place->lib->on, "time") && place->a ? "Write it with brackets, and save it: start = start.day(1)" : NULL, "This cannot be set");
    if (place->kind == N_INDEX && place->a->type->kind == TY_MAP) {
      type = place->a->type->item;
      if (n->op != '=') error_at(place->loc, "Write it like: counts[key] = (counts[key] ?? 0) + 1", "This key may not be in the map yet");
    }
  }
  if (n->op != '=') { // x += 1 means x = x + 1
    static const char signs[] = "+-*/";
    Node *old = new_node(N_TEMP, place->loc), *sum = new_node(N_BINARY, n->loc);
    old->type = type;
    sum->op = signs[n->op - T_ADD_SET];
    sum->a = old;
    sum->b = n->a;
    n->a = sum;
    n->c = old;
    n->op = '=';
    if (place->kind == N_NAME) type = place->var->type;
  }
  Type *is = check_needed(n->a, type);
  require(n->a, type);
  if (place->kind == N_NAME) {
    make_unsafe(place->var);
    if (is->kind != TY_OPTIONAL && is->kind != TY_NULL && !has_error(is)) make_safe(place->var);
  }
}

static bool is_written_zero(const Node *n) {
  while (n->kind == N_NEGATE) n = n->a;
  return n->kind == N_INT && !n->name[strspn(n->name, "0")];
}

static void check_loop(Node *n) {
  int start = name_count;
  Node *outer = current_loop;
  const Node *outer_each = each_loop;
  current_loop = &loop_header;
  if (n->kind == N_FOR) {
    if (n->op == FOR_RANGE) {
      check_needed(n->a, &type_int);
      check_needed(n->b, &type_int);
      require(n->a, &type_int);
      require(n->b, &type_int);
      if (n->by) {
        check_needed(n->by, &type_int);
        require(n->by, &type_int);
        if (is_written_zero(n->by)) error_at(n->by->loc, "Write how much to add each time, like: for i in 0..100 step 5 { }", "The `step` of a loop cannot be 0");
      }
      n->var = declare(n->name, n->loc, &type_int, VAR_LOOP);
    } else {
      Type *t = check_loop_value(n), *first = &type_error, *second = &type_error;
      if (t->kind == TY_EACH) {
        n->op = FOR_EACH;
        first = t->item;
        if (n->name2) error_at(n->loc2, "Write it like: for value in values() { }. To count them, use a `var`.", "A loop over values that come one by one has only one name");
        if (current && (current->is_page || current->is_view)) error_at(n->a->loc, "Put the loop in a `fn` that gives a list, and show that list.", "This gives its values one by one, so it cannot be used directly in a `page` or `view`");
      } else if (t->kind == TY_MAP) {
        n->op = FOR_MAP;
        first = t->key;
        second = t->item;
        if (!n->name2) error_at(n->loc, "Write it like: for key, value in map { }", "A loop over a map needs two names");
      } else if (t->kind == TY_LIST) {
        first = n->name2 ? &type_int : t->item;
        second = t->item;
      } else if (t->kind == TY_BYTES) {
        first = second = &type_int;
      } else if (t->kind == TY_SET) {
        first = t->item;
        if (n->name2) error_at(n->loc2, "Write it like: for value in set { }", "A loop over a set has only one name");
      } else if (t->kind == TY_OPTIONAL || t->kind == TY_NULL) {
        may_be_null(n->a);
      } else if (is_union(t)) {
        needs_one_type(n->a);
      } else if (!has_error(t)) {
        error_at(n->a->loc, t->kind == TY_STRING ? "For each letter, write: for letter in text.split(\"\") { }" : t->kind == TY_INT ? "To count, write: for i in 1..10 { }" : NULL,
                 "`for` goes through a list or a map, but this is `%s`", t->name);
      }
      if (n->op == FOR_EACH) each_loop = n;
      n->var = declare(n->name, n->loc, first, VAR_LOOP);
      if (n->name2) n->var2 = declare(n->name2, n->loc2, second, VAR_LOOP);
    }
  }
  // The loop may run again after its own changes.
  forget_changed(n);
  Safe *before = safe_names;
  bool ends = n->kind == N_WHILE && n->op; // do { } while a
  if (n->kind == N_WHILE && !ends) {
    check_condition(n->a);
    learn(n->a, true);
  }
  current_loop = n;
  if (n->by && n->op != FOR_RANGE) {
    Type *t = check_needed(n->by, NULL);
    if (!is_in(true)) error_at(n->by->loc, "Remove it.", "`by` is only for a loop that shows parts of the screen");
    else if (!can_be_key(t)) error_at(n->by->loc, "Write something that is different for each item, like: for note in notes by note.id { }", "`by` needs text, a number or an enum, but this is `%s`", t->name);
  }
  check_block(n->kind == N_WHILE ? n->b : n->c);
  each_loop = outer_each;
  current_loop = outer;
  safe_names = before;
  if (ends) {
    check_condition(n->a);
    if (n->flag) safe_names = before;
  }
  if (n->kind == N_WHILE && !n->flag) learn(n->a, false);
  end_names(start);
}

// Does this do something, so that its value may be left unused?
static bool does_something(const Node *n) {
  switch (n->kind) {
    case N_CALL: return n->builtin == B_NONE || n->builtin == B_ASK || n->builtin == B_PRINT || (n->builtin >= B_EXPECT && n->builtin != B_IS_LOADING && n->builtin != B_ERROR_OF);
    case N_CALL_VALUE: case N_SUPER: return true;
    case N_AUTH: return n->op == AUTH_SIGN_IN || n->op == AUTH_SIGN_OUT || n->op == AUTH_END_TOKEN || n->op == AUTH_SWITCH_COMPANY || n->op == AUTH_JOIN;
    case N_DB: return n->op != DB_ALL && n->op != DB_TRASH && n->op != DB_HISTORY && n->op != DB_ONE && (n->op < DB_COUNT || n->op > DB_MAX) && n->op != DB_VERSION && n->op != DB_STATUS && n->op != DB_KIND;
    case N_SERVER: return n->type->kind == TY_NOTHING;
    case N_ALL: case N_SLEEP: case N_HTTP: return true;
    case N_FILE: return n->op != FILE_READ && n->op != FILE_READ_BYTES && n->op != FILE_EXISTS && n->op != FILE_LIST;
    case N_LOG: case N_QUEUE: return true;
    case N_MORE: return n->op >= MORE_RUN && (n->op <= MORE_EMAIL || n->op == MORE_IMAGE_SAVE || (n->op >= MORE_PDF_HEADING && n->op < MORE_PDF_BYTES) || n->op == MORE_EXCEL_WRITE);
    case N_LIBRARY: return n->type->kind == TY_NOTHING;
    case N_METHOD: return (n->fn && !n->op) || n->type->kind == TY_NOTHING;
    case N_TRY: case N_CATCH: return does_something(n->a);
    case N_SAFE: return does_something(n->b);
    default: return false;
  }
}

// try { b } catch name { c }
static void check_try_block(Node *n) {
  if (n->flag && !in_event()) error_at(n->loc, "Use it in an `async fn` of a page, or in an event such as `onClick`.", "`optimistic` only works in the browser");
  Handler outer = handler;
  bool outer_try = in_try, seen = fail_seen;
  int errors = mistakes();
  Safe *before = safe_names;
  handler = BY_BLOCK;
  in_try = true;
  fail_seen = false;
  check_block(n->b);
  if (!fail_seen && mistakes() == errors) warn_at(n->loc, n->flag ? "Call a `server fn` in it, or remove `optimistic` and the `catch` part." : "Remove `try` and the `catch` part.", "Nothing in this `%s { }` can fail", n->flag ? "optimistic" : "try");
  handler = outer;
  in_try = outer_try;
  fail_seen = seen;
  // The error can come from any line, so only what no line changed is still known.
  Safe *after = safe_names;
  safe_names = before;
  forget_changed(n->b);
  int start = name_count;
  n->var = declare(n->name, n->loc2, error_class.type, VAR_LET);
  n->var->is_optional_name = true;
  check_block(n->c);
  end_names(start);
  meet(after, leaves(n->b), leaves(n->c));
}

static void check_expression(Node *n) {
  Node *a = n->a;
  if (a->kind == N_IF) a->type = check_if(a, NULL, false);
  else if (a->kind == N_MATCH) a->type = check_match(a, NULL, false);
  else {
    if (is_sent_header(a)) sent_header = a;
    if (is_in(true) && ((is_tag(a) && (starts_with_attributes(a) || find_screen_part(a->name) < 0)) || a->kind == N_HTML)) { // div(...) on its own line of a page is shown
      Node *shown = new_node(N_CALL, a->loc);
      shown->name = "raw";
      shown->arg_count = 1;
      shown->args = mem(sizeof *shown->args);
      shown->args[0] = (Arg){.value = a, .loc = a->loc};
      n->a = a = shown;
    }
    group_place = inside_try(a);
    if (a->kind == N_CATCH) a->type = check_catch(a, &any_many, false); else check_value(a, a->kind == N_MANY ? NULL : &any_many);
    group_place = NULL;
    if (inside_try(a)->kind == N_ALL && inside_try(a)->op == GROUP_ALL) drop_group(a);
    if (does_something(a) || has_error(a->type)) return;
    const Node *inside = a;
    while (inside->kind == N_TRY || inside->kind == N_CATCH) inside = inside->a;
    const char *help = a->kind == N_BINARY && a->op == T_EQ ? "To set a value, use one `=`." : "Save it with `let`, or remove it.";
    if (inside->kind == N_LIBRARY && inside->type->kind == TY_LIST && strcmp(inside->name, "..")) help = text_format("`%s` gives a new list. Save it, like: names = names.%s()", inside->name, inside->name);
    if (inside->kind == N_LIBRARY && inside->type->kind == TY_TIME && inside->a) help = !strcmp(inside->name, "with") ? "This gives a new time. Save it, like: start = start.day(1)" : text_format("This gives a new time. Save it, like: start = start.%s(...)", inside->name);
    error_at(n->loc, help, "This value is not used");
  }
}

static void check_return(Node *n) {
  if (!current) {
    error_at(n->loc, NULL, "`return` cannot be used in a default value");
    if (n->a) check_value(n->a, NULL);
    return;
  }
  if (in_cell && current->is_page) return error_at(n->loc, "Use `if` around the parts that you want to leave out.", "`return` cannot be in a cell of a table");
  if (current->is_place) return error_at(n->loc, "Use `if` around the parts that you want to leave out.", "`return` cannot be in the { } of your own part");
  if (now_step && current == step_fn && !now_step->is_live) return error_at(n->loc, "Use `if` around the lines that you want to leave out. To stop the whole task: fail PublicError(\"...\")", "`return` cannot be used in a step");
  if (current == in_defer) error_at(n->loc, "Put `return` in the function itself.", "`return` cannot be used inside `defer`, because the function is already ending");
  if (current == in_transaction) error_at(n->loc, "Put `return` after the block. The block can give a value: let note = try await db.transaction { ... }", "`return` cannot be used inside `db.transaction`");
  if (current->is_api && n->a && n->a->kind == N_CALL && !strcmp(n->a->name, "json") && !n->a->types && !find_var("json") && !find_fn("json")) { // it would become text with JSON in it
    error_at(n->a->loc, "Write only the object, with the result type `json`: api GET \"/test\" (): json allow public { return { \"text\": \"hello\" } }", "`json(...)` is not needed. Write `return { ... }`");
    n->a->type = &type_error;
    return;
  }
  if (current->gives_json) {
    if (n->a) check_answer(n);
    else error_at(n->loc, "Write it like: return { \"done\": true }", "This `return` needs a value for the JSON");
    return;
  }
  const char *what = current->is_test ? "test" : "function";
  if (current->result && current->result->kind == TY_EACH) {
    if (n->a) check_value(n->a, NULL), error_at(n->a->loc, "To give one more value, write `yield` with it. To end the function, write only `return`.", "This function gives its values with `yield`");
    return;
  }
  if (current->is_job) {
    error_at(n->loc, "Handle the error after all of them: await all(...) catch err { ... }", "`return` cannot be used inside `all`");
    return;
  }
  if (n->a && !current->result) { // the first `return` of a short function decides its type
    Type *t = check_needed(n->a, NULL);
    if (t->kind == TY_NULL) error_at(n->a->loc, NULL, "This function only gives `null`, so its type is not known"), t = &type_error;
    current->result = t;
  } else if (n->a) {
    Type *t = check_needed(n->a, current->result);
    if (current->is_page && !has_error(t)) error_at(n->a->loc, "Write only `return` to end the page.", "A page does not give a value back");
    else if (current->step) error_at(n->loc, current->step == STEP_BEFORE ? "Write only `return` to go on. To stop the visit, use goTo(\"/\") or: fail PublicError(\"Closed\"). To give a value to the page: request.give(\"shop\", \"12\")" : "Write only `return`.", "`%s` does not give a value back", current->name);
    else if (current->is_socket) error_at(n->loc, "Write only `return`, and answer with: send(...)", "A socket does not give a value back");
    else if (current->gives_stream) error_at(n->loc, "Send it with: await send(...)", "An `api` with the result `stream` does not give a value back");
    else if (current->is_api && !strncmp(current->name, "webhook ", 8)) error_at(n->loc, "Write only `return`. The sender only needs to know that the message has arrived.", "A webhook does not give a value back");
    else if (current->is_api && current->result->kind == TY_NOTHING && !has_error(t))
      error_at(n->a->loc, text_format("Add the result type after the inputs: (...): %s", t->name), "This `api` does not give a value back");
    else if (current->result->kind == TY_NOTHING && !has_error(t) && !current->class && !strcmp(current->name, "main"))
      error_at(n->a->loc, "Write only `return` to end the program. To end it with an error, write: fail \"message\"", "The program does not give a value back");
    else if (current->result->kind == TY_NOTHING && !has_error(t))
      error_at(n->a->loc, current->is_test || (current->is_short && !current->inner_name) ? NULL : text_format("Add the result type: fn %s(...): %s", current->inner_name ? current->inner_name : current->name, t->name), "This %s does not give a value back", what);
    else if (current->result->kind != TY_NOTHING) require(n->a, current->result);
  } else if (!current->result) {
    current->result = &type_nothing;
  } else if (current->result->kind != TY_NOTHING) {
    error_at(n->loc, NULL, "This `return` needs %s", a_type(current->result));
  }
}

// state, computed and load
// computed price = await getPrice(size). The browser asks, so the server starts with null.
static void check_asked(Node *n) {
  Node *call = n->a->a, *empty = new_node(N_NULL, n->a->loc);
  Fn *page = current, *asks = mem(sizeof *asks);
  Handler outer = handler;
  bool seen = fail_seen;
  int errors = mistakes();
  *asks = (Fn){.name = "", .is_short = true, .is_event = true, .outer = page};
  current = asks;
  handler = BY_TRY;
  awaited = call;
  Type *t = check_needed(call, n->declared ? plain(n->declared) : NULL);
  awaited = NULL;
  handler = outer;
  fail_seen = seen;
  current = page;
  if (mistakes() == errors && (call->kind != N_CALL || !call->fn || !call->fn->is_server))
    error_at(call->loc, "Write it like: computed price = await getPrice(size), where `getPrice` is a `server fn`.", "`computed` with `await` needs one call to a `server fn`");
  else if (t->kind == TY_NOTHING) error_at(call->loc, "Call it in an event, such as `onClick`.", "This gives no value, so `computed` cannot hold it"), t = &type_error;
  if (!has_error(t) && t->kind != TY_OPTIONAL) t = optional_of(t);
  if (n->declared && !has_error(t) && n->declared != t)
    error_at(n->loc, text_format("Write: computed %s: %s = ...", n->name, t->name), "`%s` is null until the answer is there, so its type is `%s`", n->name, t->name);
  if (!has_error(t)) check_needed(empty, t), require(empty, t); else empty->type = t;
  n->b = call;
  n->a = empty;
  n->var = declare(n->name, n->loc, t, VAR_COMPUTED);
  n->var->follows = n->var->is_answer = true;
}

// watch orders { }, in a window
static void check_watched(Node *n) {
  Type *t = check_needed(n, NULL);
  if (has_error(t)) return;
  while (n->kind == N_FIELD) n = n->a;
  if (n->kind != N_NAME || !n->var || !n->var->window) error_at(n->loc, "Write the name of a `state`, `load`, `live` or `computed`, like: watch orders { }", "`watch` cannot follow this");
}

static void check_live_name(Node *n) {
  if (n->op == LET_COMPUTED && n->a->kind == N_CATCH && n->a->a->kind == N_AWAIT) {
    error_at(n->a->loc, text_format("Leave `catch` out. errorOf(%s) gives the message.", n->name), "`computed` with `await` keeps the error by itself");
    n->a = n->a->a;
  }
  if (n->op == LET_COMPUTED && n->a->kind == N_AWAIT && program->window_count) error_at(n->loc, text_format("Write: load %s = ...", n->name), "In a window, `computed` cannot wait");
  else if (n->op == LET_COMPUTED && n->a->kind == N_AWAIT) {
    check_asked(n);
    return;
  }
  const char *kinds[] = {"let", "state", "computed", n->is_live ? "live" : "load"};
  Type *t;
  Var from = {0};
  if (current->is_window) made_from = &from;
  if (program->window_count && !current->is_window) error_at(n->loc, "Put it in the window, and give it to the view.", "In a Windows app, a `view` cannot have its own `%s` yet", kinds[n->op]);
  if (current->is_window && n->op != LET_COMPUTED) starting = n;
  if (n->op == LET_LOAD) {
    Handler outer = handler;
    bool seen = fail_seen;
    if (current->is_view && !current->is_window) error_at(n->loc, "Load it in the page, and give it to the view.", "`%s` can only be used in a `page`", kinds[LET_LOAD]);
    if (n->a->kind == N_CALL || n->a->kind == N_METHOD) awaited = n->a;
    handler = BY_TRY;
    t = check_needed(n->a, n->declared);
    if (awaited) error_at(n->a->loc, "Use `let` or `state` for a value that is ready at once.", "`%s` is for something that takes time", kinds[LET_LOAD]);
    awaited = NULL;
    handler = outer;
    fail_seen = seen;
  } else t = check_needed(n->a, n->declared);
  starting = NULL;
  made_from = NULL;
  if (from.is_loose) error_at(n->a->loc, "Make the value with `let`, or in a function.", "`%s` cannot read a `var` of the window, because it gets its value before the other lines run", n->name);
  if (n->declared) require(n->a, n->declared), t = n->declared;
  if (t->kind == TY_NULL) {
    error_at(n->a->loc, text_format("Write the type, like: %s %s: string? = null", kinds[n->op], n->name), "`null` alone does not say what `%s` can hold", n->name);
    t = &type_error;
  }
  if (plain(t)->kind == TY_FN) error_at(n->a->loc, NULL, "`%s` cannot hold a function", kinds[n->op]);
  n->var = declare(n->name, n->loc, t, n->op == LET_COMPUTED ? VAR_COMPUTED : VAR_STATE);
  n->var->follows = true;
  n->var->live = n->is_live;
  n->var->needs = from.needs, n->var->need_count = from.need_count;
  if (current->is_window) keep_in_window(n->var);
  if (n->shared == SHARED_ADDRESS) check_address_state(n);
  if (n->shared) n->var->used = true; // it can be only for another page
}

// fn, inside a page or view
static void check_local_fn(Fn *fn) {
  Fn *outer = current;
  Safe *before = safe_names;
  int start = name_count;
  check_input_names(fn);
  current = fn;
  safe_names = NULL;
  for (int i = 0; i < fn->input_count; i++) fn->inputs[i].var = declare(fn->inputs[i].name, fn->inputs[i].loc, fn->inputs[i].type, VAR_INPUT), fn->inputs[i].var->choices = fn->inputs[i].choices;
  check_block(fn->body);
  if (fn->result->kind == TY_EACH) needs_yield(fn);
  else if (fn->result->kind != TY_NOTHING && !leaves(fn->body))
    error_at(fn->loc, "Make sure every path ends with `return`.", "`%s` must give back a `%s`, but it can end without `return`", fn->name, fn->result->name);
  end_names(start);
  safe_names = before;
  current = outer;
  fn->ready = true;
  LIST_ADD(program->locals, program->local_count, program->local_cap, fn);
}

// The functions of a page can use each other, whatever their order is.
static void find_locals(Fn *page) {
  for (int i = 0; i < page->body->item_count; i++) {
    Node *n = page->body->items[i];
    if (n->kind != N_LOCAL_FN) continue;
    Fn *old = find_fn(n->fn->name);
    if (old) error_at(n->fn->loc, "Choose another name.", "The function `%s` already exists on %s", n->fn->name, line_text(old->loc.pos));
    else if (find_var(n->fn->name)) error_at(n->fn->loc, "Choose another name.", "`%s` is already the name of an input", n->fn->name);
    n->fn->outer = page;
    LIST_ADD(locals, local_count, local_cap, n->fn);
  }
}

// After all code is checked: gives each function what the functions that it calls need.
static void share_captures(void) {
  for (bool again = true; again;) {
    again = false;
    for (int i = 0; i < program->local_call_count; i++) {
      const LocalCall *c = &program->local_calls[i];
      for (int k = 0; k < c->to->capture_count; k++) {
        Var *var = c->to->captures[k];
        for (Fn *fn = c->from; fn && fn != var->owner; fn = fn->outer) {
          bool known = false;
          for (int j = 0; j < fn->capture_count; j++) known |= fn->captures[j] == var;
          if (known) continue;
          LIST_ADD(fn->captures, fn->capture_count, fn->capture_cap, var);
          again = true;
        }
      }
      if (c->to->changes)
        for (Fn *fn = c->from; fn; fn = fn->outer)
          if (fn->is_local && !fn->changes) fn->changes = again = true;
    }
  }
  for (int i = 0; i < program->local_call_count; i++) {
    const LocalCall *c = &program->local_calls[i];
    if (c->to->changes && !runs_later(c->from)) error_at(c->loc, "Use it in an event, like: button(\"Add\", onClick: add)", "`%s` changes a `state`, so it cannot run while the %s is made", c->to->name, program->window_count ? "window" : "page");
  }
}

static void check_block(Node *block);
#include "defer.h"

// `return` in the function of forEach only ends the turn of this item, so in a loop it is `continue`.
static void return_to_next(Node *n, bool in_loop) {
  if (!n) return;
  if (n->kind == N_RETURN) {
    if (n->a) error_at(n->a->loc, "Write only: return", "`forEach` does not use a value");
    if (in_loop) fatal_at(n->loc, "Use a loop: for item in list { ... }", "`return` in `forEach` cannot be inside another loop");
    n->kind = N_CONTINUE;
    n->a = NULL;
    return;
  }
  in_loop |= n->kind == N_FOR || n->kind == N_WHILE;
  return_to_next(n->a, in_loop);
  return_to_next(n->b, in_loop);
  return_to_next(n->c, in_loop);
  for (int i = 0; i < n->item_count; i++) return_to_next(n->items[i], in_loop);
  for (int i = 0; i < n->arg_count; i++) return_to_next(n->args[i].value, in_loop);
  for (int i = 0; i < n->arm_count; i++) return_to_next(n->arms[i].body, in_loop);
}

// Is there a class with its own `forEach`, or fn [int].forEach() ?
static bool has_own_each(void) {
  for (int i = 0; i < program->class_count; i++)
    for (int k = 0; k < program->classes[i]->method_count; k++) if (!strcmp(program->classes[i]->methods[k]->name, "forEach")) return true;
  for (int i = 0; i < program->fn_count; i++) {
    const char *dot = strrchr(program->fns[i]->name, '.');
    if (dot && !strcmp(dot + 1, "forEach")) return true;
  }
  return false;
}

// list.forEach((item, i) => { ... }) becomes a loop: for i, item in list { ... }. So it can also change names
// outside it, wait and fail. For a map it is (value, key).
static bool each_to_loop(Node *n) {
  static int number;
  Node *a = n->a;
  if (a->kind != N_METHOD || strcmp(a->name, "forEach") || a->arg_count != 1 || a->args[0].name || a->args[0].value->kind != N_LAMBDA) return false;
  Fn *f = a->args[0].value->fn;
  if (f->is_async || f->input_count < 1 || f->input_count > 2 || has_own_each()) return false;
  return_to_next(f->body, false);
  const char *given[2] = {NULL, NULL};
  Node *body = f->body, *all = new_node(N_BLOCK, body->loc);
  int cap = 0;
  for (int i = 0; i < f->input_count; i++) {
    const Input *in = &f->inputs[i];
    given[i] = in->name;
    if (!in->type) continue;
    // (item: int) => ... : the value goes through a `let` with this type.
    Node *line = new_node(N_LET, in->loc), *from = new_node(N_NAME, in->loc);
    given[i] = from->name = text_format("_each%d", ++number);
    line->name = in->name;
    line->declared = in->type;
    line->a = from;
    LIST_ADD(all->items, all->item_count, cap, line);
  }
  if (all->item_count) {
    LIST_ADD(all->items, all->item_count, cap, body);
    body = all;
  }
  bool two = f->input_count == 2;
  *n = (Node){.kind = N_FOR, .loc = f->inputs[two].loc, .op = FOR_LIST, .a = a->a, .c = body, .name = given[two], .name2 = two ? given[0] : NULL, .loc2 = f->inputs[0].loc};
  return true;
}

static void check_statement(Node *n) {
  if (n->kind == N_LET && !n->op && is_in(true) && top_level == current && !in_event() && is_connect(n->a)) return check_connect(n);
  if (is_part_name(n) && top_level == current) return check_part_name(n);
  if ((n->kind == N_LET && n->op) || n->kind == N_LOCAL_FN || n->kind == N_WATCH) {
    if (!is_in(true) || top_level != current) {
      const char *what = n->kind == N_LOCAL_FN ? "fn" : n->kind == N_WATCH ? n->op == WATCH_MOUNT ? "onMount" : n->op == WATCH_SHORTCUT ? "shortcut" : n->op == WATCH_LEAVE ? "onLeavePage" : n->op ? "onDestroy" : n->flag ? "timer" : "watch" : n->op == LET_STATE ? n->shared ? "address state" : "state" : n->is_live ? "live" : n->op == LET_LOAD ? "load" : "computed";
      fatal_at(n->loc, "Move it out of the { }, to the top of the page.", "`%s` can only be used directly inside a `page` or `view`", what);
    }
  }
  switch (n->kind) {
    case N_LOCAL_FN: check_local_fn(n->fn); break;
    case N_WATCH: {
      if (n->is_live && error_count) break; // the same mistake once is enough
      if (program->window_count && n->op) error_at(n->loc, "For the first values, use `load` or `state`. Change others in the function of a button.", "`%s` does not work in a window yet", n->op == WATCH_MOUNT ? "onMount" : n->op == WATCH_SHORTCUT ? "shortcut" : n->op == WATCH_LEAVE ? "onLeavePage" : n->op ? "onDestroy" : "watch");
      else if (program->window_count && !current->is_window) error_at(n->loc, "Put it in the window. It can change what the window gives to the view.", "In a Windows app, a `view` cannot have its own `timer` yet");
      Type *run = fn_type(NULL, 0, &type_nothing, false);
      if (n->op == WATCH_SHORTCUT) check_shortcut(n->a);
      if (n->op) {
        check_event(n->b, run);
        break;
      }
      if (current->is_window && !n->flag) check_watched(n->a);
      else check_needed(n->a, n->flag ? &type_int : NULL);
      if (n->flag) require(n->a, &type_int);
      if (n->flag && n->a->kind == N_INT && strtoll(n->a->name, NULL, 10) < 50) error_at(n->a->loc, "Use 50 or more. 1000 is one second.", "A `timer` waits at least 50 milliseconds");
      check_event(n->b, run);
      break;
    }
    case N_LET: {
      if (n->op) {
        check_live_name(n);
        break;
      }
      const char *outer_made = being_made;
      Var from = {0}, *outer_from = made_from;
      being_made = n->name;
      if (current && current->is_window) made_from = &from;
      Type *t = check_needed(n->a, n->declared);
      made_from = outer_from;
      being_made = outer_made;
      bool safe = t->kind != TY_OPTIONAL && t->kind != TY_NULL && !has_error(t);
      if (n->declared) require(n->a, n->declared), t = n->declared;
      if (n->name2) t = check_taken(n, t);
      if (t->kind == TY_NULL) {
        error_at(n->a->loc, text_format("Write the type, like: %s %s: string? = null", n->flag ? "var" : "let", n->name), "`null` alone does not say what `%s` can hold", n->name);
        t = &type_error;
      }
      if (current && current->is_window && t->kind == TY_CLASS && n->a->kind == N_NEW)
        error_at(n->loc, text_format("Write: state %s = ... It is then made once, when the window opens.", n->name), "This line runs again after each change, so `%s` would be a new object each time", n->name);
      n->var = declare(n->name, n->loc, t, n->flag ? VAR_VAR : VAR_LET);
      if (n->a->kind == N_LAMBDA && n->a->fn->inner_name) n->var->made = n->a->fn;
      n->var->needs = from.needs, n->var->need_count = from.need_count;
      n->var->is_loose = current && current->is_window && (n->flag || from.is_loose);
      n->var->inserted = table_of_new_row(n->a);
      n->var->is_translated = n->a->kind == N_TRANSLATE;
      if (safe) make_safe(n->var);
      break;
    }
    case N_LET_GROUP: {
      Var from = {0}, *outer_from = made_from;
      if (current && current->is_window) made_from = &from;
      check_let_group(n);
      made_from = outer_from;
      for (int i = 0; i < n->item_count; i++)
        if (n->items[i]->var) n->items[i]->var->needs = from.needs, n->items[i]->var->need_count = from.need_count, n->items[i]->var->is_loose = from.is_loose;
      break;
    }
    case N_SET: check_set(n); break;
    case N_STEP: check_step(n); break;
    case N_BLOCK: check_block(n); break; // of for (let i = 0; i < 3; i++) { }
    case N_EXPR:
      if (each_to_loop(n)) check_loop(n); else check_expression(n);
      break;
    case N_WHILE: case N_FOR: check_loop(n); break;
    case N_TRY_BLOCK: check_try_block(n); break;
    case N_DEFER: check_defer(n); break;
    case N_YIELD: check_yield(n); break;
    case N_BREAK: case N_CONTINUE:
      if (!current_loop) error_at(n->loc, NULL, "`%s` can only be used inside a loop", n->kind == N_BREAK ? "break" : "continue");
      else if (current_loop == &loop_header) error_at(n->loc, "Move it inside the { } of the loop.", "`%s` cannot be used in the first line of a loop", n->kind == N_BREAK ? "break" : "continue");
      else if (n->kind == N_BREAK || current_loop->kind == N_BLOCK) current_loop->flag = true;
      break;
    case N_RETURN: check_return(n); break;
    case N_FAIL:
      if (!check_public_error(n)) {
        Type *t = check_needed(n->a, &type_string);
        // fail OutOfStock("Not enough pens", left: 2), or `fail err` to pass an error on
        if (t->kind == TY_CLASS && (t->class == &error_class || t->class->is_error)) return must_say_fails(n->loc, "`fail`");
        if (t->kind == TY_CLASS) {
          error_at(n->a->loc, text_format("Make it an error: error %s { ... }", t->class->is_interface ? "OutOfStock" : t->name), "`%s` is not an error, so `fail` cannot use it", t->name);
          return;
        }
      } else check_needed(n->a, &type_string);
      require(n->a, &type_string);
      must_say_fails(n->loc, "`fail`");
      break;
    default: break;
  }
}

static void check_block(Node *block) {
  int start = name_count;
  const Fn *outer = top_level;
  top_level = current && block == current->body && !current->is_place ? current : NULL;
  if (top_level && is_in(true)) add_part_names(block);
  for (int i = 0; i < block->item_count; i++) check_statement(block->items[i]);
  top_level = outer;
  warn_never_runs(block);
  end_names(start);
}

static void check_fn(Fn *fn) {
  if (fn->js_library && program->no_js && !package_top(here = file_of(fn->loc.pos)) && !is_own_file(here)) error_at(fn->js_library->loc, "Put it into a package, or remove `ownJavaScript: false`.", "This program allows no JavaScript of its own");
  if (fn->library || fn->js_library || fn->is_remote) { // C code, or code of the server: there is nothing to check
    for (int i = 0; i < fn->input_count; i++) { // never seen by other code, so any name is fine
      Input *in = &fn->inputs[i];
      in->var = mem(sizeof *in->var);
      *in->var = (Var){.choices = in->choices, .name = in->name, .type = in->type, .kind = VAR_INPUT, .id = next_id++, .loc = in->loc, .owner = fn};
    }
    return;
  }
  error_note = fn->copy ? text_format("(in %s%s)", fn->name, fn->given ? given_names(fn->given, fn->given_count) : "") : fn->class && fn->class->copy ? text_format("(in %s)", fn->class->name) : NULL;
  here = file_of(fn->loc.pos);
  current = fn;
  current_class = fn->class ? fn->class : fn->owner;
  safe_names = NULL;
  if (fn->class) fn->this_var = declare("this", fn->loc, fn->class->type, VAR_INPUT);
  if (fn->is_window) enter_window(fn);
  if (fn->needs_user && program->users) fn->user_var = declare("user", fn->allow_loc, program->users->class->type, VAR_INPUT);
  for (int i = 0; i < fn->input_count; i++) fn->inputs[i].var = declare(fn->inputs[i].of_state ? text_format("_%s_in_address", fn->inputs[i].name) : fn->inputs[i].name, fn->inputs[i].loc, fn->inputs[i].type, VAR_INPUT), fn->inputs[i].var->choices = fn->inputs[i].choices;
  for (int i = 0; i < fn->input_count; i++) if (fn->inputs[i].of_state) fn->inputs[i].var->used = true;
  if (fn->is_window) for (int i = 0; i < fn->input_count; i++) keep_in_window(fn->inputs[i].var);
  if (fn->is_page || fn->is_view) find_locals(fn);
  if (fn->is_view) for (int i = 0; i < fn->input_count; i++) fn->inputs[i].var->follows = !is_places(fn->inputs[i].type);
  check_block(fn->body);
  if (fn->result->kind == TY_EACH) needs_yield(fn);
  else if (fn->result->kind != TY_NOTHING && !has_error(fn->result) && !leaves(fn->body))
    error_at(fn->loc, "Make sure every path ends with `return`.", "`%s` must give back %s, but it can end without `return`", fn->name, a_type(fn->result));
  local_count = 0;
  current = NULL;
  current_class = NULL;
  end_names(0);
  error_note = NULL;
}

static void check_default_value(Default *d) {
  here = file_of(d->loc.pos);
  current_default = d;
  check_needed(d->value, d->type);
  require(d->value, d->type);
  current_default = NULL;
  end_names(0);
}

// A default value that needs itself would never be ready.
static void check_default_order(Default *d) {
  d->order = 1;
  for (int i = 0; i < d->use_count; i++) {
    if (d->uses[i]->order == 0) check_default_order(d->uses[i]);
    else if (d->uses[i]->order == 1) error_at(d->loc, "Give the value yourself in one of the calls.", "The default value of `%s` needs itself, so it can never be worked out", d->name);
  }
  d->order = 2;
}

static void check_input_names(const Fn *fn) {
  for (int i = 0; i < fn->input_count; i++)
    for (int k = 0; k < i; k++)
      if (!strcmp(fn->inputs[i].name, fn->inputs[k].name)) {
        error_at(fn->inputs[i].loc, "Choose another name.", "There are two inputs called `%s`", fn->inputs[i].name);
        break;
      }
}

// ---------- Classes and enums ----------

static Class *find_class_named(Name name, bool is_interface) {
  Class *c = strcmp(name.name, "Error") ? find_class(name.name) : &error_class;
  if (!c || c == &error_class) {
    if (c) error_at(name.loc, NULL, "`Error` cannot be a parent");
    else error_at(name.loc, import_help(name.name), "There is no %s called `%s`", is_interface ? "interface" : "class", name.name);
    return NULL;
  }
  if (c->param_count) {
    error_at(name.loc, "Keep an object of it in a field.", "`%s` has types in < >, so it cannot be a parent", name.name);
    return NULL;
  }
  if (c->is_handle) {
    error_at(name.loc, "Keep it in a `private` field.", "`%s` is a handle, so it cannot be a parent", name.name);
    return NULL;
  }
  if (c->is_error && !is_interface) {
    error_at(name.loc, "Write the fields that you need in your own `error`.", "`%s` is an error, so it cannot be a parent", name.name);
    return NULL;
  }
  if (c->is_interface == is_interface) return c;
  if (is_interface) error_at(name.loc, text_format("Write: extends %s", name.name), "`%s` is a class, not an interface", name.name);
  else error_at(name.loc, text_format("Write: implements %s", name.name), "`%s` is an interface, not a class", name.name);
  return NULL;
}

// What is different between two functions that must match? NULL when nothing is.
static const char *difference(const Fn *fn, const Fn *wanted) {
  if (fn->is_getter != wanted->is_getter) return wanted->is_getter ? "it must be a `get`" : "it must be a `fn`";
  if (fn->input_count != wanted->input_count) return text_format("it must take %d input%s", wanted->input_count, wanted->input_count == 1 ? "" : "s");
  for (int i = 0; i < fn->input_count; i++) {
    if (fn->inputs[i].type != wanted->inputs[i].type) return text_format("the input `%s` must be `%s`", fn->inputs[i].name, wanted->inputs[i].type->name);
    if (fn->inputs[i].is_rest != wanted->inputs[i].is_rest) return text_format(wanted->inputs[i].is_rest ? "the input `%s` must have `...` before it" : "the input `%s` must have no `...`", fn->inputs[i].name);
    if (strcmp(fn->inputs[i].name, wanted->inputs[i].name)) return text_format("the input `%s` must be called `%s`", fn->inputs[i].name, wanted->inputs[i].name);
  }
  bool same = fn->result == wanted->result || (is_counted(fn->result) && is_counted(wanted->result) && fits_type(fn->result, wanted->result));
  if (!same) return wanted->result->kind == TY_NOTHING ? "it must give nothing back" : text_format("it must give back `%s`", wanted->result->name);
  if (fn->is_async != wanted->is_async) return wanted->is_async ? "it must be an `async fn`" : "it must not be `async`";
  if (fn->fails && !wanted->fails) return "it must not say `fails`";
  return NULL;
}

static void check_class(Class *c) {
  if (c->order == 2) return;
  c->order = 1;
  here = file_of(c->loc.pos);
  if (c->parent_name.name) c->parent = find_class_named(c->parent_name, false);
  if (c->is_error) c->parent = &error_class;
  if (c->parent) {
    if (c->parent->order == 1) {
      error_at(c->parent_name.loc, NULL, "`%s` cannot extend itself", c->name);
      c->parent = NULL;
    } else {
      check_class(c->parent);
      here = file_of(c->loc.pos);
    }
  }
  Field **own = c->fields, **all = NULL;
  int own_count = c->field_count, count = 0, cap = 0, input_cap = 0;
  for (int i = 0; c->parent && i < c->parent->field_count; i++) LIST_ADD(all, count, cap, c->parent->fields[i]);
  for (int i = 0; i < own_count; i++) {
    for (int k = 0; k < count; k++)
      if (!strcmp(all[k]->name, own[i]->name)) {
        if (all[k]->class == &error_class) error_at(own[i]->loc, k ? "Choose another name. The kind of an own error is its name." : text_format("Remove this line. The message comes first: fail %s(\"message\")", c->name), "Every error already has `%s`", own[i]->name);
        else error_at(own[i]->loc, "Choose another name.", "The field `%s` already exists%s%s", own[i]->name, all[k]->class == c ? "" : " in ", all[k]->class == c ? "" : all[k]->class->name);
        break;
      }
    LIST_ADD(all, count, cap, own[i]);
  }
  c->fields = all;
  c->field_count = count;
  for (int i = 0; i < count; i++) {
    Field *f = all[i];
    if ((f->is_private && f->fallback) || f == &error_kind) continue; // set by the class itself
    LIST_ADD(c->make.inputs, c->make.input_count, input_cap, ((Input){.name = f->name, .loc = f->loc, .type = f->type, .fallback = f->fallback}));
  }
  c->interfaces = mem(sizeof *c->interfaces * (size_t)(c->interface_count + 1));
  int found = 0;
  for (int i = 0; i < c->interface_count; i++) {
    Class *interface = find_class_named(c->interface_names[i], true);
    if (interface) c->interface_names[found] = c->interface_names[i], c->interfaces[found++] = interface;
  }
  c->interface_count = found;
  for (int i = 0; i < c->method_count; i++) {
    Fn *fn = c->methods[i], *old = c->parent ? find_method(c->parent, fn->name) : NULL;
    for (int k = 0; k < i; k++)
      if (!strcmp(c->methods[k]->name, fn->name)) {
        error_at(fn->loc, "Choose another name.", "The function `%s` already exists on %s", fn->name, line_text(c->methods[k]->loc.pos));
        break;
      }
    const Fn *listed = old;
    for (int k = 0; k < c->interface_count && !listed; k++) listed = find_method(c->interfaces[k], fn->name);
    check_sign_fn(c, fn, listed);
    if (find_field(c, fn->name)) error_at(fn->loc, "Choose another name.", "`%s` is already the name of a field", fn->name);
    if (old && old->is_private) error_at(fn->loc, "Choose another name.", "`%s` is already a private function of `%s`", fn->name, old->class->name);
    else if (old && !fn->is_override) error_at(fn->loc, text_format("To replace it, write: override %s %s", fn->is_getter ? "get" : "fn", fn->name), "The parent `%s` already has a function called `%s`", old->class->name, fn->name);
    else if (!old && fn->is_override && !find_ready(c, fn->name, NULL)) error_at(fn->loc, "Remove `override`.", c->parent ? "The parent has no function called `%s`" : "`%s` has nothing to override, because this class has no parent", fn->name);
    else if (old && fn->is_private) error_at(fn->loc, NULL, "`%s` replaces a function that is not private, so it cannot be private", fn->name);
    else if (old && difference(fn, old)) error_at(fn->loc, NULL, "`%s` does not match the one in `%s`: %s", fn->name, old->class->name, difference(fn, old));
  }
  for (int i = 0; i < own_count; i++)
    if (c->parent && find_method(c->parent, own[i]->name)) error_at(own[i]->loc, "Choose another name.", "`%s` is already the name of a function in the parent", own[i]->name);
  c->order = 2;
}

static void check_interfaces(Class *c) {
  for (int i = 0; i < c->interface_count; i++)
    for (int k = 0; k < c->interfaces[i]->method_count; k++) {
      Fn *wanted = c->interfaces[i]->methods[k], *fn = find_method(c, wanted->name);
      if (!fn) error_at(c->interface_names[i].loc, text_format("Add: fn %s", source_of(&(Node){.loc = wanted->loc})), "`%s` needs the function `%s`, because `%s` lists it", c->name, wanted->name, c->interfaces[i]->name);
      else if (fn->body && fn->class->is_interface && find_field(c, fn->name)) error_at(find_field(c, fn->name)->loc, "Choose another name.", "`%s` is already the name of a function in `%s`", fn->name, fn->class->name);
      else if (wanted->body && fn->class->is_interface && fn != wanted) error_at(c->interface_names[i].loc, text_format("Write your own in `%s`: %s %s", c->name, fn->is_getter ? "get" : "fn", fn->name), "`%s` and `%s` both have ready code for `%s`", fn->class->name, c->interfaces[i]->name, fn->name);
      else if (fn->is_private) error_at(fn->loc, NULL, "`%s` is listed in `%s`, so it cannot be private", fn->name, c->interfaces[i]->name);
      else if (difference(fn, wanted)) error_at(fn->loc, NULL, "`%s` does not match the one in `%s`: %s", fn->name, c->interfaces[i]->name, difference(fn, wanted));
    }
}

static bool is_taken_name(const Global *made) {
  Global g = *made;
  static const char *const taken[] = {"int", "float", "decimal", "bool", "string", "time", "bytes", "Error", "HttpReply", "PublicError", "Upload", "html"};
  bool is_taken = find_builtin(g.name) != B_NONE;
  if (g.class && g.class->param_count && !strcmp(g.name, "Set")) is_taken = true; // Set<string>
  for (size_t i = 0; i < sizeof taken / sizeof *taken; i++) is_taken |= !g.fn && !strcmp(taken[i], g.name);
  return is_taken;
}

static void add_global(Global g) {
  bool is_taken = is_taken_name(&g);
  here = g.file = file_of(g.loc.pos);
  Global *old = find_global(g.name);
  if (is_taken) error_at(g.loc, "Choose another name.", "`%s` is already part of the language", g.name);
  else if (old) error_at(g.loc, "Choose another name.", "%s `%s` already exists on %s", old->fn ? "The function" : old->class ? "The class" : old->constant ? (old->constant->value->kind == N_DATABASE ? "The database" : "The constant") : old->alias ? "The type" : "The enum", g.name, line_text(old->loc.pos));
  if (is_taken || old) return;
  unsigned place = hash_text(g.name) % TABLE_SIZE;
  Global *copy = mem(sizeof *copy);
  *copy = g;
  copy->next = globals[place];
  globals[place] = copy;
}

// ---------- Tables, apis and pages ----------

// Gives the names of other files to the files that import them.
static void check_imports(void) {
  for (int i = 0; i < program->group_count; i++) {
    const Group *made = program->groups[i];
    const Global *same = find_global_in(made->file, made->name);
    here = made->file;
    if (same) error_at(made->name_loc, "Give one of them another name.", "`%s` already exists on %s", made->name, line_text(same->loc.pos));
  }
  for (int i = 0; i < program->import_count; i++) {
    const Import *import = &program->imports[i];
    const char *from = files[import->from].name;
    const Global *g = find_global_in(import->from, import->own);
    const Table *table = NULL;
    const Fn *own = own_fn_in(import->from, import->own, true), *closed = own_fn_in(import->from, import->own, false);
    here = import->file;
    const Group *made = NULL;
    for (int k = 0; k < program->group_count; k++) if (program->groups[k]->file == import->from && !strcmp(program->groups[k]->name, import->own)) made = program->groups[k];
    if (made) {
      const Global *same = find_global(import->name);
      if (!made->is_exported) error_at(import->loc, text_format("Write `export` before it on line %d of %s.", line_of(made->name_loc.pos), from), "`%s` is private in %s", import->own, from);
      else if (same) error_at(import->as_loc, "Give it another name here, like: import { admin as shopAdmin }", "`%s` already exists on %s", import->name, line_text(same->loc.pos));
      continue;
    }
    for (int k = 0; k < program->table_count; k++)
      if (file_of(program->tables[k]->loc.pos) == import->from && !strcmp(program->tables[k]->name, import->own)) table = program->tables[k];
    if (g && file_of(g->loc.pos) != import->from) g = NULL; // that file has only imported it
    const Style *look = !g && !table ? style_in(program, import->from, import->own) : NULL;
    if (look && file_of(look->loc.pos) == import->from) {
      if (!look->is_exported) error_at(import->loc, in_package(import->from) ? "Only its author can share it, with `export`." : text_format("Write `export` before it on line %d of %s.", line_of(look->loc.pos), from), "`%s` is private in %s", import->own, package_called(import->from));
      continue;
    }
    if (!g && !table && on_other_side(import->from, import->own)) continue;
    bool exported = is_records_file(import->file) || (g && (g->fn ? g->fn->is_exported : g->class ? g->class->is_exported : g->constant ? g->constant->is_exported : g->alias ? g->alias->is_exported : g->choices->is_exported)) || (table && table->is_exported);
    if (own && strcmp(import->name, import->own)) error_at(import->as_loc, text_format("Write only: %s", import->own), "`%s` is a function of `%s`, and keeps its name", import->own, own->on->name);
    if (own && !exported) continue; // only functions of ready types
    if (!exported) {
      if (in_package(import->from)) from = package_called(import->from);
      if ((g || table || closed) && in_package(import->from)) error_at(import->loc, "Only its author can share it, with `export`.", "`%s` is private in %s", import->own, from);
      else if (closed && !g && !table) error_at(import->loc, text_format("Write `export` before it on line %d of %s.", line_of(closed->loc.pos), from), "`%s` is private in %s", import->own, from);
      else if (g || table) error_at(import->loc, text_format("Write `export` before it on line %d of %s.", line_of(g ? g->loc.pos : table->loc.pos), from), "`%s` is private in %s", import->own, from);
      else error_at(import->loc, NULL, "%s has nothing called `%s`", from, import->own);
      for (int k = 0; !g && each_type(k); k++)
        if (each_type(k)->kind == TY_NAMED && each_type(k)->file == import->from && !strcmp(each_type(k)->name, import->own)) each_type(k)->kind = TY_ERROR;
    }
    const Global *old = find_global(import->name);
    if (old && g && old->loc.pos == g->loc.pos) { // an `import` and an `export { } from` of the same name
      bool passes = import->passes;
      for (int k = 0; k < i; k++) passes |= program->imports[k].file == import->file && program->imports[k].passes && !strcmp(program->imports[k].name, import->name);
      if (passes) continue;
    }
    bool renamed = strcmp(import->name, import->own), taken = false;
    if (old) error_at(import->as_loc, "Give it another name here, like: import { total as shopTotal }", "`%s` already exists on %s", import->name, line_text(old->loc.pos));
    if (renamed && table && !g) error_at(import->as_loc, text_format("Write only: %s", import->own), "A table has one name everywhere, because `sql` uses it");
    if (renamed && g) {
      Global other = *g;
      other.name = import->name;
      if ((taken = is_taken_name(&other))) error_at(import->as_loc, "Choose another name.", "`%s` is already part of the language", import->name);
    }
    if (!g || old || taken) continue;
    unsigned place = hash_text(import->name) % TABLE_SIZE;
    Global *copy = mem(sizeof *copy);
    *copy = *g;
    copy->name = import->name;
    copy->file = import->file;
    copy->next = globals[place];
    globals[place] = copy;
  }
}

#include "store-tables.h"

// Can this be sent as JSON? Gives the type that cannot, or NULL.
static const Type *not_for_json(Type *t) {
  const Type *bad = NULL;
  if (t->kind == TY_FN || t->kind == TY_EACH || t->kind == TY_HTML || t->kind == TY_BYTES || is_many(t) || (t->kind == TY_CLASS && (t->class->is_interface || t->class == &reply_class || t->class->is_handle || t->class->core || t->class == &picture_class || t->class == &pdf_class || t->class == &database_class))) return t;
  if (t->visiting || (t->kind == TY_CLASS && t->class == &upload_class)) return NULL; // sent without its bytes
  if (is_union(t) && !apart_in_json(t)) return t;
  t->visiting = true;
  if (t->item) bad = not_for_json(t->item);
  for (int i = 0; t->kind == TY_CLASS && !bad && i < t->class->field_count; i++) bad = not_for_json(t->class->fields[i]->type);
  for (int i = 0; t->kind == TY_ENUM && !bad && i < t->choices->choice_count; i++)
    for (int k = 0; !bad && k < t->choices->choices[i].make.input_count; k++) bad = not_for_json(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return bad;
}

static const char *json_help(const Type *bad, const char *help) {
  if (bad && bad->kind == TY_CLASS && bad->class == &pdf_class) return "In an `api`, write: try sendPdf(doc, name: \"invoice.pdf\")";
  if (bad && bad->kind == TY_CLASS && bad->class->is_handle) return "A handle only has a meaning inside this program. Send the numbers or the text that you need.";
  if (is_union(bad)) return union_json_help(bad);
  if (is_many(bad)) return "Make a class with a field for each value, and send that.";
  return bad && bad->kind == TY_BYTES ? "Send it as text: photo.toBase64(). To read that text, write: try base64.toBytes(text)" : help;
}

// orders: random [Order]
static Type *check_random(Node *n) {
  Type *t = n->declared;
  const Type *bad = has_error(t) ? NULL : not_for_json(t);
  if (!bad && t->kind == TY_CLASS && (t->class == &json_class || t->class == &upload_class)) bad = t;
  if (bad) error_at(n->loc, "Use numbers, text, times, lists, maps, enums and your own classes.", "Asaan cannot make random values for `%s`", bad->name);
  return t;
}

// JSON leaves out fields that are private or secret. Gives the first one, or NULL.
static const Field *left_out_of_json(Type *t) {
  const Field *found = NULL;
  if (t->visiting || (t->kind == TY_CLASS && t->class == &json_class)) return NULL;
  t->visiting = true;
  if (t->item) found = left_out_of_json(t->item);
  for (int i = 0; t->kind == TY_CLASS && !found && i < t->class->field_count; i++) {
    const Field *f = t->class->fields[i];
    found = f->is_private || f->is_secret ? f : left_out_of_json(f->type);
  }
  for (int i = 0; t->kind == TY_ENUM && !found && i < t->choices->choice_count; i++)
    for (int k = 0; !found && k < t->choices->choices[i].make.input_count; k++) found = left_out_of_json(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return found;
}

// The inputs of a job wait in the database as JSON.
#include "work_check.h"

static void check_jobs(void) {
  for (int i = 0; i < program->fn_count; i++) {
    const Fn *fn = program->fns[i];
    if (!fn->queue) continue;
    here = file_of(fn->loc.pos);
    if (strlen(fn->name) > 200) error_at(fn->loc, "Choose a shorter name.", "The name of this job is too long");
    if (!program->route_count && fn->on_event) error_at(fn->loc, text_format("Write: on %s now { }. Or add a page, like: page \"/\" () allow public { }", fn->on_event), "`on` runs in the background, and that needs a website");
    else if (!program->route_count) error_at(fn->loc, "Add a page, like: page \"/\" () allow public { }", "A job needs a website, because other programs end after their last line");
    for (int k = 0; k < fn->input_count; k++) {
      const Input *input = &fn->inputs[k];
      const Type *bad = not_for_json(input->type);
      if (bad) error_at(input->loc, is_union(bad) ? union_json_help(bad) : bad->kind == TY_BYTES ? "Save the file first, and give the job its path." : "A job can get values, lists, maps, classes and enums. For a file, save it first and give its path.", "`%s` cannot wait in the queue", bad->name);
      const Field *hidden = bad ? NULL : left_out_of_json(input->type);
      if (hidden && fn->on_event) { error_at(input->loc, text_format("Give the event the id, and read the object from the database in `on`. Or write: on %s now { }", fn->on_event), "The field `%s` of `%s` is %s, so it cannot wait in the queue", hidden->name, hidden->class->name, hidden->is_secret ? "secret" : "private"); return; }
      if (hidden) error_at(input->loc, "Give the job the id, and read the object from the database there.", "The field `%s` of `%s` is %s, so it cannot wait in the queue", hidden->name, hidden->class->name, hidden->is_secret ? "secret" : "private");
      else if (!bad) can_come_from_json(input->type, input->loc);
    }
  }
}

// Are two paths the same, apart from the names of their inputs?
static bool same_path(const char *a, const char *b) {
  for (; *a && *b; a++, b++) {
    if (*a != *b) return false;
    if (*a == '{') {
      while (*a != '}') a++;
      while (*b != '}') b++;
    }
  }
  return *a == *b;
}

// The inputs of `layout` and `page 404` come from the page itself, so their names are fixed.
static void check_special(Route *r) {
  static const struct { const char *name; Type *type; bool layout; } known[] = {{"content", &type_html, true}, {"title", &type_string, true}, {"path", &type_string, true}, {"message", &type_string, false}};
  bool layout = r->special == ROUTE_LAYOUT, content = !layout;
  for (int i = 0; i < r->fn->input_count; i++) {
    const Input *in = &r->fn->inputs[i];
    size_t k = 0;
    while (k < 4 && (strcmp(known[k].name, in->name) || known[k].layout != layout || known[k].type != in->type || in->fallback)) k++;
    if (k == 4) error_at(in->loc, layout ? "It can have: content: html, title: string, path: string" : "It can have: message: string", "`%s` is not an input that %s can have", in->name, layout ? "a layout" : "this page");
    content |= !k;
  }
  if (!content) error_at(r->loc, "Write it like: layout (content: html) { raw(html\"<main>{content}</main>\") }", "A layout needs the input `content: html`, which is the page itself");
  for (int i = 0; program->routes[i] != r; i++)
    if (program->routes[i]->special == r->special) error_at(r->loc, "A website can have only one. Put them together.", "`%s` already exists on %s", r->fn->name, line_text(program->routes[i]->loc.pos));
}

// The one input of a webhook is the whole message.
static void check_hook(const Fn *fn) {
  if (fn->input_count > 1) error_at(fn->inputs[1].loc, "Make a class with the fields that you need, and write: (event: Payment)", "A webhook has one input: the whole message");
  if (!fn->input_count) return;
  const Input *in = &fn->inputs[0];
  Type *t = in->type;
  const Type *bad = has_error(t) ? NULL : not_for_json(t);
  if (in->fallback || t->kind == TY_OPTIONAL) error_at(in->loc, "Remove the `?` or the default value.", "There is always a message, so it cannot be left out");
  else if (bad || (!has_error(t) && t->kind != TY_CLASS && t->kind != TY_LIST && t->kind != TY_MAP && t->kind != TY_ENUM && t->kind != TY_STRING))
    error_at(in->loc, is_union(bad) ? union_json_help(bad) : "Use a class with the fields that you need, or `string` for the text of the message.", "A webhook cannot get `%s`", t->name);
  else if (!has_error(t) && can_come_from_json(t, in->loc)) not_sent_company(t, in->loc);
}

// A `server fn` that a screen calls: its inputs go to the server, and its result comes back.
static void check_remote(Fn *fn) {
  here = file_of(fn->loc.pos);
  for (int i = 0; i <= fn->input_count; i++) {
    Type *t = i == fn->input_count ? fn->result : fn->inputs[i].type;
    Loc loc = i == fn->input_count ? fn->loc : fn->inputs[i].loc;
    const Type *bad = has_error(t) ? NULL : not_for_json(t);
    if (bad) error_at(loc, json_help(bad, "A `server fn` can use values, lists, maps, classes and enums."), "`%s` cannot be sent between the app and the server", bad->name);
    else if (i == fn->input_count && t->kind != TY_NOTHING && !has_error(t)) can_come_from_json(t, loc);
  }
}

// plate: string check goodPlate. The first lines of the `server fn` or `api` ask it, when all other rules are right.
static void own_rules(Fn *fn) {
  int count = 0;
  for (int i = 0; i < fn->input_count; i++) count += fn->inputs[i].rules && fn->inputs[i].rules->check;
  if (!count || !fn->body) return;
  Node **items = mem(sizeof *items * (size_t)(fn->body->item_count + count * 2 + 1));
  int at = 0;
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    if (!in->rules || !in->rules->check) continue;
    Loc loc = in->rules->check_loc;
    const char *help = text_format("Write it like: fn %s(value: %s): string? { return value == ... ? \"This is wrong\" : null }", in->rules->check, plain(in->type)->name);
    Fn *rule = find_fn_to_use(in->rules->check);
    if (!rule) { error_at(loc, help, "There is no `fn` called `%s`", in->rules->check); continue; }
    if (rule->input_count != 1 || rule->result->kind != TY_OPTIONAL || rule->result->item->kind != TY_STRING) { error_at(loc, help, "`%s` must take one value, and give a text or null: what is wrong", rule->name); continue; }
    if (!fn->fails) { error_at(loc, text_format("Write `fails` after the inputs of `%s`.", *fn->name ? fn->name : "this api"), "`check` can refuse a value, so this must be able to fail"); continue; }
    Node *call = new_node(N_CALL, loc), *value = new_node(N_NAME, loc), *let = new_node(N_LET, loc), *test = new_node(N_BINARY, loc), *name = new_node(N_NAME, loc), *again = new_node(N_NAME, loc), *branch = new_node(N_IF, loc), *line = new_node(N_EXPR, loc), *block = new_node(N_BLOCK, loc), *fail = new_node(N_FAIL, loc), *error = new_node(N_CALL, loc);
    call->name = rule->name;
    value->name = in->name;
    give_arg(call, NULL, value);
    Node *result = call;
    if (rule->is_async) result = new_node(N_AWAIT, loc), result->a = call;
    if (rule->fails) call = result, result = new_node(N_TRY, loc), result->a = call;
    if (in->type->kind == TY_OPTIONAL && rule->inputs[0].type->kind != TY_OPTIONAL) { // an empty field is right
      Node *empty = new_node(N_IF, loc), *there = new_node(N_BINARY, loc), *mine = new_node(N_NAME, loc), *yes = new_node(N_BLOCK, loc), *no = new_node(N_BLOCK, loc), *yes_line = new_node(N_EXPR, loc), *no_line = new_node(N_EXPR, loc);
      mine->name = in->name;
      there->op = T_NE, there->a = mine, there->b = new_node(N_NULL, loc);
      yes_line->a = result, no_line->a = new_node(N_NULL, loc);
      yes->items = mem(sizeof(Node *)), yes->items[yes->item_count++] = yes_line;
      no->items = mem(sizeof(Node *)), no->items[no->item_count++] = no_line;
      empty->a = there, empty->b = yes, empty->c = no;
      result = empty;
    }
    if (fn->asks) {
      Node *back = new_node(N_RETURN, loc);
      back->a = result;
      items[at++] = back;
      break;
    }
    let->name = name->name = again->name = text_format("%s_wrong_", in->name);
    let->a = result;
    let->loc2 = loc;
    test->op = T_NE, test->a = name, test->b = new_node(N_NULL, loc);
    error->name = "PublicError";
    give_arg(error, NULL, again);
    give_arg(error, "field", form_text(in->name, loc));
    fail->a = error;
    block->items = mem(sizeof(Node *)), block->items[block->item_count++] = fail;
    branch->a = test, branch->b = block;
    line->a = branch;
    items[at++] = let, items[at++] = line;
  }
  for (int i = 0; i < fn->body->item_count; i++) items[at++] = fn->body->items[i];
  fn->body->items = items;
  fn->body->item_count = at;
}

static void check_route(Route *r) {
  own_rules(r->fn);
  Fn *fn = r->fn;
  here = file_of(r->loc.pos);
  for (int i = 0; i < fn->input_count; i++) { // again: string same as password
    const char *same = fn->inputs[i].rules ? fn->inputs[i].rules->same : NULL;
    int at = 0;
    while (same && at < fn->input_count && (at == i || strcmp(fn->inputs[at].name, same))) at++;
    if (same && at == fn->input_count) error_at(fn->inputs[i].loc, NULL, "There is no other input called `%s` for `same as`", same);
    else if (same && !has_error(fn->inputs[at].type) && plain(fn->inputs[at].type)->kind != TY_STRING) error_at(fn->inputs[i].loc, NULL, "`same as` needs two inputs with the type `string`");
  }
  if (r->is_call) {
    for (int i = 0; i <= fn->input_count; i++) {
      Type *t = i == fn->input_count ? fn->result : fn->inputs[i].type;
      if (i < fn->input_count) check_rules(&fn->inputs[i]);
      const Type *bad = has_error(t) || (i < fn->input_count && is_file(t)) ? NULL : not_for_json(t);
      if (bad) error_at(i == fn->input_count ? r->loc : fn->inputs[i].loc, json_help(bad, "A `server fn` can use values, lists, maps, classes and enums."), "`%s` cannot be sent between the browser and the server", bad->name);
      else if (i < fn->input_count && !has_error(t) && !is_file(t) && can_come_from_json(t, fn->inputs[i].loc)) not_sent_company(t, fn->inputs[i].loc);
    }
    return;
  }
  check_input_names(fn);
  if (r->special) return check_special(r);
  bool *in_path = mem((size_t)fn->input_count + 1);
  for (const char *p = strchr(r->path, '{'); p; p = strchr(p + 1, '{')) {
    const char *name = text_copy(p + 1, strcspn(p + 1, "}"));
    int k = 0;
    while (k < fn->input_count && strcmp(fn->inputs[k].name, name)) k++;
    if (k == fn->input_count) error_at(r->path_loc, text_format("Add it to the inputs, like: (%s: int)", name), "`{%s}` in the path is not an input", name);
    else if (fn->inputs[k].is_flash) error_at(r->path_loc, "Give them different names.", "`{%s}` in the path has the same name as the `flash` input", name);
    else if (in_path[k]) error_at(r->path_loc, NULL, "`{%s}` is in the path twice", name);
    else if (fn->inputs[k].type->kind == TY_OPTIONAL || fn->inputs[k].fallback)
      error_at(fn->inputs[k].loc, "Remove the `?` or the default value.", "`%s` is always in the path, so it cannot be left out", name);
    in_path[k] = true;
  }
  if (r->is_hook) check_hook(fn);
  if (r->is_socket) check_socket(r);
  for (int i = 0; !r->is_hook && !r->is_socket && i < fn->input_count; i++) {
    if (fn->inputs[i].is_flash) check_flash_input(r, &fn->inputs[i]);
    else check_route_input(r, &fn->inputs[i], in_path[i]);
  }
  const Type *bad = fn->is_api && !has_error(fn->result) ? not_for_json(fn->result) : NULL;
  if (bad) error_at(r->loc, is_union(bad) ? union_json_help(bad) : bad->kind == TY_BYTES ? "Save the file, and answer with: sendFile(folder, file). Or send it as text: photo.toBase64()" : "An `api` can answer with values, lists, maps, classes and enums.", "This `api` cannot answer with `%s`", bad->name);
  for (int i = 0; program->routes[i] != r; i++)
    if (!program->routes[i]->special && !strcmp(program->routes[i]->method, r->method) && same_path(program->routes[i]->path, r->path)) {
      error_at(r->path_loc, "Change the path of one of them.", "%s %s already exists on %s", r->method, r->path, line_text(program->routes[i]->loc.pos));
      break;
    }
}

// The value of kind: "small" | "big"
static void check_word(const Node *n, const Input *in) {
  if (n->kind == N_CONVERT) n = n->a;
  bool fixed = n->kind == N_STRING && (!n->item_count || (n->item_count == 1 && n->items[0]->kind == N_TEXT)), same = n->kind == N_NAME && n->var && n->var->choices;
  for (const char *at = same ? n->var->choices : ""; *at; at = strchr(at, ';') + 1) same &= strstr(text_format(";%s", in->choices), text_format(";%.*s;", (int)strcspn(at, ";"), at)) != NULL;
  if (n->kind == N_IF || fixed) check_choice(n, in->name, in->choices);
  if (n->kind == N_IF)
    for (int i = 0; i < 2; i++) {
      const Node *block = i ? n->c : n->b, *last = block && block->item_count ? block->items[block->item_count - 1] : NULL;
      if (last && last->kind == N_EXPR) check_word(last->a, in);
    }
  else if (!fixed && !same) error_at(n->loc, text_format("Choose it with `if`, like: %s: big ? \"%.*s\" : ...", in->name, (int)strcspn(in->choices, ";"), in->choices), "`%s` needs one of its words, written here", in->name);
}

static void check_view(Fn *fn) {
  check_input_names(fn);
  for (int i = 0; i < fn->input_count; i++) if (fn->inputs[i].choices && fn->inputs[i].fallback) check_choice(fn->inputs[i].fallback->value, fn->inputs[i].name, fn->inputs[i].choices);
  for (int i = 0; i < fn->input_count; i++) {
    const Type *t = fn->inputs[i].type;
    if (plain(fn->inputs[i].type)->kind != TY_FN || is_places(t) || fn->is_window) continue;
    if (t->kind == TY_OPTIONAL || t->result->kind != TY_NOTHING || fn->inputs[i].fallback) error_at(fn->inputs[i].loc, "Write it like: onRemove: fn()", "A function that is given to a `view` is for events, so it is always needed and gives nothing back");
  }
}

// tool findTeas ... show TeaCard: the view gets the result, or each item of a list
static void check_tool_show(Route *r) {
  if (!r->show) return;
  const char *help = text_format("Write it like: view %s(item: Tea) { card(item.name) { } }", r->show);
  Fn *fn = find_fn(r->show);
  Type *t = r->fn->result;
  if (!fn || !fn->is_view || fn->is_window) { error_at(r->show_loc, help, "There is no view `%s`", r->show); return; }
  if (t->kind == TY_OPTIONAL) t = t->item;
  if (t->kind == TY_LIST) t = t->item;
  if (r->fn->gives_json || t->kind == TY_NOTHING) error_at(r->show_loc, "Give a class or a list of it, like: (word: string): [Tea]", "This tool gives nothing that `%s` can show", r->show);
  else if (fn->input_count != 1 || fn->inputs[0].type != t) error_at(r->show_loc, text_format("Write it like: view %s(item: %s) { }", r->show, t->name), "`%s` must have one input of the type `%s`", r->show, t->name);
  else r->show_fn = fn;
}

#include "offline_check.h"

static void check_routes(void) {
  check_offline_fns();
  for (int i = 0; i < program->route_count; i++) check_route(program->routes[i]), check_allow(program->routes[i]), check_tool_show(program->routes[i]);
}

// Connects each type name with its class or enum.
#include "copies.h"

static void check_type_names(void) {
  Program *p = program;
  error_class = (Class){.name = "Error", .fields = error_fields, .field_count = 2, .order = 2};
  error_class.type = named_type("Error", (Loc){0, 1}, 0);
  error_class.type->kind = TY_CLASS;
  error_class.type->class = &error_class;
  upload_class = (Class){.name = "Upload", .fields = upload_fields, .field_count = 3, .order = 2};
  upload_class.type = named_type("Upload", (Loc){0, 1}, 0);
  upload_class.type->kind = TY_CLASS;
  upload_class.type->class = &upload_class;
  reply_headers.type = map_of(&type_string, &type_string);
  reply_class = (Class){.name = "HttpReply", .fields = reply_fields, .field_count = 4, .order = 2};
  reply_class.type = named_type("HttpReply", (Loc){0, 1}, 0);
  reply_class.type->kind = TY_CLASS;
  reply_class.type->class = &reply_class;
  start_json_class();
  start_picture_class();
  start_pdf_class();
  start_run_class();
  start_visit_class();
  start_place_class();
  start_database_classes();
  for (int i = 0; i < p->alias_count; i++) add_global((Global){.name = p->aliases[i]->name, .loc = p->aliases[i]->loc, .alias = p->aliases[i]});
  for (int i = 0; i < p->fn_count; i++) if (!p->fns[i]->owner && !p->fns[i]->of_enum && !p->fns[i]->on && !p->fns[i]->on_event) add_global((Global){.name = p->fns[i]->name, .loc = p->fns[i]->loc, .fn = p->fns[i]});
  for (int i = 0; i < p->view_count; i++) add_global((Global){.name = p->views[i]->name, .loc = p->views[i]->loc, .fn = p->views[i]});
  for (int i = 0; i < p->class_count; i++) {
    add_global((Global){.name = p->classes[i]->name, .loc = p->classes[i]->loc, .class = p->classes[i]});
    Type *t = p->classes[i]->type;
    if (t->kind == TY_NAMED) t->kind = TY_CLASS, t->class = p->classes[i];
  }
  for (int i = 0; i < p->constant_count; i++) add_global((Global){.name = p->constants[i]->name, .loc = p->constants[i]->loc, .constant = p->constants[i]});
  for (int i = 0; i < p->generic_fn_count; i++) add_global((Global){.name = p->generic_fns[i]->name, .loc = p->generic_fns[i]->loc, .fn = p->generic_fns[i]});
  for (int i = 0; i < p->generic_class_count; i++) add_global((Global){.name = p->generic_classes[i]->name, .loc = p->generic_classes[i]->loc, .class = p->generic_classes[i]});
  for (int i = 0; i < p->enum_count; i++) {
    add_global((Global){.name = p->enums[i]->name, .loc = p->enums[i]->loc, .choices = p->enums[i]});
    Type *t = p->enums[i]->type;
    if (t->kind == TY_NAMED) t->kind = TY_ENUM, t->choices = p->enums[i];
  }
  check_imports();
  for (int i = 0; each_type(i); i++) {
    Type *t = each_type(i);
    if (t->kind == TY_GENERIC) real_class(t);
    if (t->kind != TY_NAMED) continue;
    here = file_of(t->loc.pos);
    if (find_class(t->name) && find_class(t->name)->param_count) {
      error_at(t->loc, text_format("Write it like: %s<string>", t->name), "`%s` needs the types in < >", t->name);
      t->kind = TY_ERROR;
      continue;
    }
    int stage = planned_stage(t->name), limit = 3;
    const char *best = NULL, *const basic[] = {"int", "float", "decimal", "bool", "string", "time", "html"};
    for (size_t k = 0; k < sizeof basic / sizeof *basic; k++) closer(t->name, basic[k], &best, &limit);
    for (int k = 0; k < p->class_count; k++) if (is_here(p->classes[k]->loc)) closer(t->name, p->classes[k]->name, &best, &limit);
    for (int k = 0; k < p->enum_count; k++) if (is_here(p->enums[k]->loc)) closer(t->name, p->enums[k]->name, &best, &limit);
    if (stage) error_at(t->loc, help_for_planned(t->name), "`%s` does not exist yet", t->name);
    else if (!strcmp(t->name, "PublicError")) error_at(t->loc, "It has no fields of its own, only `message` and `kind`. For more, make your own `error`.", "`PublicError` can only be used with `fail`");
    else error_at(t->loc, import_help(t->name) ? import_help(t->name) : help_for_type(t->name) ? help_for_type(t->name) : best ? text_format("Did you mean `%s`?", best) : "Types are int, float, decimal, bool, string, time, a list like [int], a map like {string: int}, and your own classes.", "`%s` is not a type", t->name);
    t->kind = TY_ERROR;
  }
  for (int i = 0; i < p->alias_count; i++) {
    const Alias *a = p->aliases[i];
    if (a->type->rules && !strcmp(a->type->name, a->name)) check_rules(&(Input){.name = a->name, .loc = a->loc, .type = a->type->bare, .rules = (Rules *)a->type->rules});
  }
  for (int i = 0; each_type(i); i++) {
    Type *t = each_type(i);
    if (t->kind == TY_MAP && !has_param(t) && !can_be_key(t->key)) error_at(t->loc, key_help(t->key), KEY_ERROR, t->key->name);
    if (is_union(t) && !has_param(t)) check_union(t, t->loc);
    if (t->kind == TY_SET && !has_param(t) && !can_be_key(t->item)) error_at(t->loc, key_help(t->item), SET_ERROR, t->item->name);
  }
  for (int i = 0; i < p->generic_fn_count; i++) check_params(p->generic_fns[i]->params, p->generic_fns[i]->param_count);
  for (int i = 0; i < p->generic_class_count; i++) check_params(p->generic_classes[i]->params, p->generic_classes[i]->param_count);
}

#include "static_check.h"
#include "rights_check.h"
#include "step_check.h"
#include "event_check.h"

void check(Program *p, Mode mode) {
  program = program_now = p;
  package_uses = NULL;
  models = NULL;
  model_count = model_cap = 0;
  in_loop_told = NULL, asked_as = NULL;
  form_now = NULL, rows_now = NULL, when_depth = 0;
  package_use_count = package_use_cap = 0;
  current = NULL;
  current_class = NULL;
  current_loop = NULL;
  group_place = NULL;
  group_count = 0;
  handler = NOT_HANDLED;
  in_try = fail_seen = false;
  names = NULL;
  name_count = name_cap = next_id = local_count = local_cap = 0;
  locals = NULL;
  top_level = NULL;
  awaited = NULL;
  already_checked = NULL; // the next program can use the same address again
  in_transaction = in_defer = NULL;
  here = repeated = 0;
  unknown = NULL;
  unknown_count = unknown_cap = 0;
  being_made = NULL;
  calling = false;
  whole = NULL;
  safe_names = NULL;
  secret_ok = NULL;
  current_default = NULL;
  each_loop = NULL;
  start_each();
  starting = NULL;
  no_variables = classes_ready = false;
  error_note = NULL;
  limits = NULL;
  limit_count = limit_cap = classes_done = fns_done = defaults_done = 0;
  memset(globals, 0, sizeof globals);
  memset(variables, 0, sizeof variables);
  check_type_names();
  screen_start(p);
  check_translations();
  for (int i = 0; i < p->class_count; i++) check_class(p->classes[i]); // the parents of all classes must be known first
  for (int i = 0; i < p->class_count; i++) prepare_class(p->classes[i]);
  classes_ready = true;
  check_handles();
  for (int i = 0; each_type(i); i++) if (!has_param(each_type(i))) check_union(each_type(i), each_type(i)->loc); // now with the parents of classes
  for (int i = 0; i < limit_count; i++) here = file_of(limits[i].loc.pos), check_limits(&limits[i]);
  check_members();
  check_own_fns();
  for (int i = 0; i < p->enum_count; i++)
    for (int k = 0; k < p->enums[i]->choice_count; k++) {
      Choice *choice = &p->enums[i]->choices[k];
      for (int j = 0; j < k; j++)
        if (!strcmp(p->enums[i]->choices[j].name, choice->name)) error_at(choice->loc, "Choose another name.", "`%s` already has a choice called `%s`", p->enums[i]->name, choice->name);
      check_input_names(&choice->make);
    }
  for (int i = 0; i < p->constant_count; i++) check_constant(p->constants[i]);
  for (int i = 0; i < p->fn_count; i++) check_input_names(p->fns[i]);
  find_looks(p);
  for (int i = 0; i < p->view_count; i++) here = file_of(p->views[i]->loc.pos), check_view(p->views[i]);
  check_tables();
  check_jobs();
  check_tasks();
  check_routes();
  for (int i = 0; i < p->fn_count; i++) if (p->fns[i]->is_remote) check_remote(p->fns[i]);
  check_offline();
  check_install();
  check_copies();
  for (int i = 0; i < p->view_count; i++) check_fn(p->views[i]);
  for (int i = 0; i < p->route_count; i++) {
    if (!p->routes[i]->is_call) check_fn(p->routes[i]->fn);
    if (p->routes[i]->open) check_fn(p->routes[i]->open);
    if (p->routes[i]->close) check_fn(p->routes[i]->close);
  }
  for (int i = 0; i < p->test_count; i++) check_fn(p->tests[i]);
  for (int i = 0; i < p->change_count; i++) check_fn(p->changes[i]);
  for (int i = 0; i < p->timed_count; i++) check_fn(p->timed[i]);
  for (int i = 0; i < p->phone_job_count; i++) check_fn(p->phone_jobs[i]);
  for (int i = 0; i < p->step_count; i++) check_fn(p->steps[i]->fn);
  check_copies();
  if (p->timed_count && !p->route_count) error_at(p->timed[0]->loc, "Add a page, like: page \"/\" () allow public { }", "`every` needs a website, because other programs end after their last line");
  share_captures();
  check_core_captures();
  check_static_pages();
  check_live_pages();
  check_firsts();
  check_old_packages();
  check_steps();
  check_events();
  warn_translations();
  check_user_languages();
  check_token_owner();
  if (program->traces && !program->route_count) error_at(program->traces_loc, "It follows the requests of a website. Without pages and apis, remove it.", "`app.traces` needs a `page` or an `api`");
  if (program->traces) uses_http = uses_task = uses_std = true;

  finish_styles();
  check_windows(mode);
  here = 0;
  Fn *start = find_fn("main");
  if (start && (start->input_count || start->result->kind != TY_NOTHING))
    error_at(start->loc, "Write it like: fn main() { }", "`main` takes no inputs and gives nothing back");
  if (!start && !p->route_count && !p->window_count && mode == MODE_PROGRAM && !fills_tables && !error_count)
    error_at((Loc){0, 1}, "Add some code, like: print(\"Hello\")", "This program has nothing to run");
}
