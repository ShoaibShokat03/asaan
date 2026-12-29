// int(text), Color(text, Color.red), json<Product>(text) and other short ways to make a value from another. Part of check.c.
// They become nodes that were there before: a value that can fail, inside an N_CATCH. With `op`, a wrong text stops the program.

static Type *check_json(Node *n);

// The text, when it is written in the code and has no values inside.
static const char *text_in_code(const Node *n) {
  if (n->kind != N_STRING || n->item_count > 1 || (n->item_count && n->items[0]->kind != N_TEXT)) return NULL;
  return n->item_count ? n->items[0]->name : "";
}

static bool looks_like_number(const char *s, const Type *t) {
  int digits = 0;
  while (*s == ' ') s++;
  if (*s == '-') s++;
  for (; *s >= '0' && *s <= '9'; s++) digits++;
  if (!digits) return false;
  if (t->kind != TY_INT && *s == '.') {
    for (s++, digits = 0; *s >= '0' && *s <= '9'; s++) digits++;
    if (!digits) return false;
  }
  if (t->kind == TY_FLOAT && (*s == 'e' || *s == 'E')) return true; // 1e6: the program looks closer
  while (*s == ' ') s++;
  return !*s;
}

// `inner` has its type already, and can fail. `other`: the value for a wrong text, or NULL to stop.
static Type *or_stop(Node *n, Node *inner, Type *t, Node *other) {
  inner->type = t;
  inner->fails = true;
  Node *b = other ? other : new_node(N_NULL, n->loc);
  if (!other) b->type = &type_null;
  *n = (Node){.kind = N_CATCH, .loc = n->loc, .a = inner, .b = b, .op = !other};
  if (other) {
    Safe *after = safe_names;
    check_needed(other, t);
    require(other, t);
    safe_in_both(after);
  }
  return t;
}

// One text, and maybe a second value for when it is wrong.
static bool one_or_two(Node *n, const char *usage) {
  bool right = n->arg_count == 1 || n->arg_count == 2;
  for (int i = 0; i < n->arg_count; i++) right &= !n->args[i].name;
  if (right) return true;
  check_args_only(n);
  error_at(n->loc, text_format("Use it like: %s", usage), "`%s` is not used correctly", n->name);
  return false;
}

// The first value is checked, and it is text.
static Type *from_text(Node *n, Type *t, Enum *e) {
  Node *text = n->args[0].value, *other = n->arg_count > 1 ? n->args[1].value : NULL;
  Node *trim = new_node(N_METHOD, text->loc), *inner = new_node(N_METHOD, n->loc);
  const char *written = text_in_code(text);
  trim->method = M_TRIM, trim->a = text, trim->type = &type_string, trim->name = "trim";
  inner->name = "parse";
  inner->args = mem(sizeof *inner->args);
  inner->args[0] = (Arg){.value = trim, .loc = text->loc};
  inner->arg_count = 1;
  inner->method = M_PARSE;
  if (is_number(t)) {
    if (written && !other && !looks_like_number(written, t)) error_at(text->loc, NULL, "This text is not %s", t->kind == TY_INT ? "a whole number" : "a number");
    return or_stop(n, inner, t, other);
  }
  inner->method = M_ONE_OF;
  int cap = 0;
  Buf all_names = {0};
  buf_text(&all_names, "");
  bool found = false;
  for (int i = 0; i < (e ? e->choice_count : 2); i++) {
    Node *value;
    if (e) {
      if (e->choices[i].make.input_count) continue; // a text cannot say what is in it
      value = new_node(N_FIELD, n->loc);
      value->loc2 = n->loc;
      value->a = new_node(N_NAME, n->loc);
      value->a->name = n->name;
      value->name = e->choices[i].name;
    } else {
      value = new_node(N_BOOL, n->loc);
      value->flag = !i;
      value->name = i ? "false" : "true";
    }
    const char *name = value->name;
    check_value(value, t);
    value->name2 = name;
    LIST_ADD(inner->items, inner->item_count, cap, value);
    buf_format(&all_names, "%s%s", all_names.len ? ", " : "", name);
    if (written) {
      size_t from = strspn(written, " "), len = strlen(name);
      found |= !strncmp(written + from, name, len) && !written[from + len + strspn(written + from + len, " ")];
    }
  }
  inner->name2 = all_names.data;
  if (!inner->item_count) error_at(n->loc, NULL, "No choice of `%s` can be made from text, because each one has data", n->name);
  else if (written && !other && !found) error_at(text->loc, text_format("It has: %s", all_names.data), "`%s` has nothing called `%s`", n->name, written);
  return or_stop(n, inner, t, other);
}

static Type *check_from_text(Node *n, Type *t, Enum *e) {
  if (!one_or_two(n, e ? text_format("%s(text), or for a wrong text: %s(text, %s.%s)", n->name, n->name, n->name, e->choices[0].name) : "bool(text), or for a wrong text: bool(text, false)")) return t;
  Node *text = n->args[0].value;
  Type *is = check_needed(text, &type_string);
  if (has_error(is)) return t;
  if (is->kind == TY_OPTIONAL) return may_be_null(text), t;
  if (is->kind != TY_STRING) {
    error_at(text->loc, is_number(is) && !e ? "Compare the number, like: count != 0" : NULL, "`%s` needs text, but this is `%s`", n->name, is->name);
    return t;
  }
  return from_text(n, t, e);
}

// json(value), json<Product>(text) and json<Product>(text, other)
static Type *check_short_json(Node *n) {
  if (!one_or_two(n, "json(value), or json<Product>(text)")) return &type_error;
  if (n->type_count > 1 || (!n->type_count && n->arg_count > 1)) {
    check_args_only(n);
    return error_at(n->loc, "Use it like: json(value), or json<Product>(text)", "`json` is not used correctly"), &type_error;
  }
  Node *inner = new_node(N_METHOD, n->loc), *other = n->arg_count > 1 ? n->args[1].value : NULL;
  inner->a = new_node(N_NAME, n->loc);
  inner->a->name = "json";
  inner->loc2 = n->loc;
  inner->name = n->type_count ? "parse" : "text";
  inner->args = n->args;
  inner->arg_count = 1;
  if (!n->type_count) {
    *n = *inner;
    return check_json(n);
  }
  inner->declared = n->types[0];
  Handler outer = handler;
  bool seen = fail_seen;
  handler = BY_CATCH;
  Type *t = check_json(inner);
  handler = outer;
  fail_seen = seen;
  return has_error(t) ? t : or_stop(n, inner, t, other);
}

// The short names. A function or a value of the program with the same name goes first. NULL: it is none of them.
static Type *check_short_word(Node *n) {
  if (find_var(n->name)) return NULL;
  Enum *e = find_enum(n->name);
  if (e && !n->types) return check_from_text(n, e->type, e);
  if (!strcmp(n->name, "json")) return check_short_json(n);
  if (n->types) return NULL;
  if (!strcmp(n->name, "bool")) return check_from_text(n, &type_bool, NULL);
  if (!strcmp(n->name, "string")) {
    if (n->arg_count != 1 || n->args[0].name) return check_args_only(n), error_at(n->loc, "Use it like: string(value)", "`string` is not used correctly"), &type_string;
    Node *text = new_node(N_STRING, n->loc);
    int cap = 0;
    LIST_ADD(text->items, text->item_count, cap, n->args[0].value);
    *n = *text;
    return check_value(n, NULL);
  }
  static const char *const of_math[] = {"round", "abs", "min", "max"};
  for (size_t i = 0; i < sizeof of_math / sizeof *of_math; i++) {
    if (strcmp(of_math[i], n->name)) continue;
    n->kind = N_METHOD;
    n->loc2 = n->loc;
    n->a = new_node(N_NAME, n->loc);
    n->a->name = "math";
    return check_member(n, NULL);
  }
  return NULL;
}
