// Faster C code for work with `float` and with objects. Part of generate.c.
//
// 1. A result with `float` that is too big stops the program, so every result is looked at. Most results show it when one
//    before them was too big: that one stays infinite, or becomes no number at all, through + - * and at the top of a
//    division. So lines that belong together get one look, before anything is stored in an object. Only when it finds
//    something, each result is looked at in order, for the right line and message.
// 2. A loop with only such lines looks once for 256 turns. When it finds something, these turns run again, with all looks.
// 3. A longer piece, which stores in objects or calls small functions with only `float`, runs quickly and gets one look at its
//    end. It stores after that. When the look finds something, the piece runs again in the usual way, with all looks. That also
//    happens when two names are the same object, and one is read after the other was changed.
// 4. `let item = list[i]` does not count the object, when nothing in the rest of the block can take it out of the list.
// 6. A loop that only calculates list[i] from other places [i] works on 64 numbers at once. See "Many numbers at once".
// 5. In `for i in 0..list.length - 1`, list[i] needs no check, when nothing in the loop can make the list shorter.

// ---------- Lines with float ----------

typedef struct {
  const char *c, *zero; // the C variable, and C that says if it was divided by zero
  int line;
  bool shown; // a later result shows it too
} Look;

#define MOST_LOOKS 64
static struct {
  bool on, silent; // silent: the loop looks later
  bool trial;      // way 3
  Look looks[MOST_LOOKS];
  int count, made; // made: the look of the last calculation, or -1
  struct { const char *place, *c, *name; const Var *of; } stores[MOST_LOOKS];
  int store_count;
  struct { const Var *var; int look; } vars[3 * MOST_LOOKS]; // which look a variable has now
  int var_count;
  struct { const Node *call; int look; } calls[MOST_LOOKS];
  int call_count;
  const char *bad; // C: where quick functions add what nobody else would see
} group;
static bool quick_calls; // may is_float_work find calls of quick functions?
static bool is_quick_call(const Node *n, int *count);

static bool looks_later(void) { return group.on; }
static bool in_trial(void) { return group.trial; }

// The value of a field that is not stored yet, or NULL
static const char *waiting(const Node *n) {
  if (n->kind != N_FIELD || n->a->kind != N_NAME) return NULL;
  for (int i = group.store_count; i--;) if (group.stores[i].of == n->a->var && !strcmp(group.stores[i].name, n->name)) return group.stores[i].c;
  return NULL;
}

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
    case N_CALL: return is_whole_float(n) || (quick_calls && is_quick_call(n, count));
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
static const Var *group_old; // the variable of the line x += 1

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
  for (int i = 0; n->kind == N_CALL && i < group.call_count; i++) if (group.calls[i].call == n) look = group.calls[i].look;
  if (look >= 0) group.looks[look].shown = true;
}

// In a trial, also a part of a line has its own look, such as the lower side of a division
static void shows_parts(const Node *n) { if (group.trial && !group.silent) mark_shown(n, group_old); }

static void float_line(Node *n) {
  Node *place = n->kind == N_SET ? n->b : NULL;
  group_old = place && place->kind == N_NAME ? place->var : NULL;
  int count = 0;
  is_float_work(n->a, &count);
  bool wait = place && place->kind == N_FIELD;
  if (group.trial) {} // waiting() knows the values
  else if (reads_stored(n->a) || (wait && reads_stored(place)) || group.count + count > 24 || group.store_count == 24 || group.var_count + count + 4 > 24) end_group();
  const Var *old = place && place->kind == N_NAME ? place->var : NULL;
  const char *to = wait ? field_place(look(place->a).c, place->a->type->class, place->name) : NULL;
  if (n->kind == N_SET && n->c) {
    const char *before = new_name();
    EMIT("double %s = %s;\n", before, !wait ? var_name(old) : group.trial && waiting(place) ? waiting(place) : to);
    n->c->name = before;
  }
  group.made = -1;
  Value v = value(n->a);
  int made = group.made;
  const Node *top = n->a;
  while (top->kind == N_NEGATE) top = top->a;
  if (made >= 0 && !(top->kind == N_CALL && !top->builtin)) mark_shown(n->a, old); // `made` is the look of the call itself
  if (n->a->kind == N_NAME && !group.silent) { // let y = x: the same result under a second name
    made = *look_of(n->a->var);
    if (made >= 0) group.looks[made].shown = false;
  }
  if (wait) {
    group.stores[group.store_count].of = place->a->var;
    group.stores[group.store_count].place = to;
    group.stores[group.store_count].name = place->name;
    group.stores[group.store_count++].c = v.c;
    return;
  }
  if (n->kind == N_LET && !group.trial) declare(n->var, v.c);
  else EMIT("%s = %s;\n", var_name(n->kind == N_LET ? n->var : old), v.c);
  if (!group.silent) *look_of(n->kind == N_LET ? n->var : old) = made;
}

// The sum of what nobody else shows, in pairs: (a + b) + (c + d). So the processor can add at the same time.
static void emit_sum(const char **all, int count) {
  if (count < 2) {
    EMIT("%s", count ? all[0] : "0.0");
    return;
  }
  EMIT("(");
  emit_sum(all, count / 2);
  EMIT(" + ");
  emit_sum(all + count / 2, count - count / 2);
  EMIT(")");
}

static void emit_hidden(void) {
  const char *all[MOST_LOOKS + 1];
  int count = 0;
  for (int i = 0; i < group.count; i++) if (!group.looks[i].shown) all[count++] = group.looks[i].c;
  if (group.bad) all[count++] = group.bad;
  emit_sum(all, count);
}

// Fields that were changed before in the piece, and are read now
typedef struct { const Node *stored[24], *one[8], *other[8]; int count, pairs; bool again, many; } Changed;

static void find_changed(const Node *n, Changed *all) {
  for (int i = 0; n->kind == N_FIELD && i < all->count; i++) {
    if (strcmp(all->stored[i]->name, n->name)) continue;
    all->again = true;
    const Node *one = all->stored[i]->a, *other = n->a;
    bool known = one->var == other->var;
    for (int k = 0; k < all->pairs; k++) known |= all->one[k]->var == one->var && all->other[k]->var == other->var;
    if (known) continue;
    if (all->pairs == 8) all->many = true;
    else all->one[all->pairs] = one, all->other[all->pairs++] = other;
  }
  if (n->kind == N_NEGATE || n->kind == N_BINARY) find_changed(n->a, all);
  if (n->kind == N_BINARY) find_changed(n->b, all);
  for (int i = 0; n->kind == N_CALL && i < n->arg_count; i++) find_changed(n->args[i].value, all);
}

static bool calls_quick(const Node *n) {
  if (n->kind == N_NEGATE) return calls_quick(n->a);
  return (n->kind == N_CALL && !n->builtin) || (n->kind == N_BINARY && (calls_quick(n->a) || calls_quick(n->b)));
}

// Way 3. Gives how many lines it wrote, and 0 when the piece is short or needs no trial.
static int trial(Node *n, int from) {
  enum { MOST_LINES = 24, MOST_WORK = 40 };
  Changed all = {0};
  int end = from, count = 0;
  bool calls = false;
  quick_calls = true;
  for (int work; end < n->item_count && end - from < MOST_LINES; end++, count += work) {
    Node *line = n->items[end];
    if (work = 0, !is_float_line(line, &work) || count + work > MOST_WORK) break;
    calls |= calls_quick(line->a);
    bool field = line->kind == N_SET && line->b->kind == N_FIELD;
    find_changed(line->a, &all);
    if (field && line->c) find_changed(line->b, &all);
    if (field) all.stored[all.count++] = line->b;
  }
  quick_calls = false;
  if ((!calls && !all.again) || all.many || count < 3) return 0;
  memset(&group, 0, sizeof group);
  for (int i = from; i < end; i++) if (n->items[i]->kind == N_LET) EMIT("double %s;\n", var_name(n->items[i]->var));
  EMIT("{\n");
  const Var *saved[MOST_LINES];
  const char *old[MOST_LINES];
  int saved_count = 0;
  for (int i = from; i < end; i++) {
    const Node *line = n->items[i];
    if (line->kind != N_SET || line->b->kind != N_NAME) continue;
    bool known = false;
    for (int k = 0; k < saved_count; k++) known |= saved[k] == line->b->var;
    for (int k = from; k < i; k++) known |= n->items[k]->kind == N_LET && n->items[k]->var == line->b->var;
    if (known) continue;
    saved[saved_count] = line->b->var;
    EMIT("double %s = %s;\n", old[saved_count++] = new_name(), var_name(line->b->var));
  }
  const char *fine = new_name();
  EMIT("bool %s = false;\n", fine);
  if (all.pairs) EMIT("if (");
  for (int i = 0; i < all.pairs; i++) EMIT("%s%s != %s", i ? " && " : "", look((Node *)all.one[i]).c, look((Node *)all.other[i]).c);
  EMIT(all.pairs ? ") {\n" : "{\n");
  if (calls) EMIT("double %s = -0.0;\n", group.bad = new_name());
  group.on = group.trial = true;
  for (int i = from; i < end; i++) float_line(n->items[i]);
  EMIT("%s = !AN_NOT_REAL(", fine);
  emit_hidden();
  EMIT(");\nif (%s) {\n", fine);
  for (int i = 0; i < group.store_count; i++) EMIT("%s = %s;\n", group.stores[i].place, group.stores[i].c);
  EMIT("}\n}\nif (__builtin_expect(!%s, 0)) {\n", fine);
  for (int i = 0; i < saved_count; i++) EMIT("%s = %s;\n", var_name(saved[i]), old[i]);
  memset(&group, 0, sizeof group);
  for (int i = from; i < end; i++) {
    Node *line = n->items[i];
    if (line->kind == N_LET) EMIT("%s = %s;\n", var_name(line->var), value(line->a).c);
    else statement(line);
  }
  EMIT("}\n}\n");
  return end - from;
}

// Writes the lines with float that start here. Gives how many, and 0 when a group makes no sense.
static int float_lines(Node *n, int from) {
  if (group.on || !may_group()) return 0;
  int tried = trial(n, from);
  if (tried) return tried;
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

// ---------- Quick functions ----------

// A quick function only calculates with `float`: fn root(x: float): float { }. Besides the usual one it gets a second one
// without looks, for way 3. That one adds to `*bad` what its result does not show. It starts as -0.0, because gcc leaves
// out x + -0.0, but not x + 0.0.

static bool is_made_in(const Var *var, const Node *body, int before) {
  for (int i = 0; i < before; i++) if (body->items[i]->kind == N_LET && body->items[i]->var == var) return true;
  return false;
}

static bool quick_loop(const Node *n, const Var **vars, int *count, int64_t *turns) {
  if (n->kind != N_FOR || n->op != FOR_RANGE || n->by || n->a->kind != N_INT || n->b->kind != N_INT) return false;
  if (n->a->name[strspn(n->a->name, "0123456789")] || n->b->name[strspn(n->b->name, "0123456789")]) return false;
  *turns = strtoll(n->b->name, NULL, 10) - strtoll(n->a->name, NULL, 10) + 1;
  return strlen(n->a->name) < 9 && strlen(n->b->name) < 9 && *turns > 0 && *turns <= 256 && (*count = float_loop_vars(n->c, vars)) > 0;
}

static bool is_quick(Fn *fn) {
  if (fn->quick) return fn->quick > 0;
  fn->quick = -1; // also when it calls itself
  if (!fn->body || !fn->name || fn->library || fn->is_async || fn->has_yield || fn->fails || fn->is_page || fn->is_api || fn->is_view || fn->is_server || fn->is_short || fn->is_local || fn->is_socket || fn->is_test || fn->class || fn->queue || fn->capture_count) return false;
  if (fn->result->kind != TY_FLOAT || fn->input_count > 8 || fn->body->item_count > 16 || fn->body->item_count < 1) return false;
  for (int i = 0; i < fn->input_count; i++) if (fn->inputs[i].type->kind != TY_FLOAT || fn->inputs[i].var->window || fn->inputs[i].var->sent) return false;
  const Node *body = fn->body;
  int work = 0, last = body->item_count - 1;
  bool good = true, before = quick_calls;
  quick_calls = true;
  for (int i = 0; good && i < last; i++) {
    const Node *line = body->items[i];
    const Var *vars[FLOAT_VARS];
    int count = 0;
    int64_t turns;
    quick_calls = false;
    bool is_loop = quick_loop(line, vars, &count, &turns);
    quick_calls = true;
    if (is_loop) {
      work += count;
      for (int k = 0; k < count; k++) good &= is_made_in(vars[k], body, i);
    } else good = is_float_line(line, &work) && (line->kind == N_LET || (line->b->kind == N_NAME && is_made_in(line->b->var, body, i)));
  }
  good = good && body->items[last]->kind == N_RETURN && body->items[last]->a && is_float_work(body->items[last]->a, &work) && work + fn->input_count <= 40;
  quick_calls = before;
  return good && (fn->quick = 1);
}

static bool is_quick_call(const Node *n, int *count) {
  if (n->builtin || n->a || !n->fn || n->arg_count != n->fn->input_count || !is_quick(n->fn)) return false;
  for (int i = 0; i < n->arg_count; i++) if (!n->args[i].value || n->args[i].is_packed || !is_float_work(n->args[i].value, count)) return false;
  return *count += 2, true;
}

static Value quick_call(const Node *n) {
  const char *inputs[8] = {0};
  for (int i = 0; i < n->arg_count; i++) {
    group.made = -1;
    inputs[n->args[i].input] = value(n->args[i].value).c;
    if (group.made >= 0) group.looks[group.made].shown = true; // the function looks at what it gets
    mark_shown(n->args[i].value, NULL);
  }
  const char *name = new_name();
  EMIT("double %s = q%s(", name, own_name(n->fn));
  for (int i = 0; i < n->arg_count; i++) EMIT("%s, ", inputs[i]);
  EMIT("&%s);\n", group.bad);
  look_later(name, 0, "0");
  group.calls[group.call_count].call = n;
  group.calls[group.call_count++].look = group.made;
  return (Value){name, PLAIN};
}

static void quick_start(const Fn *fn) {
  EMIT("static inline double q%s(", own_name(fn));
  for (int i = 0; i < fn->input_count; i++) EMIT("double %s, ", var_name(fn->inputs[i].var));
  EMIT("double *bad)");
}

static void quick_function(const Fn *fn) {
  start_code(fn, fn->result);
  EMIT("\n");
  quick_start(fn);
  EMIT(" {\ndouble more = -0.0;\n");
  memset(&group, 0, sizeof group);
  group.on = group.trial = true;
  group.bad = "more";
  for (int i = 0; i < fn->input_count; i++) {
    look_later(var_name(fn->inputs[i].var), 0, "0");
    *look_of(fn->inputs[i].var) = group.made;
  }
  const Node *body = fn->body;
  int last = body->item_count - 1;
  for (int i = 0; i < last; i++) {
    Node *line = body->items[i];
    const Var *vars[FLOAT_VARS];
    int count, id;
    int64_t turns;
    if (line->kind != N_FOR) {
      if (line->kind == N_LET) EMIT("double %s;\n", var_name(line->var));
      float_line(line);
      continue;
    }
    quick_loop(line, vars, &count, &turns);
    id = next_id++;
    if (turns <= 16) EMIT("#pragma GCC unroll 16\n");
    EMIT("for (int64_t i%d = %s; i%d <= %s; i%d++) {\nint64_t %s = i%d;\n(void)%s;\n", id, line->a->name, id, line->b->name, id, var_name(line->var), id, var_name(line->var));
    group.silent = true;
    block(line->c);
    group.silent = false;
    EMIT("}\n");
    if (count == 1) mark_shown(&(Node){.kind = N_NAME, .var = (Var *)vars[0]}, NULL); // its last value shows the one from before
    for (int k = 0; k < count; k++) {
      const char *now = new_name();
      EMIT("double %s = %s;\n", now, var_name(vars[k]));
      look_later(now, 0, "0");
      *look_of(vars[k]) = group.made;
    }
  }
  group.made = -1;
  const Node *result = body->items[last]->a;
  Value v = value((Node *)result);
  if (group.made >= 0) group.looks[group.made].shown = true; // the caller looks at the result
  mark_shown(result, NULL);
  EMIT("*bad += ");
  emit_hidden();
  EMIT(";\nreturn %s;\n}\n", v.c);
  memset(&group, 0, sizeof group);
}

static void quick_functions(const Program *p) {
  if (is_debug) return;
  for (int i = 0; i < p->fn_count; i++) if (is_quick(p->fns[i])) quick_start(p->fns[i]), EMIT(";\n");
  for (int i = 0; i < p->fn_count; i++) if (is_quick(p->fns[i])) quick_function(p->fns[i]);
}

// ---------- Places that are always right ----------

typedef struct { const Var *list, *i; } Sure;
static Sure *sure;
static int sure_count, sure_cap;

static bool is_sure(const Node *list, const Node *i) {
  if (list->kind != N_NAME || i->kind != N_NAME) return false;
  for (int k = 0; k < sure_count; k++) if (sure[k].list == list->var && sure[k].i == i->var) return true;
  return false;
}

// name.length of a list or bytes
static bool is_length(const Node *n) {
  return n->kind == N_FIELD && (n->method == M_LIST_LENGTH || n->method == M_BYTES_LENGTH) && n->a && n->a->kind == N_NAME && !n->a->var->window;
}

// Is the variable only read by its places and its length, and set by its places? What is not known here gives false.
static bool keeps_length(const Node *n, const Var *var) {
  if (!n) return true;
  switch (n->kind) {
    case N_INT: case N_FLOAT: case N_BOOL: case N_NULL: case N_TEXT: case N_TEMP: case N_BREAK: case N_CONTINUE: return true;
    case N_NAME: return n->var != var && !n->var->window;
    case N_STRING: case N_BLOCK:
      for (int i = 0; i < n->item_count; i++) if (!keeps_length(n->items[i], var)) return false;
      return true;
    case N_INDEX: return (n->a->kind == N_NAME && n->a->var == var ? true : keeps_length(n->a, var)) && keeps_length(n->b, var);
    case N_NEGATE: case N_NOT: case N_CONVERT: case N_EXPR: case N_RETURN: return keeps_length(n->a, var);
    case N_BINARY: case N_WHILE: return keeps_length(n->a, var) && keeps_length(n->b, var);
    case N_FIELD:
      if (n->method) return is_length(n);
      return !n->flag && !n->fn && keeps_length(n->a, var);
    case N_IF: return keeps_length(n->a, var) && keeps_length(n->b, var) && keeps_length(n->c, var);
    case N_LET: return n->op == LET_PLAIN && !n->var->window && keeps_length(n->a, var);
    case N_FOR: return n->op != FOR_EACH && keeps_length(n->a, var) && keeps_length(n->b, var) && keeps_length(n->by, var) && keeps_length(n->c, var);
    case N_SET: return keeps_length(n->a, var) && keeps_length(n->b, var);
    case N_CALL:
      if (n->a || !(n->fn || n->builtin == B_DIV || n->builtin == B_TO_INT || n->builtin == B_TO_FLOAT || n->builtin == B_PRINT) || (n->fn && n->fn->library)) return false;
      for (int i = 0; i < n->arg_count; i++) if (!keeps_length(n->args[i].value, var)) return false;
      return true;
    default: return false;
  }
}

// for i in 0..list.length - 1
static void sure_loop(const Node *n) {
  if (n->by || n->a->kind != N_INT || n->var->kind == VAR_VAR || n->b->kind != N_BINARY || n->b->op != '-' || n->b->b->kind != N_INT || n->b->b->name[0] < '1' || n->b->b->name[0] > '9') return;
  const Node *length = n->b->a;
  if (!is_length(length)) return;
  const Var *list = length->a->var;
  if (list->window || list->sent || (list->type->kind != TY_LIST && list->type->kind != TY_BYTES)) return;
  if (list->kind == VAR_VAR ? list->owner != current || !keeps_length(n->c, list) : list->kind != VAR_LET && list->kind != VAR_INPUT && list->kind != VAR_LOOP) return;
  LIST_ADD(sure, sure_count, sure_cap, ((Sure){list, n->var}));
}

// ---------- Many numbers at once ----------

// for i in 0..n { out[i] = a[i] * by + b[i] }: the lists are looked at once, and then the processor works on 64 numbers at a time.
// When a result is too big, the usual loop does these 64 again, so the message and the line are the same.
// The place can also be `row * size + i`, when nothing in it changes in the loop.
#define WIDE_LISTS 8
typedef struct { const Var *lists[WIDE_LISTS]; const Node *bases[WIDE_LISTS]; bool written[WIDE_LISTS], read[WIDE_LISTS]; int count, id; const Var *i; const Node *target; } Wide;

// A whole number that is the same in each turn: the loop stores only in lists of float.
static bool is_wide_base(const Wide *w, const Node *n) {
  if (n->type->kind != TY_INT) return false;
  if (n->kind == N_NAME) return n->var != w->i && n->var->type->kind == TY_INT && !n->var->window && !n->var->sent;
  return n->kind == N_INT || (n->kind == N_BINARY && (n->op == '+' || n->op == '-' || n->op == '*') && is_wide_base(w, n->a) && is_wide_base(w, n->b));
}
static bool is_same_base(const Node *a, const Node *b) {
  if (!a || !b) return a == b;
  if (a->kind != b->kind) return false;
  if (a->kind == N_NAME) return a->var == b->var;
  if (a->kind == N_INT) return !strcmp(value((Node *)a).c, value((Node *)b).c);
  return a->op == b->op && is_same_base(a->a, b->a) && is_same_base(a->b, b->b);
}
static const char *wide_base(const Node *n) { // C for it. `far` says that a step was too big
  if (n->kind != N_BINARY) return value((Node *)n).c;
  const char *a = wide_base(n->a), *b = wide_base(n->b), *name = new_name();
  EMIT("int64_t %s;\nfar |= __builtin_%s_overflow(%s, %s, &%s);\n", name, n->op == '+' ? "add" : n->op == '-' ? "sub" : "mul", a, b, name);
  return name;
}

static int wide_list(Wide *w, const Node *n) { // list[i] or list[base + i], or -1
  if (n->kind != N_INDEX || n->c || n->a->kind != N_NAME) return -1;
  const Node *at = n->b, *base = NULL;
  if (at->kind == N_BINARY && at->op == '+') {
    bool first = at->a->kind == N_NAME && at->a->var == w->i;
    base = first ? at->b : at->a;
    at = first ? at->a : at->b;
    if (!is_wide_base(w, base)) return -1;
  }
  if (at->kind != N_NAME || at->var != w->i) return -1;
  const Var *list = n->a->var;
  if (list->type->kind != TY_LIST || n->a->type != list->type || list->type->item->kind != TY_FLOAT || list->window || list->sent) return -1;
  for (int k = 0; k < w->count; k++) if (w->lists[k] == list && is_same_base(w->bases[k], base)) return k;
  if (w->count == WIDE_LISTS) return -1;
  w->lists[w->count] = list;
  w->bases[w->count] = base;
  w->written[w->count] = w->read[w->count] = false;
  return w->count++;
}

static bool wide_work(Wide *w, const Node *n) {
  if (n->type->kind != TY_FLOAT) return false;
  switch (n->kind) {
    case N_FLOAT: case N_INT: return true;
    case N_TEMP: return !n->c;
    case N_NAME: return is_float_name(n);
    case N_CALL: return is_whole_float(n);
    case N_INDEX: {
      int k = wide_list(w, n);
      if (k >= 0) w->read[k] = true;
      return k >= 0;
    }
    case N_NEGATE: return wide_work(w, n->a);
    // What divides must be a stored number: too big would not be seen in the result.
    case N_BINARY: return n->op < 128 && strchr("+-*/", n->op) && (n->op != '/' || (n->b->kind != N_BINARY && n->b->kind != N_NEGATE)) && wide_work(w, n->a) && wide_work(w, n->b);
    default: return false;
  }
}

static const char *wide_text(const Wide *w, const Node *n) {
  switch (n->kind) {
    case N_FLOAT: case N_INT: return number(n);
    case N_TEMP: return wide_text(w, w->target);
    case N_NAME: return var_name(n->var);
    case N_CALL: return n->args[0].value->var == w->i ? text_format("(double)(i%d + k)", w->id) : text_format("(double)%s", var_name(n->args[0].value->var));
    case N_INDEX:
      return text_format("(double)w%d_%d[k]", w->id, wide_list((Wide *)w, n)); // it is in there already
    case N_NEGATE: return text_format("(-%s)", wide_text(w, n->a));
    default: return text_format("(%s %c %s)", wide_text(w, n->a), n->op, wide_text(w, n->b));
  }
}

// Stands before the usual loop from i to end, which does what is left.
static void wide_loop(const Node *n, int id) {
  Wide w = {.i = n->var, .id = id};
  const Node *body = n->c;
  if (n->by || !may_group() || body->kind != N_BLOCK || !body->item_count || body->item_count > WIDE_LISTS) return;
  for (int i = 0; i < body->item_count; i++) {
    const Node *line = body->items[i];
    if (line->kind != N_SET || line->b->kind != N_INDEX) return;
    int k = wide_list(&w, line->b);
    if (k < 0 || w.written[k] || !wide_work(&w, line->a)) return;
    w.written[k] = true;
    if (line->c) w.read[k] = true;
  }
  bool has_base = false;
  for (int k = 0; k < w.count; k++) {
    if (w.bases[k]) has_base = true;
    for (int o = 0; o < k; o++) if (w.lists[o] == w.lists[k] && (w.written[o] || w.written[k])) return; // one turn could read what another one stores
  }
  EMIT("if (i%d >= 0 && end%d - i%d >= 63", id, id, id);
  for (int k = 0; k < w.count; k++) if (!w.bases[k]) EMIT(" && end%d < %s->len", id, var_name(w.lists[k]));
  EMIT(") {\n");
  if (has_base) {
    const char *bases[WIDE_LISTS] = {0};
    EMIT("bool far = false;\n");
    for (int k = 0; k < w.count; k++) if (w.bases[k]) bases[k] = wide_base(w.bases[k]);
    for (int k = 0; k < w.count; k++) if (bases[k]) EMIT("int64_t b%d_%d = %s;\n", id, k, bases[k]);
    EMIT("if (!far");
    for (int k = 0; k < w.count; k++) if (bases[k]) EMIT(" && b%d_%d >= 0 && b%d_%d <= %s->len && end%d < %s->len - b%d_%d", id, k, id, k, var_name(w.lists[k]), id, var_name(w.lists[k]), id, k);
    EMIT(") {\n");
  }
  for (int k = 0; k < w.count; k++) if (w.written[k]) EMIT("an_own_list(&%s);\n", var_name(w.lists[k]));
  EMIT("for (; end%d - i%d >= 63; i%d += 64) {\n", id, id, id);
  for (int k = 0; k < w.count; k++) {
    const char *type = item_type(w.lists[k]->type);
    EMIT("%s%s *restrict w%d_%d = (%s *)%s->data + i%d%s;\n", w.written[k] ? "" : "const ", type, id, k, type, var_name(w.lists[k]), id, w.bases[k] ? text_format(" + b%d_%d", id, k) : "");
    if (w.written[k] && w.read[k]) EMIT("%s old%d_%d[64];\nmemcpy(old%d_%d, w%d_%d, sizeof old%d_%d);\n", type, id, k, id, k, id, k, id, k);
  }
  EMIT("#pragma GCC ivdep\nfor (int k = 0; k < 64; k++) {\n");
  for (int i = 0; i < body->item_count; i++) {
    const Node *line = body->items[i];
    w.target = line->b;
    int k = wide_list(&w, line->b);
    EMIT("w%d_%d[k] = (%s)%s;\n", id, k, item_type(line->b->a->type), wide_text(&w, line->a));
  }
  EMIT("}\nif (");
  const char *or = "";
  for (int k = 0; k < w.count; k++) if (w.written[k]) EMIT("%san_not_real_64%s(w%d_%d)", or, w.lists[k]->type->small ? "f" : "", id, k), or = " | ";
  EMIT(") {\n");
  for (int k = 0; k < w.count; k++) if (w.written[k] && w.read[k]) EMIT("memcpy(w%d_%d, old%d_%d, sizeof old%d_%d);\n", id, k, id, k, id, k);
  EMIT("break;\n}\nan_tick(%d);\n}\n}\n%s", place_of(n->loc.pos), has_base ? "}\n" : "");
}

// ---------- Code that takes nothing away ----------

static Fn **calm_fns; // looked at now, and fine so far
static int calm_count, calm_cap;

static bool is_plain_value(const Type *t) { t = plain(t); return !is_counted(t) || is_text(t) || t->kind == TY_NULL; }

static bool is_calm(const Node *n);
static const Fn *quiet_look; // is_calm looks for this function, whose own names may get another object

static bool is_calm_fn(Fn *fn) {
  if (fn->calm) return fn->calm > 0;
  if (!fn->body || fn->library || fn->is_async || fn->has_yield || fn->is_page || fn->is_api || fn->is_view || fn->is_server || fn->is_short || fn->is_local || fn->is_socket || fn->queue || fn->capture_count || fn->result->kind == TY_EACH) return fn->calm = -1, false;
  int start = calm_count;
  fn->calm = 1; // it may call itself
  LIST_ADD(calm_fns, calm_count, calm_cap, fn);
  const Fn *outer = quiet_look;
  quiet_look = NULL;
  bool calm = is_calm(fn->body);
  quiet_look = outer;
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
    case N_SET:
      if (quiet_look && !n->c && n->b->kind == N_NAME && n->b->var->kind == VAR_VAR && n->b->var->owner == quiet_look && !n->b->var->window && !n->b->var->sent) return is_calm(n->a);
      return !is_counted(n->b->type) && (n->b->kind == N_NAME ? !n->b->var->window && !is_counted(n->b->var->type) : n->b->kind == N_FIELD && !n->b->flag && !n->b->method && is_calm(n->b->a)) && is_calm(n->a);
    case N_CALL:
      for (int i = 0; i < n->arg_count; i++) if (n->args[i].value && !is_calm(n->args[i].value)) return false;
      if (n->builtin) return n->builtin == B_DIV || n->builtin == B_TO_INT || n->builtin == B_TO_FLOAT || n->builtin == B_TO_DECIMAL || (n->builtin == B_PRINT && is_plain_value(n->args[0].value->type));
      return n->fn && !n->a && is_calm_fn(n->fn);
    case N_LIBRARY: // math.max(a, b)
      if (strcmp(n->lib->on, "math")) return false;
      for (int i = 0; i < n->arg_count; i++) if (n->args[i].value && !is_calm(n->args[i].value)) return false;
      return true;
    default: return false;
  }
}

// Does this code make no text and no object, so that all it sees belongs to somebody else?
static bool makes_nothing(const Node *n) {
  if (!n) return true;
  if (n->type && is_counted(n->type)) switch (n->kind) {
    case N_NAME: case N_NULL: case N_TEXT: return true;
    case N_FIELD: if (n->flag || n->method || n->fn) return false; break;
    case N_INDEX: case N_IF: break;
    case N_CONVERT: if (!n->a || !n->a->type || (n->a->type->kind != TY_NULL && plain(n->a->type) != plain(n->type))) return false; break; // Node to Node?
    case N_SET: case N_LET: case N_BLOCK: case N_EXPR: break;
    default: return false;
  }
  if (n->kind == N_CALL && n->builtin == B_PRINT) return false; // it makes a text
  if (n->kind == N_FIELD && n->method && n->method != M_TEXT_LENGTH && n->method != M_LIST_LENGTH && n->method != M_BYTES_LENGTH && n->method != M_MAP_LENGTH) return false;
  if (n->kind == N_STRING || n->kind == N_RETURN) return n->kind == N_RETURN && (!n->a || !is_counted(n->a->type)) && makes_nothing(n->a);
  if (!makes_nothing(n->a) || !makes_nothing(n->b) || !makes_nothing(n->c) || !makes_nothing(n->by)) return false;
  for (int i = 0; i < n->item_count; i++) if (!makes_nothing(n->items[i])) return false;
  for (int i = 0; i < n->arg_count; i++) if (!makes_nothing(n->args[i].value)) return false;
  return true;
}

// A function that only walks through objects, such as a search in a tree. The caller keeps the first one, each object keeps the next, and nothing here takes
// one away. So no object needs to be counted in it.
static bool is_quiet_fn(const Fn *fn) {
  if (is_debug || !may_group() || is_counted(fn->result) || fn->fails || !fn->body || fn->library || fn->is_async || fn->has_yield || fn->is_page || fn->is_api || fn->is_view || fn->is_server || fn->is_short || fn->is_local || fn->is_socket || fn->queue || fn->capture_count || fn->result->kind == TY_EACH) return false;
  quiet_look = fn;
  bool calm = is_calm(fn->body) && makes_nothing(fn->body);
  quiet_look = NULL;
  return calm;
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
