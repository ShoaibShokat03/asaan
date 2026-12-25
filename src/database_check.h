// Other databases: let oldShop = Database("mysql", host: ...), and `db` as a value. Part of check.c.

Class database_class; // what Database(...) makes
Class status_class;   // what `await oldShop.status()` gives
#define STATUS_FIELD(name_, type_) static Field status_##name_ = {.name = #name_, .type = &type_, .class = &status_class}
STATUS_FIELD(isConnected, type_bool);
STATUS_FIELD(error, type_string);
STATUS_FIELD(kind, type_string);
STATUS_FIELD(version, type_string);
STATUS_FIELD(host, type_string);
STATUS_FIELD(port, type_int);
STATUS_FIELD(name, type_string);
STATUS_FIELD(user, type_string);
STATUS_FIELD(ping, type_int);
STATUS_FIELD(connections, type_int);
static Field *status_fields[] = {&status_isConnected, &status_error, &status_kind, &status_version, &status_host, &status_port, &status_name, &status_user, &status_ping, &status_connections};

static void start_database_classes(void) {
  database_class = (Class){.name = "Database", .order = 2};
  database_class.type = named_type("Database", (Loc){0, 1}, JSON_FILE);
  database_class.type->kind = TY_CLASS;
  database_class.type->class = &database_class;
  status_class = (Class){.name = "DatabaseStatus", .fields = status_fields, .field_count = sizeof status_fields / sizeof *status_fields, .order = 2};
  status_class.type = named_type("DatabaseStatus", (Loc){0, 1}, JSON_FILE);
  status_class.type->kind = TY_CLASS;
  status_class.type->class = &status_class;
}

// The number of a database: 0 is `db`. -1: only known when the program runs, such as an input of a function.
static int database_number(const Node *base) { return !base ? 0 : base->kind == N_DATABASE ? base->op : -1; }
static const char *database_name(int number) { return number ? program->databases[number - 1].name : "db"; }

// `db` without a call is a value too: countOrders(db)
static Type *database_value(Node *n) {
  if (!n->op) program->uses_db = uses_web = true;
  n->kind = N_DATABASE;
  return database_class.type;
}

// table orders of Order in oldShop { }
static void find_table_database(Table *t) {
  if (!t->base_name.name) return;
  const Constant *c = find_constant(t->base_name.name);
  if (c && c->value->kind == N_DATABASE) t->base = c->value->op;
  else error_at(t->base_name.loc, !strcmp(t->base_name.name, "db") ? "Remove `in db`. Every table is there, when you write nothing." : DATABASE_HELP, "There is no other database called `%s`", t->base_name.name);
}
