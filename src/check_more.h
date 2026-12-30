// Any JSON with the type `Json`, the words given to the program, values kept for all visitors, and email. Part of check.c.

Class json_class;
static Field json_text = {.name = "text", .type = &type_string, .is_private = true, .class = &json_class};
static Field json_from = {.name = "from", .type = &type_int, .is_private = true, .class = &json_class};
static Field json_len = {.name = "len", .type = &type_int, .is_private = true, .class = &json_class};
static Field *json_fields[] = {&json_text, &json_from, &json_len}; // the same as an_json_part in runtime/jsonvalue.h

Class **core_classes;
int core_class_count;
static int core_class_cap;
static Fn **core_works; // the short functions that another core runs
static int core_work_count, core_work_cap;

static void start_json_class(void) {
  core_classes = NULL, core_class_count = core_class_cap = 0;
  core_works = NULL, core_work_count = core_work_cap = 0;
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

// parallel(...), background(...) and shared(...). The work runs in another copy of the program, see runtime/parallel.h.
#define PARALLEL_HELP "Write it like: let results = await parallel(items, (item) => work(item))"
#define BACKGROUND_HELP "Write it like: let job = background(() => makeReport(orders)). Later: let report = await job"
#define SHARED_HELP "Write it like: let total = shared(0). Then: total.change((n) => n + 1), and total.value"

// Shared<int> and Background<int>: a class with only a number, by which the runtime finds the rest.
static bool core_class(Type *t) {
  bool shared = !strcmp(t->base, "Shared"), fails = !strcmp(t->base, "Background fails");
  if (!shared && !fails && strcmp(t->base, "Background")) return false;
  if (t->input_count != 1) {
    error_at(t->loc, NULL, "`%s` needs one type in < >", t->base);
    t->kind = TY_ERROR;
    return true;
  }
  Class *c = mem(sizeof *c);
  Field *id = mem(sizeof *id);
  *id = (Field){.name = "id", .type = &type_int, .is_private = true, .class = c};
  *c = (Class){.name = t->name, .type = t, .fields = mem(sizeof *c->fields), .field_count = 1, .order = 2, .given = t->inputs, .core = shared ? CORE_SHARED : fails ? CORE_JOB_FAILS : CORE_JOB};
  c->fields[0] = id;
  t->kind = TY_CLASS;
  t->class = c;
  if (fails) c->name = t->name = text_format("Background<%s>, which can fail", t->inputs[0]->name);
  LIST_ADD(core_classes, core_class_count, core_class_cap, c);
  uses_task = uses_std = uses_parallel = true;
  return true;
}

static Type *real_class(Type *t);

static Type *core_type(const char *base, Loc loc, Type *of) {
  Type **given = mem(sizeof *given);
  *given = of;
  return real_class(generic_type(base, loc, JSON_FILE, given, 1));
}

// Why a value of this type cannot go to another copy of the program. NULL: it can.
static const char *not_for_core(Type *t) {
  const char *why = NULL;
  if (t->visiting) return NULL;
  if (t->kind == TY_FN || t->kind == TY_EACH) return "a function belongs to the core that made it";
  if (is_many(t)) return "it is several values. Make a class for them";
  t->visiting = true;
  if (t->key) why = not_for_core(t->key);
  if (!why && t->item) why = not_for_core(t->item);
  if (!why && t->kind == TY_CLASS) {
    const Class *c = t->class;
    if (c->core && c->core != CORE_SHARED) why = "a job belongs to the core that started it";
    else if (c->is_interface) why = "an interface does not say what is inside";
    else if (c->is_handle) why = "a handle of C code belongs to one copy of the program";
    else if (c == &upload_class || c == &picture_class || c == &pdf_class || c == &database_class) why = "it belongs to one copy of the program";
    for (int i = 0; !c->core && !why && i < c->field_count; i++) {
      why = not_for_core(c->fields[i]->type);
      if (why) why = text_format("of its field `%s`: %s", c->fields[i]->name, why);
    }
    for (int i = 0; !why && i < program->class_count; i++) if (program->classes[i]->parent == c && program->classes[i]->type) why = not_for_core(program->classes[i]->type);
  }
  for (int i = 0; t->kind == TY_ENUM && !why && i < t->choices->choice_count; i++)
    for (int k = 0; !why && k < t->choices->choices[i].make.input_count; k++) why = not_for_core(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return why;
}

static bool check_core_value(Loc loc, Type *t) {
  const char *why = has_error(t) ? NULL : not_for_core(t);
  if (why) error_at(loc, "Use values, lists, maps, enums, and classes with only those.", "`%s` cannot be sent to another core, because %s", t->name, why);
  return !why;
}

// Looked at when everything is checked, because only then is it known what each short function remembers.
static void check_core_captures(void) {
  for (int i = 0; i < core_work_count; i++) {
    const Fn *fn = core_works[i];
    for (int k = 0; k < fn->capture_count; k++) {
      const Var *var = fn->captures[k];
      Type *t = var->type;
      bool is_window = false;
      for (int w = 0; w < program->window_count; w++) is_window |= program->windows[w]->this_var == var;
      if (is_window) error_at(fn->loc, "Put the value in a `let` first, and use that: let size = count", "Another core cannot see the window or its `state`");
      else if (!strcmp(var->name, "this") && can_change(t)) error_at(fn->loc, "Put the fields that it needs in a `let` first.", "Another core gets a copy of this object, so what it changes there would be lost");
      else if (check_core_value(fn->loc, t) && can_change(t))
        error_at(fn->loc, "To let several cores change one value, write: let total = shared(0). To only read it, put what you need in a `let` first.", "Another core gets a copy of `%s`, which has `var` fields, so what it changes there would be lost", var->name);
    }
  }
}

// The function that another core runs, with these inputs. Gives its type, or NULL after an error.
static Type *check_core_work(Node *n, Node *work, Type *item, const char *what, const char *help) {
  Fn *fn = work->kind == N_NAME && !find_var(work->name) ? find_fn_to_use(work->name) : NULL;
  int count = item ? 1 : 0;
  if (fn) {
    const char *kind = fn->is_async ? "`async`, so it only waits. For work that waits, use `all`" : fn->param_count ? "a function with types in < >" : fn->is_view ? "a `view`" : fn->is_job || fn->queue ? "a `job`"
                     : fn->is_server ? "a `server fn`" : fn->is_local ? "inside a page" : fn->library ? "a C function" : fn->result && fn->result->kind == TY_EACH ? "a function with `each`" : NULL;
    if (!kind && (fn->needs_user || fn->is_api || fn->is_page)) kind = "for visitors";
    if (kind) return error_at(work->loc, item ? "Use a normal `fn` with one input." : "Use a normal `fn`.", "`%s` cannot run `%s`, because it is %s", what, fn->name, kind), NULL;
    if (fn->input_count != count)
      return error_at(work->loc, item ? "Put more values together in a class, or write: (item) => work(item, more)" : text_format("Write it like: background(() => %s(...))", fn->name), item ? "`%s` needs one input, because `parallel` gives it one item" : "`%s` has inputs, so say what they are", fn->name), NULL;
  } else if (work->kind == N_LAMBDA) {
    if (work->fn->is_async) return error_at(work->loc, "Remove `async`. For work that waits, use `all`.", "`%s` is for work that calculates, so it cannot run an `async` function", what), NULL;
    if (work->fn->input_count != count) return error_at(work->loc, help, item ? "This function needs one input, because `parallel` gives it one item" : "This function cannot have inputs"), NULL;
    if (item && !work->fn->inputs[0].type) work->fn->inputs[0].type = item;
    LIST_ADD(core_works, core_work_count, core_work_cap, work->fn);
  } else return error_at(n->loc, help, "`%s` is not used correctly", what), NULL;
  Type *t = check_value(work, NULL);
  if (has_error(t) || t->kind != TY_FN) return NULL;
  if (is_many(t->result)) return error_at(work->loc, "Give the results in a class.", "`%s` needs a function with one result", what), NULL;
  if (t->result->kind != TY_NOTHING && !check_core_value(work->loc, t->result)) return NULL;
  if (item && !check_core_value(work->loc, t->inputs[0])) return NULL;
  uses_task = uses_std = uses_parallel = true;
  return t;
}

// await parallel(items, work), also with cores: 4
static Type *check_parallel(Node *n) {
  takes_time(n, "parallel");
  bool right = (n->arg_count == 2 || (n->arg_count == 3 && n->args[2].name && !strcmp(n->args[2].name, "cores"))) && !n->args[0].name && !n->args[1].name;
  if (!right) {
    check_args_only(n);
    error_at(n->loc, PARALLEL_HELP, "`parallel` is not used correctly");
    fail_seen = true;
    return &type_error;
  }
  Node *work = n->args[1].value;
  Fn *fn = work->kind == N_NAME && !find_var(work->name) ? find_fn_to_use(work->name) : NULL;
  Type *want = fn && fn->input_count == 1 && !fn->param_count ? fn->inputs[0].type : work->kind == N_LAMBDA && work->fn->input_count == 1 ? work->fn->inputs[0].type : NULL, *items = NULL;
  if (want) check_arg(n, 0, items = list_of(want));
  else {
    items = check_needed(n->args[0].value, NULL);
    if (!has_error(items) && items->kind != TY_LIST) error_at(n->args[0].value->loc, PARALLEL_HELP, "`parallel` needs a list, but this is %s", a_type(items)), items = &type_error;
  }
  if (n->arg_count == 3) check_arg(n, 2, &type_int);
  Type *t = has_error(items) ? NULL : check_core_work(n, work, items->item, "parallel", PARALLEL_HELP);
  n->a = NULL;
  if (!t) {
    fail_seen = true;
    return &type_error;
  }
  if (t->fails) can_fail(n, fn ? text_format("`%s`", fn->name) : "This work");
  return more(n, MORE_PARALLEL, t->result->kind == TY_NOTHING ? &type_nothing : list_of(t->result));
}

// let job = background(() => makeReport(orders))
static Type *check_background(Node *n) {
  if (n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, BACKGROUND_HELP, "`background` is not used correctly");
    return &type_error;
  }
  if (!current) return check_args_only(n), error_at(n->loc, NULL, "`background` cannot be used in a default value"), &type_error;
  Type *t = check_core_work(n, n->args[0].value, NULL, "background", BACKGROUND_HELP);
  n->a = NULL;
  if (!t) return &type_error;
  return more(n, MORE_BACKGROUND, core_type(t->fails ? "Background fails" : "Background", n->loc, t->result));
}

// `await job`: the value becomes its result.
static bool wait_for_job(Node *n) {
  if (!n->type || n->type->kind != TY_CLASS || n->type->class->core < CORE_JOB) return false;
  const Class *c = n->type->class;
  Node *job = mem(sizeof *job);
  *job = *n;
  *n = (Node){.loc = job->loc, .args = mem(sizeof *n->args), .arg_count = 1};
  n->args[0] = (Arg){.loc = job->loc, .value = job};
  if (c->core == CORE_JOB_FAILS) can_fail(n, "The work of this job");
  n->type = more(n, MORE_JOB_WAIT, c->given[0]);
  return true;
}

// let total = shared(0)
static Type *check_shared(Node *n) {
  if (n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, SHARED_HELP, "`shared` is not used correctly");
    return &type_error;
  }
  if (!current) return check_args_only(n), error_at(n->loc, NULL, "`shared` cannot be used in a default value"), &type_error;
  Type *t = check_value(n->args[0].value, NULL);
  n->a = NULL;
  if (has_error(t)) return &type_error;
  if (t->kind == TY_NULL || t->kind == TY_NOTHING) return error_at(n->args[0].value->loc, SHARED_HELP, "The type of this shared value is not known"), &type_error;
  if (!check_core_value(n->args[0].value->loc, t)) return &type_error;
  return more(n, MORE_SHARED, core_type("Shared", n->loc, t));
}

// total.value, total.change(...), job.isDone and job.stop()
static Type *check_core_part(Node *n, Class *c) {
  bool shared = c->core == CORE_SHARED, call = n->kind == N_METHOD;
  if (!n->flag && shared && !call && !strcmp(n->name, "value")) return more(n, MORE_SHARED_VALUE, c->given[0]);
  if (!n->flag && !shared && !call && !strcmp(n->name, "isDone")) return more(n, MORE_JOB_READY, &type_bool);
  if (!n->flag && !shared && call && !strcmp(n->name, "stop") && !n->arg_count) return more(n, MORE_JOB_STOP, &type_nothing);
  if (!n->flag && shared && call && !strcmp(n->name, "change") && n->arg_count == 1 && !n->args[0].name) {
    Type **input = mem(sizeof *input);
    *input = c->given[0];
    check_arg(n, 0, fn_type(input, 1, c->given[0], false));
    return more(n, MORE_SHARED_CHANGE, &type_nothing);
  }
  if (call) check_args_only(n);
  error_at(n->loc2, shared ? SHARED_HELP : "A job has: await job, job.isDone and job.stop()", shared ? "A shared value has no `%s` like this" : "A job in the background has no `%s` like this", n->name);
  return &type_error;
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
  static const char *const parts[] = {"text", "int", "float", "bool", "decimal", "list", "keys", "exists", "isNull", "isList"};
  int i = 0, count = sizeof parts / sizeof *parts, limit = 3;
  const char *best = NULL;
  for (; i < count && strcmp(parts[i], n->name); i++) closer(n->name, parts[i], &best, &limit);
  if (i == count) {
    check_args_only(n);
    error_at(n->loc2, best ? text_format("Did you mean `%s`?", best) : text_format("To get a value by its name, write: %s[\"%s\"]. A `Json` has: text, int, float, bool, decimal, list, keys, exists, isNull and isList.", source_of(n->a), n->name), "`Json` has nothing called `%s`", n->name);
    return &type_error;
  }
  if (n->kind == N_METHOD) {
    check_args_only(n);
    error_at(n->loc, text_format("Write only: %s.%s", source_of(n->a), n->name), "`%s` is not a function", n->name);
    return &type_error;
  }
  Type *const types[] = {optional_of(&type_string), optional_of(&type_int), optional_of(&type_float), optional_of(&type_bool), optional_of(&type_decimal), list_of(json_class.type), list_of(&type_string), &type_bool, &type_bool, &type_bool};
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
    arg->value = check_job(call, &fails, NULL);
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
    if (remove) check_arg(n, 0, &type_string), check_company_name(n->args[0].value, "This value in the cache");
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
  check_company_name(n->args[0].value, "This value in the cache");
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
  if (find_library("email", n->name) && n->kind == N_METHOD) return check_library(n, find_library("email", n->name), NULL, NULL); // email.sent(...) in a test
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
