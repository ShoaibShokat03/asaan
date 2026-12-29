// Conditions in normal code: db.all<Product>((p) => p.price < 100). They become the SQL after `where`. A part of
// store-check.h, which includes it. Parts without the row are worked out by the program, and sent as values.
// Every part of the SQL is true exactly when the condition is. That is why a `!` never stays: !(a && b) is written as
// not a or not b. Then it makes no difference that SQL calls a comparison with null "unknown", and not false.

typedef struct Known Known; // the fields of the row that are not null here
struct Known { int field; Known *next; };

static struct {
  const char *row; // the name of the row
  const Class *class;
  Node *sql;
  int item_cap, arm_cap;
  Node *call;
  int alias; // the last number of a short table name: r1, r2 ...
} where;

typedef struct { Type *type; bool can_be_null; int field; } Side; // type NULL: there was an error. field -1: not a plain field

#define WHERE_HELP "It can compare fields with == != < > <= >=, join parts with && || and !, and use ??, contains, startsWith, endsWith, lower, upper and length. Work out other things before the call. For everything else, write sql\"...\"."

static bool uses_row(const Node *n) {
  if (!n) return false;
  if (n->kind == N_NAME && !strcmp(n->name, where.row)) return true;
  if (uses_row(n->a) || uses_row(n->b) || uses_row(n->c) || uses_row(n->by)) return true;
  for (int i = 0; i < n->item_count; i++) if (uses_row(n->items[i])) return true;
  for (int i = 0; i < n->arg_count; i++) if (uses_row(n->args[i].value)) return true;
  for (int i = 0; i < n->arm_count; i++) {
    if (uses_row(n->arms[i].test) || uses_row(n->arms[i].guard) || uses_row(n->arms[i].body)) return true;
    for (int k = 0; k < n->arms[i].value_count; k++) if (uses_row(n->arms[i].values[k])) return true;
  }
  return n->kind == N_LAMBDA && uses_row(n->fn->body);
}

static bool is_row(const Node *n) { return n && n->kind == N_NAME && !strcmp(n->name, where.row); }

// ---------- Writing the SQL ----------

static void where_item(Node *item) { LIST_ADD(where.sql->items, where.sql->item_count, where.item_cap, item); }

static Node *where_word(int op, const char *text) {
  Node *n = new_node(N_TEXT, where.sql->loc);
  n->op = op;
  n->name = text;
  where_item(n);
  return n;
}
static void where_text(const char *text) { where_word(WHERE_TEXT, text); }

// The number of the value, or -1 when it is not sent yet.
static int where_value(const Node *n) {
  for (int i = 0, k = 0; i < where.sql->item_count; i++) {
    if (where.sql->items[i]->kind == N_TEXT) continue;
    if (where.sql->items[i] == n) return k;
    k++;
  }
  return -1;
}

// `guard`: the value is only worked out when this is true, just like in normal code. NULL: always.
static void where_send(Node *n, Node *guard) {
  if (where_value(n) >= 0) {
    where_word(WHERE_AGAIN, "")->a = n;
    return;
  }
  where_item(n);
  LIST_ADD(where.sql->arms, where.sql->arm_count, where.arm_cap, ((Arm){.test = n->kind == N_INT || n->kind == N_FLOAT || n->kind == N_BOOL || n->kind == N_TEXT ? NULL : guard}));
}

static Node *where_both(Node *a, Node *b, int op) {
  if (!a || !b) return op == T_AND ? (a ? a : b) : NULL;
  Node *n = new_node(N_BINARY, a->loc);
  n->op = op;
  n->a = a;
  n->b = b;
  n->type = &type_bool;
  return n;
}

// What the program itself knows when the condition `n` gives `result`. NULL: nothing, because it depends on the row.
static Node *where_must(Node *n, bool result) {
  if (n->kind == N_NOT && uses_row(n)) return where_must(n->a, !result);
  if (n->kind == N_BINARY && (n->op == T_AND || n->op == T_OR) && uses_row(n)) return where_both(where_must(n->a, result), where_must(n->b, result), (n->op == T_AND) == result ? T_AND : T_OR);
  int k = uses_row(n) ? -1 : where_value(n);
  if (k < 0) return NULL;
  Arm *arm = &where.sql->arms[k];
  if (!arm->body) arm->body = new_node(N_TEMP, n->loc), arm->body->type = &type_bool;
  if (result) return arm->body;
  Node *not = new_node(N_NOT, n->loc);
  not->a = arm->body;
  not->type = &type_bool;
  return not;
}

// ---------- Data of other tables: o.customer.city, u.ordersCount, o.items.length ----------

// The class of `o.customer`, or of the row itself. NULL: `n` is something else.
static Class *path_class(const Node *n) {
  if (is_row(n)) return (Class *)where.class;
  Class *c = n && n->kind == N_FIELD && !n->declared ? path_class(n->a) : NULL;
  int k = c ? field_place(c, n->name) : -1;
  const Related *r = k >= 0 ? related_field(c, k) : NULL;
  return r && (r->kind == RELATED_ONE || r->kind == RELATED_LATEST) ? r->class : NULL;
}

static bool path_can_be_null(const Node *n) {
  if (is_row(n)) return false;
  const Class *c = path_class(n->a);
  return c->fields[field_place(c, n->name)]->type->kind == TY_OPTIONAL || path_can_be_null(n->a);
}

// Sets the types on the way, for the editor.
static void name_path(Node *n) {
  if (is_row(n)) { n->type = where.class->type; return; }
  name_path(n->a);
  const Class *c = path_class(n->a);
  n->type = c->fields[field_place(c, n->name)]->type;
}

static const char *where_alias(void) { return text_format("r%d", ++where.alias); }

static void where_column_of(const char *table, const char *column) {
  where_word(WHERE_COLUMN, table);
  where_text(".");
  where_word(WHERE_COLUMN, column);
}

static void write_path(const Node *owner, const char *column, bool inside);

// The rows that belong to `owner`: from orders r1 where r1.user_id = users.id
static void write_related_rows(const Related *r, const Node *owner, const Table *own, const char *alias) {
  where_text(" from ");
  where_word(WHERE_COLUMN, r->table->name);
  where_text(text_format(" %s where ", alias));
  where_column_of(alias, r->kind == RELATED_ONE ? column_name(r->table->fields[r->table->auto_field].name) : column_name(r->table->fields[r->key].name));
  where_text(" = ");
  write_path(owner, column_name(own->fields[r->kind == RELATED_ONE ? r->key : own->auto_field].name), true);
}

// A column of the row, or of the row that a path leads to. `inside`: in a part with its own `select`, so the table must be named.
static void write_path(const Node *owner, const char *column, bool inside) {
  if (is_row(owner)) {
    if (inside) where_column_of(table_for(where.class)->name, column);
    else where_word(WHERE_COLUMN, column);
    return;
  }
  Class *c = path_class(owner->a);
  const Related *r = related_field(c, field_place(c, owner->name));
  const char *alias = where_alias(), *id = column_name(r->table->fields[r->table->auto_field].name);
  where_text("(select ");
  where_column_of(alias, column);
  if (r->kind == RELATED_ONE) write_related_rows(r, owner->a, table_for(c), alias);
  else {
    const char *newest = where_alias();
    where_text(" from ");
    where_word(WHERE_COLUMN, r->table->name);
    where_text(text_format(" %s where ", alias));
    where_column_of(alias, id);
    where_text(" = (select max(");
    where_column_of(newest, id);
    where_text(")");
    write_related_rows(r, owner->a, table_for(c), newest);
    where_text(")");
  }
  where_text(")");
}

// How many: u.ordersCount and o.items.length. NULL: `n` is something else.
static const Related *counted_rows(const Node *n, const Node **owner) {
  bool length = n->kind == N_FIELD && !strcmp(n->name, "length") && n->a->kind == N_FIELD;
  const Node *field = length ? n->a : n;
  Class *c = field->kind == N_FIELD ? path_class(field->a) : NULL;
  int k = c ? field_place(c, field->name) : -1;
  const Related *r = k >= 0 ? related_field(c, k) : NULL;
  if (!r || r->kind != (length ? RELATED_MANY : RELATED_COUNT)) return NULL;
  *owner = field->a;
  return r;
}

static void write_count(const Related *r, const Node *owner) {
  where_text("(select count(*)");
  write_related_rows(r, owner, table_for(path_class(owner)), where_alias());
  where_text(")");
}

// The rows of another user must not be seen through a condition.
static bool path_is_open(const Node *n) {
  if (is_free_code() || where.call->flag) return true;
  for (; n && !is_row(n); n = n->a) {
    Class *c = n->kind == N_FIELD ? path_class(n->a) : NULL;
    int k = c ? field_place(c, n->name) : -1;
    const Related *r = k >= 0 ? related_field(c, k) : NULL;
    for (int i = 0; r && i < r->table->field_count; i++)
      if (r->table->fields[i].is_owner) return error_at(n->loc, r->table->fields[i].is_company ? "Write the command with sql\"...\", and the company for each table in it." : "If everyone may use these rows, add: anyUser: true. Or write the command with sql\"...\".", "Every row of `%s` belongs to someone, so a condition cannot look at all of them", r->table->name), false;
  }
  return true;
}

// ---------- One side of a comparison ----------

static Side no_side(void) { return (Side){NULL, false, -1}; }

static Side cannot_ask(const Node *n) {
  error_at(n->loc, WHERE_HELP, "The database cannot work this out");
  return no_side();
}

static bool is_known(const Known *known, int field) {
  for (; known; known = known->next) if (known->field == field) return true;
  return false;
}

static Side row_side(Node *n, const Known *known);

static Side text_side(Node *n, const Known *known) {
  Side s = row_side(n, known);
  if (!s.type) return s;
  if (s.type->kind != TY_STRING) return cannot_ask(n);
  if (s.can_be_null) return error_at(n->loc, text_format("Check it first, like: %s != null && ... Or give another value: %s ?? \"\"", source_of(n), source_of(n)), "This may be `null`, so it cannot be used like this"), no_side();
  return s;
}

static bool is_plain_call(const Node *n, int inputs) {
  bool right = n->kind == N_METHOD && !n->flag && !n->declared && n->arg_count == inputs;
  for (int i = 0; i < n->arg_count; i++) right &= !n->args[i].name;
  return right;
}

// A part that uses the row: a field, field ?? value, text.lower() ...
static Side row_side(Node *n, const Known *known) {
  Side s = no_side();
  if (is_row(n)) {
    error_at(n->loc, text_format("Write a field of it, like: %s.%s", n->name, where.class->fields[where.class->field_count - 1]->name), "This is a whole row, so it cannot be compared");
    return s;
  }
  if (n->kind == N_FIELD && is_row(n->a) && !counted_rows(n, &(const Node *){0})) {
    s.field = field_place(where.class, n->name);
    n->a->type = where.class->type;
    if (s.field < 0) return error_at(n->loc2, did_you_mean_member(n->name, where.class->type), "`%s` has no field called `%s`", where.class->name, n->name), no_side();
    Type *t = n->type = where.class->fields[s.field]->type;
    const Related *other = related_field((Class *)where.class, s.field);
    if (other) return error_at(n->loc, other->kind == RELATED_MANY ? text_format("Ask how many there are, like: %s.length > 0", source_of(n)) : text_format("Use one of its fields, like: %s.%s", source_of(n), other->class->fields[other->class->field_count - 1]->name), "`%s` is a whole %s, so it cannot be compared", n->name, other->kind == RELATED_MANY ? "list" : "row"), no_side();
    if (!is_sql_value(plain(t))) return error_at(n->loc, "Read the rows first, and use `filter` on the list.", "`%s` is saved as JSON, so the database cannot compare it", n->name), no_side();
    s.type = plain(t);
    s.can_be_null = t->kind == TY_OPTIONAL && !is_known(known, s.field);
    return s;
  }
  const Node *owner;
  if (counted_rows(n, &owner)) {
    if (!path_is_open(n)) return no_side();
    name_path((Node *)owner);
    if (path_can_be_null(owner)) return error_at(n->loc, NULL, "`%s` can be `null`, so its rows cannot be counted here", source_of(owner)), no_side();
    return (Side){n->type = &type_int, false, -1};
  }
  Class *inside = n->kind == N_FIELD && !n->declared && !is_row(n->a) ? path_class(n->a) : NULL;
  if (inside) { // o.customer.city
    int k = field_place(inside, n->name);
    name_path(n->a);
    if (k < 0) return error_at(n->loc2, did_you_mean_member(n->name, inside->type), "`%s` has no field called `%s`", inside->name, n->name), no_side();
    if (inside->fields[k]->is_secret) return error_at(n->loc, NULL, "`%s` is secret, so it cannot be used here", n->name), no_side();
    Type *t = inside->fields[k]->type;
    if (!is_sql_value(plain(t)) || k >= table_for(inside)->field_count) return error_at(n->loc, "Read the rows first, and use `filter` on the list.", "The database cannot compare `%s`", n->name), no_side();
    if (!path_is_open(n)) return no_side();
    s.type = plain(t);
    s.can_be_null = t->kind == TY_OPTIONAL || path_can_be_null(n->a);
    n->type = s.can_be_null ? optional_of(s.type) : s.type;
    return s;
  }
  if (n->kind == N_DEFAULT && !uses_row(n->b)) {
    s = row_side(n->a, known);
    if (!s.type) return s;
    if (n->a->type->kind != TY_OPTIONAL) return error_at(n->loc, "Remove `??` and what comes after it.", "This is never `null`, so `??` does nothing"), no_side();
    check_needed(n->b, s.type);
    require(n->b, s.type);
    if (n->b->type != s.type) return no_side();
    return (Side){n->type = s.type, false, -1};
  }
  bool change = is_plain_call(n, 0) && (!strcmp(n->name, "lower") || !strcmp(n->name, "upper"));
  if (change || (n->kind == N_FIELD && !n->flag && !strcmp(n->name, "length"))) {
    s = text_side(n->a, known);
    if (s.type) s = (Side){n->type = change ? &type_string : &type_int, false, -1};
    return s;
  }
  if (n->a && n->a->kind == N_FIELD && is_row(n->a->a)) { // so that an editor can suggest what comes after the point
    int place = field_place(where.class, n->a->name);
    if (place >= 0) n->a->type = where.class->fields[place]->type;
  }
  return cannot_ask(n);
}

static void write_side(Node *n, Node *guard) {
  const Node *owner;
  const Related *counted = uses_row(n) ? counted_rows(n, &owner) : NULL;
  if (!uses_row(n)) where_send(n, guard);
  else if (counted) write_count(counted, owner);
  else if (n->kind == N_FIELD && !n->declared && path_class(n->a)) {
    write_path(n->a, column_name(n->name), false);
    if (!is_row(n->a) && plain(n->type)->kind == TY_DECIMAL) where_word(WHERE_DECIMAL, "");
  }
  else if (n->kind == N_DEFAULT) {
    where_text("coalesce(");
    write_side(n->a, guard);
    where_text(", ");
    where_send(n->b, guard);
    where_text(")");
    if (n->type->kind == TY_DECIMAL) where_word(WHERE_DECIMAL, "");
  } else {
    where_word(n->kind == N_FIELD ? WHERE_LENGTH : *n->name == 'l' ? WHERE_LOWER : WHERE_UPPER, "");
    where_text("(");
    write_side(n->a, guard);
    where_text(")");
  }
}

// ---------- The parts of a condition ----------

// After an error on one side, the other side can still show its own mistakes.
static void check_unless_row(Node *n) { if (!uses_row(n) && n->kind != N_NULL) check_value(n, NULL); }

static bool write_equal(Node *row, Node *other, bool same, const Known *known, Node *guard) {
  Side s = row_side(row, known);
  if (!s.type) return check_unless_row(other), false;
  if (other->kind == N_NULL) {
    if (row->type->kind != TY_OPTIONAL) return error_at(row->loc, NULL, "This is never `null`, so the comparison does nothing"), false;
    write_side(row, guard);
    where_text(same ? " is null" : " is not null");
    return true;
  }
  const char *column = s.can_be_null && s.field >= 0 ? column_name(where.class->fields[s.field]->name) : NULL;
  if (!same && s.can_be_null && s.field < 0) return error_at(row->loc, text_format("Give another value for `null`: %s ?? ...", source_of(row)), "This may be `null`, so it cannot be used with `!=`"), check_unless_row(other), false;
  if (!uses_row(other)) {
    secret_ok = other;
    Type *t = check_needed(other, s.type);
    if (has_error(t)) return false;
    if (t->kind == TY_NULL) return error_at(other->loc, NULL, "Write only `null` here"), false;
    require(other, t->kind == TY_OPTIONAL ? optional_of(s.type) : s.type);
    if (!same && column) where_text("(");
    write_side(row, guard);
    where_word(WHERE_SAME, column)->flag = !same;
    where_send(other, guard);
    if (!same && column) where_text(")");
    return true;
  }
  Side o = row_side(other, known);
  if (!o.type) return false;
  if (o.type != s.type) return error_at(other->loc, NULL, "This is `%s`, but the other side is `%s`", o.type->name, s.type->name), false;
  bool nulls = s.can_be_null || o.can_be_null;
  if (nulls) where_text("(");
  write_side(row, guard);
  where_text(same ? " = " : " <> ");
  write_side(other, guard);
  if (!nulls) return true;
  where_text(" or (");
  write_side(row, guard);
  where_text(same ? " is null and " : " is null) <> (");
  write_side(other, guard);
  where_text(" is null))");
  return true;
}

static bool write_order(Node *n, bool not, const Known *known, Node *guard) {
  static const struct { int op; const char *sql, *swapped, *not, *not_swapped; } signs[] = {
    {'<', " < ", " > ", " >= ", " <= "}, {'>', " > ", " < ", " <= ", " >= "}, {T_LE, " <= ", " >= ", " > ", " < "}, {T_GE, " >= ", " <= ", " < ", " > "}};
  Node *row = n->a, *other = n->b;
  bool swapped = !uses_row(row);
  if (swapped) row = n->b, other = n->a;
  int k = 0;
  while (signs[k].op != n->op) k++;
  Side s = row_side(row, known), o = {0};
  if (!s.type) return check_unless_row(other), false;
  if (!is_number(s.type) && s.type->kind != TY_TIME) return error_at(row->loc, NULL, "This sign is only for numbers and times, but this is `%s`", s.type->name), check_unless_row(other), false;
  bool may_be_null = s.can_be_null;
  if (uses_row(other)) {
    o = row_side(other, known);
    if (!o.type) return false;
    if (o.type != s.type) return error_at(other->loc, NULL, "This is `%s`, but the other side is `%s`", o.type->name, s.type->name), false;
    if (o.can_be_null) may_be_null = true, row = other;
  } else {
    secret_ok = other;
    if (has_error(check_needed(other, s.type))) return false;
    require(other, s.type);
  }
  if (may_be_null) return error_at(row->loc, text_format("Check it first, like: %s != null && ... Or give another value: %s ?? 0", source_of(row), source_of(row)), "This may be `null`, so it cannot be used like this"), false;
  if (uses_row(other)) row = swapped ? n->b : n->a;
  write_side(row, guard);
  where_text(swapped ? (not ? signs[k].not_swapped : signs[k].swapped) : not ? signs[k].not : signs[k].sql);
  write_side(other, guard);
  return true;
}

// name.contains(word), name.startsWith(word), name.endsWith(word), and ids.contains(p.id) for a list of the program
static bool write_search(Node *n, bool not, const Known *known, Node *guard) {
  Node *whole_ = n->a, *part = n->args[0].value;
  bool contains = !strcmp(n->name, "contains"), starts = !strcmp(n->name, "startsWith");
  if (!uses_row(whole_)) {
    Side s = row_side(part, known);
    if (!s.type) return check_unless_row(whole_), false;
    Type *t = check_needed(whole_, list_of(s.type));
    if (has_error(t)) return false;
    if (contains && t->kind == TY_LIST) {
      if (s.can_be_null) return error_at(part->loc, text_format("Check it first, like: %s != null && ...", source_of(part)), "This may be `null`, so it cannot be used like this"), false;
      if (!is_sql_list(t) || t->item != s.type) return error_at(whole_->loc, NULL, "This must be a list of `%s`, but it is `%s`", s.type->name, t->name), false;
      write_side(part, guard);
      where_text(not ? " not in " : " in ");
      where_send(whole_, guard);
      return true;
    }
    if (t->kind != TY_STRING) return cannot_ask(n), false;
    if (!text_side(part, known).type) return false;
  } else {
    if (!text_side(whole_, known).type) return check_unless_row(part), false;
    if (uses_row(part)) {
      if (!text_side(part, known).type) return false;
    } else {
      if (has_error(check_needed(part, &type_string))) return false;
      require(part, &type_string);
      if (part->type->kind != TY_STRING) return false;
    }
  }
  if (contains || starts) {
    where_word(WHERE_FIND, "");
    where_text("(");
    write_side(whole_, guard);
    where_text(", ");
    write_side(part, guard);
    where_text(contains ? (not ? ") = 0" : ") > 0") : not ? ") <> 1" : ") = 1");
    return true;
  }
  where_text("substr(");
  write_side(whole_, guard);
  where_text(", ");
  where_word(WHERE_LENGTH, "");
  where_text("(");
  write_side(whole_, guard);
  where_text(") - ");
  where_word(WHERE_LENGTH, "");
  where_text("(");
  write_side(part, guard);
  where_text(") + 1)");
  where_text(not ? " <> " : " = ");
  write_side(part, guard);
  return true;
}

// After `p.stock != null`, the field is known.
static const Known *learn_row(const Node *n, bool result, const Known *known) {
  if (n->kind == N_NOT) return learn_row(n->a, !result, known);
  if (n->kind != N_BINARY) return known;
  if (n->op == (result ? T_AND : T_OR)) return learn_row(n->b, result, learn_row(n->a, result, known));
  if (n->op != (result ? T_NE : T_EQ)) return known;
  const Node *field = n->b->kind == N_NULL ? n->a : n->a->kind == N_NULL ? n->b : NULL;
  if (!field || field->kind != N_FIELD || !is_row(field->a)) return known;
  Known *more = mem(sizeof *more);
  *more = (Known){field_place(where.class, field->name), (Known *)known};
  return more;
}

static bool write_where(Node *n, bool not, const Known *known, Node *guard) {
  n->type = &type_bool;
  if (!uses_row(n)) {
    int errors = error_count;
    check_condition(n);
    if (error_count > errors) return false;
    if (not) where_text("not ");
    where_send(n, guard);
    return true;
  }
  if (n->kind == N_NOT) return write_where(n->a, !not, known, guard);
  if (n->kind == N_BINARY && (n->op == T_AND || n->op == T_OR)) {
    bool and = n->op == T_AND;
    where_text("(");
    bool ok = write_where(n->a, not, known, guard);
    Safe *before = safe_names;
    learn(n->a, and);
    where_text(and != not ? " and " : " or ");
    ok &= write_where(n->b, not, learn_row(n->a, and, known), where_both(guard, where_must(n->a, and), T_AND));
    safe_in_both(before);
    where_text(")");
    return ok;
  }
  if (n->kind == N_BINARY && (n->op == T_EQ || n->op == T_NE)) {
    bool swapped = !uses_row(n->a);
    return write_equal(swapped ? n->b : n->a, swapped ? n->a : n->b, (n->op == T_EQ) != not, known, guard);
  }
  if (n->kind == N_BINARY && (n->op == '<' || n->op == '>' || n->op == T_LE || n->op == T_GE)) return write_order(n, not, known, guard);
  if (is_plain_call(n, 1) && (!strcmp(n->name, "contains") || !strcmp(n->name, "startsWith") || !strcmp(n->name, "endsWith"))) return write_search(n, not, known, guard);
  if (n->kind == N_FIELD || n->kind == N_DEFAULT) {
    Side s = row_side(n, known);
    if (!s.type) return false;
    if (s.type->kind != TY_BOOL) return error_at(n->loc, text_format("Compare it, like: %s == ...", source_of(n)), "This must be `bool`, but it is `%s`", s.type->name), false;
    if (s.can_be_null) return error_at(n->loc, text_format("Write: %s == true", source_of(n)), "This may be `null`, so it cannot be used like this"), false;
    if (not) where_text("not ");
    write_side(n, guard);
    return true;
  }
  return cannot_ask(n), false;
}

// Changes the short function into an N_SQL that `var` belongs to. Its value `by` stays for the editor.
static void check_where(const Node *call, Node *n, const Class *c) {
  Fn *fn = n->fn;
  if (fn->input_count != 1 || fn->is_async) {
    error_at(n->loc, text_format("Write it like: db.%s<%s>((row) => row.%s == ...)", call->name, c->name, c->fields[0]->name), "A condition gets one row, and nothing else");
    return;
  }
  if (!fn->is_line || fn->body->items[0]->kind != N_EXPR) {
    error_at(n->loc, "Write only the condition after =>. Work out the values before the call.", "A condition for the database cannot have a block or change something");
    return;
  }
  Input *input = &fn->inputs[0];
  if (input->type && input->type != c->type) error_at(input->loc, text_format("Write only its name: (%s) => ...", input->name), "The row is a `%s`, not a `%s`", c->name, input->type->name);
  int start = name_count;
  Node *body = fn->body->items[0]->a;
  Var *row = declare(input->name, input->loc, c->type, VAR_INPUT);
  __typeof__(where) outer = where; // a value in a condition can have its own call of `db`
  where = (__typeof__(where)){.row = input->name, .class = c, .sql = new_node(N_SQL, n->loc), .call = (Node *)call};
  bool uses = uses_row(body);
  if (!uses && body->kind != N_BOOL && (call->op == DB_UPDATE || call->op == DB_DELETE))
    error_at(body->loc, text_format("Use a field, like: %s.%s == ... For all rows, write: (%s) => true", input->name, c->fields[0]->name, input->name), "This condition does not look at the row, so it would %s every row or none", call->op == DB_DELETE ? "delete" : "change");
  Safe *before = safe_names;
  write_where(body, false, NULL, NULL);
  safe_names = before;
  *n = *where.sql;
  n->var = row;
  n->by = body;
  where = outer;
  end_names(start);
  uses_web = true;
}
