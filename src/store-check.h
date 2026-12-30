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
static const Related *related_field(Class *c, int field);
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
    if (related_field(c, i)) continue;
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

static const char *plain_text(const Node *n) { return n->kind == N_STRING && n->item_count == 1 && n->items[0]->kind == N_TEXT ? n->items[0]->name : n->kind == N_TEXT ? n->name : NULL; }

#include "store_related.h"
#include "database_check.h"
#include "store_where.h"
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
    if (table && arg->input >= 0 && table->fields[arg->input].is_owner && !n->flag) check_given_owner(arg, table->fields[arg->input].is_company);
    if (want) require(arg->value, want);
  }
  return given;
}

// add 50 User (role: "admin"): the runtime makes up what is not given. See runtime/samples.h.
static void check_sample(Node *n, Class *c) {
  const Table *table = n->table;
  check_value(n->by->a, &type_int);
  if (table && table->base) error_at(n->loc, "Use a table in `db`.", "`testData` cannot fill the tables of `%s`", database_name(table->base));
  bool *given = check_fields(n, c, 0);
  for (int k = 0; table && k < c->field_count; k++) {
    Type *type = c->fields[k]->type;
    if (given[k] || k == table->auto_field || table->fields[k].is_now) continue;
    if (c->fields[k]->fallback) use_default(c->fields[k]->fallback);
    else if (type->kind != TY_OPTIONAL && !is_simple_value(type) && type->kind != TY_LIST && type->kind != TY_MAP && !is_simple_enum(type))
      error_at(n->loc, text_format("Write it like: add %s %s (%s: ...)", n->by->name, c->name, c->fields[k]->name), "Asaan cannot make up a value for `%s` (%s)", c->fields[k]->name, type->name);
  }
}

static void check_insert(Node *n, Class *c) {
  if (n->by && n->op == DB_INSERT) return check_sample(n, c);
  const Table *table = n->table;
  if (!n->flag) fill_owner(n, c);
  bool *given = check_fields(n, c, 0);
  for (int k = 0; table && k < c->field_count; k++) {
    if (given[k] || k == table->auto_field || table->fields[k].is_now) continue;
    if (c->fields[k]->fallback) use_default(c->fields[k]->fallback);
    else if (c->fields[k]->type->kind != TY_OPTIONAL) error_at(n->loc, NULL, "`db.%s` needs the field `%s` (%s)", n->name, c->fields[k]->name, c->fields[k]->type->name);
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
  if (!condition && n->table && (n->op == DB_ALL || n->op == DB_ONE)) { // only a condition, such as sql"price > 5"
    const char *first = sql->item_count && sql->items[0]->kind == N_TEXT ? sql->items[0]->name : "";
    first += strspn(first, " \n\t\r(");
    size_t len = strcspn(first, " \n\t\r=<>!.,()");
    bool part = len == 5 && !strncasecmp(first, "where", 5);
    for (int k = 0; k < n->table->field_count; k++) {
      const char *column = column_name(n->table->fields[k].name);
      part |= strlen(column) == len && !strncasecmp(first, column, len);
    }
    if (part) {
      error_at(sql->loc, text_format("Write a condition in normal code, like: (row) => row.id > 5. Or the whole command: sql\"select * from %s where ...\"", n->table->name), "`db.%s` needs a whole SQL command, and this is only a condition", n->name);
      return;
    }
  }
  if (!n->flag) check_owner(n, sql, condition);
  if (!(current && current->is_change)) check_sql_names(program, sql, condition, base_of_command(n, sql)); // a change is about old tables
}

static bool needs_table(Node *n, const Class *c) {
  int base = database_number(n->c);
  if (n->table && n->table->base == COMPANY_BASE && !n->c) return true; // see find_company_database
  if (n->table && n->table->base && base >= 0 && base != n->table->base) {
    const char *right = database_name(n->table->base);
    error_at(n->loc, text_format("Write: %s.%s<%s>(...)", right, n->name, c->name), "The table `%s` is in `%s`, not in `%s`", n->table->name, right, database_name(base));
  }
  if (n->table) return true;
  if (table_on_other_side(c->name)) error_at(n->loc, program->is_phone ? "Write `on phone` after the class, if this belongs to the phone. Else ask the server: write a `server fn` that gives the data, and call it." : "The server cannot see the phones. Leave out `on phone`, if this belongs to the server.", program->is_phone ? "The table of `%s` is on the server" : "The table of `%s` is on the phone", c->name);
  else error_at(n->loc, text_format("Add a table: table notes of %s%s { id: auto }", c->name, program->is_phone ? " on phone" : ""), "`%s` has no table", c->name);
  return false;
}

// The first value of db.update, db.delete and db.one: the id of a row, or sql"...".
static void check_which(Node *n, Class *c) {
  Arg *arg = n->arg_count && !n->args[0].name ? &n->args[0] : NULL;
  bool one = n->op == DB_ONE;
  if (!arg) {
    if (one) error_at(n->loc, "Write it like: try await db.one<Note>(id), or: try await db.one<Note>((note) => note.text == word)", "`db.one` needs an id or a condition");
    else error_at(n->loc, text_format("Write which rows, like: db.%s<%s>(id%s). A condition is also possible: (row) => row.%s == ... For all rows, write: (row) => true", n->name, c->name, n->op == DB_UPDATE ? ", ..." : "", c->fields[0]->name), "`db.%s` must say which rows", n->name);
    return;
  }
  arg->input = -1;
  if (arg->value->kind == N_LAMBDA) {
    check_where(n, arg->value, c);
    if (needs_table(n, c) && !n->flag) n->b = own_rows(n);
    return;
  }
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

// db.all<Note>(sql"...", sort: sort, sortable: ["name", "price"], page: page, size: 20)
// "-price" in: sort: "-price". NULL when the program works it out.
static const char *sort_text(const Node *n) { return plain_text(n->kind == N_CONVERT ? n->a : n); }

// A field of the table, or the number of rows in another table: sort: "-ordersCount"
static bool can_sort_by(const Node *n, Class *c, int place) {
  const Related *r = related_field(c, place);
  return !r || (r->kind == RELATED_COUNT && n->table);
}

// Also: db.all<Note>((note) => note.price < 100, sort: "-price", take: 20), and db.one<Note>(condition, sort: "-price")
static void check_all_rows(Node *n, Class *c) {
  static const char *const takes[] = {"", "sort", "sortable", "page", "size", "take", "search", "in", "after", "filter", "keep"};
  Arg *found[11] = {0};
  bool one = n->op == DB_ONE;
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    int k = 0;
    if (arg->name) for (k = 10; k && (strcmp(takes[k], arg->name) || (one && k > 1 && k < 10)); k--) {}
    arg->input = k;
    if ((arg->name && !k) || found[k] || (!k && i)) {
      check_value(arg->value, NULL);
      error_at(arg->loc, one ? "It takes an id or a condition, `sort` and `keep`." : "It takes a condition, search, in, filter, sort, sortable, take, after, page, size and keep.", arg->name ? "`db.%s` has no input called `%s`" : "`db.%s` takes only one condition%s", n->name, arg->name ? arg->name : "");
      continue;
    }
    found[k] = arg;
    if (k >= EXTRA_SEARCH) continue; // see check_extras
    if (!k) {
      if (one) check_which(n, c), arg->input = 0;
      else if (arg->value->kind == N_LAMBDA) check_where(n, arg->value, c);
      else if (arg->value->kind == N_SQL) check_command(n, arg->value, NULL);
      else check_value(arg->value, NULL), error_at(arg->value->loc, "Write a condition, like: (row) => row.id > 5. Or write sql before the text: sql\"select ... where id = {id}\". Then values can never act as SQL.", "`db.all` takes a condition or sql\"...\", and never plain text");
    } else if (k == 2) {
      bool right = arg->value->kind == N_LIST && arg->value->item_count;
      for (int j = 0; right && j < arg->value->item_count; j++) {
        const char *field = plain_text(arg->value->items[j]);
        int place = field ? field_place(c, field) : -1;
        right = field != NULL;
        if (field && place < 0) error_at(arg->value->items[j]->loc, did_you_mean_member(field, c->type), "`%s` has no field called `%s`", c->name, field);
        else if (field && !can_sort_by(n, c, place)) error_at(arg->value->items[j]->loc, NULL, "Rows cannot be sorted by `%s`", field);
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
  if (sql && sql->var) sql = NULL; // a condition in normal code
  if (!one && !sql && needs_table(n, c) && !n->flag) n->b = own_rows(n);
  if (sql && sql->kind == N_SQL && !n->flag && owned_inside(c)) n->b = own_rows(n);
  if (sql && (found[6] || found[7] || found[8] || found[9] || found[10])) error_at(sql->loc, found[10] ? "Use a condition in normal code. Or keep the answer yourself with `cache.get`." : "Write a condition in normal code, like: (row) => row.price < 100", "`search`, `filter`, `after` and `keep` cannot be used with sql\"...\"");
  else if (n->table && !sql && !one) check_extras(n, c, found, found[1] ? sort_text(found[1]->value) : NULL);
  const char *order = found[1] ? sort_text(found[1]->value) : NULL;
  if (order && !found[2]) {
    const char *field = order + (*order == '-');
    int place = field_place(c, field);
    if (place < 0) error_at(found[1]->value->loc, did_you_mean_member(field, c->type), "`%s` has no field called `%s`", c->name, field);
    else if (!can_sort_by(n, c, place)) error_at(found[1]->value->loc, NULL, "Rows cannot be sorted by `%s`", field);
    else if (!is_sql_value(plain(c->fields[place]->type))) error_at(found[1]->value->loc, NULL, "Rows cannot be sorted by `%s`, because it is saved as JSON", field);
  } else if (one && found[1]) error_at(found[1]->value->loc, "Write it like: sort: \"-price\". The `-` puts the biggest first.", "`sort` of `db.one` must be the name of a field in quotes");
  if (one && found[10] && n->table && !(sql && sql->kind == N_SQL)) check_extras(n, c, found, NULL);
  if (one && found[1] && found[0] && !found[0]->value->var) error_at(found[1]->loc, sql->kind == N_SQL ? "Write `order by` in the SQL." : "Remove it.", sql->kind == N_SQL ? "`db.one` takes `sort` only with a condition in normal code" : "An id finds only one row, so `sort` does nothing");
  if (found[5] && found[3]) error_at(found[5]->loc, "Remove it. `size` says how many rows a page has.", "`take` cannot be used with `page`");
  if (found[1] && !found[2] && !order && !one) error_at(found[1]->loc, "When the program chooses the order, write it in quotes: sort: \"-price\". When a visitor chooses it, add the fields that a visitor may sort by. The first one is used when `sort` is empty or wrong: sortable: [\"name\", \"price\"]", "`sort` needs `sortable`");
  if (found[2] && !found[1]) error_at(found[2]->loc, "Add: sort: sort", "`sortable` needs `sort`");
  if (!found[3] != !found[4]) error_at((found[3] ? found[3] : found[4])->loc, "Write both, like: page: page, size: 20", "`page` and `size` belong together");
  if (!sql || sql->kind != N_SQL || (!found[1] && !found[3] && !found[5])) return;
  bool sorted = sql_has(sql, "order");
  if (sql_has(sql, ";") || sql_has(sql, "limit") || sql_has(sql, "for")) error_at(sql->loc, NULL, "With `sort`, `take` or `page`, the SQL cannot have `limit`, `for` or `;`");
  else if (found[1] && sorted) error_at(sql->loc, "Remove `order by` from the SQL.", "`sort` already puts the rows in order");
  else if (!found[1] && !sorted) error_at(sql->loc, "Add an order, like: order by id", found[3] ? "Pages need rows in a fixed order" : "`take` needs rows in a fixed order");
}

static void check_total_of(Node *n, Class *c, int first, bool order);

// search, in, filter and keep come last. Takes them off until the caller puts `arg_count` back.
static int set_aside(Node *n, Class *c) {
  int given = n->arg_count;
  Arg *found[11] = {0};
  while (n->arg_count) {
    Arg *arg = &n->args[n->arg_count - 1];
    int k = extra_named(arg->name);
    if (!k || (k != EXTRA_KEEP && (n->op != DB_COUNT || k == EXTRA_AFTER))) break;
    arg->input = k;
    if (found[k]) error_at(arg->loc, NULL, "`%s` is given twice", arg->name);
    found[k] = arg;
    n->arg_count--;
  }
  if (given > n->arg_count) check_extras(n, c, found, NULL);
  return given;
}
static bool has_field_first(int op) { return op == DB_SUM || op == DB_AVERAGE || op == DB_MIN || op == DB_MAX; }

// db.count, db.sum, db.average, db.min and db.max
static void check_total(Node *n, Class *c) {
  int first = has_field_first(n->op);
  bool order = n->op == DB_MIN || n->op == DB_MAX;
  if (!needs_table(n, c)) return check_args_only(n);
  int given = set_aside(n, c);
  check_total_of(n, c, first, order);
  if (given > n->arg_count && n->arg_count && n->args[0].value->kind == N_SQL && !n->args[0].value->var) error_at(n->args[0].value->loc, "Write a condition in normal code, like: (row) => row.price < 100", "`search`, `filter` and `keep` cannot be used with sql\"...\"");
  n->arg_count = given;
}

static void check_total_of(Node *n, Class *c, int first, bool order) {
  const char *field = first && n->arg_count && !n->args[0].name ? plain_text(n->args[0].value) : NULL;
  int place = field ? field_place(c, field) : -1;
  if (first && !field) error_at(n->loc, text_format("Write it like: db.%s<%s>(\"price\")", n->name, c->name), "`db.%s` needs the name of a field in quotes", n->name);
  else if (first && place < 0) error_at(n->args[0].value->loc, did_you_mean_member(field, c->type), "`%s` has no field called `%s`", c->name, field);
  else if (first && c->fields[place]->is_secret) error_at(n->args[0].value->loc, NULL, "`%s` is secret, so it cannot be used here", field);
  else if (first && !is_number(plain(c->fields[place]->type)) && !(order && plain(c->fields[place]->type)->kind == TY_TIME)) error_at(n->args[0].value->loc, order ? text_format("To get the first or last row, write: db.one<%s>((row) => true, sort: \"%s\")", c->name, field) : NULL, order ? "`%s` is not a number or a time" : "`%s` is not a number, so it cannot be added up", field);
  else if (first) n->args[0].input = place, n->declared = plain(c->fields[place]->type);
  if (n->arg_count <= first) {
    if (!n->flag) n->b = own_rows(n);
    return;
  }
  if (n->arg_count == first + 1 && !n->args[first].name && n->args[first].value->kind == N_LAMBDA) {
    check_where(n, n->args[first].value, c);
    if (!n->flag) n->b = own_rows(n);
  } else if (n->arg_count > first + 1 || n->args[first].name || n->args[first].value->kind != N_SQL) error_at(n->args[first].loc, text_format("Write it like: db.%s<%s>(%s(row) => row.%s == ...)", n->name, c->name, first ? "\"price\", " : "", c->fields[0]->name), "`db.%s` takes one condition", n->name);
  else check_command(n, n->args[first].value, n->table);
}

// The row that a `db.insert` before this one made in another table, when this change uses it. NULL: there is none.
static const Var *row_made_before(const Node *n, const Table *table) {
  const Var *found = n && n->kind == N_NAME && n->var && n->var->inserted && n->var->inserted != table && n->var->owner == current ? n->var : NULL;
  if (!n || found) return found;
  found = row_made_before(n->a, table);
  if (!found) found = row_made_before(n->b, table);
  for (int i = 0; i < n->item_count && !found; i++) found = row_made_before(n->items[i], table);
  for (int i = 0; i < n->arg_count && !found; i++) found = row_made_before(n->args[i].value, table);
  return found;
}

// The table of: let order = try await db.insert<Order>(...), outside a transaction.
static const Table *table_of_new_row(const Node *n) {
  while (n->kind == N_TRY || n->kind == N_AWAIT || n->kind == N_CATCH || n->kind == N_CONVERT) n = n->a;
  return n->kind == N_DB && n->op == DB_INSERT && current != in_transaction ? n->table : NULL;
}

// Two changes that belong together, but the first one stays when the second one fails.
static void warn_not_together(const Node *n) {
  if (!n->table || current == in_transaction || is_free_code()) return;
  const Var *row = row_made_before(&(Node){.kind = N_LIST, .args = n->args, .arg_count = n->arg_count}, n->table);
  if (row) warn_at(n->loc, "Put both in one block, so that all of it is saved, or nothing: try await db.transaction { ... }", "When this fails, `%s` stays in the database without it", row->name);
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

// db.save<Product>(by: "code", code: "A1", price: 5): changes the row with this code, or adds it.
static void check_save(Node *n, Class *c) {
  const Table *t = n->table;
  Node *by = NULL;
  int left = 0;
  for (int i = 0; i < n->arg_count; i++) if (!by && n->args[i].name && !strcmp(n->args[i].name, "by") && field_place(c, "by") < 0) by = n->args[i].value; else n->args[left++] = n->args[i];
  n->arg_count = left;
  const char *help = text_format("Write it like: db.save<%s>(by: \"code\", code: \"A1\", ...). The table needs: code: unique, max 50", c->name);
  int fields[16], count = 0;
  bool right = by != NULL;
  for (int i = 0; right && i < (by->kind == N_LIST ? by->item_count : 1); i++) {
    const Node *item = by->kind == N_LIST ? by->items[i] : by;
    const char *name = plain_text(item);
    int k = name ? field_place(c, name) : -1;
    if (name && k < 0) error_at(item->loc, did_you_mean_member(name, c->type), "`%s` has no field called `%s`", c->name, name);
    if (k < 0 || count == 16) right = false; else fields[count++] = k;
  }
  if (!by || (!right && by->kind != N_LIST && !plain_text(by))) error_at(by ? by->loc : n->loc, help, "`db.save` must know by which field it finds the row");
  bool unique = right && count == 1 && t->fields[fields[0]].is_unique;
  for (int i = 0; right && !unique && i < t->index_count; i++) {
    const TableIndex *index = &t->indexes[i];
    int same = 0;
    for (int k = 0; k < count; k++) for (int j = 0; j < index->count; j++) same += index->fields[j] == fields[k];
    unique = index->is_unique && index->count == count && same == count;
  }
  if (right && !unique) error_at(by->loc, count == 1 ? text_format("Add to the table `%s`: %s: unique", t->name, c->fields[fields[0]]->name) : text_format("Add to the table `%s` a line like: unique(userId, slug)", t->name), "Two rows could have the same value here, so `db.save` cannot know which one to change");
  check_insert(n, c);
  n->items = mem(sizeof *n->items * (size_t)(count + 1));
  for (int i = 0; right && i < count; i++) {
    bool given = false;
    for (int k = 0; k < n->arg_count; k++) given |= n->args[k].input == fields[i];
    if (!given) error_at(by->loc, text_format("Add: %s: ...", c->fields[fields[i]]->name), "`db.save` needs the value of `%s`", c->fields[fields[i]]->name);
    Node *field = new_node(N_INT, by->loc);
    field->op = fields[i];
    n->items[i] = field;
  }
  n->declared = c->type;
  if (!n->flag) n->b = own_rows(n);
  n->by = by;
}

// db.trash<Product>(), db.restore<Product>(id), db.deleteForever<Product>(id) and db.history<Product>(id)
static void check_trash(Node *n, Class *c) {
  if (!needs_table(n, c)) return check_args_only(n);
  if (n->op == DB_HISTORY && !n->table->history) {
    error_at(n->loc, text_format("Add to the table `%s` a line: history: true", n->table->name), "The table `%s` has no history", n->table->name);
    return check_args_only(n);
  }
  if (!n->table->trash && n->op != DB_HISTORY && !(n->op == DB_DELETE_FOREVER && n->table->history)) {
    error_at(n->loc, n->op == DB_DELETE_FOREVER ? text_format("`db.delete<%s>(id)` already deletes the row forever.", c->name) : text_format("Add to the table `%s` a line like: trash: \"30 days\"", n->table->name), "The table `%s` has no trash", n->table->name);
    return check_args_only(n);
  }
  bool list = n->op == DB_TRASH;
  if (n->arg_count != !list || (!list && (n->args[0].name || n->args[0].value->kind == N_LAMBDA || n->args[0].value->kind == N_SQL))) {
    for (int i = 0; i < n->arg_count; i++) if (n->args[i].value->kind != N_LAMBDA && n->args[i].value->kind != N_SQL) check_value(n->args[i].value, NULL);
    error_at(n->loc, text_format("Write it like: try await db.%s<%s>(%s)", n->name, c->name, list ? "" : "id"), list ? "`db.%s` takes no values" : "`db.%s` takes the id of one row", n->name);
  } else if (!list) n->args[0].input = -1, check_needed(n->args[0].value, &type_int), require(n->args[0].value, &type_int);
  if (!n->flag) n->b = own_rows(n);
}

static Table *table_called(const char *name, int base);
static const char *asked_as; // how the call is written in the program, for messages. NULL: db.all<User>

// `base`: the database before the point, or NULL for `db`.
static Type *check_db(Node *n, Type *want, Node *base) {
  static const char *const calls[] = {NULL, "all", "one", "run", "insert", "update", "delete", "count", "sum", "exists", "average", "min", "max", "save", "add", "insertAll", "trash", "restore", "deleteForever", "history", "backup", "version", "status", "kind"};
  const char *asked = asked_as;
  asked_as = NULL;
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
    if (n->kind == N_FIELD && table_called(n->name, -1)) error_at(n->loc2, text_format("To get its rows, write: try await %s.%s.all()", base ? source_of(base) : "db", n->name), "The table `%s` is not a value", n->name);
    else error_at(n->loc2, wrong ? text_format("Write it with ( ): %s.%s()", base ? source_of(base) : "db", n->name) : text_format("It has: %sall, one, run, insert, insertAll, save, update, add, delete, restore, trash, deleteForever, history, count, sum, exists, average, min, max, transaction, backup, status, kind and version.", base ? "" : "connect, "), wrong ? "`%s%s` is not used correctly" : "`%s` has nothing called `%s`", wrong ? "" : base ? source_of(base) : "db", n->name);
    return &type_error;
  }
  program->uses_db = uses_web = true;
  n->op = call;
  const Arg last = n->arg_count ? n->args[n->arg_count - 1] : (Arg){0};
  n->flag = call < DB_BACKUP && take_any_user(n, call == DB_INSERT || call == DB_INSERT_ALL); // from here on: the rows of everyone may be used
  if (call == DB_INSERT_ALL && !n->declared) { // the list says which class
    Type *list = n->arg_count == 1 && !n->args[0].name ? check_value(n->args[0].value, NULL) : NULL;
    if (!list || list->kind != TY_LIST || list->item->kind != TY_CLASS) {
      if (!list) check_args_only(n);
      if (!list || !has_error(list)) error_at(n->loc, "Write it like: try await db.insertAll(products), with a list of objects", "`db.insertAll` takes one list of rows");
      if (awaited == n) awaited = NULL;
      fail_seen = true;
      return &type_error;
    }
    n->declared = list->item;
  }
  Type *t = n->declared;
  bool typed = call != DB_RUN && call < DB_BACKUP, right = !typed ? !t : t && t->kind == TY_CLASS;
  if (!right && !(t && has_error(t)))
    error_at(n->loc, call == DB_RUN ? "Write it like: try await db.run(sql\"delete from notes where id = {id}\")" : !typed ? "Remove the part between `<` and `>`." : text_format("Write it like: db.%s<Note>(...)", n->name),
             !typed ? "`db.%s` needs no type" : "`db.%s` needs the name of a class between `<` and `>`", n->name);
  if (right && t) right = fits_database(t->class, n->loc);
  if (!right) {
    n->kind = N_DB;
    for (int i = 0; i < n->arg_count; i++)
      if (n->args[i].value->kind == N_SQL) check_sql(n->args[i].value); else if (n->args[i].value->kind != N_LAMBDA) check_value(n->args[i].value, NULL);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  const char *name = asked ? asked : text_format("%s.%s", base ? source_of(base) : "db", n->name);
  if (call != DB_KIND) takes_time(n, t && !asked ? text_format("%s<%s>", name, t->name) : name);
  n->kind = N_DB;
  n->a = NULL;
  n->c = base;
  n->table = t ? table_for(t->class) : NULL;
  if (n->flag) check_any(n, !strcmp(last.name, "anyCompany"), last.loc);
  if (n->table && n->table->class && n->table->class != t->class) { // a class with data of other tables
    if (call == DB_INSERT || call == DB_UPDATE || call == DB_DELETE || (call >= DB_SAVE && call < DB_BACKUP)) error_at(n->loc, text_format("Write: db.%s<%s>(...)", n->name, n->table->class->name), "`%s` is only for reading. The table is of `%s`", t->name, n->table->class->name);
    else if (!(n->arg_count && n->args[0].value->kind == N_SQL) && !check_view_fields(n, t->class)) n->table = NULL, right = false;
  }
  if (!right) {
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    for (int i = 0; i < n->arg_count; i++) if (n->args[i].value->kind != N_LAMBDA && n->args[i].value->kind != N_MAP && n->args[i].value->kind != N_SQL) check_value(n->args[i].value, NULL);
    return &type_error;
  }
  Type *result = call == DB_ALL || call == DB_TRASH ? list_of(t) : call == DB_HISTORY ? list_of(change_class.type) : call == DB_ONE ? optional_of(t) : call == DB_INSERT && n->by ? &type_nothing : call == DB_INSERT || call == DB_SAVE ? t : call == DB_INSERT_ALL ? &type_nothing : call == DB_EXISTS ? &type_bool : typed ? &type_int : call == DB_VERSION || call == DB_KIND ? &type_string : call == DB_STATUS ? status_class.type : &type_nothing;
  switch (call) {
    case DB_ALL: check_all_rows(n, t->class); break;
    case DB_ONE:
      if (n->link && !n->arg_count && !strcmp(n->link_to, column_name(t->class->fields[n->table->auto_field]->name))) n->b = n->flag ? NULL : own_rows(n); // order.user()
      else if (n->arg_count && !n->args[0].name) check_all_rows(n, t->class); else check_args_only(n), check_which(n, t->class);
      break;
    case DB_EXISTS:
      if (!needs_table(n, t->class)) check_args_only(n);
      else {
        int given = set_aside(n, t->class);
        if (!n->arg_count) n->b = n->flag ? NULL : own_rows(n);
        else {
          check_which(n, t->class);
          if (n->arg_count > 1) check_value(n->args[1].value, NULL), error_at(n->args[1].loc, NULL, "`db.exists` takes only an id or a condition");
        }
        n->arg_count = given;
      }
      break;
    case DB_INSERT:
      needs_table(n, t->class);
      check_insert(n, t->class);
      break;
    case DB_SAVE:
      if (needs_table(n, t->class)) check_save(n, t->class); else check_args_only(n);
      break;
    case DB_INSERT_ALL:
      if (n->arg_count != 1 || n->args[0].name) check_args_only(n), error_at(n->loc, "Write it like: try await db.insertAll(products)", "`db.insertAll` takes one list of rows");
      else if (needs_table(n, t->class)) {
        if (!n->args[0].value->type) check_arg(n, 0, list_of(t)); else require(n->args[0].value, list_of(t));
        const Fn *fn = outer_fn();
        if (!n->flag && !is_free_code() && fn && (fn->user_var || in_company(n->table))) n->b = own_rows(n);
      }
      break;
    case DB_UPDATE: case DB_DELETE: case DB_ADD:
      if (!needs_table(n, t->class)) {
        for (int i = 0; i < n->arg_count; i++) if (n->args[i].value->kind != N_SQL) check_value(n->args[i].value, NULL);
        break;
      }
      check_which(n, t->class);
      if (call != DB_DELETE) {
        bool which = n->arg_count && !n->args[0].name;
        check_fields(n, t->class, which);
        if (n->arg_count <= which) error_at(n->loc, text_format(call == DB_ADD ? "Write it like: db.add<%s>(id, stock: -1)" : "Write it like: db.update<%s>(id, %s: ...)", t->name, t->class->fields[t->class->field_count - 1]->name), "`db.%s` needs at least one value with a name", n->name);
        for (int i = which; call == DB_ADD && i < n->arg_count; i++) {
          const Type *field = n->args[i].input < 0 ? NULL : plain(t->class->fields[n->args[i].input]->type);
          if (field && !is_number(plain((Type *)field))) error_at(n->args[i].loc, text_format("Use: db.update<%s>(id, %s: ...)", t->name, n->args[i].name), "`db.add` only adds to numbers, but `%s` is `%s`", n->args[i].name, field->name);
        }
      } else if (n->arg_count > 1) check_value(n->args[1].value, NULL), error_at(n->args[1].loc, NULL, "`db.delete` takes only an id or a condition");
      break;
    case DB_TRASH: case DB_RESTORE: case DB_DELETE_FOREVER: case DB_HISTORY: check_trash(n, t->class); break;
    case DB_COUNT: case DB_SUM: case DB_AVERAGE: case DB_MIN: case DB_MAX:
      check_total(n, t->class);
      if (call != DB_COUNT) result = n->declared == t ? &type_error : n->declared;
      if (call == DB_AVERAGE && result->kind == TY_INT) result = &type_float;
      if (call > DB_SUM && result != &type_error) result = optional_of(result); // null without rows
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
      for (int i = 0; !base && i < program->table_count; i++) {
        const Table *kept = program->tables[i];
        if (kept->history && sql_has(sql, kept->name) && (sql_has(sql, "update") || sql_has(sql, "insert") || sql_has(sql, "delete"))) warn_at(sql->loc, "Use db.update, db.insert or db.delete.", "This change of `%s` will not be in its history", kept->name);
      }
      bool deletes = sql_has(sql, "delete") && sql_has(sql, "from");
      if ((deletes || (sql_has(sql, "update") && sql_has(sql, "set") && !sql_has(sql, "insert") && !sql_has(sql, "alter"))) && !sql_has(sql, "where"))
        error_at(sql->loc, "Add the rows, like: where id = {id}. If you really want all rows, write: where 1 = 1", "This would %s every row of the table", deletes ? "delete" : "change");
    }
  }
  if (call == DB_INSERT || call == DB_UPDATE || call == DB_DELETE || (call >= DB_SAVE && call <= DB_INSERT_ALL)) warn_not_together(n);
  find_company_database(n);
  if (call != DB_STATUS && call != DB_KIND) can_fail(n, text_format("`%s`", name));
  return result;
}

#include "table_model.h"
