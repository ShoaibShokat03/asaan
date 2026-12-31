// The C code of N_MORE. Part of generate.c. The functions are in runtime/jsonvalue.h, args.h, cache.h and email.h.

#include "generate_image.h"

typedef struct { Type *how, *items; } CoreWork; // each kind of function that other cores run. items: NULL for `background`
static CoreWork *parallel_calls;
static int parallel_count, parallel_cap;

static void parallel_functions(void) {
  for (int i = 0; i < parallel_count; i++) {
    const Type *how = parallel_calls[i].how;
    EMIT("\nstatic void parallel%d(an_head *how, const void *item, void *result) {\n(void)item, (void)result;\n", i);
    if (how->result->kind != TY_NOTHING) EMIT("*(%s *)result = ", c_type(how->result));
    EMIT("(%s((an_fn *)how)->code)(how", function_cast(how));
    if (how->input_count) EMIT(", *(%s const *)item", parallel_calls[i].items && parallel_calls[i].items->small ? item_type(parallel_calls[i].items) : c_type(how->inputs[0]));
    EMIT(");\n}\n");
  }
  EMIT("static const an_parallel_fn parallel_fns[] = {");
  for (int i = 0; i < parallel_count; i++) {
    Type *how = parallel_calls[i].how, *items = parallel_calls[i].items;
    EMIT("{parallel%d, %s, %s, %s}, ", i, type_ref(how), items ? type_ref(items) : "NULL", how->result->kind == TY_NOTHING ? "NULL" : type_ref(list_of(how->result)));
  }
  EMIT("%s};\nstatic const an_parallel_fn *parallel_list(void) { return parallel_fns; }\n", parallel_count ? "" : "{0}");
}

static int core_work(Type *how, Type *items) {
  for (int i = 0; i < parallel_count; i++) if (parallel_calls[i].how == how && parallel_calls[i].items == items) return i;
  LIST_ADD(parallel_calls, parallel_count, parallel_cap, ((CoreWork){how, items}));
  return parallel_count - 1;
}

// A variable that the runtime fills in.
static const char *empty_value(const Type *t) {
  const char *name = new_name();
  EMIT("%s %s;\nmemset(&%s, 0, sizeof %s);\n", c_type(t), name, name, name);
  return name;
}

static Value call_more(Node *n) {
  if (n->op >= MORE_IMAGE_READ && n->op < MORE_PDF_NEW) return call_image(n);
  static const char *const parts[] = {[MORE_JSON_TEXT] = "as_text", [MORE_JSON_INT] = "as_int", [MORE_JSON_FLOAT] = "as_float", [MORE_JSON_BOOL] = "as_bool", [MORE_JSON_DECIMAL] = "as_decimal",
                                      [MORE_JSON_LIST] = "items", [MORE_JSON_KEYS] = "names", [MORE_JSON_EXISTS] = "here", [MORE_JSON_IS_NULL] = "is_null", [MORE_JSON_IS_LIST] = "is_list"};
  if (n->op >= MORE_EXCEL_READ) return call_excel(n);
  if (n->op >= MORE_PDF_NEW) return call_pdf(n);
  const char *name = new_name();
  int line = place_of(n->loc.pos);
  switch ((MoreCall)n->op) {
    case MORE_JSON_READ: {
      Value text = value(n->args[0].value);
      EMIT("an_head *%s = an_json_value(%s, %s, %d);\n", name, type_ref(n->type), text.c, line);
      done_with(text, &type_string);
      check_failure();
      return hold(name, n->type);
    }
    case MORE_JSON_AT: {
      Value data = value(n->a), key = value(n->b);
      bool by_name = n->b->type->kind == TY_STRING;
      EMIT("an_head *%s = an_json_%s(%s, %s);\n", name, by_name ? "named" : "item", data.c, key.c);
      done_with(key, n->b->type);
      done_with(data, n->a->type);
      return hold(name, n->type);
    }
    case MORE_RANDOM:
      uses_tries = uses_json = true;
      EMIT("%s %s = {0};\nan_try_value(%s, \"%s\", &%s, %d);\n", c_type(n->type), name, type_ref(n->type), n->name, name, place_of(n->loc.pos));
      return hold(name, n->type);
    case MORE_ARGS:
      EMIT("an_list *%s = an_args(%s);\n", name, type_ref(n->type));
      return hold(name, n->type);
    case MORE_RUN: {
      Value v[4] = {0};
      for (int i = 0; i < n->arg_count; i++) if (n->args[i].value) v[i] = value(n->args[i].value);
      const char *code = new_name(), *text = new_name(), *errors = new_name(), *type = text_format("c%d", run_class.id);
      EMIT("int64_t %s = 0;\nan_str *%s = NULL, *%s = NULL;\n", code, text, errors);
      EMIT("an_program_run(&(an_run){%s, %s, %s, %s}, &%s, &%s, &%s, %d);\n", v[0].c, v[1].c ? v[1].c : "NULL", v[2].c ? v[2].c : "NULL", v[3].c ? v[3].c : "30000", code, text, errors, line);
      for (int i = n->arg_count - 1; i >= 0; i--) if (n->args[i].value) done_with(v[i], n->args[i].value->type);
      check_failure();
      EMIT("an_head *%s = an_new(%s, sizeof(%s));\n", name, type_ref(run_class.type), type);
      EMIT("((%s *)%s)->f_code = %s;\n((%s *)%s)->f_text = %s;\n((%s *)%s)->f_errors = %s;\n", type, name, code, type, name, text, type, name, errors);
      return hold(name, n->type);
    }
    case MORE_VISIT: {
      Value v[7] = {0};
      for (int i = 0; i < n->arg_count; i++) if (n->args[i].value) v[i] = value(n->args[i].value);
      const char *status = new_name(), *text = new_name(), *html = new_name(), *path = new_name(), *type = text_format("c%d", visit_class.id), *json = NULL;
      EMIT("int64_t %s = 0;\nan_str *%s = NULL, *%s = NULL, *%s = NULL;\n", status, text, html, path);
      if (n->args[3].value) json = new_name(), EMIT("an_str *%s = an_value_to_json(%s, (%s[]){%s}, %d);\n", json, type_ref(n->args[3].value->type), c_type(n->args[3].value->type), v[3].c, line);
      EMIT("an_web_visit(&(an_visit_how){%s, %s, %s, %s, %s, (an_head *)%s, %s}, &%s, &%s, &%s, &%s, %d);\n", v[0].c, v[1].c ? v[1].c : "NULL", v[2].c ? v[2].c : "NULL", json ? json : "NULL", v[4].c ? v[4].c : "NULL", v[5].c ? v[5].c : "NULL", v[6].c ? v[6].c : "NULL", status, text, html, path, line);
      if (json) EMIT("an_release(%s);\n", json);
      for (int i = n->arg_count - 1; i >= 0; i--) if (n->args[i].value) done_with(v[i], n->args[i].value->type);
      check_failure();
      EMIT("an_head *%s = an_new(%s, sizeof(%s));\n", name, type_ref(visit_class.type), type);
      EMIT("((%s *)%s)->f_status = %s;\n((%s *)%s)->f_text = %s;\n((%s *)%s)->f_html = %s;\n((%s *)%s)->f_path = %s;\n", type, name, status, type, name, text, type, name, html, type, name, path);
      return hold(name, n->type);
    }
    case MORE_PARALLEL: {
      Value items = value(n->args[0].value), how = value(n->args[1].value), cores = n->arg_count == 3 ? value(n->args[2].value) : (Value){"0", PLAIN};
      bool gives = n->type->kind != TY_NOTHING;
      EMIT("an_list *%s = an_parallel(parallel_list(), %d, %s, %s, %s, %d);\n(void)%s;\n", name, core_work(n->args[1].value->type, n->args[0].value->type), items.c, how.c, cores.c, line, name);
      done_with(how, n->args[1].value->type);
      done_with(items, n->args[0].value->type);
      check_failure();
      return gives ? hold(name, n->type) : (Value){"", PLAIN};
    }
    case MORE_BACKGROUND: {
      Value how = value(n->args[0].value);
      EMIT("an_head *%s = an_background_start(parallel_list(), %d, %s, %s, %d);\n", name, core_work(n->args[0].value->type, NULL), type_ref(n->type), how.c, line);
      done_with(how, n->args[0].value->type);
      return hold(name, n->type);
    }
    case MORE_JOB_WAIT: {
      Value job = value(n->args[0].value);
      bool gives = n->type->kind != TY_NOTHING;
      if (gives) name = empty_value(n->type);
      EMIT("an_background_wait(%s, %s%s, %d);\n", job.c, gives ? "&" : "", gives ? name : "NULL", line);
      done_with(job, n->args[0].value->type);
      check_failure();
      return !gives ? (Value){"", PLAIN} : is_counted(n->type) ? hold(name, n->type) : (Value){name, PLAIN};
    }
    case MORE_JOB_READY: case MORE_JOB_STOP: {
      Value job = value(n->a);
      if (n->op == MORE_JOB_READY) EMIT("bool %s = an_background_ready(%s, %d);\n", name, job.c, line);
      else EMIT("an_background_stop(%s, %d);\n", job.c, line);
      done_with(job, n->a->type);
      return (Value){n->op == MORE_JOB_READY ? name : "", PLAIN};
    }
    case MORE_SHARED: {
      Type *t = n->type->class->given[0];
      Value first = value(n->args[0].value);
      EMIT("an_head *%s = an_shared_new(%s, %s, (%s[]){%s}, %d);\n", name, type_ref(n->type), type_ref(t), c_type(t), first.c, line);
      done_with(first, n->args[0].value->type);
      return hold(name, n->type);
    }
    case MORE_SHARED_VALUE: {
      Value shared = value(n->a);
      name = empty_value(n->type);
      EMIT("an_shared_get(%s, %s, &%s, %d);\n", shared.c, type_ref(n->type), name, line);
      done_with(shared, n->a->type);
      return is_counted(n->type) ? hold(name, n->type) : (Value){name, PLAIN};
    }
    case MORE_SHARED_CHANGE: {
      Type *t = n->a->type->class->given[0];
      Value shared = value(n->a), how = value(n->args[0].value);
      const char *before = empty_value(t);
      EMIT("an_shared_take(%s, %s, &%s, %d);\n", shared.c, type_ref(t), before, line);
      Value old = is_counted(t) ? hold(before, t) : (Value){before, PLAIN};
      EMIT("%s %s = (%s((an_fn *)%s)->code)(%s, %s);\n", c_type(t), name, function_cast(n->args[0].value->type), how.c, how.c, old.c);
      Value now = is_counted(t) ? hold(name, t) : (Value){name, PLAIN};
      EMIT("an_shared_give(%s, &%s, %d);\n", type_ref(t), name, line);
      done_with(now, t);
      done_with(old, t);
      done_with(how, n->args[0].value->type);
      done_with(shared, n->a->type);
      return (Value){"", PLAIN};
    }
    case MORE_CACHE_GET: {
      Value key = value(n->args[0].value), minutes = value(n->args[1].value), load = value(n->args[2].value);
      const char *place = new_name();
      EMIT("%s %s;\nmemset(&%s, 0, sizeof %s);\nvoid *%s = NULL;\n", c_type(n->type), name, name, name, place);
      EMIT("if (!an_cache_find(%s, %s, %s, &%s, &%s, %d)) {\n", type_ref(n->type), key.c, minutes.c, name, place, line);
      EMIT("%s = (%s((an_fn *)%s)->code)(%s);\nan_cache_loaded(%s, %s, &%s, %d);\n}\n", name, function_cast(n->args[2].value->type), load.c, load.c, place, type_ref(n->type), name, line);
      done_with(load, n->args[2].value->type);
      done_with(key, &type_string);
      check_failure();
      return is_counted(n->type) ? hold(name, n->type) : (Value){name, PLAIN};
    }
    case MORE_CACHE_REMOVE: {
      Value key = value(n->args[0].value);
      EMIT("an_cache_remove(%s);\n", key.c);
      done_with(key, &type_string);
      return (Value){"", PLAIN};
    }
    case MORE_IN_LANGUAGE: {
      Type *t = n->args[0].value->type;
      Value who = value(n->args[0].value);
      const char *outer = language_now;
      language_now = new_name();
      if (t->kind == TY_INT) EMIT("int %s = %s(%s);\n", language_now, keeps_languages() ? "an_user_language" : "0 * (int)", who.c); // 0: there is no `translate`
      else EMIT("int %s = an_language_of_code(%s, %d);\n", language_now, who.c, line);
      Value text = value(n->args[1].value);
      language_now = outer;
      const char *made = new_name();
      EMIT("an_str *%s = an_keep(%s);\n", made, text.c);
      done_with(text, &type_string);
      done_with(who, t);
      return hold(made, &type_string);
    }
    case MORE_CACHE_CLEAR:
      EMIT("an_cache_clear();\n");
      return (Value){"", PLAIN};
    case MORE_EMAIL: {
      Value *inputs = mem(sizeof *inputs * (size_t)n->arg_count);
      for (int i = 0; i < n->arg_count; i++) if (n->args[i].value) inputs[i] = value(n->args[i].value);
      EMIT("an_email_send(&(an_email){");
      for (int i = 0; i < n->arg_count; i++) EMIT("%s%s", i ? ", " : "", n->args[i].value ? inputs[i].c : "NULL");
      EMIT("}, %d);\n", line);
      for (int i = n->arg_count - 1; i >= 0; i--) if (n->args[i].value) done_with(inputs[i], n->args[i].value->type);
      check_failure();
      return (Value){"", PLAIN};
    }
    default: {
      Value data = value(n->a);
      bool many = n->op == MORE_JSON_LIST || n->op == MORE_JSON_KEYS;
      EMIT("%s %s = an_json_%s(%s%s%s);\n", c_type(n->type), name, parts[n->op], data.c, many ? ", " : "", many ? type_ref(n->type) : "");
      done_with(data, n->a->type);
      return is_counted(n->type) ? hold(name, n->type) : (Value){name, PLAIN};
    }
  }
}
