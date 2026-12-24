// int | string: one of several types. Part of types.c.
// It is an enum that the compiler makes: each choice is a type, and holds one `value` of it. So the generator, the
// runtime and the browser can use what enums already have.

static bool same_shape(const Type *from, const Type *to);

bool is_union(const Type *t) { return t && t->kind == TY_ENUM && t->choices && t->choices->is_union; }

int union_place(const Type *all, const Type *t) {
  for (int i = 0; i < all->input_count; i++) if (all->inputs[i] == t) return i;
  for (int i = 0; i < all->input_count; i++) if (t->kind != TY_NULL && same_shape(t, all->inputs[i])) return i;
  return -1;
}

bool goes_into(const Type *from, const Type *to) {
  const Type *all = to->kind == TY_OPTIONAL ? to->item : to;
  if (!is_union(all) || (from->kind == TY_OPTIONAL && to->kind != TY_OPTIONAL)) return false;
  if (from->kind == TY_OPTIONAL) from = from->item;
  if (!is_union(from)) return union_place(all, from) >= 0;
  for (int i = 0; i < from->input_count; i++) if (union_place(all, from->inputs[i]) < 0) return false;
  return true;
}

Type *union_of(Type **members, int count) {
  Type **all = NULL;
  int n = 0, cap = 0;
  bool has_null = false;
  for (int i = 0; i < count; i++) {
    Type *t = members[i];
    if (t->kind == TY_OPTIONAL) has_null = true, t = t->item;
    if (t->kind == TY_NULL) { has_null = true; continue; }
    if (t->kind == TY_ERROR) return t;
    for (int k = 0; k < (is_union(t) ? t->input_count : 1); k++) {
      Type *one = is_union(t) ? t->inputs[k] : t;
      bool known = false;
      for (int j = 0; j < n && !known; j++) known = all[j] == one;
      if (!known) LIST_ADD(all, n, cap, one);
    }
  }
  if (!n) return &type_null;
  Type *made = n == 1 ? all[0] : NULL;
  for (int i = 0; !made && i < type_count; i++) { // `string | int` is the same type as `int | string`
    Type *t = types[i];
    if (!is_union(t) || t->input_count != n) continue;
    int same = 0;
    for (int k = 0; k < n; k++) for (int j = 0; j < n; j++) same += t->inputs[k] == all[j];
    if (same == n) made = t;
  }
  if (!made) {
    Buf name = {0};
    Enum *e = mem(sizeof *e);
    e->choices = mem(sizeof *e->choices * (size_t)n);
    for (int i = 0; i < n; i++) {
      Input *value = mem(sizeof *value);
      buf_format(&name, all[i]->kind == TY_FN ? "%s(%s)" : "%s%s", i ? " | " : "", all[i]->name);
      *value = (Input){.name = "value", .type = all[i]};
      e->choices[i] = (Choice){.name = all[i]->name, .make = {.name = all[i]->name, .inputs = value, .input_count = 1}};
    }
    e->name = name.data;
    e->choice_count = n;
    e->is_union = true;
    made = e->type = add_type((Type){.kind = TY_ENUM, .name = name.data, .inputs = all, .input_count = n, .choices = e}, hash_text(name.data) % TABLE_SIZE);
  }
  return has_null ? optional_of(made) : made;
}
