// offline fn save(note: Note) fails allow user { }. Part of check.c.
// When an input is a row of a table, the server compares the row with what the visitor saw. For that, this makes a
// function that gives the row as it is now: return try await db.one<Note>(note.id)

static Fn *row_now(const Route *r, int input, const Table *t) {
  Fn *fn = mem(sizeof *fn);
  Loc loc = r->fn->inputs[input].loc;
  *fn = *r->fn;
  fn->name = text_format("%s_now_", r->fn->name);
  fn->is_offline = false, fn->is_exported = false;
  fn->inputs = mem(sizeof *fn->inputs * (size_t)(fn->input_count + 1));
  for (int i = 0; i < fn->input_count; i++) fn->inputs[i] = r->fn->inputs[i], fn->inputs[i].rules = NULL;
  fn->result = optional_of(t->class->type);
  Node *db = new_node(N_NAME, loc), *one = new_node(N_METHOD, loc), *row = new_node(N_NAME, loc), *id = new_node(N_FIELD, loc), *wait = new_node(N_AWAIT, loc), *can = new_node(N_TRY, loc), *back = new_node(N_RETURN, loc);
  db->name = "db", one->name = "one", one->a = db, one->loc2 = loc, one->declared = t->class->type;
  row->name = fn->inputs[input].name;
  id->name = t->class->fields[t->auto_field]->name, id->loc2 = loc, id->a = row;
  give_arg(one, NULL, id);
  wait->a = one, can->a = wait, back->a = can;
  fn->body = new_node(N_BLOCK, loc);
  fn->body->items = mem(sizeof(Node *)), fn->body->items[fn->body->item_count++] = back;
  LIST_ADD(program->fns, program->fn_count, program->fn_cap, fn);
  return fn;
}

static void check_offline_fns(void) {
  for (int i = 0; i < program->route_count; i++) {
    Route *r = program->routes[i];
    if (!r->fn->is_offline || r->fn->asks) continue;
    if (!program->table_count) { error_at(r->fn->loc, "Add a table, like: table notes of Note { id: auto }", "An `offline fn` saves in the database, and this program has none"); continue; }
    r->row_input = -1;
    for (int k = 0; k < r->fn->input_count; k++) {
      const Input *in = &r->fn->inputs[k];
      const Type *t = in->type->kind == TY_LIST ? in->type->item : plain(in->type);
      if (is_file(in->type)) { error_at(in->loc, "Send it with a `server fn`, when there is internet.", "An `offline fn` cannot take a file, because the browser has too little place to keep it"); continue; }
      const Table *table = t->kind == TY_CLASS ? find_table_of(t->class) : NULL;
      if (!table || table->auto_field < 0) continue;
      const char *help = text_format("Take one, like: offline fn %s(%s: %s) fails allow user { }", r->fn->name, in->name, t->name);
      if (in->type->kind != TY_CLASS) error_at(in->loc, help, "An `offline fn` changes one row, so that it can ask when somebody else changed it too");
      else if (table->base && table->base != COMPANY_BASE) error_at(in->loc, "Use a table of `db`.", "An `offline fn` cannot change a row of another database");
      else if (r->row_input >= 0) error_at(in->loc, help, "An `offline fn` can take only one row of a table");
      else r->row_input = k, r->row_now = row_now(r, k, table);
    }
  }
}
