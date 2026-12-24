// int | string: values that go in, and values that are read out. Part of generate.c.

// Makes a value of `to` that takes over `c`, a value of its type number `place`.
static void fill_union(const char *name, Type *to, int place, const char *c) {
  const char *type = choice_type(to->choices, place);
  EMIT("%s = an_new(%s, sizeof(%s));\n((an_enum *)%s)->choice = %d;\n((%s *)%s)->f_value = %s;\n", name, type_ref(to), type, name, place, type, name, c);
}

// `v`, of a type that goes into `to`, as a value of `to`.
static Value into_union(Value v, Type *from, Type *to) {
  const char *name = new_name();
  Type *one = from->kind == TY_OPTIONAL ? from->item : from, *all = to->kind == TY_OPTIONAL ? to->item : to;
  if (!is_union(one)) {
    const char *c = take(v, from);
    EMIT("an_head *%s = NULL;\n", name);
    if (one != from) EMIT("if (%s) {\n", has_value(c, from));
    fill_union(name, all, union_place(all, one), one != from ? inside(c, from) : c);
    if (one != from) EMIT("}\n");
    return hold(name, to);
  }
  type_ref(one);
  EMIT("an_head *%s = NULL;\n", name);
  if (one != from) EMIT("if (%s) ", v.c);
  EMIT("switch (((an_enum *)%s)->choice) {\n", v.c);
  for (int i = 0; i < one->input_count; i++) {
    const Type *t = one->inputs[i];
    const char *c = text_format("((%s *)%s)->f_value", choice_type(one->choices, i), v.c);
    EMIT("case %d: ", i);
    fill_union(name, all, union_place(all, t), is_counted(t) ? share(c, t) : c);
    EMIT("break;\n");
  }
  EMIT("}\n");
  done_with(v, from);
  return hold(name, to);
}

// A name that is known to be one of the types here: the value inside it. Otherwise `c` itself.
static const char *out_of_union(const char *c, const Type *from, const Type *known) {
  const Type *all = plain(from);
  if (!is_union(all) || plain(known) == all) return c;
  type_ref((Type *)all);
  return text_format("((%s *)%s)->f_value", choice_type(all->choices, union_place(all, known)), c);
}

static Value is_member(Node *n) {
  Value v = value(n->a);
  const char *name = new_name();
  EMIT("bool %s = %s%s((an_enum *)%s)->choice == %d;\n", name, n->a->type->kind == TY_OPTIONAL ? v.c : "", n->a->type->kind == TY_OPTIONAL ? " != NULL && " : "", v.c, n->op);
  done_with(v, n->a->type);
  return (Value){name, PLAIN};
}
