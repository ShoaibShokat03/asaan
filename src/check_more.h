// Any JSON with the type `Json`, the words given to the program, values kept for all visitors, and email. Part of check.c.

Class json_class;
static Field json_text = {.name = "text", .type = &type_string, .is_private = true, .class = &json_class};
static Field json_from = {.name = "from", .type = &type_int, .is_private = true, .class = &json_class};
static Field json_len = {.name = "len", .type = &type_int, .is_private = true, .class = &json_class};
static Field *json_fields[] = {&json_text, &json_from, &json_len}; // the same as an_json_part in runtime/jsonvalue.h

static void start_json_class(void) {
  json_class = (Class){.name = "Json", .fields = json_fields, .field_count = 3, .order = 2};
  json_class.type = named_type("Json", (Loc){0, 1}, JSON_FILE);
  json_class.type->kind = TY_CLASS;
  json_class.type->class = &json_class;
}

static Type *more(Node *n, MoreCall op, Type *t) {
  n->kind = N_MORE;
  n->op = op;
  return t;
}

// ---------- All cores ----------

#define PARALLEL_HELP "Write it like: let results = await parallel(items, work). `work` is the name of a `fn` with one input"

// Another copy of the program does the work, so every value must arrive there exactly as it is here. NULL: it does.
static const char *not_for_copy(Type *t) {
  const char *why = NULL;
  if (t->visiting) return NULL;
  t->visiting = true;
  if (t->item) why = not_for_copy(t->item);
  if (t->kind == TY_CLASS) {
    for (int i = 0; !why && i < t->class->field_count; i++) {
      const Field *f = t->class->fields[i];
      if (f->is_private || f->is_secret) why = text_format("the field `%s` of `%s` is %s", f->name, t->name, f->is_secret ? "secret" : "private");
      else why = not_for_copy(f->type);
    }
    for (int i = 0; !why && i < program->class_count; i++)
      if (program->classes[i]->parent == t->class) why = text_format("`%s` extends `%s`, and the other core could not see which of them it gets", program->classes[i]->name, t->name);
  }
  for (int i = 0; t->kind == TY_ENUM && !why && i < t->choices->choice_count; i++)
    for (int k = 0; !why && k < t->choices->choices[i].make.input_count; k++) why = not_for_copy(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return why;
}

static bool check_copied(const Node *n, Type *t) {
  const Type *bad = not_for_json(t);
  const char *why = bad ? NULL : not_for_copy(t);
  if (bad) error_at(n->loc, "Use values, lists, maps, classes and enums.", "`%s` cannot be sent to another core", bad->name);
  else if (why) error_at(n->loc, "Make a small class with only what the work needs.", "`%s` cannot be sent to another core, because %s", t->name, why);
  return !bad && !why && can_come_from_json(t, n->loc);
}

// await parallel(items, work), also with cores: 4
static Type *check_parallel(Node *n) {
  takes_time(n, "parallel");
  bool right = (n->arg_count == 2 || (n->arg_count == 3 && n->args[2].name && !strcmp(n->args[2].name, "cores"))) && !n->args[0].name && !n->args[1].name;
  const Node *work = right ? n->args[1].value : NULL;
  Fn *fn = work && work->kind == N_NAME && !find_var(work->name) ? find_fn_to_use(work->name) : NULL;
  if (!fn) {
    if (right && work->kind == N_LAMBDA) error_at(work->loc, "Write a `fn` with a name, and give its name: await parallel(items, work)", "Another core cannot see the names around this short function");
    else error_at(n->loc, PARALLEL_HELP, "`parallel` is not used correctly");
    if (right) check_value(n->args[0].value, NULL);
    fail_seen = true;
    return &type_error;
  }
  const char *kind = fn->is_async ? "`async`, so it only waits. For work that waits, use `all`" : fn->param_count ? "a function with types in < >" : fn->is_view ? "a `view`" : fn->is_job || fn->queue ? "a `job`"
                   : fn->is_server ? "a `server fn`" : fn->is_local ? "inside a page" : fn->result && fn->result->kind == TY_EACH ? "a function with `each`" : NULL;
  if (!kind && (fn->needs_user || fn->is_api || fn->is_page)) kind = "for visitors";
  if (kind || fn->input_count != 1) {
    check_value(n->args[0].value, NULL);
    if (kind) error_at(work->loc, "Use a normal `fn` with one input.", "`parallel` cannot run `%s`, because it is %s", fn->name, kind);
    else error_at(work->loc, "Put more values together in a class.", "`%s` needs one input, because `parallel` gives it one item", fn->name);
    fail_seen = true;
    return &type_error;
  }
  Type *item = fn->inputs[0].type, *items = list_of(item), *result = fn->result ? fn->result : &type_nothing;
  check_arg(n, 0, items);
  if (n->arg_count == 3) check_arg(n, 2, &type_int);
  if (!has_error(item) && !has_error(result)) {
    if (is_many(result)) error_at(work->loc, "Give the results in a class.", "`parallel` needs a function with one result");
    else if (check_copied(work, item) && result->kind != TY_NOTHING) check_copied(work, result);
  }
  uses_task = uses_std = uses_json = uses_parallel = true;
  n->fn = fn;
  n->a = NULL;
  if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
  return more(n, MORE_PARALLEL, result->kind == TY_NOTHING ? &type_nothing : list_of(result));
}

// ---------- Any JSON ----------

// let data = try json.read(text)
static Type *check_json_read(Node *n) {
  if (n->kind != N_METHOD || n->flag || n->declared || n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, n->declared ? "Write: try json.read(text). To make a value of your own type, write: try json.parse<Settings>(text)" : "Write it like: let data = try json.read(text)", "`json.read` is not used correctly");
    fail_seen = true;
    return json_class.type;
  }
  check_arg(n, 0, &type_string);
  uses_json = true;
  n->a = NULL;
  can_fail(n, "`json.read`");
  return more(n, MORE_JSON_READ, json_class.type);
}

// data["name"] and data[0]
static Type *check_json_at(Node *n) {
  Type *key = check_needed(n->b, NULL);
  if (!has_error(key) && key->kind != TY_STRING && key->kind != TY_INT) {
    if (key->kind == TY_OPTIONAL || key->kind == TY_NULL) may_be_null(n->b);
    else error_at(n->b->loc, "Write a name, like data[\"name\"], or a place in a list, like data[0].", "`%s` cannot be used to look in a `Json`", key->name);
  }
  uses_json = true;
  return more(n, MORE_JSON_AT, json_class.type);
}

static Type *check_json_part(Node *n) {
  static const char *const parts[] = {"text", "int", "float", "bool", "decimal", "list", "keys", "exists", "isNull"};
  int i = 0, count = sizeof parts / sizeof *parts, limit = 3;
  const char *best = NULL;
  for (; i < count && strcmp(parts[i], n->name); i++) closer(n->name, parts[i], &best, &limit);
  if (i == count) {
    check_args_only(n);
    error_at(n->loc2, best ? text_format("Did you mean `%s`?", best) : text_format("To get a value by its name, write: %s[\"%s\"]. A `Json` has: text, int, float, bool, decimal, list, keys, exists and isNull.", source_of(n->a), n->name), "`Json` has nothing called `%s`", n->name);
    return &type_error;
  }
  if (n->kind == N_METHOD) {
    check_args_only(n);
    error_at(n->loc, text_format("Write only: %s.%s", source_of(n->a), n->name), "`%s` is not a function", n->name);
    return &type_error;
  }
  Type *const types[] = {optional_of(&type_string), optional_of(&type_int), optional_of(&type_float), optional_of(&type_bool), optional_of(&type_decimal), list_of(json_class.type), list_of(&type_string), &type_bool, &type_bool};
  uses_json = true;
  return more(n, (MoreCall)(MORE_JSON_TEXT + i), types[i]);
}

#include "check_image.h"

// ---------- program, cache, email and image ----------

// These words are only special before a `.`, and only when the program has nothing else with this name.
static bool is_more_group(const char *name) {
  return (!strcmp(name, "program") || !strcmp(name, "cache") || !strcmp(name, "email") || !strcmp(name, "image")) && !find_fn(name) && !find_class(name) && !find_enum(name) && !find_constant(name);
}

#define CACHE_HELP "Write it like: try await cache.get(\"top\", minutes: 10, () => loadTop())"
#define EMAIL_HELP "Write it like: try await email.send(to: address, subject: \"Hello\", text: \"Your order is ready\")"
static const char *more_help(const char *name) {
  return !strcmp(name, "program") ? "Write it like: for word in program.args { }. To start another program: try await program.run(\"git\", [\"log\"])" : !strcmp(name, "cache") ? CACHE_HELP : !strcmp(name, "image") ? IMAGE_HELP : EMAIL_HELP;
}

// Gives the function inside the type that cannot be kept, or NULL.
static const Type *not_for_cache(Type *t) {
  const Type *bad = NULL;
  if (t->kind == TY_FN || (t->kind == TY_CLASS && t->class->is_handle)) return t;
  if (t->visiting) return NULL;
  t->visiting = true;
  if (t->item) bad = not_for_cache(t->item);
  for (int i = 0; t->kind == TY_CLASS && !bad && i < t->class->field_count; i++) bad = not_for_cache(t->class->fields[i]->type);
  for (int i = 0; t->kind == TY_ENUM && !bad && i < t->choices->choice_count; i++)
    for (int k = 0; !bad && k < t->choices->choices[i].make.input_count; k++) bad = not_for_cache(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return bad;
}

// The function that makes the value. () => loadTop() may also wait and fail, without `await` and `try` in it.
static Type *check_loader(Arg *arg) {
  Node *n = arg->value;
  if (n->kind == N_LAMBDA && !n->fn->input_count && n->fn->is_line && n->fn->body->items[0]->kind == N_EXPR) {
    Node *call = n->fn->body->items[0]->a;
    bool fails = false;
    while (call->kind == N_AWAIT || call->kind == N_TRY) call = call->a;
    arg->value = check_job(call, &fails, false);
    return arg->value->fn->result;
  }
  Type *t = check_needed(n, NULL);
  if (has_error(t)) return t;
  if (t->kind == TY_FN && !t->input_count) return t->result;
  error_at(n->loc, CACHE_HELP, "The last input of `cache.get` must be a function without inputs");
  return &type_error;
}

static Type *check_cache(Node *n) {
  bool get = !strcmp(n->name, "get"), remove = !strcmp(n->name, "remove"), clear = !strcmp(n->name, "clear");
  bool right = n->kind == N_METHOD && !n->flag && !n->declared;
  if (!get && !remove && !clear) {
    check_args_only(n);
    error_at(n->loc2, "`cache` has: get, remove and clear.", "`cache` has nothing called `%s`", n->name);
    fail_seen = true;
    return &type_error;
  }
  if (!current) return check_args_only(n), error_at(n->loc, NULL, "`cache` cannot be used in a default value"), &type_error;
  if (!get) {
    if (!right || n->arg_count != remove || (remove && n->args[0].name)) {
      check_args_only(n);
      error_at(n->loc, remove ? "Write it like: cache.remove(\"top\")" : "Write only: cache.clear()", "`cache.%s` is not used correctly", n->name);
      return &type_nothing;
    }
    if (remove) check_arg(n, 0, &type_string);
    uses_task = uses_cache = true;
    n->a = NULL;
    return more(n, remove ? MORE_CACHE_REMOVE : MORE_CACHE_CLEAR, &type_nothing);
  }
  takes_time(n, "cache.get");
  Arg key = {0}, minutes = {0}, load = {0};
  for (int i = 0; i < n->arg_count; i++) {
    Arg a = n->args[i], *to = a.name ? strcmp(a.name, "minutes") ? NULL : &minutes : key.value ? &load : &key;
    if (!to || to->value) right = false;
    else *to = a;
  }
  if (!right || !key.value || !minutes.value || !load.value) {
    check_args_only(n);
    error_at(n->loc, CACHE_HELP, "`cache.get` is not used correctly");
    fail_seen = true;
    return &type_error;
  }
  n->args = mem(sizeof *n->args * 3);
  n->args[0] = key, n->args[1] = minutes, n->args[2] = load;
  n->arg_count = 3;
  check_arg(n, 0, &type_string);
  check_arg(n, 1, &type_int);
  Type *t = check_loader(&n->args[2]);
  if (t->kind == TY_NOTHING || t->kind == TY_NULL) {
    error_at(load.loc, CACHE_HELP, "This function gives nothing back, so there is nothing to keep");
    t = &type_error;
  } else if (!has_error(t) && not_for_cache(t)) {
    error_at(load.loc, "Keep the values, and make the function again from them.", "`%s` cannot be kept, because a function belongs to one visitor", t->name);
    t = &type_error;
  }
  uses_task = uses_cache = true;
  n->a = NULL;
  can_fail(n, "`cache.get`");
  return more(n, MORE_CACHE_GET, t);
}

static Type *check_email(Node *n) {
  static const char *const parts[] = {"to", "subject", "text", "html", "from", "replyTo"}; // the same order as in generate_more.h
  enum { COUNT = sizeof parts / sizeof *parts, NEEDED = 3 };
  bool right = n->kind == N_METHOD && !n->flag && !n->declared;
  if (strcmp(n->name, "send")) {
    check_args_only(n);
    error_at(n->loc2, EMAIL_HELP, "`email` has nothing called `%s`", n->name);
    fail_seen = true;
    return &type_error;
  }
  takes_time(n, "email.send");
  Arg *inputs = mem(sizeof *inputs * COUNT);
  const char *help = EMAIL_HELP;
  for (int i = 0; i < n->arg_count && right; i++) {
    int k = 0;
    while (k < COUNT && (!n->args[i].name || strcmp(parts[k], n->args[i].name))) k++;
    right = k < COUNT && !inputs[k].value;
    if (right) inputs[k] = n->args[i];
    else if (n->args[i].name) help = "It has: to, subject, text, html, from and replyTo.";
  }
  for (int k = 0; k < NEEDED && right; k++) right = inputs[k].value != NULL;
  if (!right) {
    check_args_only(n);
    error_at(n->loc, help, "`email.send` is not used correctly");
    fail_seen = true;
    return &type_nothing;
  }
  n->args = inputs;
  n->arg_count = COUNT;
  for (int k = 0; k < COUNT; k++) {
    if (!inputs[k].value) continue;
    if (k == 3 && check_needed(inputs[k].value, NULL)->kind == TY_HTML) continue; // html: html"..." or plain text
    if (k == 3) require(inputs[k].value, &type_string);
    else check_arg(n, k, &type_string);
  }
  uses_task = uses_http = uses_std = uses_email = program->uses_env = true;
  n->a = NULL;
  can_fail(n, "`email.send`");
  return more(n, MORE_EMAIL, &type_nothing);
}

#include "run_check.h"
#include "visit_check.h"

static Type *check_more(Node *n) {
  if (!strcmp(n->a->name, "cache")) return check_cache(n);
  if (!strcmp(n->a->name, "email")) return check_email(n);
  if (!strcmp(n->a->name, "image")) return check_image(n);
  if (!strcmp(n->name, "run")) return check_run(n);
  if (strcmp(n->name, "args") || n->kind != N_FIELD || n->flag) {
    bool args = !strcmp(n->name, "args");
    check_args_only(n);
    error_at(args ? n->loc : n->loc2, args ? "It is a list of text. Write it like: for word in program.args { }" : "`program` has: args and run.", args ? "`program.args` is not a function" : "`program` has nothing called `%s`", n->name);
    return args ? list_of(&type_string) : &type_error;
  }
  uses_args = true;
  n->a = NULL;
  return more(n, MORE_ARGS, list_of(&type_string));
}
