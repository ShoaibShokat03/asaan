// The C code of N_MORE. Part of generate.c. The functions are in runtime/jsonvalue.h, args.h, cache.h and email.h.

#include "generate_image.h"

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
