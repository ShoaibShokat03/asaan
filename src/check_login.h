// Part of check.c: logins, `allow user`, `secret` fields, and rows that belong to someone.

// Finds the account type: the class called User that has a table.
static bool need_users(Loc loc) {
  static const char *const help = "Write: class User { id: int, email: string, secret passwordHash: string } with one field on each line, and: table users of User { id: auto }";
  if (program->users) return true;
  for (int i = 0; i < program->table_count && !program->users; i++) {
    Table *t = program->tables[i];
    int outer = here;
    here = file_of(t->loc.pos);
    Class *c = !strcmp(t->class_name.name, "User") ? find_class("User") : NULL;
    here = outer;
    if (!c) continue;
    // This can run before the table itself is checked.
    for (int k = 0; k < t->field_count; k++)
      if (t->fields[k].is_auto && fits_database(c, t->class_name.loc)) t->class = c, program->users = t;
  }
  if (program->users && program->users->base_name.name) return error_at(program->users->base_name.loc, "Remove `in` and the name after it.", "Logins need the table of `User` in the main database"), false;
  if (!program->users) return error_at(loc, help, "This needs a class called `User` with a table, to know who can sign in"), false;
  return uses_login = uses_web = uses_std = program->uses_db = true;
}

static const Fn *outer_fn(void) {
  const Fn *fn = current;
  while (fn && fn->outer) fn = fn->outer;
  return fn;
}

// ---------- allow user, allow role ----------

static void check_allow(const Route *r) {
  const Fn *fn = r->fn;
  if (!fn->needs_user || !need_users(fn->allow_loc)) return;
  if (fn->role) {
    const Class *c = program->users->class;
    const Field *role = find_field(c, "role");
    if (!role || role->type != &type_string || role->is_secret) error_at(fn->allow_loc, "Add to the class User: role: string = \"user\"", "`allow role(...)` needs a field `role` of type `string` in `User`");
  }
  if (!fn->is_page) return;
  for (int i = 0; i < program->route_count; i++) {
    const Route *login = program->routes[i];
    if (!login->fn->is_page || strcmp(login->path, "/login")) continue;
    if (login->fn->needs_user) error_at(login->fn->allow_loc, "Write: allow public", "The page \"/login\" is for people who are not signed in yet");
    for (int k = 0; k < login->fn->input_count; k++)
      if (!login->fn->inputs[k].fallback && login->fn->inputs[k].type->kind != TY_OPTIONAL) error_at(login->fn->inputs[k].loc, "Give it a default value.", "Visitors are sent to \"/login\" without inputs, so `%s` cannot be needed", login->fn->inputs[k].name);
    return;
  }
  error_at(fn->allow_loc, "Add: page \"/login\" () allow public { }", "Visitors who are not signed in go to \"/login\", but there is no such page");
}

// The page or api that calls such a `server fn` already asked who the visitor is, so it gives that user along.
static void give_user(Node *n, const Fn *fn) {
  const Fn *from = outer_fn();
  const char *allow = fn->role ? text_format("allow role(\"%s\")", fn->role) : "allow user";
  if (!from || !from->needs_user || (fn->role && (!from->role || strcmp(fn->role, from->role)))) {
    error_at(n->loc, text_format("Write `%s` here too, or call it from an event.", allow), "`%s` is only for `%s`, and this code can run for others", fn->name, allow);
    return;
  }
  if (!from->user_var) return; // there is an error about User
  n->a = new_node(N_NAME, n->loc);
  n->a->name = "user";
  check_value(n->a, NULL);
  if (n->a->var != from->user_var) error_at(n->loc, "Choose another name for your own `user`.", "`%s` needs the signed-in `user`, but here that name is something else", fn->name);
}

// ---------- Rows that belong to someone ----------

#define OWNER_HELP "Only the id of a `User` can say whose it is, such as user.id."

// Is this the id of an account, such as user.id?
static bool is_user_id(const Node *n) {
  while (n->kind == N_CONVERT) n = n->a;
  const Table *t = program->users;
  return t && n->kind == N_FIELD && n->a && n->a->type && n->a->type->kind == TY_CLASS && n->a->type->class == t->class && t->auto_field >= 0 && !strcmp(n->name, t->class->fields[t->auto_field]->name);
}

// ---------- Rows that belong to a company: companyId: company ----------
// It works like `owner`, with the company of the visitor in the place of the visitor. The table of User has such a field too, and
// the table of Company belongs to itself. So a page of company A cannot even ask for rows of company B.

// The field of User that says the company, or NULL.
static const char *company_field(void) {
  for (int i = 0; i < program->table_count; i++) {
    const Table *t = program->tables[i];
    for (int k = 0; !strcmp(t->class_name.name, "User") && k < t->field_count; k++) if (t->fields[k].is_company) return t->fields[k].name;
  }
  return NULL;
}

static const Table *need_company(Loc loc) {
  const Table *found = NULL;
  for (int i = 0; i < program->table_count; i++) if (!strcmp(program->tables[i]->class_name.name, "Company")) found = program->tables[i];
  if (!found) return error_at(loc, "Write: class Company { id: int, name: string } with one field on each line, and: table companies of Company { id: auto }", "`company` needs a class called `Company` with a table"), NULL;
  if (!need_users(loc)) return NULL;
  if (!company_field()) return error_at(loc, "Add to the class User: companyId: int, and to its table: companyId: company", "It is not known in which company a `User` is"), NULL;
  return found;
}

static bool in_company(const Table *t) {
  for (int k = 0; t && k < t->field_count; k++) if (t->fields[k].is_company) return true;
  return false;
}

// Is this the company of an account, such as user.companyId, or the id of a Company?
static bool is_company_id(const Node *n) {
  while (n->kind == N_CONVERT) n = n->a;
  const char *field = company_field();
  if (!field || !program->users || n->kind != N_FIELD || !n->a || !n->a->type || n->a->type->kind != TY_CLASS) return false;
  const Class *c = n->a->type->class;
  if (c == program->users->class) return !strcmp(n->name, field);
  if (strcmp(c->name, "Company")) return false;
  const Table *t = find_table_of(c);
  return t && t->auto_field >= 0 && !strcmp(n->name, c->fields[t->auto_field]->name);
}

// A name that all companies share would mix their data: cache.get("top") in a page of one company.
static void check_company_name(const Node *n, const char *what) {
  const Fn *fn = outer_fn();
  if (!company_field() || !fn || !fn->user_var || !n || has_error(n->type) || is_company_id(n) || is_user_id(n)) return;
  for (int i = 0; n->kind == N_STRING && i < n->item_count; i++) if (n->items[i]->kind != N_TEXT && (is_company_id(n->items[i]) || is_user_id(n->items[i]))) return;
  error_at(n->loc, text_format("Put the company into the name, like: \"orders {user.%s}\". If all companies may share it, put this call into a normal `fn`.", company_field()), "%s would be shared by all companies", what);
}

// Tests, and code that only the owner of the website starts, can use everything.
static bool is_free_code(void) {
  const Fn *fn = outer_fn();
  return !fn || fn->is_test || fn->is_change || fn->is_loose || fn->is_test_data || (!fn->class && !fn->is_page && !fn->is_api && !strcmp(fn->name, "main"));
}

// Inside `allow user`, a new row belongs to that user, without writing it.
static void fill_owner(Node *n, const Class *c) {
  const Table *t = n->table;
  const Fn *fn = outer_fn();
  for (int k = 0; t && fn && fn->user_var && k < t->field_count; k++) {
    if (!t->fields[k].is_owner || t->fields[k].is_auto) continue; // a new Company
    for (int i = 0; i < n->arg_count; i++) if (n->args[i].name && !strcmp(n->args[i].name, c->fields[k]->name)) return;
    Node *id = new_node(N_FIELD, n->loc), *name = new_node(N_NAME, n->loc);
    name->name = "user";
    id->name = t->fields[k].is_company ? company_field() : program->users->class->fields[program->users->auto_field]->name;
    id->loc2 = n->loc;
    id->a = name;
    if (!id->name) return;
    Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
    for (int i = 0; i < n->arg_count; i++) args[i] = n->args[i];
    args[n->arg_count++] = (Arg){.name = c->fields[k]->name, .loc = n->loc, .value = id};
    n->args = args;
  }
}

static void check_given_owner(const Arg *arg, bool company) {
  if (company) {
    if (!is_free_code() && !has_error(arg->value->type) && !is_company_id(arg->value))
      error_at(arg->value->loc, "Inside `allow user`, leave it out. Otherwise give the id of a `Company`, such as company.id, or write: anyCompany: true", "`%s` says which company this row belongs to, so it cannot be any number", arg->name);
    return;
  }
  if (!is_free_code() && !has_error(arg->value->type) && !is_user_id(arg->value))
    error_at(arg->value->loc, "Inside `allow user`, leave it out: the row then belongs to `user`. " OWNER_HELP, "`%s` says who owns this row, so it cannot be any number", arg->name);
}

// db.all<Note>(sql"...", anyUser: true)
static bool take_any_user(Node *n, bool inserts) {
  const char *name = n->arg_count ? n->args[n->arg_count - 1].name : NULL;
  bool company = name && !strcmp(name, "anyCompany");
  if (!name || (!company && (inserts || strcmp(name, "anyUser")))) return false;
  if (company && !company_field()) error_at(n->args[n->arg_count - 1].loc, "Remove it.", "This program has no companies");
  const Arg *arg = &n->args[--n->arg_count];
  if (arg->value->kind != N_BOOL || !arg->value->flag) error_at(arg->loc, "Leave it out to use only the rows of one user.", "Only `%s: true` can be written here", company ? "anyCompany" : "anyUser");
  return true;
}

// The rows of a company need the longer word, so it is never by mistake.
static void check_any(const Node *n, bool company, Loc loc) {
  const Table *t = n->table;
  if (!company && in_company(t)) error_at(loc, "Write `anyCompany: true`, and only for your own staff or before the login.", "The rows of `%s` belong to a company, so `anyUser` is not enough", t->name);
  for (int k = 0; company && t && !in_company(t) && k < t->field_count; k++) if (t->fields[k].is_owner) error_at(loc, "Write: anyUser: true", "The rows of `%s` belong to one user, not to a company", t->name);
}

// Owned rows can only be used with `owner = {user.id}` after `where`, and an `or` may not go around it.
// `condition`: the SQL is only the part after `where`, about this table.
static void check_owner_kind(const Node *n, const Node *sql, const Table *condition, bool company) {
  const Table *owned = NULL;
  const char *column = NULL;
  bool ok = false, after_where = condition != NULL;
  int needed = 0, seen = 0; // of a company: each table in the SQL needs its own condition
  int state = 0, depth = 0, found_at = 0, or_at = 1000; // state: 1 after the column, 2 after its =
  char in = 0;
  if (is_free_code()) return;
  for (int f = 0; condition && f < condition->field_count; f++) if (condition->fields[f].is_owner && condition->fields[f].is_company == company) needed++, owned = condition, column = column_name(condition->fields[f].name);
  // First the table, as it can come after the column.
  for (int round = 0; round < 2; round++) {
    state = depth = 0, in = 0;
    for (int i = 0; i < sql->item_count; i++) {
      Node *part = sql->items[i];
      if (part->kind != N_TEXT) {
        if (state == 2 && after_where && company && is_company_id(part)) found_at = seen++ && found_at > depth ? found_at : depth;
        else if (state == 2 && after_where && !ok && !company && is_user_id(part)) ok = true, found_at = depth;
        state = 0;
        continue;
      }
      for (const char *p = part->name; *p;) {
        if (in) {
          if (in == '-' ? *p == '\n' : in == '*' ? *p == '*' && p[1] == '/' : *p == in) p += in == '*', in = 0;
          p++;
          continue;
        }
        if (*p == '\'' || (*p == '-' && p[1] == '-') || (*p == '/' && p[1] == '*')) {
          in = *p == '/' ? '*' : *p;
          p += in == '\'' ? 1 : 2;
          continue;
        }
        size_t len = 0;
        while ((p[len] | 32) >= 'a' && (p[len] | 32) <= 'z' ? true : (p[len] >= '0' && p[len] <= '9') || p[len] == '_' || (unsigned char)p[len] >= 0x80) len++;
        if (!len) {
          if (*p == '(') depth++;
          if (*p == ')') depth--;
          if (*p == '=' && state == 1) state = 2;
          else if (*p != ' ' && *p != '\n' && *p != '\t' && *p != '\r' && *p != '"' && *p != '`') state = 0;
          p++;
          continue;
        }
        char *word = text_copy(p, len);
        for (char *c = word; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        p += len;
        state = 0;
        if (!round) {
          for (int k = 0; k < program->table_count; k++) {
            const Table *t = program->tables[k];
            if (t->class && !strcasecmp(t->name, word))
              for (int f = 0; f < t->field_count; f++) if (t->fields[f].is_owner && t->fields[f].is_company == company) needed += !company || *p != '.', owned = t, column = column_name(t->fields[f].name);
          }
          continue;
        }
        if (!strcmp(word, "where")) after_where = true;
        if (after_where && (!strcmp(word, "or") || !strcmp(word, "not") || !strcmp(word, "union") || !strcmp(word, "except")) && depth < or_at) or_at = depth;
        if (company) {
          for (int k = 0; k < program->table_count; k++)
            for (int f = 0; f < program->tables[k]->field_count; f++) if (program->tables[k]->fields[f].is_company && !strcasecmp(word, column_name(program->tables[k]->fields[f].name))) state = 1;
        } else if (column && !strcasecmp(word, column)) state = 1;
      }
    }
    if (!owned) return;
  }
  if (company) {
    ok = seen >= needed;
    if (ok && or_at > found_at) return;
    error_at(n->loc, ok ? text_format("Put the other part in ( ), like: where %s = {user.%s} and (a = 1 or b = 2)", column, company_field()) : text_format("Add after `where`, for each table with companies: %s = {user.%s}. Only for your own staff, write: sql\"...\", anyCompany: true", column, company_field()),
             ok ? "Because of the `or`, `not` or `union`, this can also use rows of `%s` of other companies" : "Every row of `%s` belongs to one company, but this uses the rows of all companies", owned->name);
    return;
  }
  if (ok && or_at > found_at) return;
  error_at(n->loc, ok ? text_format("Put the other part in ( ), like: where %s = {user.id} and (a = 1 or b = 2)", column) : text_format(condition ? "Add to the condition: %s = {user.id}. If everyone may use these rows, write: sql\"...\", anyUser: true" : "Add after `where`: %s = {user.id}. If everyone may use these rows, write: sql\"...\", anyUser: true", column),
           ok ? "Because of the `or`, `not` or `union`, this can also use rows of `%s` that belong to others" : "Every row of `%s` belongs to one user, but this uses the rows of everyone", owned->name);
}

static void check_owner(const Node *n, const Node *sql, const Table *condition) {
  check_owner_kind(n, sql, condition, false);
  if (company_field()) check_owner_kind(n, sql, condition, true);
}

// The rows inside the rows get the same `user` or company, so both kinds cannot be in one answer.
static const Table *other_kind_inside(Class *c, bool company) {
  look_at_view(c);
  for (int i = 0; i < c->related_count; i++) {
    const Table *t = c->related[i].table;
    for (int k = 0; k < t->field_count; k++) if (t->fields[k].is_owner && t->fields[k].is_company != company) return t;
    const Table *deeper = c->related[i].class ? other_kind_inside(c->related[i].class, company) : NULL;
    if (deeper) return deeper;
  }
  return NULL;
}

// Without SQL, as in db.one<Note>(id) or db.all<Note>(), only the rows of `user` are used. Gives the id of the user.
static Node *own_rows(Node *n) {
  const Table *t = n->table;
  const Fn *fn = outer_fn();
  bool reads = (n->op == DB_ALL || n->op == DB_ONE) && n->declared && n->declared->kind == TY_CLASS;
  bool own = false;
  for (int k = 0; t && k < t->field_count; k++) own |= t->fields[k].is_owner;
  if (!own) t = reads ? owned_inside(n->declared->class) : NULL; // the rows inside the rows
  if (t && !is_free_code()) {
    const bool company = in_company(t);
    const Table *other = reads ? other_kind_inside(n->declared->class, company) : NULL;
    if (other) error_at(n->loc, "Ask for them in two steps.", "Rows of `%s` belong to a company, and rows of `%s` to one user, so they cannot be in one answer", company ? t->name : other->name, company ? other->name : t->name);
    if (!fn->user_var && company) {
      error_at(n->loc, text_format("Use it inside `allow user`, or say which company: sql\"... = {company.id}\". Only for your own staff or before the login, add: anyCompany: true"), "Every row of `%s` belongs to one company, but this uses the rows of all companies", t->name);
      return NULL;
    }
    if (!fn->user_var) {
      error_at(n->loc, "Use it inside `allow user`, or write the owner yourself: sql\"... = {user.id}\". If everyone may use these rows, add: anyUser: true", "Every row of `%s` belongs to one user, but this uses the rows of everyone", t->name);
      return NULL;
    }
    Node *id = new_node(N_FIELD, n->loc), *name = new_node(N_NAME, n->loc);
    name->name = "user";
    id->name = company ? company_field() : program->users->class->fields[program->users->auto_field]->name;
    id->loc2 = n->loc;
    id->a = name;
    if (!id->name) return NULL;
    check_needed(id, &type_int);
    if (!(company ? is_company_id(id) : is_user_id(id))) error_at(n->loc, "Give the other variable another name.", "`user` is not the visitor here, so the owner of the rows is not known"); // hidden by another name
    return id;
  }
  return NULL;
}

// ---------- app.companyDatabases(): one database for each company ----------

static bool sql_has(const Node *sql, const char *word);

// The database of a command: that of the company when the SQL uses one of its tables.
static int base_of_command(const Node *n, const Node *sql) {
  if (!program->company_bases || n->c) return database_number(n->c);
  if (n->table && n->table->base == COMPANY_BASE) return COMPANY_BASE;
  for (int i = 0; !n->table && sql && i < program->table_count; i++) if (program->tables[i]->base == COMPANY_BASE && sql_has(sql, program->tables[i]->name)) return COMPANY_BASE;
  return 0;
}

// c.id and c.id, or user.companyId two times
static bool same_id(const Node *a, const Node *b) {
  while (a && a->kind == N_CONVERT) a = a->a;
  while (b && b->kind == N_CONVERT) b = b->a;
  if (!a || !b || a->kind != b->kind) return false;
  if (a->kind == N_NAME) return !strcmp(a->name, b->name);
  return a->kind == N_FIELD && !strcmp(a->name, b->name) && same_id(a->a, b->a);
}

// The value after `company_id =` in SQL, or NULL. `other`: a second one that may be another company.
static Node *company_in_sql(const Node *sql, Node **other) {
  Node *found = NULL;
  int state = 0; // 1 after the column, 2 after its =
  for (int i = 0; i < sql->item_count; i++) {
    Node *part = sql->items[i];
    if (part->kind != N_TEXT) {
      if (state == 2 && !found) found = part; else if (state == 2 && !same_id(found, part)) *other = part;
      state = 0;
      continue;
    }
    for (const char *p = part->name; *p;) {
      size_t len = 0;
      while (isalnum((unsigned char)p[len]) || p[len] == '_' || (unsigned char)p[len] >= 0x80) len++;
      if (!len) {
        if (*p == '=' && state == 1) state = 2; else if (!strchr(" \n\t\r\"`", *p)) state = 0;
        p++;
        continue;
      }
      const char *word = text_copy(p, len);
      state = 0;
      for (int k = 0; k < program->table_count; k++)
        for (int f = 0; f < program->tables[k]->field_count; f++) if (program->tables[k]->fields[f].is_company && !program->tables[k]->fields[f].is_auto && !strcasecmp(word, column_name(program->tables[k]->fields[f].name))) state = 1;
      p += len;
    }
  }
  return found;
}

// Finds out of which company the rows are. The id was checked before: `user` can only reach the own company.
static void find_company_database(Node *n) {
  Node *sql = NULL, *other = NULL;
  for (int i = 0; i < n->arg_count && !sql; i++) if (n->args[i].value->kind == N_SQL) sql = n->args[i].value;
  if (!program->company_bases || base_of_command(n, sql) != COMPANY_BASE) return;
  const Fn *fn = outer_fn();
  if (fn && fn->is_change) { error_at(n->loc, "Asaan adds and renames columns there by itself, see `was` in a table.", "A `change` is only for the tables in `db`, not for the databases of companies"); return; }
  if (n->flag && !(sql && company_in_sql(sql, &other))) { error_at(n->loc, "Ask one company after the other: for company in try await db.all<Company>(anyCompany: true) { ... sql\"... company_id = {company.id}\", anyCompany: true }", "Each company has its own database, so `anyCompany` cannot see all of them at once"); return; }
  if (n->b) n->company = n->b;
  for (int i = 0; !n->company && n->table && n->table->class && i < n->arg_count; i++) {
    const int k = n->args[i].name ? n->args[i].input : -1;
    if (k >= 0 && k < n->table->field_count && n->table->fields[k].is_company) n->company = n->args[i].value;
  }
  if (!n->company && sql) n->company = company_in_sql(sql, &other);
  if (other) { error_at(other->loc, "Ask one company after the other.", "Each company has its own database, so one command can only be about one company"); return; }
  const Node *id = n->company;
  while (id && id->kind == N_CONVERT) id = id->a;
  if (id && (id->kind == N_FIELD || id->kind == N_NAME || id->kind == N_INT || id->kind == N_TEMP || has_error(id->type))) return;
  if (id) error_at(id->loc, "Put it into a `let` first, and use that name.", "The id of the company must be a simple value here");
  else error_at(n->loc, "Add to the condition: company_id = {company.id}. In `db.insert`, give `companyId`.", "Each company has its own database, so it must be known which company this is about");
}

// ---------- auth. ----------

static bool is_secret_field(const Node *n) {
  while (n->kind == N_CONVERT || n->kind == N_SAFE) n = n->kind == N_SAFE ? n->b : n->a;
  if (n->kind == N_NULL) return true;
  const Field *f = n->kind == N_FIELD && n->a && n->a->type && n->a->type->kind == TY_CLASS ? find_field(n->a->type->class, n->name) : NULL;
  return f && f->is_secret;
}

// For auth.token: where the class User has the email and the saved password. Gives false after an error.
static bool find_login_fields(Loc loc) {
  const Table *t = program->users;
  const Class *c = t->class;
  int email = -1, password = -1, secrets = 0;
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (!strcmp(f->name, "email") && f->type == &type_string && !f->is_secret) email = i;
    if (!f->is_secret || plain(f->type)->kind != TY_STRING) continue;
    if (!secrets++ || !strcmp(f->name, "passwordHash")) password = i;
  }
  if (secrets > 1 && strcmp(c->fields[password]->name, "passwordHash")) password = -1;
  if (email < 0 || password < 0) return error_at(loc, "Add to the class User: email: string, and: secret passwordHash: string", "`auth.token` needs the fields `email` and `passwordHash` in `User`"), false;
  bool unique = email < t->field_count && t->fields[email].is_unique;
  for (int i = 0; i < t->index_count; i++) unique |= t->indexes[i].is_unique && t->indexes[i].count == 1 && !strcmp(t->indexes[i].names[0].name, "email");
  if (!unique) return error_at(loc, "Add to the table of User: email: unique", "`auth.token` finds the account by its email, so two accounts cannot have the same one"), false;
  program->login_email = email + 1;
  program->login_password = password + 1;
  return true;
}

static Type *check_auth(Node *n) {
  static const struct { const char *name; const char *inputs[4]; const char *usage; } calls[] = {
    {NULL, {0}, NULL},
    {"hash", {"password"}, "let hash = try await auth.hash(password)"},
    {"check", {"password", "hash", "login"}, "try await auth.check(password, user?.passwordHash, login: email)"},
    {"signIn", {"user", "goTo"}, "try await auth.signIn(user, goTo: \"/\")"},
    {"signOut", {"everywhere"}, "try await auth.signOut()"},
    {"user", {0}, "let user = try await auth.user()"},
    {"resetCode", {"user"}, "let code = try await auth.resetCode(user)"},
    {"userOfCode", {"code"}, "let user = try await auth.userOfCode(code)"},
    {"token", {"email", "password", "days"}, "return try await auth.token(email, password, days: 30)"},
    {"endToken", {0}, "try await auth.endToken()"},
    {"newCode", {0}, "let secret = auth.newCode()"},
    {"codeImage", {"secret", "name"}, "raw(auth.codeImage(user.codeSecret, name: user.email))"},
    {"checkCode", {"code", "secret", "login"}, "try await auth.checkCode(code, user.codeSecret, login: user.email)"},
  };
  int call = sizeof calls / sizeof *calls - 1;
  while (call && strcmp(calls[call].name, n->name)) call--;
  bool right = call && n->kind == N_METHOD && !n->flag && !n->declared;
  if (!right || !need_users(n->loc)) {
    check_args_only(n);
    if (!call) error_at(n->loc2, "`auth` has: hash, check, signIn, signOut, user, resetCode, userOfCode, token, endToken, newCode, codeImage and checkCode.", "`auth` has nothing called `%s`", n->name);
    else if (!right) error_at(n->loc, text_format("Use it like: %s", calls[call].usage), "`auth.%s` is not used correctly", n->name);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  Type *user = program->users->class->type;
  bool quick = call == AUTH_NEW_CODE || call == AUTH_CODE_IMAGE; // no waiting, and no errors
  if (!quick) takes_time(n, text_format("auth.%s", n->name));
  const Fn *fn = outer_fn();
  if ((call == AUTH_SIGN_IN || call == AUTH_SIGN_OUT) && !(fn && (fn->is_server || (fn->is_api && (strncmp(fn->name, "GET ", 4) || (fn->finishes_login && call == AUTH_SIGN_IN))))))
    error_at(n->loc, "Send a form with method=\"post\" to it. Other websites can make a browser open a page or a GET address.", "`auth.%s` can only be used in an `api` that is not GET, or in a `server fn`", n->name);
  if (fn && fn->step && (call == AUTH_SIGN_IN || call == AUTH_SIGN_OUT || call == AUTH_TOKEN || call == AUTH_END_TOKEN)) return error_at(n->loc, "Do it in an `api`.", "`auth.%s` cannot be used in `%s`", n->name, fn->name), &type_error;
  if (call == AUTH_USER && !(fn && (fn->is_api || fn->is_page || fn->is_server))) error_at(n->loc, NULL, "`auth.user` can only be used inside an `api`, a `page` or a `server fn`");

  if (fn && (fn->needs_token || fn->is_socket) && (call == AUTH_SIGN_IN || call == AUTH_SIGN_OUT))
    error_at(n->loc, fn->is_socket ? "Use it in an `api` that is not GET." : "To end the token, use: try await auth.endToken()", "`auth.%s` needs an answer with a cookie, and here there is none", n->name);
  if (call == AUTH_TOKEN && !(fn && fn->is_api && !fn->is_socket && strncmp(fn->name, "GET ", 4)))
    error_at(n->loc, "Write it like: api POST \"/token\" (email: string, password: string): string fails allow public { ... }. A password in a GET address can be seen by others.", "`auth.token` can only be used in an `api` that is not GET");
  else if (call == AUTH_TOKEN) find_login_fields(n->loc);
  if (call == AUTH_END_TOKEN && !(fn && fn->needs_token)) error_at(n->loc, "It ends the token that the request came with.", "`auth.endToken` can only be used directly in an `api` with `allow token`");

  Fn *make = mem(sizeof *make);
  *make = (Fn){.name = text_format("auth.%s", n->name), .loc = n->loc, .result = &type_nothing, .fails = !quick, .inputs = mem(sizeof(Input) * 4)};
  for (; make->input_count < 4 && calls[call].inputs[make->input_count]; make->input_count++) {
    const char *name = calls[call].inputs[make->input_count];
    Type *t = !strcmp(name, "user") ? user : !strcmp(name, "everywhere") ? &type_bool : !strcmp(name, "days") ? &type_int : !strcmp(name, "hash") || !strcmp(name, "secret") || !strcmp(name, "goTo") ? optional_of(&type_string) : &type_string;
    make->inputs[make->input_count] = (Input){.name = name, .loc = n->loc, .type = t};
  }
  // An input that can be left out is written here, as null or false.
  const char *extra = call == AUTH_SIGN_IN ? "goTo" : call == AUTH_SIGN_OUT ? "everywhere" : call == AUTH_TOKEN ? "days" : NULL;
  bool given = n->arg_count >= make->input_count;
  for (int i = 0; i < n->arg_count; i++) given |= extra && n->args[i].name && !strcmp(n->args[i].name, extra);
  if (call == AUTH_SIGN_IN && given && fn && fn->is_server) error_at(n->loc, "Use goTo(\"/\") in the page, after the call.", "A `server fn` cannot go to another page");
  if (extra && !given) {
    Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
    for (int i = 0; i < n->arg_count; i++) args[i] = n->args[i];
    args[n->arg_count++] = (Arg){.name = extra, .loc = n->loc, .value = new_node(call == AUTH_SIGN_IN ? N_NULL : call == AUTH_TOKEN ? N_INT : N_BOOL, n->loc)};
    if (call == AUTH_TOKEN) args[n->arg_count - 1].value->name = "30";
    n->args = args;
  }
  Node *hash = NULL;
  for (int i = 0; (call == AUTH_CHECK || call == AUTH_CHECK_CODE || call == AUTH_CODE_IMAGE) && i < n->arg_count; i++)
    if (n->args[i].name ? !strcmp(n->args[i].name, call == AUTH_CHECK ? "hash" : "secret") : i == (call != AUTH_CODE_IMAGE)) hash = n->args[i].value;
  secret_ok = hash;
  int errors = mistakes();
  check_inputs(n, make);
  if (hash && call == AUTH_CHECK_CODE && mistakes() == errors && !is_secret_field(hash))
    error_at(hash->loc, "In the class User, write: secret codeSecret: string? = null. Then it can never be shown or sent by mistake.", "The saved secret of the code must be a `secret` field");
  if (hash && call == AUTH_CHECK && mistakes() == errors && !is_secret_field(hash))
    error_at(hash->loc, "In the class User, write: secret passwordHash: string. Then it can never be shown or sent by mistake.", "The saved password must be a `secret` field");
  n->kind = N_AUTH;
  n->op = call;
  n->a = NULL;
  n->fn = make;
  if (!quick) can_fail(n, text_format("`auth.%s`", n->name));
  return make->result = call == AUTH_CODE_IMAGE ? &type_html : call == AUTH_NEW_CODE ? &type_string : call == AUTH_CHECK_CODE ? &type_bool : call == AUTH_HASH || call == AUTH_RESET_CODE || call == AUTH_TOKEN ? &type_string : call == AUTH_CHECK ? &type_bool : call == AUTH_USER || call == AUTH_USER_OF_CODE ? optional_of(user) : &type_nothing;
}
