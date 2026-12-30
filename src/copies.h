// Constants, and functions and classes with types in < >. Part of check.c.

// ---------- Constants ----------

static const Constant *find_constant(const char *name) { Global *g = find_global(name); return g ? g->constant : NULL; }

// The first part of the value that a constant cannot have, or NULL.
static const Node *not_constant(const Node *n) {
  const Node *bad = NULL;
  if (!n) return NULL;
  switch (n->kind) {
    case N_INT: case N_FLOAT: case N_BOOL: case N_NULL: case N_TEXT: case N_NAME: case N_DATABASE: return NULL;
    case N_STRING: case N_NEGATE: case N_NOT: case N_BINARY: case N_LIST: case N_MAP: case N_SPREAD: case N_MANY: break;
    case N_CALL:
      if (strcmp(n->name, "Set") || find_fn(n->name) || find_class(n->name)) return n;
      break;
    case N_FIELD: case N_METHOD: // a choice of an enum, or a ready value such as math.pi
      if (n->a->kind != N_NAME || n->flag || (!find_enum(n->a->name) && !(n->kind == N_FIELD && is_group_here(n->a->name)))) return n;
      for (int i = 0; i < n->arg_count && !bad; i++) bad = not_constant(n->args[i].value);
      return bad;
    default: return n;
  }
  bad = not_constant(n->a);
  if (!bad) bad = not_constant(n->b);
  for (int i = 0; i < n->item_count && !bad; i++) bad = not_constant(n->items[i]);
  for (int i = 0; i < n->arg_count && !bad; i++) bad = not_constant(n->args[i].value);
  return bad;
}

// Makes `n` a copy of the value. A constant without a type is like the number itself, so it takes the type that is needed.
static Type *check_constant_value(const Constant *c, Node *n, Type *want) {
  Loc loc = n->loc;
  int file = here;
  bool outside = no_variables;
  here = file_of(c->loc.pos);
  no_variables = true; // the names in it are other constants, never variables of the place that uses it
  Node *value = copy_node(c->value, NULL);
  Type *t = check_needed(value, c->type ? c->type : want);
  if (c->type) require(value, c->type), t = has_error(value->type) ? &type_error : c->type;
  no_variables = outside;
  here = file;
  *n = *value;
  n->loc = loc;
  n->constant = c;
  if (c->type) n->written = 1; // it has its own type, so it is not a written number
  return t;
}

static void check_constant(Constant *c) {
  if (c->order) return;
  int file = here;
  c->order = 1;
  here = file_of(c->loc.pos);
  const Node *bad = not_constant(c->value);
  if (bad) {
    error_at(bad->loc, "Use plain values and other constants. For a value that must be worked out, write a function: fn name(): int { return ... }", "The value of the constant `%s` must be known before the program runs", c->name);
    c->is_wrong = true;
  } else {
    int before = mistakes();
    Node *test = new_node(N_NAME, c->value->loc);
    Type *t = check_constant_value(c, test, NULL);
    if (t->kind == TY_NULL) error_at(c->loc, text_format("Write its type, like: const %s: string? = null", c->name), "The type of `%s` is not known", c->name);
    else if (t->kind == TY_FN) error_at(c->loc, NULL, "A constant cannot be a function");
    c->size = count_nodes(test);
    if (c->size > 5000) error_at(c->loc, "Keep it in a file or a table.", "The value of the constant `%s` is too big", c->name);
    if (mistakes() > before) c->is_wrong = true;
  }
  c->order = 2;
  here = file;
}

static Type *use_constant(const Constant *found, Node *n, Type *want) {
  Constant *c = (Constant *)found;
  if (c->order == 1) {
    error_at(n->loc, NULL, "The constant `%s` needs itself, so it can never be worked out", c->name);
    c->is_wrong = true;
  } else check_constant(c);
  if (c->is_wrong) return repeated++, &type_error;
  return check_constant_value(c, n, want);
}

// ---------- Types in < > ----------

static struct { Param *params; Type **given; int count; Loc loc; } swapping; // what each T becomes now
static bool classes_ready; // from then on a new copy of a class is checked right away
typedef struct { const Param *params; int count; Type **given; Loc loc; } Limits;
static Limits *limits; // not checked yet
static int limit_count, limit_cap;

static Class *copy_class(Class *c, Type *t);
static void prepare_class(Class *c);

static bool check_limits(const Limits *l) {
  bool good = true;
  for (int i = 0; i < l->count; i++) {
    const Type *want = l->params[i].limit, *is = l->given[i];
    if (!want || want->kind != TY_CLASS || fits_type(is, want)) continue;
    const char *help = is->kind != TY_CLASS ? NULL : text_format(want->class->is_interface ? "Write: class %s implements %s" : "Write: class %s extends %s", is->name, want->name);
    error_at(l->loc, help, "`%s` must be `%s` here, but it is `%s`", l->params[i].name, want->name, is->name);
    good = false;
  }
  return good;
}

static void need_limits(const Param *params, int count, Type **given, Loc loc) {
  Limits l = {params, count, given, loc};
  if (classes_ready) check_limits(&l); else LIST_ADD(limits, limit_count, limit_cap, l);
}

static bool core_class(Type *t);

// Gives Page<string> its own class.
static Type *real_class(Type *t) {
  if (t->kind != TY_GENERIC || has_param(t)) return t;
  if (t->file == JSON_FILE && core_class(t)) return t;
  Global *g = find_global_in(t->file, t->base);
  Class *c = g ? g->class : NULL;
  int file = here;
  here = file_of(t->loc.pos);
  if (c && c->param_count == t->input_count) {
    copy_class(c, t);
    need_limits(c->params, c->param_count, t->inputs, t->loc);
  } else {
    if (!g) error_at(t->loc, import_help(t->base), "`%s` is not a type", t->base);
    else if (!c || !c->param_count) error_at(t->loc, text_format("Write only: %s", t->base), "`%s` has no types in < >", t->base);
    else error_at(t->loc, NULL, "`%s` needs %d type%s in < >, but %d %s given", t->base, c->param_count, c->param_count == 1 ? "" : "s", t->input_count, t->input_count == 1 ? "was" : "were");
    t->kind = TY_ERROR;
  }
  here = file;
  return t;
}

// The type with the real types in the place of each T.
static Type *swap_type(Type *t) {
  Type *made = NULL;
  if (!has_param(t)) return t; // also [uint16]
  Type **inputs = mem(sizeof *inputs * (size_t)(t->input_count + 1));
  for (int i = 0; i < t->input_count; i++) inputs[i] = swap_type(t->inputs[i]);
  switch (t->kind) {
    case TY_PARAM:
      for (int i = 0; i < swapping.count; i++) if (swapping.params[i].type == t) return swapping.given[i];
      return t;
    case TY_LIST: made = list_of(swap_type(t->item)); break;
    case TY_EACH: made = each_of(swap_type(t->item)); break;
    case TY_OPTIONAL: made = optional_of(swap_type(t->item)); break;
    case TY_MAP:
      made = map_of(swap_type(t->key), swap_type(t->item));
      if (classes_ready && !can_be_key(made->key)) error_at(swapping.loc, key_help(made->key), KEY_ERROR, made->key->name);
      if (!made->loc.len) made->loc = swapping.loc;
      break;
    case TY_SET:
      made = set_of(swap_type(t->item));
      if (classes_ready && !can_be_key(made->item)) error_at(swapping.loc, key_help(made->item), SET_ERROR, made->item->name);
      if (!made->loc.len) made->loc = swapping.loc;
      break;
    case TY_FN: made = t->is_async ? async_fn_type(inputs, t->input_count, swap_type(t->result), t->fails) : fn_type(inputs, t->input_count, swap_type(t->result), t->fails); break;
    case TY_GENERIC:
      if (!strcmp(t->base, MANY_BASE)) {
        int before = program->class_count;
        made = many_of(program, inputs, t->input_count, swapping.loc);
        if (classes_ready && program->class_count > before) prepare_class(made->class);
        break;
      }
      made = real_class(generic_type(t->base, swapping.loc, t->file, inputs, t->input_count)); break;
    case TY_ENUM: // int | T
      made = union_of(inputs, t->input_count);
      if (classes_ready) check_union(plain(made), swapping.loc);
      break;
    default: return t;
  }
  return made;
}

static Default *copy_default(const Default *from) {
  if (!from) return NULL;
  Default *d = mem(sizeof *d);
  *d = (Default){.type = from->type ? swap_type(from->type) : NULL, .loc = from->loc, .name = from->name, .value = copy_node(from->value, swap_type), .id = program->default_count};
  LIST_ADD(program->defaults, program->default_count, program->default_cap, d);
  return d;
}

static Fn *copy_with_defaults(const Fn *from) {
  Fn *fn = copy_fn(from, swap_type);
  for (int i = 0; i < fn->input_count; i++) fn->inputs[i].fallback = copy_default(from->inputs[i].fallback);
  return fn;
}

static const char *given_names(Type **given, int count) {
  Buf b = {0};
  for (int i = 0; i < count; i++) buf_format(&b, "%s%s", i ? ", " : "<", given[i]->name);
  buf_text(&b, ">");
  return b.len > 80 ? "<...>" : b.data;
}

static void too_many_copies(int count, const char *name, Loc loc) {
  if (count > 200) fatal_at(loc, "It uses itself with a new type each time.", "`%s` would need too many copies", name);
}

static void prepare_class(Class *c) {
  const char *outer = error_note;
  int file = here;
  if (c->copy) error_note = text_format("(in %s)", c->name);
  check_class(c);
  check_interfaces(c);
  for (int k = 0; k < c->method_count; k++) check_input_names(c->methods[k]);
  error_note = outer;
  here = file;
}

static Class *copy_class(Class *from, Type *t) {
  Class *c = mem(sizeof *c);
  too_many_copies(++from->copy, from->name, t->loc);
  *c = *from;
  c->short_name = from->name;
  c->name = c->make.name = t->name;
  c->given = t->inputs;
  c->type = t;
  t->kind = TY_CLASS; // before the fields, because they can use the same type
  t->class = c;
  __typeof__(swapping) outer = swapping;
  swapping = (__typeof__(swapping)){from->params, t->inputs, from->param_count, t->loc};
  c->params = NULL;
  c->param_count = 0;
  c->fields = mem(sizeof *c->fields * (size_t)(from->field_count + 1));
  for (int i = 0; i < from->field_count; i++) {
    Field *f = c->fields[i] = mem(sizeof *f);
    *f = *from->fields[i];
    f->type = swap_type(f->type);
    f->fallback = copy_default(f->fallback);
    f->class = c;
  }
  c->methods = mem(sizeof *c->methods * (size_t)(from->method_count + 1));
  for (int i = 0; i < from->method_count; i++) (c->methods[i] = copy_with_defaults(from->methods[i]))->class = c;
  c->interface_names = mem(sizeof *c->interface_names * (size_t)(from->interface_count + 1));
  for (int i = 0; i < from->interface_count; i++) c->interface_names[i] = from->interface_names[i];
  swapping = outer;
  LIST_ADD(program->classes, program->class_count, program->class_cap, c);
  if (classes_ready) prepare_class(c);
  return c;
}

static const Type *not_for_json(Type *t);
static const char *not_for_shape(Type *t);

// ai.read<Bill> and ai.choose<Mood>: a type that does not fit is told at the line of the program, and not in runtime/ai.an
static void check_ai_type(const Fn *from, Type *t, Loc loc) {
  bool choose = !strcmp(from->name, "aiChoose");
  if ((!choose && strcmp(from->name, "aiRead")) || !is_own_file(file_of(from->loc.pos)) || has_error(t) || t->kind == TY_PARAM) return;
  bool plain_enum = t->kind == TY_ENUM && !is_union(t);
  const Type *bad = not_for_json(t);
  const char *why = bad ? text_format("`%s` cannot be made from JSON", bad->name) : not_for_shape(t);
  if (choose && !why && !plain_enum) fatal_at(loc, "Write an enum with a line for each choice. For all other types there is: ai.read<Bill>(photo)", "`ai.choose` needs an enum, but `%s` is none", t->name);
  if (why) fatal_at(loc, "Use a class, a list of a class, or an enum with plain choices.", "An AI cannot give back `%s`: %s", t->name, why);
}

static Fn *fn_with(Fn *from, Type **given, Loc loc) {
  for (Fn *fn = from->next_copy; fn; fn = fn->next_copy) {
    bool same = true;
    for (int i = 0; same && i < from->param_count; i++) same = fn->given[i] == given[i];
    if (same) return fn;
  }
  if (from->param_count == 1) check_ai_type(from, given[0], loc);
  too_many_copies(++from->copy, from->name, loc);
  __typeof__(swapping) outer = swapping;
  swapping = (__typeof__(swapping)){from->params, given, from->param_count, loc};
  int number = from->copy;
  Fn *fn = copy_with_defaults(from);
  swapping = outer;
  fn->params = NULL;
  fn->param_count = 0;
  fn->copy = number;
  fn->given = given;
  fn->given_count = from->param_count;
  fn->next_copy = from->next_copy;
  from->next_copy = fn;
  LIST_ADD(program->fns, program->fn_count, program->fn_cap, fn);
  check_input_names(fn);
  return fn;
}

// Finds what each T is, by comparing [T] with [string].
static void compare_types(const Type *wanted, Type *is, const Param *params, Type **given, int count) {
  if (!wanted || !is || !has_param(wanted)) return;
  if (wanted->kind == TY_PARAM) {
    bool useful = is->kind != TY_NULL && is->kind != TY_NOTHING && is->kind != TY_NEVER && is->kind != TY_ERROR;
    for (int i = 0; useful && i < count; i++) if (params[i].type == wanted && !given[i]) given[i] = is;
    return;
  }
  if (wanted->kind == TY_OPTIONAL) { compare_types(wanted->item, plain(is), params, given, count); return; }
  if (wanted->kind == TY_GENERIC) {
    const Class *c = is->kind == TY_CLASS ? is->class : NULL;
    if (c && is->base && is->file == wanted->file && !strcmp(is->base, wanted->base) && is->input_count == wanted->input_count)
      for (int i = 0; i < is->input_count; i++) compare_types(wanted->inputs[i], is->inputs[i], params, given, count);
    return;
  }
  if (is_union(wanted)) { compare_union(wanted, is, params, given, count); return; }
  if (wanted->kind != is->kind) return;
  compare_types(wanted->item, is->item, params, given, count);
  compare_types(wanted->key, is->key, params, given, count);
  for (int i = 0; wanted->kind == TY_FN && i < wanted->input_count && i < is->input_count; i++) compare_types(wanted->inputs[i], is->inputs[i], params, given, count);
  compare_types(wanted->result, is->result, params, given, count);
}

// [] and {} do not say what they hold.
static bool is_empty(const Node *n) { return (n->kind == N_LIST || n->kind == N_MAP) && !n->item_count && !n->arg_count; }

static bool all_known(const Type *t, const Param *params, Type **given, int count) {
  if (!t) return true;
  for (int i = 0; t->kind == TY_PARAM && i < count; i++) if (params[i].type == t) return given[i] != NULL;
  for (int i = 0; i < t->input_count; i++) if (!all_known(t->inputs[i], params, given, count)) return false;
  return all_known(t->item, params, given, count) && all_known(t->key, params, given, count) && all_known(t->result, params, given, count);
}

// The types for one call, from firstOr<int>(...) or from its values. NULL when that is not possible.
static Type **types_for(Node *n, const char *name, const Param *params, int count, const Input *inputs, int input_count) {
  Type **given = mem(sizeof *given * (size_t)(count + 1));
  bool wrong = false;
  if (n->types) {
    if (n->type_count == count) {
      for (int i = 0; i < count; i++) given[i] = n->types[i], wrong |= has_error(given[i]);
      if (!wrong) return given;
    } else error_at(n->loc, NULL, "`%s` needs %d type%s in < >, but %d %s given", name, count, count == 1 ? "" : "s", n->type_count, n->type_count == 1 ? "was" : "were");
    for (int i = 0; i < n->arg_count; i++) check_value(n->args[i].value, NULL);
    return NULL;
  }
  int before = mistakes();
  for (int round = 0; round < 2; round++) // short functions come last, because their inputs may be a T
    for (int i = 0; i < n->arg_count; i++) {
      Arg *arg = &n->args[i];
      Node *value = arg->value;
      const Input *in = arg->is_packed ? &inputs[input_count - 1] : !arg->name && i < input_count ? &inputs[i] : NULL;
      for (int k = 0; arg->name && k < input_count; k++) if (!strcmp(inputs[k].name, arg->name)) in = &inputs[k];
      if (!in || arg->checked || (value->kind == N_LAMBDA) != (round == 1) || all_known(in->type, params, given, count)) continue;
      if (is_empty(value)) continue;
      const Type *wanted = plain(in->type);
      if (round && wanted->kind == TY_FN && wanted->input_count == value->fn->input_count) {
        __typeof__(swapping) outer = swapping;
        swapping = (__typeof__(swapping)){(Param *)params, given, count, n->loc};
        for (int k = 0; k < wanted->input_count; k++)
          if (!value->fn->inputs[k].type && all_known(wanted->inputs[k], params, given, count)) value->fn->inputs[k].type = swap_type(wanted->inputs[k]);
        swapping = outer;
      }
      Type *t = check_needed(value, NULL);
      arg->checked = true;
      wrong |= has_error(t);
      compare_types(in->type, t, params, given, count);
    }
  for (int i = 0; i < count; i++) {
    if (given[i]) continue;
    if (!wrong && mistakes() == before) {
      Buf example = {0};
      for (int k = 0; k < count; k++) buf_format(&example, "%s%s", k ? ", " : "", given[k] ? given[k]->name : "string");
      error_at(n->loc, text_format("Write it, like: %s<%s>(...)", name, example.data), "The type `%s` of `%s` cannot be worked out from these values", params[i].name, name);
    }
    for (int k = 0; k < n->arg_count; k++) if (!n->args[k].checked && !is_empty(n->args[k].value)) check_value(n->args[k].value, NULL);
    return NULL;
  }
  return given;
}

static Fn *fn_for_call(Node *n, Fn *fn) {
  pack_rest(n, fn);
  Type **given = types_for(n, fn->name, fn->params, fn->param_count, fn->inputs, fn->input_count);
  if (!given) return NULL;
  return check_limits(&(Limits){fn->params, fn->param_count, given, n->loc}) ? fn_with(fn, given, n->loc) : NULL;
}

static Class *class_for_call(Node *n, Class *c) {
  // What the call can give: the fields of the parent, then its own. See check_class
  Class *parent = c->parent_name.name ? find_class(c->parent_name.name) : NULL;
  Input *inputs = NULL;
  int count = 0, cap = 0;
  if (parent && !parent->param_count) for (int i = 0; i < parent->make.input_count; i++) LIST_ADD(inputs, count, cap, parent->make.inputs[i]);
  for (int i = 0; i < c->field_count; i++)
    if (!c->fields[i]->is_private || !c->fields[i]->fallback) LIST_ADD(inputs, count, cap, ((Input){.name = c->fields[i]->name, .type = c->fields[i]->type}));
  Type **given = types_for(n, c->name, c->params, c->param_count, inputs, count);
  if (!given) return NULL;
  Type *t = real_class(generic_type(c->name, n->loc, file_of(c->loc.pos), given, c->param_count));
  return t->kind == TY_CLASS ? t->class : NULL;
}

static void check_params(const Param *params, int count) {
  for (int i = 0; i < count; i++) {
    const Param *p = &params[i];
    here = file_of(p->loc.pos);
    if (find_class(p->name) || find_enum(p->name)) error_at(p->loc, "Choose another name, like `T`.", "`%s` is already the name of %s", p->name, find_enum(p->name) ? "an enum" : "a class");
    if (p->limit && p->limit->kind != TY_CLASS && !has_error(p->limit)) error_at(p->loc, "Write it like: fn show<T: Shape>(shape: T) { }, where `Shape` is an interface or a class", "`%s` cannot be the limit of `%s`", p->limit->name, p->name);
  }
}

static int classes_done, fns_done, defaults_done; // new copies are added to these lists while the program is checked

// Checks everything that is new in the lists. That can make more copies.
static void check_copies(void) {
  while (defaults_done < program->default_count || classes_done < program->class_count || fns_done < program->fn_count) {
    int first = defaults_done;
    while (defaults_done < program->default_count) check_default_value(program->defaults[defaults_done++]);
    for (int i = first; i < program->default_count; i++) if (!program->defaults[i]->order) check_default_order(program->defaults[i]);
    while (classes_done < program->class_count) {
      Class *c = program->classes[classes_done++];
      for (int k = 0; k < c->method_count; k++) if (c->methods[k]->body) check_fn(c->methods[k]);
    }
    if (defaults_done < program->default_count || classes_done < program->class_count) continue;
    while (fns_done < program->fn_count) check_fn(program->fns[fns_done++]);
  }
}
