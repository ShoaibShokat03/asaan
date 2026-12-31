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

#include "member_check.h"

static void check_allow(const Route *r) {
  const Fn *fn = r->fn;
  if (!fn->needs_user || !need_users(fn->allow_loc)) return;
  if (fn->role && !strncmp(fn->role, MEMBER_ROLE, strlen(MEMBER_ROLE))) {
    if (!program->members) error_at(fn->allow_loc, MEMBER_HELP, "`allow member` needs a table that says who is in which company");
    else if (strcmp(fn->role, MEMBER_ROLE) && !find_field(program->members->class, "role")) error_at(fn->allow_loc, text_format("Add to the class %s: role: string = \"user\"", program->members->class->name), "`allow member(...)` needs the field `role`");
  } else if (fn->role) {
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
  const char *allow = fn->role ? text_format("allow %s", allow_text(fn->role)) : "allow user";
  if (!from || !from->needs_user || !role_is_inside(from->role, fn->role)) {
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

// Did the visitor send this object? Then its id can be any number.
static bool is_sent(const Node *n) {
  while (n && (n->kind == N_FIELD || n->kind == N_INDEX || n->kind == N_CONVERT || n->kind == N_SAFE)) n = n->kind == N_SAFE ? n->b : n->a;
  const Var *v = n && n->kind == N_NAME ? n->var : NULL;
  return v && v->kind == VAR_INPUT && v->owner && (v->owner->is_page || v->owner->is_api || v->owner->is_server) && v != v->owner->user_var;
}

// Is this the id of an account, such as user.id?
static bool is_user_id(const Node *n) {
  while (n->kind == N_CONVERT) n = n->a;
  const Table *t = program->users;
  return t && n->kind == N_FIELD && n->a && n->a->type && n->a->type->kind == TY_CLASS && n->a->type->class == t->class && t->auto_field >= 0 && !strcmp(n->name, t->class->fields[t->auto_field]->name) && !is_sent(n->a);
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
  if (!field || !program->users || n->kind != N_FIELD || !n->a || !n->a->type || n->a->type->kind != TY_CLASS || is_sent(n->a)) return false;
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

// The name of a file that the visitor chooses: "bills/{id}.pdf" also gives the bills of the other companies. `folder` can be NULL.
static void check_company_file(const Node *folder, const Node *name) {
  const Fn *fn = outer_fn();
  if (!company_field() || !fn || !fn->user_var) return;
  bool sent = false, apart = false;
  for (int k = 0; k < 2; k++) {
    const Node *n = k ? name : folder;
    if (!n || has_error(n->type)) continue;
    if (n->kind != N_STRING) sent |= is_sent(n);
    for (int i = 0; n->kind == N_STRING && i < n->item_count; i++) if (n->items[i]->kind != N_TEXT) sent |= is_sent(n->items[i]), apart |= is_company_id(n->items[i]) || is_user_id(n->items[i]);
  }
  if (sent && !apart) warn_at(name->loc, text_format("Put the company into the folder, like: \"files/{user.%s}\". Or take the name from a row of the database.", company_field()), "The visitor chooses this file, so it can be one of another company");
}

// Tests, and code that only the owner of the website starts, can use everything.
static bool is_free_code(void) {
  const Fn *fn = outer_fn();
  return !fn || fn->is_test || fn->is_change || fn->is_loose || fn->is_test_data || (!fn->class && !fn->is_page && !fn->is_api && !strcmp(fn->name, "main"));
}

// The id of a Company opens its rows, so a Company comes only from the database: not from a visitor, and not from a number.
static bool is_company_class(const Class *c) {
  return company_field() && c && !strcmp(c->name, "Company") && find_table_of(c);
}
static void not_made_company(Loc loc, const Class *c) {
  if (is_company_class(c) && !is_free_code()) error_at(loc, "Read it: try await db.one<Company>(id). For a new one: try await db.insert<Company>(name: name)", "A `Company` cannot be made here, because its id opens all rows of that company");
}
static bool has_company(Type *t) {
  if (!t || t->visiting) return false;
  t->visiting = true;
  bool found = t->kind == TY_CLASS && is_company_class(t->class);
  if (!found && t->item) found = has_company(t->item);
  for (int i = 0; !found && t->kind == TY_CLASS && i < t->class->field_count; i++) found = has_company(t->class->fields[i]->type);
  t->visiting = false;
  return found;
}
static void not_sent_company(Type *t, Loc loc) {
  if (company_field() && has_company(t)) error_at(loc, "Get its id, and read it: try await db.one<Company>(id)", "A visitor cannot send a `Company`, because its id opens all rows of that company");
}
static void not_set_company(const Node *place) { // user.companyId = 5
  if (!is_free_code() && is_company_id(place)) error_at(place->loc, "Change it in the database: db.update<User>(id, ...). There it is checked too.", "`%s` opens all rows of that company, so it cannot be changed here", place->name);
}

static void not_with_company(const Arg *arg, const Class *c) {
  if (is_free_code() || !company_field()) return;
  const Table *t = find_table_of(c);
  bool opens = c == (program->users ? program->users->class : NULL) ? !strcmp(arg->name, company_field()) : is_company_class(c) && t->auto_field >= 0 && !strcmp(arg->name, c->fields[t->auto_field]->name);
  if (opens) error_at(arg->loc, "Change it in the database: db.update<User>(id, ...). There it is checked too.", "`%s` opens all rows of that company, so it cannot be changed here", arg->name);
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

// ---------- Owned rows in SQL ----------
// Owned rows can only be used with `owner = {user.id}` after `where`. Each `select` is a part of its own, with its own tables
// and its own `where`. Inside a part, an `or` may not go around the condition.

typedef struct { const Table *table; const char *column, *name; int part, depth; bool done; } OwnedTable; // name: how the SQL calls it
typedef struct { int depth, or_at; } SqlPart;
typedef struct {
  OwnedTable tables[32];
  SqlPart parts[64];
  int table_count, part_count, depth;
  int part_at[64];                  // the part of each depth of ( )
  bool where_at[64], in_set, is_full; // is_full: too much to check, so it is refused
  char in;                          // in a text or a comment
  int state;                        // 1 after the column, 2 after its =, 3 after the right value
  const char *before;               // a, in: a.user_id
  OwnedTable *last;
  Node *moved;                      // set company_id = {this}
} SqlScan;

static bool sql_word_in(const char *word, const char *list) { return strstr(list, text_format(" %s ", word)) != NULL; }

static size_t sql_word_length(const char *p) {
  size_t len = 0;
  while (isalnum((unsigned char)p[len]) || p[len] == '_' || (unsigned char)p[len] >= 0x80) len++;
  return len;
}

static const char *sql_word_at(const char *p) { // the next word in small letters, or ""
  p += strspn(p, " \n\t\r\"`");
  char *word = text_copy(p, sql_word_length(p));
  for (char *c = word; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
  return word;
}

static void sql_new_part(SqlScan *s) {
  if (s->part_count == 64) { s->is_full = true; return; }
  s->parts[s->part_count] = (SqlPart){s->depth, 1000};
  s->part_at[s->depth] = s->part_count++;
  s->where_at[s->depth] = false;
}

static const char *owner_column(const Table *t, bool company) {
  for (int f = 0; f < t->field_count; f++) if (t->fields[f].is_owner && t->fields[f].is_company == company) return column_name(t->fields[f].name);
  return NULL;
}

static void sql_table(SqlScan *s, const Table *t, bool company, const char *name) {
  const char *column = t->class ? owner_column(t, company) : NULL;
  if (!column) return;
  if (s->table_count == 32) { s->is_full = true; return; }
  s->tables[s->table_count++] = (OwnedTable){t, column, name, s->part_at[s->depth], 0, false};
}

// One word of the SQL. `next` is the text after it. In the first round the tables are found, in the second their conditions.
static void sql_word(SqlScan *s, const char *word, const char *next, bool company, bool tables) {
  int d = s->depth;
  const char *before = s->before;
  s->before = *next == '.' || (strchr("\"`", *next) && *next && next[1] == '.') ? word : NULL;
  if (s->state == 3 && sql_word_in(word, " is in like between ") && s->last) s->last->done = false; // (user_id = {user.id}) is false
  s->state = 0;
  if (!before && sql_word_in(word, " union except intersect ")) { sql_new_part(s); return; }
  if (!before && sql_word_in(word, " select order group having limit returning set ")) s->where_at[d] = false, s->in_set = !strcmp(word, "set");
  if (!before && !strcmp(word, "where")) s->where_at[d] = true, s->in_set = false;
  if (!before && s->where_at[d] && sql_word_in(word, " or xor not case ") && d < s->parts[s->part_at[d]].or_at) s->parts[s->part_at[d]].or_at = d;
  if (tables && !s->before) for (int k = 0; k < program->table_count; k++) if (!strcasecmp(program->tables[k]->name, word)) {
    const char *name = sql_word_at(next + (*next == '"' || *next == '`'));
    const char *gap = next + strspn(next, " \n\t\r\"`");
    if (!strcmp(name, "as")) name = sql_word_at(gap + 2);
    if (!*name || sql_word_in(name, " where join on inner left right full cross natural outer order group having limit offset set values select union except intersect using default returning window indexed not for ")) name = word;
    sql_table(s, program->tables[k], company, name);
  }
  if (tables || !(s->where_at[d] || s->in_set)) return;
  for (int i = 0; i < s->table_count; i++) {
    OwnedTable *t = &s->tables[i];
    if (t->part != s->part_at[d] || (t->done && !s->in_set) || strcasecmp(t->column, word) || (before && strcmp(before, t->name))) continue;
    s->last = t;
    s->state = 1;
    return;
  }
}

static void sql_scan(SqlScan *s, const Node *sql, bool company, bool tables) {
  for (int i = 0; i < sql->item_count && !s->is_full; i++) {
    Node *part = sql->items[i];
    if (part->kind != N_TEXT) {
      bool right = s->state == 2 && !s->in && (company ? is_company_id(part) : is_user_id(part));
      if (right && !s->in_set) s->last->done = true, s->last->depth = s->depth;
      if (s->state == 2 && s->in_set && !right) s->moved = part;
      s->state = right && !s->in_set ? 3 : 0;
      continue;
    }
    for (const char *p = part->name; *p && !s->is_full;) {
      if (s->in) {
        if (s->in == '-' ? *p == '\n' : s->in == '*' ? *p == '*' && p[1] == '/' : *p == s->in) p += s->in == '*', s->in = 0;
        p++;
        continue;
      }
      if (*p == '\'' || (*p == '-' && p[1] == '-') || (*p == '/' && p[1] == '*')) {
        s->in = *p == '/' ? '*' : *p;
        p += s->in == '\'' ? 1 : 2;
        continue;
      }
      size_t len = sql_word_length(p);
      if (len) {
        const char *word = sql_word_at(p);
        p += len;
        sql_word(s, word, p, company, tables);
        continue;
      }
      if (*p == '(') {
        if (s->depth == 63) { s->is_full = true; return; }
        s->depth++;
        s->part_at[s->depth] = s->part_at[s->depth - 1];
        s->where_at[s->depth] = s->where_at[s->depth - 1];
        const char *first = sql_word_at(p + 1);
        if (!strcmp(first, "select") || !strcmp(first, "with")) sql_new_part(s);
        if (!strcmp(first, "where")) p += 1 + strspn(p + 1, " \n\t\r") + 4; // count(*) filter (where ...) says nothing about the rows
      } else if (*p == ')') s->depth -= s->depth > 0;
      else if (*p == ';') sql_new_part(s);
      if (*p == '=' && s->state == 1) s->state = 2;
      else if (s->state == 3 && strchr("=<>+-*/|%&!", *p)) s->last->done = false, s->state = 0; // (user_id = {user.id}) = false
      else if (s->state != 3 && !strchr(" \n\t\r\"`", *p)) s->state = 0;
      if (!strchr(".\"`", *p)) s->before = NULL;
      p++;
    }
  }
}

// `condition`: the SQL is only the part after `where`, about this table.
static void check_owner_kind(const Node *n, const Node *sql, const Table *condition, bool company) {
  if (is_free_code()) return;
  SqlScan *s = mem(sizeof *s);
  for (int round = 0; round < 2; round++) {
    s->part_count = s->depth = s->state = 0;
    s->in = 0, s->in_set = false, s->before = NULL;
    sql_new_part(s);
    s->where_at[0] = condition != NULL;
    if (!round && condition) sql_table(s, condition, company, condition->name);
    sql_scan(s, sql, company, !round);
    if (!s->table_count && !s->is_full) return;
  }
  if (s->is_full) { error_at(n->loc, "Make two commands of it.", "This SQL is too long to check whose rows it uses"); return; }
  if (company && s->moved) {
    error_at(s->moved->loc, "Give the id of a `Company`, such as company.id. Only for your own staff, write: sql\"...\", anyCompany: true", "This moves the row to another company, so it cannot be any number");
    return;
  }
  // Of a company, each table needs its condition. Of a user, one of them is enough, but in the outermost `select` that has any.
  int outermost = 1000;
  for (int i = 0; i < s->table_count; i++) if (s->parts[s->tables[i].part].depth < outermost) outermost = s->parts[s->tables[i].part].depth;
  for (int i = 0; i < s->table_count; i++) {
    const OwnedTable *t = &s->tables[i];
    bool ok = t->done, wide = ok && s->parts[t->part].or_at <= t->depth;
    if (!company) {
      if (s->parts[t->part].depth != outermost) continue;
      for (int k = 0; k < s->table_count && !(ok && !wide); k++) if (s->tables[k].part == t->part && s->tables[k].done) ok = true, wide = s->parts[t->part].or_at <= s->tables[k].depth;
    }
    if (ok && !wide) continue;
    const char *id = company ? text_format("user.%s", company_field()) : "user.id";
    if (ok) error_at(n->loc, text_format("Put the other part in ( ), like: where %s = {%s} and (a = 1 or b = 2)", t->column, id), company ? "Because of the `or`, `not` or `union`, this can also use rows of `%s` of other companies" : "Because of the `or`, `not` or `union`, this can also use rows of `%s` that belong to others", t->table->name);
    else if (company) error_at(n->loc, text_format("Add after `where`, for each table with companies: %s = {%s}. Only for your own staff, write: sql\"...\", anyCompany: true", t->column, id), "Every row of `%s` belongs to one company, but this uses the rows of all companies", t->table->name);
    else error_at(n->loc, text_format(condition ? "Add to the condition: %s = {user.id}. If everyone may use these rows, write: sql\"...\", anyUser: true" : "Add after `where`, in each `select` with such rows: %s = {user.id}. If everyone may use these rows, write: sql\"...\", anyUser: true", t->column), "Every row of `%s` belongs to one user, but this uses the rows of everyone", t->table->name);
    return;
  }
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

// app.tokens(ownerOf)
static void check_token_owner(void) {
  static const char *const help = "Write it like: async fn ownerOf(ticket: string): User? fails { ... }";
  const Loc loc = program->token_owner_loc;
  if (!program->token_owner) return;
  here = file_of(loc.pos);
  if (!need_users(loc)) return;
  Fn *fn = find_fn_to_use(program->token_owner);
  if (!fn) { error_at(loc, help, "There is no function called `%s`", program->token_owner); return; }
  Type *user = program->users->class->type;
  bool right = fn->input_count == 1 && fn->inputs[0].type == &type_string && (fn->result == user || fn->result == optional_of(user));
  if (!right || fn->library || fn->js_library || fn->needs_user || fn->param_count) { error_at(loc, help, "`%s` must take one string, and give a `User?`", fn->name); return; }
  bool some = false;
  for (int i = 0; i < program->route_count; i++) some |= program->routes[i]->fn->needs_token;
  if (!some) error_at(loc, "Write `allow token` at the `api` that the other program asks.", "`app.tokens` needs an `api` with `allow token`");
  program->token_owner_fn = fn;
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
    {"companies", {0}, "for company in try await auth.companies() { }"},
    {"member", {0}, "let member = try await auth.member()"},
    {"switchCompany", {"id"}, "try await auth.switchCompany(company.id)"},
    {"invite", {"email", "role"}, "let code = try await auth.invite(email, role: \"user\")"},
    {"join", {"code"}, "try await auth.join(code)"},
    {"companyOfAddress", {0}, "let company = try await auth.companyOfAddress()"},
  };
  int call = sizeof calls / sizeof *calls - 1;
  while (call && strcmp(calls[call].name, n->name)) call--;
  bool right = call && n->kind == N_METHOD && !n->flag && !n->declared;
  if (!right || !need_users(n->loc)) {
    check_args_only(n);
    if (!call) error_at(n->loc2, "`auth` has: hash, check, signIn, signOut, user, resetCode, userOfCode, token, endToken, newCode, codeImage and checkCode. For companies: companies, member, switchCompany, invite, join and companyOfAddress.", "`auth` has nothing called `%s`", n->name);
    else if (!right) error_at(n->loc, text_format("Use it like: %s", calls[call].usage), "`auth.%s` is not used correctly", n->name);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  if (call >= AUTH_COMPANIES && !check_member_call(n, call)) {
    check_args_only(n);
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
    Type *t = !strcmp(name, "user") ? user : !strcmp(name, "everywhere") ? &type_bool : !strcmp(name, "days") || !strcmp(name, "id") ? &type_int : !strcmp(name, "hash") || !strcmp(name, "secret") || !strcmp(name, "goTo") ? optional_of(&type_string) : &type_string;
    make->inputs[make->input_count] = (Input){.name = name, .loc = n->loc, .type = t};
  }
  // An input that can be left out is written here, as null or false.
  const char *extra = call == AUTH_SIGN_IN ? "goTo" : call == AUTH_SIGN_OUT ? "everywhere" : call == AUTH_TOKEN ? "days" : call == AUTH_INVITE ? "role" : NULL;
  bool given = n->arg_count >= make->input_count;
  for (int i = 0; i < n->arg_count; i++) given |= extra && n->args[i].name && !strcmp(n->args[i].name, extra);
  if (extra && !given) {
    Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
    for (int i = 0; i < n->arg_count; i++) args[i] = n->args[i];
    args[n->arg_count++] = (Arg){.name = extra, .loc = n->loc, .value = new_node(call == AUTH_SIGN_IN ? N_NULL : call == AUTH_TOKEN ? N_INT : call == AUTH_INVITE ? N_TEXT : N_BOOL, n->loc)};
    if (call == AUTH_TOKEN) args[n->arg_count - 1].value->name = "30";
    if (call == AUTH_INVITE) args[n->arg_count - 1].value->name = "user";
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
  if (call == AUTH_COMPANIES) return make->result = list_of(company_table()->class->type);
  if (call == AUTH_COMPANY_OF_ADDRESS) return make->result = optional_of(company_table()->class->type);
  if (call == AUTH_MEMBER) return make->result = optional_of(program->members->class->type);
  if (call == AUTH_INVITE) return make->result = &type_string;
  return make->result = call == AUTH_CODE_IMAGE ? &type_html : call == AUTH_NEW_CODE ? &type_string : call == AUTH_CHECK_CODE ? &type_bool : call == AUTH_HASH || call == AUTH_RESET_CODE || call == AUTH_TOKEN ? &type_string : call == AUTH_CHECK ? &type_bool : call == AUTH_USER || call == AUTH_USER_OF_CODE ? optional_of(user) : &type_nothing;
}
