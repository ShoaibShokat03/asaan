// Checks the tables of a program. A part of check.c, which includes it.

static bool is_table_here(const Table *t) {
  int file = file_of(t->loc.pos);
  if (file == here) return true;
  for (int i = 0; i < program->import_count; i++)
    if (program->imports[i].file == here && program->imports[i].from == file && !strcmp(program->imports[i].own, t->name)) return true;
  return false;
}

static bool is_field_column(const Class *c, const char *column) {
  for (int i = 0; i < c->field_count; i++) if (!strcmp(column_name(c->fields[i]->name), column)) return true;
  return false;
}

static void check_table_index(TableIndex *index, const Class *c, const TableField *fields) {
  index->fields = mem(sizeof *index->fields * (size_t)index->count);
  for (int i = 0; i < index->count; i++) {
    int k = index->fields[i] = field_place(c, index->names[i].name);
    if (k < 0) {
      error_at(index->names[i].loc, did_you_mean_member(index->names[i].name, c->type), "`%s` has no field called `%s`", c->name, index->names[i].name);
      return;
    }
    for (int j = 0; j < i; j++) if (index->fields[j] == k) error_at(index->names[i].loc, NULL, "The field `%s` is written twice", index->names[i].name);
    Type *t = plain(c->fields[k]->type);
    if (t->kind == TY_STRING && (!fields[k].max || fields[k].max > 768)) error_at(index->names[i].loc, text_format("Add a line to the table, like: %s: max 255", c->fields[k]->name), "A string in an index needs a `max` of 768 or less");
    else if (!is_sql_value(t)) error_at(index->names[i].loc, NULL, "`%s` is saved as JSON, so it cannot be in an index", index->names[i].name);
  }
}

static void check_table(Table *t) {
  here = file_of(t->loc.pos);
  find_table_database(t);
  Class *c = find_class(t->class_name.name);
  if (!c) {
    error_at(t->class_name.loc, import_help(t->class_name.name), "There is no class called `%s`", t->class_name.name);
    return;
  }
  if (c->param_count) {
    error_at(t->class_name.loc, "Make a normal class for the table.", "`%s` has types in < >, so it cannot be a table", c->name);
    return;
  }
  for (int i = 0; i < program->table_count && program->tables[i] != t; i++) {
    if (!strcmp(program->tables[i]->name, t->name)) error_at(t->loc, "Choose another name.", "The table `%s` already exists on %s", t->name, line_text(program->tables[i]->loc.pos));
    if (program->tables[i]->class == c) error_at(t->class_name.loc, "Make another class for the second table.", "`%s` already has the table `%s`", c->name, program->tables[i]->name);
  }
  if (strlen(t->name) > 63 || !strncmp(t->name, "sqlite_", 7) || (!strncmp(t->name, "asaan_", 6) && !is_own_file(file_of(t->loc.pos)))) error_at(t->loc, "Choose another name.", "A table name can have at most 63 letters, and cannot start with `sqlite_` or `asaan_`");
  if (t->trash && t->base) error_at(t->trash_loc, "Leave it out, or delete the rows yourself.", "`trash` is only for tables in `db`");
  if (t->history && t->base) error_at(t->history_loc, "Leave it out.", "`history` is only for tables in `db`");
  if (!fits_database(c, t->class_name.loc)) return;
  t->class = c;
  t->auto_field = -1;
  t->removed = mem(sizeof *t->removed * (size_t)(t->field_count + 1));
  TableField *fields = mem(sizeof *fields * (size_t)c->field_count);
  for (int i = 0; i < c->field_count; i++) fields[i].name = c->fields[i]->name;
  for (int i = 0; i < t->field_count; i++) {
    TableField *f = &t->fields[i];
    int k = field_place(c, f->name);
    if (f->is_removed) {
      if (k >= 0 || is_field_column(c, column_name(f->name))) error_at(f->loc, text_format("Remove the field from `%s` first, or remove this line.", c->name), "`%s` still has the field `%s`, so it cannot be `removed`", c->name, f->name);
      t->removed[t->removed_count++] = column_name(f->name);
      continue;
    }
    if (k < 0) {
      error_at(f->loc, did_you_mean_member(f->name, c->type), "`%s` has no field called `%s`", c->name, f->name);
      continue;
    }
    Type *type = c->fields[k]->type;
    bool is_text = plain(type)->kind == TY_STRING;
    if (fields[k].loc.len) error_at(f->loc, "Put everything on one line, like: email: unique, max 255", "The field `%s` is written twice", f->name);
    fields[k] = *f;
    if (f->is_auto) {
      if (type != &type_int || f->references) error_at(f->loc, NULL, "The `auto` field `%s` must be a plain `int`", f->name);
      if (t->auto_field >= 0) error_at(f->loc, NULL, "A table can have only one `auto` field");
      t->auto_field = k;
    }
    if (f->max && !is_text) error_at(f->max_loc, NULL, "`max` is only for `string`, but `%s` is `%s`", f->name, type->name);
    if (f->is_unique && is_text && (!f->max || f->max > 768)) error_at(f->loc, text_format("Write it like: %s: unique, max 255", f->name), "A `unique` string needs a `max` of 768 or less");
    if (f->is_index && is_text && (!f->max || f->max > 768)) error_at(f->loc, text_format("Write it like: %s: index, max 255", f->name), "A string with an `index` needs a `max` of 768 or less");
    if ((f->is_unique || f->is_index) && !is_sql_value(plain(type))) error_at(f->loc, NULL, "`%s` is saved as JSON, so it cannot be `%s`", f->name, f->is_unique ? "unique" : "index");
    if ((f->is_unique || f->is_index) && is_simple_enum(plain(type))) error_at(f->loc, NULL, "An enum cannot be `%s` yet", f->is_unique ? "unique" : "index");
    if (f->is_member) {
      if (type != &type_int || f->is_auto || f->references || f->is_owner) error_at(f->loc, "Write it like: userId: member", "The `member` field `%s` must be a plain `int`", f->name);
      else if (need_users(f->loc)) f->references = fields[k].references = program->users->name, f->references_loc = fields[k].references_loc = f->loc;
    }
    if (f->is_owner) {
      if (type != &type_int || f->is_auto || f->references) error_at(f->loc, NULL, "The `owner` field `%s` must be a plain `int`", f->name);
      else if (f->is_company) {
        const Table *companies = need_company(f->loc);
        if (companies) f->references = fields[k].references = companies->name, f->references_loc = fields[k].references_loc = f->loc;
        if (!strcmp(c->name, "User") && c->fields[k]->is_var) error_at(f->loc, text_format("Remove `var` from `%s` in the class User.", f->name), "The company of a user must not be changed in the program, only in the database");
      } else if (need_users(f->loc)) f->references = fields[k].references = program->users->name, f->references_loc = fields[k].references_loc = f->loc;
      for (int j = 0; j < c->field_count; j++) if (j != k && fields[j].is_owner) error_at(f->loc, NULL, "A table can have only one `owner` or `company` field");
    }
    if (f->references && plain(type)->kind != TY_INT) error_at(f->loc, NULL, "`%s` points to another table, so it must be `int`", f->name);
    if (f->is_now && !is_text && plain(type)->kind != TY_TIME && plain(type)->kind != TY_INT) error_at(f->loc, text_format("Write in the class: %s: time", f->name), "A field with `%s` must be a `time`, a `string` or an `int`", f->is_changed ? "changed" : "now");
    if (f->was && is_field_column(c, column_name(f->was))) error_at(f->loc, "Write the name that this field had before.", "`%s` still has the field `%s`, so it is not an old name", c->name, f->was);
  }
  int id = field_place(c, "id"); // `id: auto` may be left out
  if (t->auto_field < 0 && id >= 0 && c->fields[id]->type == &type_int && !fields[id].loc.len) fields[id].is_auto = true, t->auto_field = id;
  t->fields = fields;
  t->field_count = c->field_count;
  for (int i = 0; i < t->index_count; i++) check_table_index(&t->indexes[i], c, fields);
  if (t->auto_field < 0) error_at(t->loc, id < 0 ? text_format("Add to the class `%s`: id: int", c->name) : "Write it like: id: auto", "The table `%s` needs one `auto` field", t->name);
}

static void check_tables(void) {
  for (int i = 0; i < program->table_count; i++) check_table(program->tables[i]);
  // A company sees only its own row of the table of companies.
  for (int i = 0; company_field() && i < program->table_count; i++) {
    Table *t = program->tables[i];
    if (t->class && !strcmp(t->class->name, "Company") && t->auto_field >= 0) t->fields[t->auto_field].is_owner = t->fields[t->auto_field].is_company = true;
  }
  check_member_tables();
  if (program->company_bases && !company_field()) error_at(program->company_bases_loc, "Add: class Company with a table, and `companyId: company` to the tables that belong to companies.", "`app.companyDatabases` needs tables with `company`");
  for (int i = 0; program->company_bases && i < program->table_count; i++) { // the accounts and the companies stay in `db`
    Table *t = program->tables[i];
    if (!t->class || !strcmp(t->class->name, "User") || !strcmp(t->class->name, "Company") || t == program->members) continue;
    for (int k = 0; k < t->field_count; k++) if (t->fields[k].is_company && !t->base) t->base = COMPANY_BASE, t->fields[k].references = NULL;
  }
  for (int i = 0; i < program->table_count; i++) {
    Table *t = program->tables[i];
    here = file_of(t->loc.pos);
    for (int k = 0; t->class && k < t->field_count; k++) {
      const Table *found = NULL, *meant = NULL; // meant: `references User` with the name of the class
      if (!t->fields[k].references) continue;
      for (int j = 0; j < program->table_count; j++) {
        if (!strcmp(program->tables[j]->name, t->fields[k].references)) found = program->tables[j];
        if (!strcmp(program->tables[j]->class_name.name, t->fields[k].references)) meant = program->tables[j];
      }
      if (!found || (!is_table_here(found) && !t->fields[k].is_owner)) error_at(t->fields[k].references_loc, found ? text_format("It is in %s. Write `export` before it there, and add it to an `import` here.", files[file_of(found->loc.pos)].name) : meant ? text_format("Write the name of the table and not of the class: references %s", meant->name) : NULL, "There is no table called `%s`", t->fields[k].references);
      else if (found->base != t->base) error_at(t->fields[k].references_loc, t->fields[k].is_owner ? "Write sql\"user_id = {user.id}\" yourself for this table." : "Remove `references` here.", "`%s` is in `%s` and `%s` is in `%s`, and a database only knows its own tables", t->name, database_name(t->base), found->name, database_name(found->base));
    }
  }
  for (int i = 0; i < program->change_count; i++) {
    const Fn *c = program->changes[i];
    if (!*c->name || strlen(c->name) > 200) error_at(c->loc, NULL, "The name of a `change` must have 1 to 200 letters");
    for (int k = 0; k < i; k++) if (!strcmp(program->changes[k]->name, c->name)) error_at(c->loc, "Give each change its own name, for example with the date.", "There are two changes with this name");
  }
}
