// Checks calls of `db`. A part of check.c, which includes it.

// passwordHash becomes password_hash.
char *column_name(const char *field) {
  Buf b = {0};
  for (const char *p = field; *p; p++) {
    bool big = *p >= 'A' && *p <= 'Z';
    if (big && p > field) buf_add(&b, "_", 1);
    char c = big ? (char)(*p + 32) : *p;
    buf_add(&b, &c, 1);
  }
  return b.data;
}

// Every choice is only a name, so it is saved as that name.
static bool is_simple_enum(const Type *t) {
  if (t->kind != TY_ENUM) return false;
  for (int i = 0; i < t->choices->choice_count; i++) if (t->choices->choices[i].make.input_count) return false;
  return true;
}

// Can this be a value in sql"..."?
static bool is_sql_value(Type *t) { return is_simple_value(t) || is_simple_enum(t); }

// Can this be one column? Lists, maps, classes and enums are saved as JSON.
static bool fits_column(Type *t, Loc loc) {
  if (is_simple_value(plain(t))) return true;
  if (plain(t)->kind == TY_SET || is_union(plain(t))) return false;
  if (not_for_json(plain(t)) || !can_come_from_json(plain(t), loc)) return false;
  return uses_json = true;
}

// Can objects of this class be read from and written to the database?
static bool fits_database(Class *c, Loc loc) {
  if (c->is_interface) {
    error_at(loc, "Use a class.", "`%s` is an interface, so it cannot be used with the database", c->name);
    return false;
  }
  if (c->is_error) {
    error_at(loc, "Use a class.", "`%s` is an error, so it cannot be used with the database", c->name);
    return false;
  }
  if (!c->field_count) error_at(loc, NULL, "`%s` has no fields", c->name);
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (has_error(f->type)) return false;
    if (f->is_private || !fits_column(f->type, loc)) {
      error_at(loc, f->is_private ? NULL : plain(f->type)->kind == TY_BYTES ? BYTES_IN_DATABASE : is_union(plain(f->type)) ? "A column of a table has one type. Make a field with `?` for each type, or an enum that holds data." : plain(f->type)->kind == TY_SET ? "A set cannot be saved. Keep a list in the class, and make a set of it when you need one: Set(list)" : "Use fields of type bool, int, float, decimal, time or string. Lists, maps, classes and enums are saved as JSON.",
               f->is_private ? "`%s` cannot be used with the database, because its field `%s` is private" : "`%s` cannot be used with the database, because of the type of its field `%s`", c->name, f->name);
      return false;
    }
    for (int k = 0; k < i; k++)
      if (!strcmp(column_name(f->name), column_name(c->fields[k]->name))) {
        error_at(loc, NULL, "The fields `%s` and `%s` would have the same name in the database", c->fields[k]->name, f->name);
        return false;
      }
  }
  return c->field_count > 0;
}

static Table *find_table_of(const Class *c) {
  for (int i = 0; i < program->table_count; i++)
    if (program->tables[i]->class == c) return program->tables[i];
  return NULL;
}

static int field_place(const Class *c, const char *name) {
  int k = c->field_count - 1;
  while (k >= 0 && strcmp(c->fields[k]->name, name)) k--;
  return k;
}

#include "database_check.h"
#include "check_login.h"

// The named values of db.insert and db.update, from argument `first` on.
static bool *check_fields(Node *n, Class *c, int first) {
  Table *table = n->table;
  bool *given = mem((size_t)c->field_count + 1);
  for (int i = first; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    arg->input = arg->name ? field_place(c, arg->name) : -1;
    if (!arg->name) error_at(arg->loc, text_format("Write the name of the field, like: %s: ...", c->fields[c->field_count - 1]->name), "Every value for `db.%s` needs a name", n->name);
    else if (arg->input < 0) error_at(arg->loc, did_you_mean_member(arg->name, c->type), "`%s` has no field called `%s`", c->name, arg->name);
    else if (given[arg->input]) error_at(arg->loc, NULL, "The field `%s` is given twice", arg->name);
    else if (table && arg->input == table->auto_field) error_at(arg->loc, "Remove it.", "The database chooses `%s` itself, because it is `auto`", arg->name);
    if (arg->input >= 0) given[arg->input] = true;
    Type *want = arg->input < 0 ? NULL : c->fields[arg->input]->type;
    secret_ok = arg->value;
    check_needed(arg->value, want);
    if (table && arg->input >= 0 && table->fields[arg->input].is_owner) check_given_owner(arg);
    if (want) require(arg->value, want);
  }
  return given;
}

static void check_insert(Node *n, Class *c) {
  const Table *table = n->table;
  fill_owner(n, c);
  bool *given = check_fields(n, c, 0);
  for (int k = 0; table && k < c->field_count; k++) {
    if (given[k] || k == table->auto_field || table->fields[k].is_now) continue;
    if (c->fields[k]->fallback) use_default(c->fields[k]->fallback);
    else if (c->fields[k]->type->kind != TY_OPTIONAL) error_at(n->loc, NULL, "`db.insert` needs the field `%s` (%s)", c->fields[k]->name, c->fields[k]->type->name);
  }
}

// Goes over the SQL outside quotes and comments. Is this word there, outside brackets?
static bool sql_has(const Node *sql, const char *word) {
  char in = 0, before = ' ';
  int depth = 0;
  size_t len = strlen(word);
  for (int i = 0; i < sql->item_count; i++) {
    if (sql->items[i]->kind != N_TEXT) { before = ' '; continue; }
    for (const char *p = sql->items[i]->name; *p; before = *p++) {
      if (in) {
        if (in == '-' ? *p == '\n' : in == '*' ? *p == '*' && p[1] == '/' : *p == in) p += in == '*', in = 0;
        continue;
      }
      if (*p == '\'' || *p == '"' || *p == '`') in = *p;
      else if ((*p == '-' && p[1] == '-') || (*p == '/' && p[1] == '*')) in = *++p;
      else if (*p == '(') depth++;
      else if (*p == ')') depth--;
      size_t k = 0;
      while (!in && !depth && k < len && (p[k] == word[k] || ((p[k] | 32) == word[k] && word[k] >= 'a'))) k++;
      char after = k == len ? p[k] : 'a', b = before | 32, a = after | 32;
      if (k == len && (word[0] == ';' || (!(b >= 'a' && b <= 'z') && before != '_' && before != '.' && !(a >= 'a' && a <= 'z') && after != '_'))) return true;
    }
  }
  return false;
}

// sql"..." for one call. `condition`: only the part after `where`, about the table of the class.
static void check_command(const Node *n, Node *sql, const Table *condition) {
  int errors = error_count;
  check_sql(sql);
  if (error_count > errors) return;
  if (condition) {
    const char *first = sql->item_count && sql->items[0]->kind == N_TEXT ? sql->items[0]->name : "";
    while (*first == ' ' || *first == '\n' || *first == '\t') first++;
    static const char *const words[] = {"where", "select", "update", "delete"};
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) {
      size_t len = strlen(words[i]);
      if (!strncmp(first, words[i], len) && strchr(" \n", first[len]) && *first) {
        error_at(sql->loc, "Write only the part after `where`, like: sql\"id = {id}\"", "This must be a condition, but it starts with `%s`", words[i]);
        return;
      }
    }
    if (sql_has(sql, ";") || sql_has(sql, "order") || sql_has(sql, "limit")) {
      error_at(sql->loc, "Write only the part after `where`, like: sql\"id = {id}\"", "A condition cannot have `;`, `order by` or `limit`");
      return;
    }
  }
  if (!n->flag) check_owner(n, sql, condition);
  if (!(current && current->is_change)) check_sql_names(program, sql, condition, database_number(n->c)); // a change is about old tables
}

static bool needs_table(Node *n, const Class *c) {
  int base = database_number(n->c);
  if (n->table && n->table->base && base >= 0 && base != n->table->base) {
    const char *right = database_name(n->table->base);
    error_at(n->loc, text_format("Write: %s.%s<%s>(...)", right, n->name, c->name), "The table `%s` is in `%s`, not in `%s`", n->table->name, right, database_name(base));
  }
  if (n->table) return true;
  error_at(n->loc, text_format("Add a table: table notes of %s { id: auto }", c->name), "`%s` has no table", c->name);
  return false;
}

// The first value of db.update, db.delete and db.one: the id of a row, or sql"...".
static void check_which(Node *n, Class *c) {
  Arg *arg = n->arg_count && !n->args[0].name ? &n->args[0] : NULL;
  bool one = n->op == DB_ONE;
  if (!arg) {
    if (one) error_at(n->loc, "Write it like: try await db.one<Note>(id)", "`db.one` needs an id or sql\"...\"");
    else error_at(n->loc, text_format("Write which rows, like: db.%s<%s>(id%s). A condition is also possible: sql\"done = {true}\". For all rows, write sql\"1 = 1\".", n->name, c->name, n->op == DB_UPDATE ? ", ..." : ""), "`db.%s` must say which rows", n->name);
    return;
  }
  arg->input = -1;
  if (arg->value->kind == N_SQL) {
    check_command(n, arg->value, one ? NULL : n->table);
    return;
  }
  Type *t = check_needed(arg->value, &type_int);
  if (t->kind == TY_STRING) error_at(arg->value->loc, "Write sql before the text: sql\"... where id = {id}\". Then values can never act as SQL.", "`db.%s` takes an id or sql\"...\", and never plain text", n->name);
  else {
    require(arg->value, &type_int);
    if (needs_table(n, c) && !n->flag) n->b = own_rows(n);
  }
}

static const char *plain_text(const Node *n) { return n->kind == N_STRING && n->item_count == 1 && n->items[0]->kind == N_TEXT ? n->items[0]->name : n->kind == N_TEXT ? n->name : NULL; }

// db.all<Note>(sql"...", sort: sort, sortable: ["name", "price"], page: page, size: 20)
static void check_all_rows(Node *n, Class *c) {
  static const char *const takes[] = {"", "sort", "sortable", "page", "size"};
  Arg *found[5] = {0};
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    int k = 0;
    if (arg->name) for (k = 4; k && strcmp(takes[k], arg->name); k--) {}
    arg->input = k;
    if ((arg->name && !k) || found[k] || (!k && i)) {
      check_value(arg->value, NULL);
      error_at(arg->loc, "It takes: sql\"...\", sort, sortable, page and size.", arg->name ? "`db.all` has no input called `%s`" : "`db.all` takes only one sql\"...\"%s", arg->name ? arg->name : "");
      continue;
    }
    found[k] = arg;
    if (!k) {
      if (arg->value->kind == N_SQL) check_command(n, arg->value, NULL);
      else check_value(arg->value, NULL), error_at(arg->value->loc, "Write sql before the text: sql\"select ... where id = {id}\". Then values can never act as SQL.", "`db.all` takes one sql\"...\", and never plain text");
    } else if (k == 2) {
      bool right = arg->value->kind == N_LIST && arg->value->item_count;
      for (int j = 0; right && j < arg->value->item_count; j++) {
        const char *field = plain_text(arg->value->items[j]);
        int place = field ? field_place(c, field) : -1;
        right = field != NULL;
        if (field && place < 0) error_at(arg->value->items[j]->loc, did_you_mean_member(field, c->type), "`%s` has no field called `%s`", c->name, field);
        else if (field && c->fields[place]->is_secret) error_at(arg->value->items[j]->loc, NULL, "`%s` is secret, so visitors cannot sort by it", field);
        else if (field && !is_sql_value(plain(c->fields[place]->type))) error_at(arg->value->items[j]->loc, NULL, "Rows cannot be sorted by `%s`, because it is saved as JSON", field);
      }
      if (!right) error_at(arg->value->loc, "Write it like: sortable: [\"name\", \"price\"]", "`sortable` must be a list of field names in quotes");
    } else {
      Type *want = k == 1 ? optional_of(&type_string) : &type_int;
      check_needed(arg->value, want);
      require(arg->value, want);
    }
  }
  const Node *sql = found[0] ? found[0]->value : NULL;
  if (!sql && needs_table(n, c) && !n->flag) n->b = own_rows(n);
  if (found[1] && !found[2]) error_at(found[1]->loc, "Add the fields that a visitor may sort by. The first one is used when `sort` is empty or wrong: sortable: [\"name\", \"price\"]", "`sort` needs `sortable`");
  if (found[2] && !found[1]) error_at(found[2]->loc, "Add: sort: sort", "`sortable` needs `sort`");
  if (!found[3] != !found[4]) error_at((found[3] ? found[3] : found[4])->loc, "Write both, like: page: page, size: 20", "`page` and `size` belong together");
  if (!sql || sql->kind != N_SQL || (!found[2] && !found[3])) return;
  bool sorted = sql_has(sql, "order");
  if (sql_has(sql, ";") || sql_has(sql, "limit") || sql_has(sql, "for")) error_at(sql->loc, NULL, "With `sort` or `page`, the SQL cannot have `limit`, `for` or `;`");
  else if (found[2] && sorted) error_at(sql->loc, "Remove `order by` from the SQL.", "`sort` already puts the rows in order");
  else if (!found[2] && !sorted) error_at(sql->loc, "Add an order, like: order by id", "Pages need rows in a fixed order");
}

static void check_total(Node *n, Class *c) {
  int first = n->op == DB_SUM;
  if (!needs_table(n, c)) return check_args_only(n);
  const char *field = first && n->arg_count && !n->args[0].name ? plain_text(n->args[0].value) : NULL;
  int place = field ? field_place(c, field) : -1;
  if (first && !field) error_at(n->loc, text_format("Write it like: db.sum<%s>(\"price\")", c->name), "`db.sum` needs the name of a field in quotes");
  else if (first && place < 0) error_at(n->args[0].value->loc, did_you_mean_member(field, c->type), "`%s` has no field called `%s`", c->name, field);
  else if (first && c->fields[place]->is_secret) error_at(n->args[0].value->loc, NULL, "`%s` is secret, so it cannot be used here", field);
  else if (first && !is_number(plain(c->fields[place]->type))) error_at(n->args[0].value->loc, NULL, "`%s` is not a number, so it cannot be added up", field);
  else if (first) n->args[0].input = place, n->declared = plain(c->fields[place]->type);
  if (n->arg_count <= first) {
    if (!n->flag) n->b = own_rows(n);
    return;
  }
  if (n->arg_count > first + 1 || n->args[first].name || n->args[first].value->kind != N_SQL) error_at(n->args[first].loc, text_format("Write it like: db.%s<%s>(%ssql\"user_id = {id}\")", n->name, c->name, first ? "\"price\", " : ""), "`db.%s` takes one condition as sql\"...\"", n->name);
  else check_command(n, n->args[first].value, n->table);
}

// try await db.transaction { ... }. Everything in it is saved, or nothing. The last line can give a value.
static Type *check_transaction(Node *n, Type *want, Node *base) {
  if (!n->b) {
    check_args_only(n);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    error_at(n->loc, "Write it like: try await db.transaction { ... }", "`db.transaction` needs a block");
    return &type_error;
  }
  program->uses_db = uses_web = true;
  const char *name = text_format("%s.transaction", base ? source_of(base) : "db");
  takes_time(n, name);
  can_fail(n, text_format("`%s`", name));
  n->kind = N_DB;
  n->op = DB_TRANSACTION;
  n->a = NULL;
  n->c = base;
  const Fn *outer = in_transaction;
  Handler outer_handler = handler;
  Node *outer_loop = current_loop, *outer_awaited = awaited, *block = n->b;
  int start = name_count;
  Type *type = &type_nothing;
  in_transaction = current;
  handler = NOT_HANDLED;
  current_loop = NULL;
  awaited = NULL;
  for (int i = 0; i < block->item_count; i++) {
    Node *line = block->items[i], *a = line->a;
    const Node *call = a;
    while (call && (call->kind == N_TRY || call->kind == N_AWAIT || call->kind == N_CATCH)) call = call->a;
    bool group = call && call->kind == N_CALL && !strcmp(call->name, "all"); // gives no single value
    bool value = i == block->item_count - 1 && line->kind == N_EXPR && !group && a->kind != N_IF && a->kind != N_MATCH && !(a->kind == N_CATCH && a->flag);
    if (!value) check_statement(line);
    else {
      type = check_value(a, want);
      if (type->kind == TY_NULL) error_at(a->loc, NULL, "The block of a transaction cannot end with `null`"), type = &type_error;
    }
  }
  warn_never_runs(block);
  end_names(start);
  in_transaction = outer;
  handler = outer_handler;
  current_loop = outer_loop;
  awaited = outer_awaited;
  fail_seen = true;
  return type;
}

// `base`: the database before the point, or NULL for `db`.
static Type *check_db(Node *n, Type *want, Node *base) {
  static const char *const calls[] = {NULL, "all", "one", "run", "insert", "update", "delete", "count", "sum", "backup", "version", "status", "kind"};
  if (!base && n->kind == N_METHOD && !strcmp(n->name, "kind") && !n->declared) return program->uses_db = uses_web = true, check_server(n, "db");
  int call = n->kind == N_METHOD && !n->flag ? DB_KIND : DB_NONE;
  if (call && !strcmp(n->name, "transaction") && !n->declared) return check_transaction(n, want, base);
  while (call && strcmp(calls[call], n->name)) call--;
  if (!call && !strcmp(n->name, "connect")) {
    check_args_only(n);
    if (base) return error_at(n->loc2, NULL, "A `Database` connects by itself, when it is used for the first time"), &type_error;
    error_at(n->loc2, "Write it on a line of its own, outside of { }, in the main file. It connects when the program starts.", "`db.connect` cannot be inside a function");
    return &type_error;
  }
  if (!call) {
    check_args_only(n);
    bool wrong = n->kind == N_FIELD && (!strcmp(n->name, "kind") || !strcmp(n->name, "status") || !strcmp(n->name, "version"));
    error_at(n->loc2, wrong ? text_format("Write it with ( ): %s.%s()", base ? source_of(base) : "db", n->name) : text_format("It has: %sall, one, run, insert, update, delete, count, sum, transaction, backup, status, kind and version.", base ? "" : "connect, "), wrong ? "`%s%s` is not used correctly" : "`%s` has nothing called `%s`", wrong ? "" : base ? source_of(base) : "db", n->name);
    return &type_error;
  }
  program->uses_db = uses_web = true;
  n->op = call;
  n->flag = call != DB_INSERT && call < DB_BACKUP && take_any_user(n); // from here on: the rows of everyone may be used
  Type *t = n->declared;
  bool typed = call != DB_RUN && call < DB_BACKUP, right = !typed ? !t : t && t->kind == TY_CLASS;
  if (!right && !(t && has_error(t)))
    error_at(n->loc, call == DB_RUN ? "Write it like: try await db.run(sql\"delete from notes where id = {id}\")" : !typed ? "Remove the part between `<` and `>`." : text_format("Write it like: db.%s<Note>(...)", n->name),
             !typed ? "`db.%s` needs no type" : "`db.%s` needs the name of a class between `<` and `>`", n->name);
  if (right && t) right = fits_database(t->class, n->loc);
  if (!right) {
    n->kind = N_DB;
    for (int i = 0; i < n->arg_count; i++)
      if (n->args[i].value->kind == N_SQL) check_sql(n->args[i].value); else check_value(n->args[i].value, NULL);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  const char *name = text_format("%s.%s", base ? source_of(base) : "db", n->name);
  if (call != DB_KIND) takes_time(n, t ? text_format("%s<%s>", name, t->name) : name);
  n->kind = N_DB;
  n->a = NULL;
  n->c = base;
  n->table = t ? find_table_of(t->class) : NULL;
  Type *result = call == DB_ALL ? list_of(t) : call == DB_ONE ? optional_of(t) : call == DB_INSERT ? t : typed ? &type_int : call == DB_VERSION || call == DB_KIND ? &type_string : call == DB_STATUS ? status_class.type : &type_nothing;
  switch (call) {
    case DB_ALL: check_all_rows(n, t->class); break;
    case DB_ONE:
      check_which(n, t->class);
      if (n->arg_count > 1) check_value(n->args[1].value, NULL), error_at(n->args[1].loc, NULL, "`db.one` takes only an id or sql\"...\"");
      break;
    case DB_INSERT:
      needs_table(n, t->class);
      check_insert(n, t->class);
      break;
    case DB_UPDATE: case DB_DELETE:
      if (!needs_table(n, t->class)) {
        for (int i = 0; i < n->arg_count; i++) if (n->args[i].value->kind != N_SQL) check_value(n->args[i].value, NULL);
        break;
      }
      check_which(n, t->class);
      if (call == DB_UPDATE) {
        bool which = n->arg_count && !n->args[0].name;
        check_fields(n, t->class, which);
        if (n->arg_count <= which) error_at(n->loc, text_format("Write it like: db.update<%s>(id, %s: ...)", t->name, t->class->fields[t->class->field_count - 1]->name), "`db.update` needs at least one new value");
      } else if (n->arg_count > 1) check_value(n->args[1].value, NULL), error_at(n->args[1].loc, NULL, "`db.delete` takes only an id or a condition");
      break;
    case DB_COUNT: case DB_SUM:
      check_total(n, t->class);
      if (call == DB_SUM) result = n->declared == t ? &type_error : n->declared;
      break;
    case DB_VERSION: case DB_STATUS: case DB_KIND:
      if (n->arg_count) check_args_only(n), error_at(n->loc, text_format("Write it like: %s%s()", call == DB_VERSION ? "try await " : call == DB_STATUS ? "await " : "", name), "`%s` takes no values", name);
      break;
    case DB_BACKUP:
      uses_std = true;
      if (n->arg_count != 1 || n->args[0].name) check_args_only(n), error_at(n->loc, "Write it like: try await db.backup(\"backups/monday.db\")", "`db.backup` needs the name of the new file");
      else check_arg(n, 0, &type_string);
      break;
    default: {
      Node *sql = n->arg_count == 1 && !n->args[0].name ? n->args[0].value : NULL;
      if (!sql || sql->kind != N_SQL) {
        // Plain text is refused even when it is written in the code, so that nobody gets used to it.
        for (int i = 0; i < n->arg_count; i++)
          if (n->args[i].value->kind == N_SQL) check_sql(n->args[i].value); else check_value(n->args[i].value, NULL);
        error_at(sql ? sql->loc : n->loc, "Write sql before the text: sql\"select ... where id = {id}\". Then values can never act as SQL.", "`db.%s` takes one sql\"...\", and never plain text", n->name);
        break;
      }
      check_command(n, sql, NULL);
      bool deletes = sql_has(sql, "delete") && sql_has(sql, "from");
      if ((deletes || (sql_has(sql, "update") && sql_has(sql, "set") && !sql_has(sql, "insert") && !sql_has(sql, "alter"))) && !sql_has(sql, "where"))
        error_at(sql->loc, "Add the rows, like: where id = {id}. If you really want all rows, write: where 1 = 1", "This would %s every row of the table", deletes ? "delete" : "change");
    }
  }
  if (call != DB_STATUS && call != DB_KIND) can_fail(n, text_format("`%s`", name));
  return result;
}
