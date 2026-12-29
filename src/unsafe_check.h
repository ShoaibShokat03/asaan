// The rules that keep C code and its pointers in one place. Part of check.c.

// The handle inside this type that other files could get, or NULL.
static const Type *handle_in(Type *t) {
  const Type *found = NULL;
  if (!t || t->visiting) return NULL;
  if (t->kind == TY_CLASS && t->class->is_handle) return t;
  t->visiting = true;
  if (t->item) found = handle_in(t->item);
  if (!found && t->key) found = handle_in(t->key);
  for (int i = 0; !found && i < t->input_count; i++) found = handle_in(t->inputs[i]);
  if (!found && t->result) found = handle_in(t->result);
  for (int i = 0; t->kind == TY_CLASS && !found && i < t->class->field_count; i++)
    if (!t->class->fields[i]->is_private) found = handle_in(t->class->fields[i]->type);
  for (int i = 0; t->kind == TY_ENUM && !found && i < t->choices->choice_count; i++)
    for (int k = 0; !found && k < t->choices->choices[i].make.input_count; k++) found = handle_in(t->choices->choices[i].make.inputs[k].type);
  t->visiting = false;
  return found;
}

static void keep_handles(const Fn *fn, const char *what) {
  const Type *found = handle_in(fn->result);
  for (int i = 0; !found && i < fn->input_count; i++) found = handle_in(fn->inputs[i].type);
  if (found) error_at(fn->loc, "Keep the handle in a `private` field of a class, and give that class to other files.", "%s `%s` is for other files, so it cannot use the handle `%s`", what, fn->name, found->name);
}

static void check_handles(void) {
  const Program *p = program;
  if (!p->library_count) return;
  for (int i = 0; i < p->fn_count; i++) if (p->fns[i]->is_exported && !p->fns[i]->library) keep_handles(p->fns[i], "The function");
  for (int i = 0; i < p->generic_fn_count; i++) if (p->generic_fns[i]->is_exported) keep_handles(p->generic_fns[i], "The function");
  for (int i = 0; i < p->own_fn_count; i++) if (p->own_fns[i]->is_exported) keep_handles(p->own_fns[i], "The function");
  for (int i = 0; i < p->view_count; i++) if (p->views[i]->is_exported) keep_handles(p->views[i], "The view");
  for (int i = 0; i < p->class_count + p->generic_class_count; i++) {
    const Class *c = i < p->class_count ? p->classes[i] : p->generic_classes[i - p->class_count];
    if (!c->is_exported) continue;
    for (int k = 0; k < c->field_count; k++) {
      const Field *f = c->fields[k];
      const Type *found = f->is_private ? NULL : handle_in(f->type);
      if (found) error_at(f->loc, text_format("Write `private` before it: private %s: %s", f->name, f->type->name), "The class `%s` is for other files, so its field `%s` cannot show the handle `%s`", c->name, f->name, found->name);
    }
    for (int k = 0; k < c->method_count; k++) if (!c->methods[k]->is_private) keep_handles(c->methods[k], "The function");
    for (int k = 0; k < c->static_count; k++) if (!c->statics[k]->is_private) keep_handles(c->statics[k], "The function");
  }
  for (int i = 0; i < p->enum_count; i++) {
    const Type *found = p->enums[i]->is_exported ? handle_in(p->enums[i]->type) : NULL;
    if (found) error_at(p->enums[i]->loc, "Keep the handle in a `private` field of a class.", "The enum `%s` is for other files, so it cannot use the handle `%s`", p->enums[i]->name, found->name);
  }
}

// var data: bytes. C changes the value itself, so the call needs a `var` that C can get the place of.
static void check_c_places(Node *n, const Fn *fn) {
  for (int i = 0; i < fn->shape_count; i++) {
    const CShape *s = &fn->shapes[i];
    if (s->way != C_VAR || s->kind == C_STRUCT) continue; // a struct is an object, and those are never copied
    for (int k = 0; k < n->arg_count; k++) {
      if (n->args[k].input != s->place) continue;
      Node *v = n->args[k].value;
      if (!v->type || has_error(v->type)) break;
      const Type *is = v->kind == N_NAME && v->var ? v->var->type : NULL;
      if (v->kind == N_FIELD && v->a->type && v->a->type->kind == TY_CLASS) {
        const Field *f = find_field(v->a->type->class, v->name);
        if (f) is = f->type;
      }
      if (v->kind == N_INDEX && v->a->type->kind == TY_LIST) is = v->a->type->item;
      if (is != s->type) error_at(v->loc, text_format("Keep it in a `var` first: var %s: %s = ...", s->name, s->type->name), "C changes `%s`, so this must be a `var` with the type `%s`", s->name, s->type->name);
      else require_change(v);
    }
  }
}

// Is `unsafe` there exactly when a C function is called?
static bool check_unsafe(Node *n) {
  const Fn *fn = find_fn(n->name);
  bool is_c = fn && fn->library;
  if (is_c == n->is_unsafe) return true;
  if (is_c) error_at(n->loc, text_format("Write: unsafe %s(...). A mistake in C code can stop the whole program, so each call shows it.", n->name), "`%s` is a C function, so its call needs `unsafe`", n->name);
  else error_at(n->loc, "Remove `unsafe`. It is only for functions of an `unsafe library`.", "`%s` is not a C function", n->name);
  check_args_only(n);
  return false;
}
