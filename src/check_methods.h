// fn string.shout() { }: own functions on ready types, and the signs of a class. Part of check.c.

static const char *own_name_of(const Fn *fn) { return strrchr(fn->name, '.') + 1; }

// Can `here` use this function? It is in this file, or it was imported by its short name.
static bool can_use_own(const Fn *fn) {
  int file = file_of(fn->loc.pos);
  if (file == here) return true;
  for (int i = 0; fn->is_exported && i < program->import_count; i++) {
    const Import *import = &program->imports[i];
    if (import->file == here && import->from == file && !strcmp(import->name, own_name_of(fn))) return true;
  }
  return false;
}

// A function with this short name in a file, for an import. `exported`: only one that can be imported.
static const Fn *own_fn_in(int file, const char *name, bool exported) {
  for (int i = 0; i < program->own_fn_count; i++) {
    const Fn *fn = program->own_fns[i];
    if (file_of(fn->loc.pos) == file && (fn->is_exported || !exported) && !strcmp(own_name_of(fn), name)) return fn;
  }
  return NULL;
}

// Does the type have this name itself? Then an own function never comes in its place.
static bool has_member(const Type *t, const char *name) {
  if (t->kind == TY_CLASS) return find_field(t->class, name) || find_method(t->class, name) || find_static(t->class, name);
  if (t->kind == TY_ENUM) {
    for (int i = 0; i < t->choices->choice_count; i++) if (!strcmp(t->choices->choices[i].name, name)) return true;
    return !strcmp(name, "all") || find_enum_fn(t->choices, name);
  }
  const LibFn *f = library_on(t) ? find_library(library_on(t), name) : NULL;
  if (f && library_on_value(f)) return true;
  for (int i = 0; i < METHOD_COUNT; i++) if (methods[i].on == t->kind && !strcmp(methods[i].name, name)) return true;
  return false;
}

// Finds the own function for n->name on a value of this type. `wrong`: there was one, but it gave an error.
static Fn *find_own(const Node *n, Type *t, bool *wrong) {
  Fn *best = NULL, *closed = NULL, *other = NULL;
  *wrong = false;
  if (!program->own_fn_count || has_error(t) || has_member(t, n->name)) return NULL;
  for (int i = 0; i < program->own_fn_count; i++) {
    Fn *fn = program->own_fns[i];
    if (strcmp(own_name_of(fn), n->name)) continue;
    if (has_error(fn->on)) return *wrong = true, repeated++, NULL; // its type is an error already
    if ((fn->on != t && !fits_type(t, fn->on))) continue;
    if (!can_use_own(fn)) closed = is_offered(fn->loc) ? fn : closed;
    else if (!best || (best->on != fn->on && fits_type(fn->on, best->on))) best = fn, other = NULL;
    else if (best->on == fn->on ? file_of(best->loc.pos) != file_of(fn->loc.pos) : !fits_type(best->on, fn->on)) other = fn; // twice in one file is an error already
  }
  if (best && other) {
    *wrong = true;
    if (best->on == other->on) error_at(n->loc2, "Import only one of them, or give one another name.", "`%s` is here twice: on %s and on %s", best->name, line_text(best->loc.pos), line_text(other->loc.pos));
    else error_at(n->loc2, text_format("Write one for `%s` itself.", t->name), "Both `%s` and `%s` can be used here", best->name, other->name);
  } else if (!best && closed) {
    const char *file = package_called(file_of(closed->loc.pos));
    *wrong = true;
    for (int i = 0; i < program->import_count; i++) // that import is an error already
      if (program->imports[i].file == here && program->imports[i].from == file_of(closed->loc.pos) && !strcmp(program->imports[i].name, n->name)) return repeated++, NULL;
    if (closed->is_exported) error_at(n->loc2, text_format("It is in %s. Add `%s` to an `import` at the top of this file.", file, n->name), "`%s` is not imported here", closed->name);
    else error_at(n->loc2, text_format("Write `export` before it on line %d of %s. Then import `%s` here.", line_of(closed->loc.pos), file, n->name), "`%s` is private in %s", closed->name, file);
  }
  return *wrong ? NULL : best;
}

// Help for a name that this type does not have: it is there for another type.
static const char *own_help(const char *name, const Type *t) {
  for (int i = 0; i < program->own_fn_count; i++) {
    const Fn *fn = program->own_fns[i];
    if (strcmp(own_name_of(fn), name) || !can_use_own(fn) || has_error(fn->on)) continue;
    if (!t) return text_format("It is a function of `%s`. Write the value first, like: value.%s(...)", fn->on->name, name);
    bool number = t->kind == TY_INT || t->kind == TY_FLOAT || t->kind == TY_DECIMAL;
    if (number && (fn->on->kind == TY_INT || fn->on->kind == TY_FLOAT || fn->on->kind == TY_DECIMAL)) return text_format("`%s` is for `%s`. Change the value first: %s(value).%s(...)", name, fn->on->name, fn->on->name, name);
    return text_format("`%s` is for `%s`, and not for `%s`.", name, fn->on->name, t->name);
  }
  return NULL;
}

static void closer_own(const char *name, const Type *t, const char **best, int *limit) {
  for (int i = 0; i < program->own_fn_count; i++)
    if (!has_error(program->own_fns[i]->on) && can_use_own(program->own_fns[i]) && fits_type((Type *)t, program->own_fns[i]->on)) closer(name, own_name_of(program->own_fns[i]), best, limit);
}

static void check_own_fns(void) {
  for (int i = 0; i < program->own_fn_count; i++) {
    Fn *fn = program->own_fns[i];
    Type *t = fn->on;
    const char *name = own_name_of(fn);
    here = file_of(fn->loc.pos);
    fn->name = text_format("%s.%s", t->name, name);
    const Class *c = t->kind == TY_CLASS ? t->class : NULL;
    if (has_error(t)) continue;
    if (t->kind == TY_FN || t->kind == TY_NOTHING || t->kind == TY_OPTIONAL || (c && !c->loc.len && c != &error_class))
      error_at(fn->loc, text_format("Make a normal function, and give it the value: fn %s(value: %s) { ... }", name, t->name), "`%s` cannot have functions of your own", t->name);
    else if (has_member(t, name)) error_at(fn->loc, "Choose another name.", "`%s` already has `%s`", t->name, name);
    else if (c && !c->copy && !c->is_error && c != &error_class && is_here(c->loc)) error_at(fn->loc, text_format("Move it into the { } of `%s`, and write: fn %s(...)", c->name, name), "The class `%s` is in this file, so its functions belong inside it", c->name);
    for (int k = 0; k < i; k++) {
      const Fn *old = program->own_fns[k];
      if (old->on == t && is_here(old->loc) && !strcmp(own_name_of(old), name)) {
        error_at(fn->loc, "Choose another name.", "`%s` already exists on %s", fn->name, line_text(old->loc.pos));
        break;
      }
    }
  }
}

// ---------- Signs of a class ----------

static const char *sign_name(int op) { return op == '>' || op == T_LE || op == T_GE ? "<" : op == T_NE ? "==" : op_text(op); }
static bool gives_answer(const char *name) { return !strcmp(name, "<") || !strcmp(name, "=="); }

// `a > b` is `b < a`, so both sides must know the sign. `listed`: the one in the parent or in an interface.
static void check_sign_fn(const Class *c, const Fn *fn, const Fn *listed) {
  if (!gives_answer(fn->name) || has_error(fn->inputs[0].type) || has_error(fn->result)) return;
  const char *help = text_format("Write it like: fn %s(other: %s): bool { ... }", fn->name, c->name);
  if (fn->result->kind != TY_BOOL) error_at(fn->loc, help, "`%s` must give back `bool`", fn->name);
  else if (!listed && fn->inputs[0].type != c->type) error_at(fn->inputs[0].loc, help, "`%s` can only compare with another `%s`", fn->name, c->name);
}

static Fn *find_sign(const Type *t, int op) { return t->kind == TY_CLASS ? find_method(t->class, sign_name(op)) : NULL; }

static Type *no_sign(Node *n, const Class *c, const char *name, bool compares) {
  const char *line = !strcmp(name, "-()") ? text_format("fn -(): %s { ... }", c->name) : text_format("fn %s(other: %s): %s { ... }", name, c->name, gives_answer(name) ? "bool" : c->name);
  const char *because = n->kind == N_BINARY && strcmp(name, op_text(n->op)) ? text_format(", and `%s` needs it", op_text(n->op)) : "";
  error_at(n->loc, c->loc.len ? text_format("Write it inside %s `%s`: %s", c->is_interface ? "the interface" : "the class", c->name, line) : NULL, "`%s` has no `%s`%s", c->name, strcmp(name, "-()") ? name : "-", because);
  return compares ? &type_bool : &type_error;
}

// Makes a call of a + b, where `a` is an object. Both sides are checked already.
static Type *use_sign(Node *n, Type *t, bool compares) {
  Fn *fn = find_sign(t, n->op);
  if (!fn) return no_sign(n, t->class, sign_name(n->op), compares);
  Type *wanted = fn->inputs[0].type, *b = n->b->type;
  if (b->kind == TY_OPTIONAL && wanted->kind != TY_OPTIONAL && !has_error(b)) {
    may_be_null(n->b);
    return fn->result;
  }
  if (!has_error(b) && b != wanted && !fits_type(b, wanted) && !(is_union(plain(wanted)) && goes_into(b, wanted))) {
    error_at(n->b->loc, NULL, "`%s` of `%s` needs `%s` on its right side, but this is `%s`", op_text(n->op), t->name, wanted->name, b->name);
    return fn->result;
  }
  require(n->b, wanted);
  bool swapped = n->op == '>' || n->op == T_LE, opposite = n->op == T_LE || n->op == T_GE;
  Node *self = n->a, *other = n->b;
  if (swapped) { // a > b is b < a
    require(n->a, wanted);
    if (has_error(wanted) || has_error(b) || wanted->kind != TY_CLASS || !(fn = find_sign(wanted, '<'))) return &type_bool; // it has an error already
    t = wanted;
    self = n->b, other = n->a;
  }
  Node *call = opposite ? new_node(N_METHOD, n->loc) : n;
  Arg *arg = mem(sizeof *arg);
  *arg = (Arg){.loc = other->loc, .value = other, .checked = true};
  call->kind = N_METHOD;
  call->name = fn->name;
  call->op = swapped ? SIGN_SWAPPED : SIGN_USED;
  call->fn = fn;
  call->class = t->class;
  call->a = self;
  call->b = NULL;
  call->args = arg;
  call->arg_count = 1;
  call->type = fn->result;
  if (opposite) n->kind = N_NOT, n->a = call, n->b = NULL;
  return fn->result;
}

// -a
static Type *use_minus(Node *n, Type *t) {
  Fn *fn = find_method(t->class, "-()");
  if (!fn) return no_sign(n, t->class, "-()", false);
  n->kind = N_METHOD;
  n->name = fn->name;
  n->op = SIGN_USED;
  n->fn = fn;
  n->class = t->class;
  return fn->result;
}

// 2 * money, where only `money` has the sign.
static Type *wrong_side(Node *n, bool compares) {
  Fn *fn = find_sign(n->b->type, n->op);
  bool turns = fn && (n->op == '*' || n->op == '+') && fits_type(n->a->type, fn->inputs[0].type);
  error_at(n->loc, turns ? text_format("Write: %s %s %s", source_of(n->b), op_text(n->op), source_of(n->a)) : fn ? NULL : "The left side decides what the sign does.",
           "The left side of `%s` is `%s`, which cannot be used with `%s`", op_text(n->op), n->a->type->name, n->b->type->name);
  return compares ? &type_bool : &type_error;
}
