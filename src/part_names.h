// input("Search", bind: word, as: search), and then in an event: search.focus(). Part of check.c.
// Each name becomes a line `state search = false` at the top of the page or view: the server knows nothing about it,
// and in the browser it is a PartName, which finds the part that is on the page now.

#define PART_NAME_HELP "Write it like: input(\"Search\", bind: word, as: search), and in an event: search.focus()"

typedef struct { const char *name, *takes, *gives, *parts; } PartWork; // takes: i, f. gives: NULL for a function without a result, else a value: i, f, b
static const PartWork part_works[] = {
  {"focus", "", NULL, NULL}, {"select", "", NULL, " input textarea "}, {"scrollTo", "", NULL, NULL}, {"toTop", "", NULL, NULL}, {"toEnd", "", NULL, NULL}, {"fullScreen", "", NULL, NULL},
  {"open", "", NULL, " dialog dropdown accordion "}, {"close", "", NULL, " dialog dropdown accordion "},
  {"play", "", NULL, " video "}, {"pause", "", NULL, " video "}, {"volume", "i", NULL, " video "}, {"seek", "f", NULL, " video "},
  {"width", "", "i", NULL}, {"height", "", "i", NULL}, {"x", "", "i", NULL}, {"y", "", "i", NULL},
  {"isPlaying", "", "b", " video "}, {"time", "", "f", " video "}, {"length", "", "f", " video "},
};
#define PART_WORKS (int)(sizeof part_works / sizeof *part_works)

typedef struct { Node *lines[64]; int count; } PartNames;

static void find_part_names(Node *n, PartNames *all, bool in_loop) {
  if (!n || n->kind == N_LAMBDA) return;
  for (int i = 0; n->kind == N_CALL && n->name && find_screen_part(n->name) >= 0 && i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    if (!a->name || strcmp(a->name, "as")) continue;
    if (a->value->kind != N_NAME) { error_at(a->value->loc, PART_NAME_HELP, "`as` needs a new name"); continue; }
    if (in_loop) { error_at(a->loc, "Put the part in a `view`, and give it the name there. Then each one has its own.", "In a loop there would be many parts called `%s`", a->value->name); continue; }
    bool known = false;
    for (int k = 0; k < all->count; k++) if (!strcmp(all->lines[k]->name, a->value->name)) known = !strcmp(all->lines[k]->name2, n->name) ? true : (error_at(a->loc, "Give each part a name of its own.", "Two different parts are called `%s`", a->value->name), true);
    if (known || all->count == 64) continue;
    Node *line = new_node(N_LET, a->value->loc);
    line->op = LET_STATE, line->name = a->value->name, line->name2 = n->name;
    line->by = new_node(N_NULL, line->loc);
    line->a = new_node(N_BOOL, line->loc);
    all->lines[all->count++] = line;
  }
  bool loop = in_loop || n->kind == N_FOR || n->kind == N_WHILE;
  find_part_names(n->a, all, loop), find_part_names(n->b, all, loop), find_part_names(n->c, all, loop);
  for (int i = 0; i < n->item_count; i++) find_part_names(n->items[i], all, loop);
  for (int i = 0; i < n->arg_count; i++) if (n->args[i].value->kind == N_LAMBDA && n->args[i].value->fn->is_place) find_part_names(n->args[i].value->fn->body, all, loop);
  for (int i = 0; i < n->arm_count; i++) find_part_names(n->arms[i].body, all, loop);
}

static bool is_part_name(const Node *n) { return n->kind == N_LET && n->op == LET_STATE && n->by && n->by->kind == N_NULL && n->name2; }

static void add_part_names(Node *block) {
  PartNames all = {0};
  if (block->item_count && is_part_name(block->items[0])) return; // checked again
  find_part_names(block, &all, false);
  if (!all.count) return;
  if (program->window_count) { error_at(all.lines[0]->loc, "Change what the screen shows with a `state`.", "`as` works on websites, and not in apps yet"); return; }
  Node **items = mem(sizeof *items * (size_t)(block->item_count + all.count));
  memcpy(items, all.lines, sizeof *items * (size_t)all.count);
  memcpy(items + all.count, block->items, sizeof *items * (size_t)block->item_count);
  block->items = items, block->item_count += all.count;
}

static void check_part_name(Node *n) {
  n->a->type = &type_bool;
  n->var = declare(n->name, n->loc, &type_bool, VAR_STATE);
  n->var->follows = n->var->used = true;
  n->var->part = n->name2;
}

// search.focus(), film.volume(50), picture.width
static Type *check_part_work(Node *n, Var *var) {
  const PartWork *work = NULL;
  const char *best = NULL;
  int limit = 3;
  Buf all = {0};
  var->used = true;
  for (int i = 0; i < PART_WORKS; i++) {
    const PartWork *w = &part_works[i];
    if (w->parts && !strstr(w->parts, text_format(" %s ", var->part))) continue;
    if (!strcmp(w->name, n->name)) work = w;
    closer(n->name, w->name, &best, &limit);
    buf_format(&all, "%s%s%s", all.len ? ", " : "", w->name, w->gives ? "" : *w->takes ? "(...)" : "()");
  }
  Type *gives = !work ? &type_error : !work->gives ? &type_nothing : *work->gives == 'i' ? &type_int : *work->gives == 'f' ? &type_float : &type_bool;
  if (!work || (n->kind == N_METHOD) != !work->gives || n->flag || n->arg_count != (int)strlen(work->takes) || (n->arg_count && n->args[0].name)) {
    check_args_only(n);
    error_at(n->loc, !work && best ? text_format("Did you mean `%s`?", best) : work && !strcmp(work->name, "volume") ? "Write it like: film.volume(50), from 0 to 100" : work && !strcmp(work->name, "seek") ? "Write it like: film.seek(30.0), in seconds" : text_format("`%s` has: %s", var->part, all.data),
             work ? "`%s.%s` is not used correctly" : "`%s` has nothing called `%s`", var->name, n->name);
    return gives;
  }
  bool later = in_event();
  for (Fn *fn = current; fn; fn = fn->outer) if (fn->is_local) fn->changes = later = true;
  if (!later) error_at(n->loc, "Use it in an event, such as: button(\"Search\", onClick: () => search.focus())", "`%s.%s` cannot be used while the page is made", var->name, n->name);
  Node *name = new_node(N_NAME, n->loc);
  name->name = var->name, name->var = var, name->type = &type_bool;
  use_var(var);
  n->items = mem(sizeof *n->items * 2);
  n->items[0] = name, n->item_count = 1;
  if (n->arg_count) {
    Type *want = *work->takes == 'i' ? &type_int : &type_float;
    check_needed(n->args[0].value, want);
    require(n->args[0].value, want);
    n->items[n->item_count++] = n->args[0].value;
  }
  n->arg_count = 0;
  n->a = NULL;
  n->kind = N_SERVER;
  n->name = text_format("%s%s", work->gives ? "part_get " : "part_do ", work->name);
  return gives;
}
