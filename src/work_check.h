// Part of check.c: the steps of a task. What `let` makes at the top of a step can be used in the steps after it: it is saved
// in the database as JSON, but only when a later step really uses it. So a task goes on after a restart, also days later.

// A name from a step before this one
static void use_kept(Var *var) {
  if (!var->step || var->step == now_step || var->kept) return;
  const char *again = "Read it again in the step that needs it, for example from the database.";
  const Type *bad = has_error(var->type) ? NULL : not_for_json(var->type);
  const Field *hidden = bad || has_error(var->type) ? NULL : left_out_of_json(var->type);
  if (var->kind == VAR_VAR) error_at(var->loc, text_format("Put the last value into a `let`, like: let done = %s", var->name), "`%s` is a `var`, so a later step cannot use it", var->name);
  else if (bad) error_at(var->loc, bad->kind == TY_BYTES ? "Save the file first, and read it again in the later step." : again, "A later step uses `%s`, but `%s` cannot be saved until then", var->name, bad->name);
  else if (hidden) error_at(var->loc, again, "A later step uses `%s`, but the field `%s` of `%s` is %s, so it is not saved", var->name, hidden->name, hidden->class->name, hidden->is_secret ? "secret" : "private");
  else if (!has_error(var->type)) can_come_from_json(var->type, var->loc);
  var->kept = true;
}

static void check_step(Node *n) {
  Node *block = n->b;
  int start = name_count, count = 0;
  now_step = n, step_fn = current;
  for (int i = 0; i < block->item_count; i++) check_statement(block->items[i]);
  warn_never_runs(block);
  now_step = NULL;
  Var **mine = mem(sizeof *mine * (size_t)(block->item_count + 1));
  for (int i = 0; i < block->item_count; i++) {
    const Node *line = block->items[i];
    if (line->kind == N_LET && line->var && !line->op) mine[count++] = line->var, line->var->is_optional_name = true;
  }
  // They were used up to now, or are still used later. So only the others can be told to be useless
  end_names(start);
  for (int i = 0; i < count; i++) {
    Var *v = mine[i];
    v->step = n, v->is_optional_name = false;
    v->next = variables[v->place], variables[v->place] = v;
    LIST_ADD(names, name_count, name_cap, v);
  }
}

// monthReport.start(month: 3)
static Type *check_task_start(Node *n, Fn *job) {
  if (strcmp(n->name, "start") || n->kind != N_METHOD || n->flag) {
    check_args_only(n);
    error_at(n->loc, text_format("Start it like: let work = try await %s.start(...)", job->name), "`%s` is a task. It has only `start`", job->name);
    return &type_error;
  }
  if (!current) error_at(n->loc, NULL, "A task cannot be started in a default value");
  Fn *fn = job->starts;
  n->kind = N_CALL;
  n->a = NULL;
  n->fn = fn;
  takes_time(n, text_format("%s.start", job->name));
  check_inputs(n, fn);
  can_fail(n, text_format("`%s.start`", job->name));
  return fn->result;
}
