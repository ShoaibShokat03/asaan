// Writes the C code for a condition in normal code. A part of generate.c. See store_where.h.

typedef struct { int count; Value *values, *texts; Type **types; } DbValues;

static DbValues new_values(int most) {
  size_t n = (size_t)(most + 1);
  return (DbValues){0, mem(sizeof(Value) * n), mem(sizeof(Value) * n), mem(sizeof(Type *) * n)};
}

static bool is_plain_column(const Type *t);

// Works out one value of the program, and gives the name of its an_db_value.
static const char *put_condition_value(Node *n, const Arm *arm, DbValues *all, int line) {
  Type *t = n->type;
  const char *guard = arm->test ? value(arm->test).c : NULL, *name = new_name(), *sent = new_name();
  Value v;
  if (!guard) v = value(n);
  else { // only when normal code would work it out too
    EMIT("%s %s = {0};\nif (%s) {\n", c_type(t), name, guard);
    int start = held_count;
    Value inner = value(n);
    const char *taken = take(inner, t);
    EMIT("%s = %s;\n", name, taken);
    release_down_to(start);
    held_count = start;
    EMIT("}\n");
    v = hold(name, t);
  }
  if (arm->body) {
    const char *test = new_name();
    EMIT("bool %s = %s;\n", test, v.c);
    arm->body->name = test;
  }
  all->types[all->count] = t;
  all->values[all->count] = v;
  Value text = {"", PLAIN};
  if (t->kind == TY_LIST) {
    const char *items = new_name();
    EMIT("an_sql_items %s = {{-1, 0}, %s, %s};\nan_db_value %s = {.type = AN_DB_LIST, .s = (an_str *)&%s};\n", items, type_ref(t), v.c, sent, items);
  } else if (is_plain_column(t)) {
    EMIT("an_db_value %s = %s%san_sql_value(%s, (%s[]){%s})%s;\n", sent, guard ? guard : "", guard ? " ? " : "", type_ref(t), c_type(t), v.c, guard ? " : an_db_null()" : "");
  } else {
    const char *json = new_name();
    EMIT("an_str *%s = %s%san_data_json(%s, (%s[]){%s}, %d)%s;\n", json, guard ? guard : "", guard ? " ? " : "", type_ref(t), c_type(t), v.c, line, guard ? " : NULL" : "");
    text = hold(json, &type_string);
    EMIT("an_db_value %s = an_sql_text(%s);\n", sent, json);
  }
  all->texts[all->count++] = text;
  return sent;
}

static const char *put_condition(Node *sql, DbValues *all, int line) {
  static const char *const words[] = {[WHERE_FIND] = "AN_SQL_FIND", [WHERE_LENGTH] = "AN_SQL_LENGTH", [WHERE_LOWER] = "AN_SQL_LOWER", [WHERE_UPPER] = "AN_SQL_UPPER", [WHERE_DECIMAL] = "AN_SQL_DECIMAL"};
  const char **sent = mem(sizeof *sent * (size_t)(sql->item_count + 1));
  *all = new_values(sql->arm_count);
  for (int i = 0, k = 0; i < sql->item_count; i++) if (sql->items[i]->kind != N_TEXT) sent[i] = put_condition_value(sql->items[i], &sql->arms[k++], all, line);
  Buf pieces = {0}, values = {0}, text = {0};
  int count = 0;
  const Node *same = NULL;
  buf_text(&text, "");
  for (int i = 0; i < sql->item_count; i++) {
    const Node *n = sql->items[i];
    if (n->kind == N_TEXT && n->op == WHERE_TEXT) {
      buf_text(&text, n->name);
      continue;
    }
    if (n->kind == N_TEXT && n->op == WHERE_SAME) {
      same = n;
      continue;
    }
    const char *one = sent[i];
    if (n->kind == N_TEXT && n->op == WHERE_AGAIN) for (int k = 0; k < sql->item_count; k++) if (sql->items[k] == n->a) one = sent[k];
    if (same) {
      const char *name = new_name();
      EMIT("an_sql_same %s = {%s, %s%s%s, %s};\n", name, one, same->name ? "\"" : "", same->name ? same->name : "NULL", same->name ? "\"" : "", same->flag ? "true" : "false");
      one = text_format("{.type = AN_DB_SAME, .s = (an_str *)&%s}", name);
      same = NULL;
    } else if (n->kind == N_TEXT && n->op == WHERE_COLUMN) one = text_format("{.type = AN_DB_NAMED, .s = (an_str *)\"%s\"}", n->name);
    else if (n->kind == N_TEXT && n->op != WHERE_AGAIN) one = text_format("{.type = AN_DB_WORD, .i = %s}", words[n->op]);
    buf_format(&pieces, "%s, ", constant_text(text.data).c);
    buf_format(&values, "%s%s", count++ ? ", " : "", one);
    text = (Buf){0};
    buf_text(&text, "");
  }
  const char *query = new_name();
  EMIT("an_query %s = {%d, (an_str *[]){%s%s}, ", query, count, pieces.len ? pieces.data : "", constant_text(text.data).c);
  if (count) EMIT("(an_db_value[]){%s}, 0};\n", values.data); else EMIT("NULL, 0};\n");
  return text_format("&%s", query);
}
