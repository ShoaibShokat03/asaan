// Faster C code for work with `float` and with objects. Part of generate.c.
//
// 1. A result with `float` that is too big stops the program, so every result is looked at. Most results show it when one
//    before them was too big: that one stays infinite, or becomes no number at all, through + - * and at the top of a
//    division. So lines that belong together get one look, before anything is stored in an object. Only when it finds
//    something, each result is looked at in order, for the right line and message.
// 2. A loop with only such lines looks once for 256 turns. When it finds something, these turns run again, with all looks.
// 3. `let item = list[i]` does not count the object, when nothing in the rest of the block can take it out of the list.

// ---------- Lines with float ----------

typedef struct {
  const char *c, *zero; // the C variable, and C that says if it was divided by zero
  int line;
  bool shown; // a later result shows it too
} Look;

static struct {
  bool on, silent; // silent: the loop looks later
  Look looks[24];
  int count, made; // made: the look of the last calculation, or -1
  struct { const char *place, *c, *name; } stores[24];
  int store_count;
  struct { const Var *var; int look; } vars[24]; // which look a variable has now
  int var_count;
} group;

static bool looks_later(void) { return group.on; }

static bool is_float_name(const Node *n) { return n->kind == N_NAME && n->type->kind == TY_FLOAT && n->var->type->kind == TY_FLOAT && !n->var->window && !n->var->sent; }

static bool is_object_name(const Node *n) { return n->kind == N_NAME && n->type->kind == TY_CLASS && !n->var->window; }

static bool is_whole_float(const Node *n) { // float(i)
  if (n->kind != N_CALL || n->builtin != B_TO_FLOAT || n->arg_count != 1) return false;
  const Node *a = n->args[0].value;
  return a->kind == N_NAME && a->type->kind == TY_INT && a->var->type->kind == TY_INT && !a->var->window;
}

// Can only be too big, or divided by zero. Adds the number of its calculations to `count`.
static bool is_float_work(const Node *n, int *count) {
  if (n->type->kind != TY_FLOAT) return false;
  switch (n->kind) {
    case N_FLOAT: case N_INT: case N_TEMP: return true;
    case N_NAME: return is_float_name(n);
    case N_FIELD: return !n->method && !n->flag && is_object_name(n->a);
    case N_CALL: return is_whole_float(n);
    case N_NEGATE: return is_float_work(n->a, count);
    case N_BINARY: return strchr("+-*/", n->op < 128 ? n->op : '?') && ++*count && is_float_work(n->a, count) && is_float_work(n->b, count);
    default: return false;
  }
}

static bool is_float_line(const Node *n, int *count) {
  if (n->kind == N_LET) return n->op == LET_PLAIN && n->var->type->kind == TY_FLOAT && !n->var->window && !n->var->sent && is_float_work(n->a, count);
  if (n->kind != N_SET || n->b->type->kind != TY_FLOAT || (n->c && n->c->type->kind != TY_FLOAT)) return false;
  bool place = is_float_name(n->b) || (n->b->kind == N_FIELD && !n->b->method && !n->b->flag && is_object_name(n->b->a));
  return place && is_float_work(n->a, count);
}

static bool may_group(void) { return !debug.on && !each_body && !on_screen && !(current && current->is_live); }

static bool reads_stored(const Node *n) {
  if (n->kind == N_FIELD) for (int i = 0; i < group.store_count; i++) if (!strcmp(group.stores[i].name, n->name)) return true;
  if (n->kind == N_NEGATE) return reads_stored(n->a);
  return n->kind == N_BINARY && (reads_stored(n->a) || reads_stored(n->b));
}

// Looks at all results since the last time, and then stores what waits for that.
static void end_group(void) {
  int hidden = 0;
  for (int i = 0; i < group.count; i++) hidden += !group.looks[i].shown;
  if (hidden) {
    EMIT("if (AN_NOT_REAL(");
    const char *plus = "";
    for (int i = 0; i < group.count; i++) if (!group.looks[i].shown) EMIT("%s%s", plus, group.looks[i].c), plus = " + ";
    EMIT(")) {\n");
    // Many big numbers can be too big together, and each one is fine. Then this finds nothing.
    for (int i = 0; i < group.count; i++) EMIT("if (AN_NOT_REAL(%s)) an_stop(%d, %s ? AN_ZERO : AN_FLOAT_TOO_BIG);\n", group.looks[i].c, group.looks[i].line, group.looks[i].zero);
    EMIT("}\n");
  }
  for (int i = 0; i < group.store_count; i++) EMIT("%s = %s;\n", group.stores[i].place, group.stores[i].c);
  group.count = group.store_count = group.var_count = 0;
}

static void look_later(const char *c, int line, const char *zero) {
  group.made = -1;
  if (group.silent) return;
  group.made = group.count;
  group.looks[group.count++] = (Look){c, zero, line, false};
}

static int *look_of(const Var *var) {
  for (int i = 0; i < group.var_count; i++) if (group.vars[i].var == var) return &group.vars[i].look;
  group.vars[group.var_count].var = var;
  group.vars[group.var_count].look = -1;
  return &group.vars[group.var_count++].look;
}

// What the result of `n` shows, when it was too big. `old`: the variable of x += 1
static void mark_shown(const Node *n, const Var *old) {
  if (n->kind == N_NEGATE) mark_shown(n->a, old);
  if (n->kind == N_BINARY) {
    mark_shown(n->a, old);
    if (n->op != '/') mark_shown(n->b, old);
  }
  const Var *var = n->kind == N_NAME ? n->var : n->kind == N_TEMP ? old : NULL;
  int look = var ? *look_of(var) : -1;
  if (look >= 0) group.looks[look].shown = true;
}

static void float_line(Node *n) {
  Node *place = n->kind == N_SET ? n->b : NULL;
  int count = 0;
  is_float_work(n->a, &count);
  bool wait = place && place->kind == N_FIELD;
  if (reads_stored(n->a) || (wait && reads_stored(place)) || group.count + count > 24 || group.store_count == 24 || group.var_count + count + 4 > 24) end_group();
  const Var *old = place && place->kind == N_NAME ? place->var : NULL;
  const char *to = wait ? field_place(look(place->a).c, place->a->type->class, place->name) : NULL;
  if (n->kind == N_SET && n->c) {
    const char *before = new_name();
    EMIT("double %s = %s;\n", before, wait ? to : var_name(old));
    n->c->name = before;
  }
  group.made = -1;
  Value v = value(n->a);
  int made = group.made;
  if (made >= 0) mark_shown(n->a, old);
  if (n->a->kind == N_NAME && !group.silent) { // let y = x: the same result under a second name
    made = *look_of(n->a->var);
    if (made >= 0) group.looks[made].shown = false;
  }
  if (wait) {
    group.stores[group.store_count].place = to;
    group.stores[group.store_count].name = place->name;
    group.stores[group.store_count++].c = v.c;
    return;
  }
  if (n->kind == N_LET) declare(n->var, v.c);
  else EMIT("%s = %s;\n", var_name(old), v.c);
  if (!group.silent) *look_of(n->kind == N_LET ? n->var : old) = made;
}

// Writes the lines with float that start here. Gives how many, and 0 when a group makes no sense.
static int float_lines(Node *n, int from) {
  if (group.on || !may_group()) return 0;
  int count = 0, end = from;
  while (end < n->item_count && is_float_line(n->items[end], &(int){0})) is_float_line(n->items[end++], &count);
  if (end - from < 2 || count < 2) return 0;
  for (int i = from; i < end; i++) if (count = 0, is_float_line(n->items[i], &count), count > 16) return 0;
  memset(&group, 0, sizeof group);
  group.on = true;
  for (int i = from; i < end; i++) float_line(n->items[i]);
  end_group();
  group.on = false;
  return end - from;
}

// ---------- Loops with float ----------

#define FLOAT_VARS 16
typedef struct { const Var *var; unsigned from; int look; } Follow; // from: the variables from before this turn that it shows

static Follow *follow(Follow *all, int *count, const Var *var) {
  for (int i = 0; i < *count; i++) if (all[i].var == var) return &all[i];
  if (*count == FLOAT_VARS) return NULL;
  all[*count] = (Follow){var, 0, -1};
  return &all[(*count)++];
}

// Adds what `n` shows. False when a part of it would not be seen at the end.
static bool shows(const Node *n, const Var *old, Follow *all, int *count, unsigned *from, bool *shown) {
  if (n->kind == N_NEGATE) return shows(n->a, old, all, count, from, shown);
  if (n->kind == N_BINARY) return shows(n->a, old, all, count, from, shown) && (n->op == '/' ? n->b->kind != N_BINARY && n->b->kind != N_NEGATE : shows(n->b, old, all, count, from, shown));
  const Var *var = n->kind == N_NAME ? n->var : n->kind == N_TEMP ? old : NULL;
  if (!var) return true;
  Follow *f = follow(all, count, var);
  if (!f) return false;
  *from |= f->from;
  if (f->look >= 0) shown[f->look] = true;
  return true;
}

// Finds the variables that show at the end if any result was too big. Gives how many, and 0 when that is not sure.
static int float_loop_vars(const Node *body, const Var **vars) {
  Follow all[FLOAT_VARS];
  bool shown[FLOAT_VARS] = {0};
  int follows = 0, count = 0, work = 0;
  if (body->item_count < 1 || body->item_count > FLOAT_VARS) return 0;
  for (int i = 0; i < body->item_count; i++) {
    const Node *n = body->items[i];
    if (!is_float_line(n, &work) || (n->kind == N_SET && n->b->kind != N_NAME)) return 0;
    if (n->kind == N_LET) continue;
    int k = 0;
    while (k < count && vars[k] != n->b->var) k++;
    bool inner = false;
    for (int j = 0; j < i; j++) inner |= body->items[j]->kind == N_LET && body->items[j]->var == n->b->var;
    if (!inner && k == count) vars[count++] = n->b->var;
  }
  if (!count || !work || work > 40) return 0;
  for (int i = 0; i < count; i++) follow(all, &follows, vars[i])->from = 1u << i;
  const Var *target[FLOAT_VARS];
  unsigned from[FLOAT_VARS] = {0};
  for (int i = 0; i < body->item_count; i++) {
    const Node *n = body->items[i];
    target[i] = n->kind == N_LET ? n->var : n->b->var;
    if (!shows(n->a, n->kind == N_LET ? NULL : n->b->var, all, &follows, &from[i], shown)) return 0;
    Follow *f = follow(all, &follows, target[i]);
    if (!f) return 0;
    f->from = from[i];
    f->look = i;
  }
  for (int i = 0; i < body->item_count; i++) {
    int k = 0;
    while (k < count && vars[k] != target[i]) k++;
    // A result that no other shows must stay in its variable, and in all later turns
    if (!shown[i] && (k == count || !(from[i] & 1u << k) || follow(all, &follows, target[i])->look != i)) return 0;
  }
  return count;
}

// Writes the turns from i to `end` in parts of 256. `each`: C at the start of every turn.
static void float_loop(Node *body, int id, const char *each, const Var **vars, int count, int line) {
  EMIT("for (;;) {\nint64_t from%d = i%d, stop%d = (uint64_t)end%d - (uint64_t)i%d > 255 ? i%d + 255 : end%d;\nan_ticks_of((unsigned)(stop%d - i%d) + 1, %d);\n", id, id, id, id, id, id, id, id, id, line);
  for (int i = 0; i < count; i++) EMIT("double old%d_%d = %s;\n", id, i, var_name(vars[i]));
  EMIT("for (;; i%d++) {\n%s", id, each);
  memset(&group, 0, sizeof group);
  group.on = group.silent = true;
  block(body);
  group.on = group.silent = false;
  EMIT("if (i%d == stop%d) break;\n}\nif (AN_NOT_REAL(", id, id);
  for (int i = 0; i < count; i++) EMIT("%s%s", i ? " + " : "", var_name(vars[i]));
  EMIT(")) {\ni%d = from%d;\n", id, id);
  for (int i = 0; i < count; i++) EMIT("%s = old%d_%d;\n", var_name(vars[i]), id, i);
  EMIT("for (;; i%d++) {\n%s", id, each);
  block(body);
  EMIT("if (i%d == stop%d) break;\n}\n}\nif (i%d == end%d) break;\ni%d++;\n}\n", id, id, id, id, id);
}

// ---------- Code that takes nothing away ----------

static Fn **calm_fns; // looked at now, and fine so far
static int calm_count, calm_cap;

static bool is_plain_value(const Type *t) { t = plain(t); return !is_counted(t) || is_text(t) || t->kind == TY_NULL; }

static bool is_calm(const Node *n);

static bool is_calm_fn(Fn *fn) {
  if (fn->calm) return fn->calm > 0;
  if (!fn->body || fn->library || fn->is_async || fn->has_yield || fn->is_page || fn->is_api || fn->is_view || fn->is_server || fn->is_short || fn->is_local || fn->is_socket || fn->queue || fn->capture_count || fn->result->kind == TY_EACH) return fn->calm = -1, false;
  int start = calm_count;
  fn->calm = 1; // it may call itself
  LIST_ADD(calm_fns, calm_count, calm_cap, fn);
  bool calm = is_calm(fn->body);
  if (!calm) {
    // The others may have been called fine only because this one was thought to be
    for (int i = start; i < calm_count; i++) calm_fns[i]->calm = 0;
    calm_count = start;
    fn->calm = -1;
  }
  if (!start) calm_count = 0;
  return calm;
}

static bool are_calm(Node *const *items, int from, int count) {
  for (int i = from; i < count; i++) if (!is_calm(items[i])) return false;
  return true;
}

// Can this never take an object out of a list, a field or a variable, or run other code of the program at the same time?
static bool is_calm(const Node *n) {
  if (!n) return true;
  switch (n->kind) {
    case N_INT: case N_FLOAT: case N_BOOL: case N_NULL: case N_TEXT: case N_TEMP: case N_BREAK: case N_CONTINUE: return true;
    case N_NAME: return !n->var->window;
    case N_STRING:
      for (int i = 0; i < n->item_count; i++) if (n->items[i]->kind != N_TEXT && (!is_plain_value(n->items[i]->type) || !is_calm(n->items[i]))) return false;
      return true;
    case N_NEGATE: case N_NOT: case N_CONVERT: case N_EXPR: case N_RETURN: return is_calm(n->a);
    case N_BINARY: return (is_null(n->a) || is_null(n->b) || (is_plain_value(n->a->type) && is_plain_value(n->b->type))) && is_calm(n->a) && is_calm(n->b);
    case N_FIELD: return !n->flag && !n->fn && is_calm(n->a);
    case N_INDEX: return is_calm(n->a) && is_calm(n->b);
    case N_IF: return is_calm(n->a) && is_calm(n->b) && is_calm(n->c);
    case N_BLOCK: return are_calm(n->items, 0, n->item_count);
    case N_LET: return n->op == LET_PLAIN && !n->var->window && is_calm(n->a);
    case N_WHILE: return is_calm(n->a) && is_calm(n->b);
    case N_FOR: return n->op != FOR_EACH && is_calm(n->a) && is_calm(n->b) && is_calm(n->by) && is_calm(n->c);
    case N_SET: return !is_counted(n->b->type) && (n->b->kind == N_NAME ? !n->b->var->window && !is_counted(n->b->var->type) : n->b->kind == N_FIELD && !n->b->flag && !n->b->method && is_calm(n->b->a)) && is_calm(n->a);
    case N_CALL:
      for (int i = 0; i < n->arg_count; i++) if (n->args[i].value && !is_calm(n->args[i].value)) return false;
      if (n->builtin) return n->builtin == B_DIV || n->builtin == B_TO_INT || n->builtin == B_TO_FLOAT || n->builtin == B_TO_DECIMAL || (n->builtin == B_PRINT && is_plain_value(n->args[0].value->type));
      return n->fn && !n->a && is_calm_fn(n->fn);
    default: return false;
  }
}

// let item = list[i], when the list keeps the item for the rest of this block. False: write it in the usual way.
static bool borrowed_line(Node *n, int at) {
  Node *let = n->items[at];
  if (let->kind != N_LET || let->op != LET_PLAIN || let->flag || let->var->kind != VAR_LET || let->var->window || let->var->sent || !is_counted(let->var->type)) return false;
  if (!may_group() || let->a->type != let->var->type || (let->a->kind != N_FIELD && let->a->kind != N_INDEX) || let->a->method || let->a->flag) return false;
  if (!is_calm(let->a) || !are_calm(n->items, at + 1, n->item_count)) return false;
  Value v = look(let->a);
  const char *end = v.owner == LOOSE || v.owner == STABLE ? "" : is_text(let->var->type) ? " AN_TEXT_NAME" : " AN_NAME";
  hand_over(v);
  EMIT("%s %s%s = %s;\n", c_type(let->var->type), var_name(let->var), end, v.c);
  return true;
}
