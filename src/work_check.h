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

static void check_ai_shares(void) {
  if (program->knows_loc.len) {
    here = file_of(program->knows_loc.pos);
    const Field *role = need_users(program->knows_loc) ? find_field(program->users->class, "role") : NULL;
    if (program->knows_role && program->users && (!role || role->type != &type_string || role->is_secret)) error_at(program->knows_loc, "Add to the class User: role: string = \"user\"", "`role(...)` in `knows` needs a field `role` of type `string` in `User`");
  }
  Loc loc = program->ai_shares_loc;
  if (!program->ai_shares[0] && !program->ai_shares[1]) return;
  here = file_of(loc.pos);
  if (!need_users(loc)) return;
  const Table *t = program->users;
  bool company = false, department = false;
  for (int i = 0; i < t->field_count; i++) company |= t->fields[i].is_company;
  for (int i = 0; i < t->class->field_count; i++) {
    const Field *f = t->class->fields[i];
    department |= (!strcmp(f->name, "department") && f->type == &type_string) || (!strcmp(f->name, "departmentId") && f->type == &type_int);
  }
  if (program->ai_shares[0] && !company) error_at(loc, "Give each user a company: table users of User { id: auto, companyId: company }", "`companyLimit` needs to know the company of each `User`");
  if (program->ai_shares[1] && !department) error_at(loc, "Add to the class User: department: string", "`departmentLimit` needs a field `department` of type `string` in `User`");
}

static void check_tasks(void) {
  check_ai_shares();
  for (int i = 0; i < program->route_count; i++) {
    const Route *r = program->routes[i];
    if (!r->second || r->is_second) continue;
    here = file_of(r->loc.pos);
    if (!need_users(r->second_loc)) continue;
    const Field *role = find_field(program->users->class, "role");
    if (!role || role->type != &type_string || role->is_secret) error_at(r->second_loc, "Add to the class User: role: string = \"user\"", "`approve by role(...)` needs a field `role` of type `string` in `User`");
  }
  bool logins = false;
  for (int i = 0; i < program->table_count; i++) logins |= !strcmp(program->tables[i]->class_name.name, "User");
  for (int i = 0; i < program->route_count; i++) {
    const Route *r = program->routes[i];
    if (!r->task) continue;
    here = file_of(r->loc.pos);
    if (r->robot) {
      if (!need_users(r->robot_loc)) continue;
      const Table *t = program->users;
      int email = -1;
      for (int k = 0; k < t->class->field_count; k++) if (!strcmp(t->class->fields[k]->name, "email") && t->class->fields[k]->type == &type_string) email = k;
      if (email < 0) error_at(r->robot_loc, "Add to the class User: email: string", "`as` finds the user by the email, but `User` has none");
      else program->login_email = email + 1;
    }
    if (r->when_row) {
      const Table *t = NULL;
      for (int k = 0; k < program->table_count; k++) if (!strcmp(program->tables[k]->class_name.name, r->when_row)) t = program->tables[k];
      if (!t) error_at(r->when_loc, "Write the name of a class with a table, like: when row Order", "There is no table of `%s`", r->when_row);
      else if (t->base_name.name) error_at(r->when_loc, NULL, "`when row` only works for a table in the main database");
    }
    if (!r->turns && (r->when_row || r->when_file)) {
      const Input *in = &r->fn->inputs[0];
      if (in->type != (r->when_row ? &type_int : &type_string)) error_at(in->loc, r->when_row ? "Write: (id: int)" : "Write: (path: string)", r->when_row ? "This input is the id of the new row, so it must be `int`" : "This input is the path of the new file, so it must be `string`");
    }
    if (logins && !r->fn->needs_user) error_at(r->fn->allow_loc, "Write: allow user, or: allow role(\"admin\")", "This program has logins, so a task cannot be for everybody");
    else if (r->is_timed && r->fn->needs_user && !r->robot) error_at(r->loc, "Add a user for this work, and write: as \"robot@shop.com\"", "`%s` starts by itself, so nobody is signed in. Say as which user it works", r->task);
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
