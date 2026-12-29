// Functions that are called on the name of a class or on a choice of an enum, `with`, and conditions in `match`. Part of check.c.

// Is this function made as Box.square or Size.label? Then `name` is the part after the dot.
static bool is_member_called(const Fn *fn, const char *name) { return !strcmp(strrchr(fn->name, '.') + 1, name); }

static Fn *find_static(const Class *c, const char *name) {
  for (; c; c = c->parent)
    for (int i = 0; i < c->static_count; i++) if (is_member_called(c->statics[i], name)) return c->statics[i];
  return NULL;
}

static Fn *find_enum_fn(const Enum *e, const char *name) {
  for (int i = 0; i < e->fn_count; i++) if (is_member_called(e->fns[i], name)) return e->fns[i];
  return NULL;
}

// Turns a.name(args) into a call of a normal function. `self` becomes its first input, when it has a `this`.
static Type *call_member(Node *n, Fn *fn, Node *self) {
  if (n->kind == N_FIELD) {
    error_at(n->loc, text_format("To call it, write: %s(...). To give it to other code, write: () => %s(...)", source_of(n), source_of(n)), "`%s` is a function, not a value", n->name);
    return &type_error;
  }
  if (n->b) error_at(n->b->loc, "Remove the { }.", "`%s` cannot have { } after it", n->name);
  const char *text = source_of(&(Node){.loc = {n->loc.pos, n->loc2.pos + n->loc2.len - n->loc.pos}});
  if (self) {
    Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
    args[0] = (Arg){.loc = self->loc, .value = self, .checked = true};
    for (int i = 0; i < n->arg_count; i++) args[i + 1] = n->args[i];
    n->args = args;
    n->arg_count++;
  }
  n->kind = N_CALL;
  n->a = NULL;
  n->fn = fn;
  n->name = fn->name;
  if (fn->is_async) takes_time(n, text);
  check_inputs(n, fn);
  if (fn->fails) can_fail(n, text_format("`%s`", fn->name));
  return fn->result;
}

// Size.all
static Type *check_all_choices(Node *n, Enum *e) {
  Node *list = new_node(N_LIST, n->loc);
  int cap = 0;
  for (int i = 0; i < e->choice_count; i++) {
    if (e->choices[i].make.input_count) {
      error_at(n->loc2, "Make your own list, and give each choice its values.", "`%s.all` cannot be made, because the choice `%s` holds data", e->name, e->choices[i].name);
      return list_of(e->type);
    }
    Node *choice = new_node(N_CHOICE, n->loc);
    choice->name = e->choices[i].name;
    choice->op = i;
    choice->fn = &e->choices[i].make;
    choice->type = e->type;
    LIST_ADD(list->items, list->item_count, cap, choice);
  }
  *n = *list;
  return list_of(e->type);
}

// user with { age: 31 }
static Type *check_with(Node *n) {
  Type *t = check_needed(n->a, NULL);
  Class *c = t->kind == TY_CLASS ? t->class : NULL;
  if (t->kind == TY_TIME) { // start with { day: 1, hour: 9 }
    int count, before = error_count;
    LibInput *inputs = library_inputs(library_with(), &count);
    for (int i = 0; i < n->arg_count; i++) {
      int k = 0;
      while (k < count && strcmp(inputs[k].name, n->args[i].name)) k++;
      if (k == count) error_at(n->args[i].loc, "It can change: year, month, day, hour, minute and second. A `zone` can be there too.", "A `time` has no `%s` to change", n->args[i].name);
      for (int j = 0; j < i; j++) if (!strcmp(n->args[j].name, n->args[i].name)) error_at(n->args[i].loc, NULL, "`%s` is given twice", n->args[i].name);
    }
    if (error_count > before) return check_args_only(n), &type_error;
    n->kind = N_METHOD, n->name = "with";
    return check_library(n, library_with(), t, NULL);
  }
  if (t->kind == TY_OPTIONAL) may_be_null(n->a);
  else if (!c && !has_error(t)) error_at(n->loc2, t->kind == TY_LIST || t->kind == TY_MAP ? "Copy it with `var`, and change the copy." : NULL, "`with` is only for an object of a class or a time, but this is `%s`", t->name);
  else if (c && (c->is_interface || c->is_error || c->is_handle || c == &error_class || c == &reply_class || c == &run_class || c == &visit_class || c == &place_class || c == &database_class || c == &status_class || c == &change_class || c == &upload_class)) {
    error_at(n->loc2, c->is_interface ? "Use it where the class is known." : NULL, "`with` cannot be used with %s, but this is `%s`", c->is_interface ? "an interface" : c->is_handle ? "a handle" : "an error or a ready object", c->name);
    c = NULL;
  }
  if (!c) {
    check_args_only(n);
    return &type_error;
  }
  for (int i = 0; i < n->arg_count; i++) if (n->args[i].name) not_with_company(&n->args[i], c); // user with { companyId: 5 }
  n->class = c;
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    Field *f = find_field(c, arg->name);
    if (!f) {
      error_at(arg->loc, find_method(c, arg->name) ? "Only fields can be given." : did_you_mean_member(arg->name, t), "`%s` has no field called `%s`", c->name, arg->name);
      check_value(arg->value, NULL);
      continue;
    }
    if (f->is_private && f->class != current_class) error_at(arg->loc, NULL, "`%s` is private, so it can only be used inside `%s`", f->name, f->class->name);
    for (int k = 0; k < i; k++) if (!strcmp(n->args[k].name, arg->name)) error_at(arg->loc, NULL, "The field `%s` is given twice", f->name);
    for (int k = 0; k < c->field_count; k++) if (c->fields[k] == f) arg->input = k;
    check_needed(arg->value, f->type);
    require(arg->value, f->type);
  }
  return t;
}

// The condition in: card(name) if name != "" => ...
static void check_guard(Node *guard) {
  check_needed(guard, &type_bool);
  require(guard, &type_bool);
  learn(guard, true);
}

// The object of: let { name } = user
static Type *check_taken(Node *n, Type *t) {
  if (t->kind == TY_CLASS || has_error(t)) return t;
  if (t->kind == TY_OPTIONAL) may_be_null(n->a);
  else error_at(n->loc, t->kind == TY_LIST ? "Take each item by its place, like: let first = items.get(0)" : t->kind == TY_MAP ? "Take each value by its key, like: let age = ages[\"Ali\"]" : t->kind == TY_ENUM ? "Use `match` to take the values out of a choice." : NULL,
                "`let { }` takes fields out of an object of a class, but this is `%s`", t->name);
  return &type_error;
}

static void check_members(void) {
  for (int i = 0; i < program->enum_count; i++) {
    const Enum *e = program->enums[i];
    for (int k = 0; k < e->fn_count; k++) {
      const char *name = strrchr(e->fns[k]->name, '.') + 1;
      bool taken = !strcmp(name, "all");
      here = file_of(e->loc.pos);
      for (int j = 0; j < e->choice_count; j++) taken |= !strcmp(e->choices[j].name, name);
      for (int j = 0; j < k; j++) taken |= is_member_called(e->fns[j], name);
      if (taken) error_at(e->fns[k]->loc, "Choose another name.", "`%s` already exists in `%s`", name, e->name);
    }
  }
  for (int i = 0; i < program->class_count; i++) {
    const Class *c = program->classes[i];
    for (int k = 0; k < c->static_count; k++) {
      const char *name = strrchr(c->statics[k]->name, '.') + 1;
      bool taken = find_field(c, name) || find_method(c, name) || (c->parent && find_static(c->parent, name));
      here = file_of(c->loc.pos);
      for (int j = 0; j < k; j++) taken |= is_member_called(c->statics[j], name);
      if (taken) error_at(c->statics[k]->loc, "Choose another name.", "`%s` already exists in `%s`", name, c->name);
    }
  }
}
