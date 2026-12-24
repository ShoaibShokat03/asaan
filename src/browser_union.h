// int | string in JavaScript: a choice with the name of the type, and the value inside. Part of browser.c.

static Js union_type(const Type *t, Loc loc) {
  Buf b = {0};
  for (int i = 0; i < t->input_count; i++) buf_format(&b, "%s[%s, %s]", i ? ", " : "", quoted(t->inputs[i]->name), type_name(t->inputs[i], loc));
  return text_format("an.union(%s)", b.data);
}

// `v`, of a type that goes into `to`.
static Js into_union(Js v, const Type *from, const Type *to) {
  from = plain((Type *)from);
  to = plain((Type *)to);
  if (!is_union(from)) return text_format("an.one(%s, %s)", quoted(to->inputs[union_place(to, from)]->name), v);
  Buf other = {0}; // a child class goes in as its parent
  for (int i = 0; i < from->input_count; i++) {
    const Type *t = to->inputs[union_place(to, from->inputs[i])];
    if (t != from->inputs[i]) buf_format(&other, "%s%s: %s", other.len ? ", " : "", quoted(from->inputs[i]->name), quoted(t->name));
  }
  return other.len ? text_format("an.widen(%s, { %s })", v, other.data) : v;
}

// A name that is known to be one of the types here: the value inside it.
static Js out_of_union(Js v, const Var *var, const Type *known) {
  const Type *all = plain(var->type);
  return is_union(all) && known && plain((Type *)known) != all ? text_format("%s.values[0]", v) : v;
}

static Js arm_name(const Arm *arm) { return arm->choice == ARM_NULL ? "undefined" : quoted(arm->name); }

// How the name of the choice is read: `null` has none.
static const char *dot_name(const Node *match) { return match->a->type->kind == TY_OPTIONAL ? "?.name" : ".name"; }
