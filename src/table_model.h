// Tables as models: db.users.all(), ali.orders(), and db.users.with("orders").all(). A part of store-check.h, which includes it.
// Nothing is new inside: each of them becomes the same call as db.all<User>(...), so `owner`, `secret` and conditions work the same.

static Table related_asked; // the table of `ali.orders` in ali.orders.count(), before it is checked
static const Node *in_loop_told;
static const char *const model_calls[] = {"all", "one", "count", "sum", "average", "min", "max", "exists", "insert", "add", "update", "delete", NULL};
#define MODEL_CALLS "all, one, count, sum, average, min, max, exists, insert, update and delete"

static bool in_words(const char *const *all, const char *name) {
  while (*all && strcmp(*all, name)) all++;
  return *all != NULL;
}

// orderItems and order_items are both the table `order_items`.
static Table *table_called(const char *name, int base) {
  const char *column = column_name(name);
  for (int i = 0; i < program->table_count; i++) {
    Table *t = program->tables[i];
    if (t->class && !t->on_phone.len == !program->is_phone && (base < 0 || t->base == base) && (!strcmp(t->name, name) || !strcmp(t->name, column))) return t;
  }
  return NULL;
}

// order_items as it is written after `db.`
static const char *model_name(const char *table) {
  Buf b = {0};
  for (const char *p = table; *p; p++) {
    char c = *p == '_' && p[1] >= 'a' && p[1] <= 'z' ? (char)(*++p - 32) : *p;
    buf_add(&b, &c, 1);
  }
  return b.data ? b.data : table;
}

static const char *all_tables(void) {
  Buf b = {0};
  for (int i = 0; i < program->table_count && i < 12; i++) if (program->tables[i]->class) buf_format(&b, "%sdb.%s", b.len ? ", " : "", model_name(program->tables[i]->name));
  return b.len ? text_format("There is: %s", b.data) : "There is no table yet. Add one: table notes of Note { id: auto }";
}

// ---------- with("orders", "orders.items") ----------

typedef struct { Class *made, *from; const char *names; } Model;
static Model *models;
static int model_count, model_cap;

// What `name` means for a row of `own`. Gives the type of the field, or NULL after a message.
static Type *type_of_related(const Table *own, const char *name, const char **inside, int count, Loc loc);

static Class *model_with(const Table *own, const char **paths, int count, Loc loc) {
  Class *from = own->class;
  Buf written = {0};
  for (int i = 0; i < count; i++) buf_format(&written, "%s%s", i ? ", " : "", paths[i]);
  for (int i = 0; i < model_count; i++) if (models[i].from == from && !strcmp(models[i].names, written.data)) return models[i].made;
  Class *c = mem(sizeof *c);
  Type *t = mem(sizeof *t);
  const char *name = text_format("%s with %s", from->name, written.data);
  *t = *from->type;
  *c = (Class){.name = name, .loc = from->loc, .type = t, .parent = from, .order = 2, .short_name = from->name, .copy = program->class_count + 1};
  t->name = name;
  t->class = c;
  c->make.name = name;
  c->make.loc = from->loc;
  c->fields = mem(sizeof *c->fields * (size_t)(from->field_count + count + 1));
  for (int i = 0; i < from->field_count; i++) c->fields[c->field_count++] = from->fields[i];
  for (int i = 0; i < count; i++) {
    const char *dot = strchr(paths[i], '.'), *first = dot ? text_format("%.*s", (int)(dot - paths[i]), paths[i]) : paths[i];
    bool before = false;
    for (int k = 0; k < i; k++) before |= !strncmp(paths[k], first, strlen(first)) && (!paths[k][strlen(first)] || paths[k][strlen(first)] == '.');
    if (before) continue;
    if (field_place(from, first) >= 0) {
      error_at(loc, "Give one of them another name.", "`%s` already has a field called `%s`", from->name, first);
      return NULL;
    }
    const char **inside = mem(sizeof *inside * (size_t)(count + 1));
    int inside_count = 0;
    for (int k = i; k < count; k++) if (!strncmp(paths[k], first, strlen(first)) && paths[k][strlen(first)] == '.') inside[inside_count++] = paths[k] + strlen(first) + 1;
    Type *type = type_of_related(own, first, inside, inside_count, loc);
    if (!type) return NULL;
    Field *f = mem(sizeof *f);
    *f = (Field){.name = first, .loc = loc, .type = type, .class = c};
    c->fields[c->field_count++] = f;
  }
  LIST_ADD(program->classes, program->class_count, program->class_cap, c);
  LIST_ADD(models, model_count, model_cap, ((Model){c, from, written.data}));
  return c;
}

// The names that `with` and a point can use here: orders, user
static const char *related_names(const Table *own) {
  Buf b = {0};
  for (int i = 0; i < own->field_count; i++) {
    const char *f = own->fields[i].name;
    size_t len = strlen(f);
    if (own->fields[i].references && len > 2 && !strcmp(f + len - 2, "Id")) buf_format(&b, "%s%.*s", b.len ? ", " : "", (int)len - 2, f);
  }
  for (int i = 0; i < program->table_count; i++)
    if (program->tables[i]->class && link_between(program->tables[i], own, NULL) != -1) buf_format(&b, "%s%s", b.len ? ", " : "", model_name(program->tables[i]->name));
  return b.len ? text_format("`%s` has: %s", own->class->name, b.data) : text_format("No table is linked with `%s`. Write in the other table: userId: references %s", own->name, own->name);
}

static Type *type_of_related(const Table *own, const char *name, const char **inside, int count, Loc loc) {
  Table *other = NULL;
  int key = -1;
  size_t len = strlen(name);
  bool number = len > 5 && !strcmp(name + len - 5, "Count"), one = false;
  for (int i = 0; i < own->field_count && !other; i++) {
    if (!own->fields[i].references || strcmp(own->fields[i].name, text_format("%sId", name))) continue;
    one = true, key = i;
    for (int k = 0; k < program->table_count; k++) if (!strcmp(program->tables[k]->name, own->fields[i].references) && program->tables[k]->base == own->base) other = program->tables[k];
  }
  if (!other) other = table_called(number ? text_format("%.*s", (int)len - 5, name) : name, own->base);
  if (!other || !other->class || (!one && link_between(other, own, NULL) == -1)) return error_at(loc, related_names(own), "`%s` has nothing called `%s` in another table", own->class->name, name), NULL;
  if (!one && link_between(other, own, NULL) == -2) {
    error_at(loc, "Write a class for it, or read them with their own call.", "More than one field of `%s` points to `%s`, so `%s` is not clear", other->name, own->name, name);
    return NULL;
  }
  if (number) return count ? error_at(loc, NULL, "`%s` is a number, so there is nothing inside it", name), NULL : &type_int;
  Class *class = count ? model_with(other, inside, count, loc) : other->class;
  if (!class) return NULL;
  return !one ? list_of(class->type) : own->class->fields[key]->type->kind == TY_OPTIONAL ? optional_of(class->type) : class->type;
}

// The class that db.users.with("orders") reads. NULL after a message.
static Type *class_with(const Table *t, const Node *with) {
  const char **paths = mem(sizeof *paths * (size_t)(with->arg_count + 1));
  for (int i = 0; i < with->arg_count; i++) {
    paths[i] = with->args[i].name ? NULL : plain_text(with->args[i].value);
    if (!paths[i] || !*paths[i] || *paths[i] == '.' || paths[i][strlen(paths[i]) - 1] == '.' || strstr(paths[i], "..")) return error_at(with->args[i].loc, "Write it like: with(\"orders\"), with(\"orders\", \"notes\") or with(\"orders.items\")", "`with` needs names in quotes"), NULL;
  }
  if (!with->arg_count) return error_at(with->loc, related_names(t), "`with` needs the names of what to read, too"), NULL;
  const Class *c = model_with(t, paths, with->arg_count, with->loc2);
  return c ? c->type : NULL;
}

// ---------- The calls ----------

static Type *wrong_call(Node *n) {
  check_args_only(n);
  if (awaited == n) awaited = NULL;
  fail_seen = true;
  return &type_error;
}

static Type *model_call(Node *n, Table *t, Node *with, const char *said, bool short_way, Type *want, Node *base) {
  bool reads = !strcmp(n->name, "all") || !strcmp(n->name, "one");
  if (n->declared) return error_at(n->loc, "Remove the part between `<` and `>`.", "`%s` already says which table", said), wrong_call(n);
  if (with && !reads) return error_at(n->loc, text_format("Write: %s.%s(...)", said, n->name), "`with` works only for `all` and `one`"), wrong_call(n);
  n->declared = with ? class_with(t, with) : t->class->type;
  if (!n->declared) return wrong_call(n);
  if (!short_way) said = text_format("%s%s.%s", said, with ? ".with(...)" : "", n->name);
  asked_as = said;
  n->kind = N_METHOD;
  return check_db(n, want, base);
}

// db.users.all(...), oldShop.users.all(...) and db.users.with("orders").all(...). NULL: it is something else.
static Type *check_model(Node *n, Type *want) {
  Node *with = n->kind == N_METHOD && n->a->kind == N_METHOD && !strcmp(n->a->name, "with") ? n->a : NULL, *table = with ? with->a : n->a;
  if (n->flag || table->kind != N_FIELD || table->flag || table->a->kind != N_NAME || find_var(table->a->name)) return NULL;
  const char *db = table->a->name;
  const Constant *other = strcmp(db, "db") ? find_constant(db) : NULL;
  if (other ? other->value->kind != N_DATABASE : strcmp(db, "db") || find_fn(db)) return NULL;
  const char *said = text_format("%s.%s", db, table->name);
  Table *t = table_called(table->name, other ? other->value->op : -1);
  if (!t) {
    if (other && table_called(table->name, -1)) error_at(table->loc2, NULL, "The table `%s` is not in `%s`", table->name, db);
    else error_at(table->loc2, all_tables(), "There is no table called `%s`", table->name);
    return wrong_call(n);
  }
  if (n->kind == N_FIELD || (!in_words(model_calls, n->name) && strcmp(n->name, "insertAll") && strcmp(n->name, "save") && strcmp(n->name, "trash") && strcmp(n->name, "restore") && strcmp(n->name, "deleteForever") && strcmp(n->name, "history"))) {
    error_at(n->loc2, n->kind == N_METHOD && !strcmp(n->name, "with") ? text_format("Add what to read: %s.with(...).all()", said) : text_format("It has: %s", MODEL_CALLS), n->kind == N_FIELD ? "`%s.%s` needs ( )" : "`%s` has no call `%s`", said, n->name);
    return wrong_call(n);
  }
  Node *base = NULL;
  if (t->base > 0 && t->base != COMPANY_BASE) check_needed(base = table->a, database_class.type);
  return model_call(n, t, with, said, false, want, base);
}

// Is this value the item of the loop around it? Then each turn asks the database.
static void warn_in_loop(const Node *n, const Node *row, const Table *own, const char *name) {
  while (row->kind == N_FIELD) row = row->a;
  if (!current_loop || current_loop->kind != N_FOR || row->kind != N_NAME || !row->var || row->var != current_loop->var || in_loop_told == current_loop) return;
  in_loop_told = current_loop;
  warn_at(n->loc, text_format("Read them together, with a few questions: db.%s.with(\"%s\").all(). Then use %s.%s without ( )", model_name(own->name), name, row->name, name), "This asks the database once for each `%s`", row->name);
}

// ali.orders(...), ali.orders.count() and order.user(). `n->a` is checked already. NULL: this class has no such table.
static Type *check_related(Node *n, Class *c, Node *row, const char *name, const char *call, Node *with, Type *want) {
  const Table *own = table_for(c);
  if (!own || own->auto_field < 0) return NULL;
  Table *other = NULL;
  int key = -1;
  bool one = false;
  for (int i = 0; i < own->field_count && !other; i++) {
    if (!own->fields[i].references || strcmp(own->fields[i].name, text_format("%sId", name))) continue;
    one = true, key = i;
    for (int k = 0; k < program->table_count; k++) if (!strcmp(program->tables[k]->name, own->fields[i].references) && program->tables[k]->base == own->base) other = program->tables[k];
  }
  if (!other) other = table_called(name, own->base), one = false;
  if (!other || !other->class || (!one && (key = link_between(other, own, NULL)) == -1)) return NULL;
  const char *said = text_format("%s.%s", source_of(row), name);
  if (!one) {
    const char *by = NULL;
    for (int i = 0; i < n->arg_count; i++) {
      if (!n->args[i].name || strcmp(n->args[i].name, "by") || !(by = plain_text(n->args[i].value))) continue;
      for (int k = i; k + 1 < n->arg_count; k++) n->args[k] = n->args[k + 1];
      n->arg_count--;
      break;
    }
    if (by) {
      key = -1;
      for (int i = 0; i < other->field_count; i++) if (other->fields[i].references && !strcmp(other->fields[i].references, own->name) && !strcmp(other->fields[i].name, by)) key = i;
      if (key < 0) return error_at(n->loc, NULL, "`%s` of the table `%s` does not point to `%s`", by, other->name, own->name), wrong_call(n);
    }
    if (key == -2) {
      for (int i = 0; i < other->field_count && !by; i++) if (other->fields[i].references && !strcmp(other->fields[i].references, own->name)) by = other->fields[i].name;
      return error_at(n->loc, text_format("Say which one, like: %s%s%s(by: \"%s\")", said, strcmp(call, "all") ? "." : "", strcmp(call, "all") ? call : "", by), "More than one field of `%s` points to `%s`", other->name, own->name), wrong_call(n);
    }
  } else if (strcmp(call, "all") || n->arg_count) return error_at(n->loc, text_format("Write: %s()", said), "This is one row of `%s`, so it takes nothing in ( )", other->name), wrong_call(n);
  bool makes = !strcmp(call, "insert") || (!strcmp(call, "add") && !(n->arg_count && !n->args[0].name));
  Node *base = NULL, *id = new_node(N_FIELD, n->loc);
  if (own->base > 0 && own->base != COMPANY_BASE) base = new_node(N_DATABASE, n->loc), base->op = own->base, base->type = database_class.type;
  id->name = own->class->fields[one ? key : own->auto_field]->name;
  id->loc2 = n->loc;
  if (makes) {
    if (row->kind != N_NAME) return error_at(row->loc, text_format("let row = ... and then: row.%s.add(...)", name), "Give this row a name first"), wrong_call(n);
    Node *again = new_node(N_NAME, row->loc); // it is checked once more, as a value of the call
    again->name = row->name;
    id->a = again;
    Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
    for (int i = 0; i < n->arg_count; i++) {
      args[i] = n->args[i];
      if (args[i].name && !strcmp(args[i].name, other->class->fields[key]->name)) return error_at(args[i].loc, "Remove it.", "`%s` is filled in by `%s`", args[i].name, said), wrong_call(n);
    }
    args[n->arg_count++] = (Arg){.name = other->class->fields[key]->name, .loc = n->loc, .value = id};
    n->args = args;
    call = "insert";
  } else {
    id->a = row;
    id->type = own->class->fields[one ? key : own->auto_field]->type;
    n->link = id;
    n->link_to = column_name(other->class->fields[one ? other->auto_field : key]->name);
    if (n->arg_count && n->args[0].value->kind == N_SQL) return error_at(n->args[0].value->loc, "Write a condition in normal code, like: (row) => row.id > 5", "`%s` cannot take sql\"...\"", said), wrong_call(n);
    if (!strcmp(call, "all") || !strcmp(call, "one") || !strcmp(call, "count") || !strcmp(call, "sum") || !strcmp(call, "exists")) warn_in_loop(n, row, own, name);
  }
  bool short_way = n->kind == N_METHOD && !strcmp(n->name, name);
  n->name = one ? "one" : call;
  n->kind = N_METHOD;
  n->a = NULL;
  return model_call(n, other, with, said, short_way, want, base);
}

// A name that the class does not have. NULL: no table has it either.
static Type *check_related_name(Node *n, Class *c, Type *want) {
  if (n->kind == N_METHOD) return check_related(n, c, n->a, n->name, "all", NULL, want);
  const Table *own = table_for(c);
  const Table *other = own ? table_called(n->name, own->base) : NULL;
  bool there = other && other->class && link_between(other, own, NULL) != -1;
  for (int i = 0; own && i < own->field_count; i++) there |= own->fields[i].references && !strcmp(own->fields[i].name, text_format("%sId", n->name));
  if (!there) return NULL;
  if (n->table == &related_asked) return n->table = (Table *)own, &type_error;
  error_at(n->loc2, text_format("To read it now, write: try await %s.%s(). For many rows: db.%s.with(\"%s\").all()", source_of(n->a), n->name, model_name(own->name), n->name), "`%s` is in another table, and was not read", n->name);
  return &type_error;
}

// ali.orders.count() and ali.orders.with("items").all(). NULL: it is something else, and `*t` is the type of what is before the last point.
static Type *check_related_call(Node *n, Type *want, Type **t) {
  Node *with = n->a->kind == N_METHOD && !strcmp(n->a->name, "with") && n->a->a->kind == N_FIELD && table_called(n->a->a->name, -1) ? n->a : NULL, *named = with ? with->a : n->a;
  if (!program->table_count || n->kind != N_METHOD || n->flag || named->kind != N_FIELD || !in_words(model_calls, n->name)) return NULL;
  named->table = &related_asked;
  Type *is = check_needed(named, NULL);
  if (named->table == &related_asked) {
    named->table = NULL;
    *t = is;
    if (!with) return NULL;
    if (!has_error(is)) error_at(with->loc2, text_format("`%s` is already there, so use it without `with`.", named->name), "`with` works only for tables");
    return wrong_call(n);
  }
  return check_related(n, plain(named->a->type)->class, named->a, named->name, n->name, with, want);
}

// For the editor. `c` NULL: what can stand after `db.`. Otherwise what can stand after a row of this class.
bool model_word(Class *c, int i, const char **name, const char **usage) {
  const Table *own = c ? table_for(c) : NULL;
  if (c && !own) return false;
  for (int k = 0; own && k < own->field_count; k++) {
    const char *f = own->fields[k].name;
    size_t len = strlen(f);
    if (!own->fields[k].references || len < 3 || strcmp(f + len - 2, "Id") || i--) continue;
    *name = text_format("%.*s", (int)len - 2, f), *usage = text_format("try await row.%s(): its row of the table `%s`", *name, own->fields[k].references);
    return true;
  }
  for (int k = 0; k < program->table_count; k++) {
    const Table *t = program->tables[k];
    if (!t->class || (own && (t->base != own->base || link_between(t, own, NULL) == -1)) || i--) continue;
    *name = model_name(t->name), *usage = own ? text_format("try await row.%s(): its rows of the table `%s`", *name, t->name) : text_format("try await db.%s.all(): the rows of %s", *name, t->class->name);
    return true;
  }
  return false;
}

// What can stand after `db.users.` and `ali.orders.`
const char *model_call_word(const Node *n, int i) {
  if (!n || n->kind != N_FIELD || !n->a) return NULL;
  const Type *t = n->a->type ? plain(n->a->type) : NULL;
  bool of_db = n->a->kind == N_NAME && !strcmp(n->a->name, "db"), of_row = !of_db && t && t->kind == TY_CLASS && table_for(t->class) && field_place(t->class, n->name) < 0;
  if ((!of_db && !of_row) || !table_called(n->name, -1)) return NULL;
  return i < (int)(sizeof model_calls / sizeof *model_calls) - 1 ? model_calls[i] : i == (int)(sizeof model_calls / sizeof *model_calls) - 1 ? "with" : NULL;
}
