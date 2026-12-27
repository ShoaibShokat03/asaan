// The C code of N_MORE. Part of generate.c. The functions are in runtime/jsonvalue.h, args.h, cache.h and email.h.

#include "generate_image.h"

typedef struct { const Fn *fn; const char *items, *results; } ParallelCall; // each function that `parallel` runs
static ParallelCall *parallel_calls;
static int parallel_count, parallel_cap;

static void parallel_functions(void) {
  for (int i = 0; i < parallel_count; i++) {
    const Fn *fn = parallel_calls[i].fn;
    bool gives = strcmp(parallel_calls[i].results, "NULL");
    EMIT("\nstatic void parallel%d(const void *item, void *result) {\n(void)result;\n", i);
    if (gives) EMIT("*(%s *)result = ", c_type(fn->result));
    EMIT("%s(*(%s const *)item);\n}\n", fn_name(fn), c_type(fn->inputs[0].type));
  }
  EMIT("static const an_parallel_fn parallel_fns[] = {");
  for (int i = 0; i < parallel_count; i++) EMIT("{parallel%d, %s, %s}, ", i, parallel_calls[i].items, parallel_calls[i].results);
  EMIT("};\nstatic const an_parallel_fn *parallel_list(void) { return parallel_fns; }\n");
}

static Value call_more(Node *n) {
  if (n->op >= MORE_IMAGE_READ && n->op < MORE_PDF_NEW) return call_image(n);
  static const char *const parts[] = {[MORE_JSON_TEXT] = "as_text", [MORE_JSON_INT] = "as_int", [MORE_JSON_FLOAT] = "as_float", [MORE_JSON_BOOL] = "as_bool", [MORE_JSON_DECIMAL] = "as_decimal",
                                      [MORE_JSON_LIST] = "items", [MORE_JSON_KEYS] = "names", [MORE_JSON_EXISTS] = "here", [MORE_JSON_IS_NULL] = "is_null"};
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
      Value v[6] = {0};
      for (int i = 0; i < n->arg_count; i++) if (n->args[i].value) v[i] = value(n->args[i].value);
      const char *status = new_name(), *text = new_name(), *html = new_name(), *path = new_name(), *type = text_format("c%d", visit_class.id), *json = NULL;
      EMIT("int64_t %s = 0;\nan_str *%s = NULL, *%s = NULL, *%s = NULL;\n", status, text, html, path);
      if (n->args[3].value) json = new_name(), EMIT("an_str *%s = an_value_to_json(%s, (%s[]){%s}, %d);\n", json, type_ref(n->args[3].value->type), c_type(n->args[3].value->type), v[3].c, line);
      EMIT("an_web_visit(&(an_visit_how){%s, %s, %s, %s, %s, (an_head *)%s}, &%s, &%s, &%s, &%s, %d);\n", v[0].c, v[1].c ? v[1].c : "NULL", v[2].c ? v[2].c : "NULL", json ? json : "NULL", v[4].c ? v[4].c : "NULL", v[5].c ? v[5].c : "NULL", status, text, html, path, line);
      if (json) EMIT("an_release(%s);\n", json);
      for (int i = n->arg_count - 1; i >= 0; i--) if (n->args[i].value) done_with(v[i], n->args[i].value->type);
      check_failure();
      EMIT("an_head *%s = an_new(%s, sizeof(%s));\n", name, type_ref(visit_class.type), type);
      EMIT("((%s *)%s)->f_status = %s;\n((%s *)%s)->f_text = %s;\n((%s *)%s)->f_html = %s;\n((%s *)%s)->f_path = %s;\n", type, name, status, type, name, text, type, name, html, type, name, path);
      return hold(name, n->type);
    }
    case MORE_PARALLEL: {
      Value items = value(n->args[0].value), cores = n->arg_count == 3 ? value(n->args[2].value) : (Value){"0", PLAIN};
      bool gives = n->type->kind != TY_NOTHING;
      int number = 0;
      while (number < parallel_count && parallel_calls[number].fn != n->fn) number++;
      if (number == parallel_count) LIST_ADD(parallel_calls, parallel_count, parallel_cap, ((ParallelCall){n->fn, type_ref(n->args[0].value->type), gives ? type_ref(n->type) : "NULL"}));
      EMIT("an_list *%s = an_parallel(parallel_list(), %d, %s, %s, %d);\n", name, number, items.c, cores.c, line);
      done_with(items, n->args[0].value->type);
      check_failure();
      return gives ? hold(name, n->type) : (Value){"", PLAIN};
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
