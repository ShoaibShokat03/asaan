// Writes the C code for `db` and for tables. A part of generate.c, which includes it.

static bool is_plain_column(const Type *t) {
  t = plain(t);
  return t->kind == TY_BOOL || t->kind == TY_INT || t->kind == TY_FLOAT || t->kind == TY_DECIMAL || t->kind == TY_TIME || t->kind == TY_STRING;
}

// Adds a value to a list for the database. Gives what must be released after the command.
static Value put_db_value(Buf *b, Value v, Type *t, int line) {
  const char *comma = b->len ? ", " : "";
  if (is_plain_column(t)) {
    buf_format(b, "%san_sql_value(%s, (%s[]){%s})", comma, type_ref(t), c_type(t), v.c);
    return (Value){"", PLAIN};
  }
  const char *name = new_name();
  EMIT("an_str *%s = an_data_json(%s, (%s[]){%s}, %d);\n", name, type_ref(t), c_type(t), v.c, line);
  buf_format(b, "%san_sql_text(%s)", comma, name);
  return hold(name, &type_string);
}

static void end_values(const DbValues *all) {
  for (int i = all->count - 1; i >= 0; i--) {
    done_with(all->texts[i], &type_string);
    done_with(all->values[i], all->types[i]);
  }
}

// Writes an an_query for sql"...", and gives the C name of its place, or NULL without SQL.
static const char *put_query(Node *sql, DbValues *all, int line) {
  if (!sql || sql->kind != N_SQL) return "NULL";
  if (sql->var) return put_condition(sql, all, line);
  int count = count_values(sql);
  *all = new_values(count);
  for (int i = 0; i < sql->item_count; i++)
    if (sql->items[i]->kind != N_TEXT) all->types[all->count] = sql->items[i]->type, all->values[all->count++] = value(sql->items[i]);
  Buf list = {0};
  for (int i = 0; i < count; i++) {
    all->texts[i] = (Value){"", PLAIN};
    if (all->types[i]->kind == TY_LIST) buf_format(&list, "%san_sql_list(%s, %s)", list.len ? ", " : "", type_ref(all->types[i]), all->values[i].c);
    else all->texts[i] = put_db_value(&list, all->values[i], all->types[i], line);
  }
  const char *query = new_name();
  EMIT("an_query %s = {%d, %s, ", query, count, pieces_of(sql, count));
  if (count) EMIT("(an_db_value[]){%s}, 0};\n", list.data); else EMIT("NULL, 0};\n");
  return text_format("&%s", query);
}

// The values of db.insert and db.update, as three inputs of a C function: how many, which fields, and the values.
static const char *put_fields(Node *n, int first, bool defaults, DbValues *all) {
  const Class *c = n->declared->class;
  Value *values = mem(sizeof *values * (size_t)c->field_count);
  *all = new_values(c->field_count);
  for (int i = first; i < n->arg_count; i++) values[n->args[i].input] = value(n->args[i].value);
  Buf places = {0}, list = {0};
  for (int i = 0; i < c->field_count; i++) {
    if (defaults && !values[i].c && c->fields[i]->fallback && i != n->table->auto_field && !n->table->fields[i].is_now) values[i] = default_of(c->fields[i]->fallback);
    if (!values[i].c) continue; // the database fills it in: a new number, the time, or null
    buf_format(&places, "%s%d", places.len ? ", " : "", i);
    all->types[all->count] = c->fields[i]->type;
    all->values[all->count] = values[i];
    Value text = put_db_value(&list, values[i], c->fields[i]->type, place_of(n->loc.pos));
    all->texts[all->count++] = text;
  }
  return all->count ? text_format("%d, (int[]){%s}, (an_db_value[]){%s}", all->count, places.data, list.data) : "0, NULL, NULL";
}

// The C code for the database before the point.
static const char *put_base(const Node *n) {
  if (n->company) {
    const char *name = new_name();
    Value id = value(n->company);
    EMIT("an_database *%s = an_company_base(%s, %d);\n", name, id.c, place_of(n->loc.pos));
    done_with(id, n->company->type);
    check_failure();
    return name;
  }
  if (!n->c) return "(&an_db_main)";
  const char *name = new_name();
  Value v = value(n->c);
  EMIT("an_database *%s = (an_database *)%s;\n", name, v.c); // it lives as long as the program
  done_with(v, n->c->type);
  return name;
}

static Value db_transaction(Node *n) {
  const char *base = put_base(n);
  Catcher here = {next_id++, held_count}, *outer = catcher, *outer_transaction = transaction;
  bool gives = n->type->kind != TY_NOTHING;
  const char *name = new_name();
  int line = place_of(n->loc.pos), start = held_count;
  if (gives) EMIT("%s %s;\n", c_type(n->type), name);
  EMIT("an_data_begin(%s, %d);\n", base, line);
  check_failure();
  catcher = transaction = &here;
  EMIT("{\n");
  for (int i = 0; i < n->b->item_count; i++) {
    Node *part = n->b->items[i];
    if (gives && i == n->b->item_count - 1) {
      Value v = value(part->a);
      EMIT("%s = %s;\n", name, take(v, part->a->type));
    } else statement(part);
  }
  release_down_to(start);
  held_count = start;
  if (program->company_bases && !n->c) EMIT("an_company_commit(%d);\n", line), check_failure();
  catcher = outer;
  transaction = outer_transaction;
  EMIT("}\nan_data_commit(%s, %d);\n", base, line);
  if (gives && is_counted(n->type)) EMIT("if (an_failure != NULL) "), release((Held){name, is_text(n->type)});
  EMIT("goto done%d;\ncatch%d:;\n%san_data_undo(%s);\ndone%d:;\n", here.id, here.id, program->company_bases && !n->c ? "an_company_undo();\n" : "", base, here.id);
  check_failure();
  return gives ? hold(name, n->type) : (Value){"", PLAIN};
}

// The tables that an answer is made of, for `keep`.
static const char *tables_of(const Node *n) {
  Buf names = {0};
  buf_format(&names, "\"%s\", ", n->table->name);
  for (int a = 0; a < n->arg_count; a++) {
    const Node *sql = n->args[a].value;
    for (int i = 0; sql->kind == N_SQL && i < sql->item_count; i++)
      for (int k = 0; sql->items[i]->kind == N_TEXT && sql->items[i]->op == WHERE_COLUMN && k < program->table_count; k++)
        if (program->tables[k] != n->table && !strcmp(program->tables[k]->name, sql->items[i]->name)) buf_format(&names, "\"%s\", ", program->tables[k]->name);
  }
  const Class *c = n->declared->kind == TY_CLASS ? n->declared->class : NULL;
  for (int i = 0; c && i < c->related_count; i++) if (c->related[i].kind == RELATED_COUNT) buf_format(&names, "\"%s\", ", c->related[i].table->name); // it can be sorted by it
  buf_text(&names, "NULL");
  return names.data;
}

// search, filter and after, as an_data_extra. Gives the C code for an_data_which.
static const char *put_extras(Node *n, DbValues *all, int line) {
  static const Arm always = {0};
  const Node *fields = NULL;
  int most = 0, count = 0;
  bool down = false;
  for (int i = 0; i < n->arg_count; i++) {
    const Node *v = n->args[i].value;
    if (n->args[i].input == EXTRA_IN) fields = v;
    if (n->args[i].input >= EXTRA_SEARCH) most += v->kind == N_MAP ? v->item_count / 2 : 1;
    if (n->args[i].input == 1) {
      const Node *text = v->kind == N_CONVERT ? v->a : v;
      const char *order = text->kind == N_TEXT ? text->name : text->item_count && text->items[0]->kind == N_TEXT ? text->items[0]->name : "";
      down = *order == '-';
    }
  }
  if (!most) return "";
  *all = new_values(most);
  const char *keep = "";
  Buf list = {0};
  for (int i = 0; i < n->arg_count; i++) {
    Node *v = n->args[i].value;
    int input = n->args[i].input;
    if (input == EXTRA_KEEP) keep = text_format(", .keep = %s, .tables = (const char *const[]){%s}", value(v).c, tables_of(n));
    else if (input == EXTRA_FILTER) for (int k = 0; k + 1 < v->item_count; k += 2) {
      const char *name = put_condition_value(v->items[k + 1], &always, all, line);
      const Node *key = v->items[k];
      buf_format(&list, "{.kind = '%c', .value = %s, .column = \"%s\"}, ", key->kind == N_TEXT && key->op ? key->op : 'f', name, column_name(key->kind == N_TEXT ? key->name : key->items[0]->name)), count++;
    } else if (input == EXTRA_AFTER) {
      const char *name = put_condition_value(v, &always, all, line);
      buf_format(&list, "{.kind = 'a', .value = %s, .column = \"%s\", .down = %s}, ", name, column_name(n->table->fields[n->table->auto_field].name), down ? "true" : "false"), count++;
    } else if (input == EXTRA_SEARCH && fields) {
      const char *name = put_condition_value(v, &always, all, line);
      buf_format(&list, "{.kind = 's', .value = %s, .count = %d, .columns = (const char *[]){", name, fields->item_count), count++;
      for (int k = 0; k < fields->item_count; k++) buf_format(&list, "\"%s\", ", column_name(fields->items[k]->kind == N_TEXT ? fields->items[k]->name : fields->items[k]->items[0]->name));
      buf_text(&list, "}}, ");
    }
  }
  return count ? text_format("%s, .extra_count = %d, .extras = (an_data_extra[]){%s}", keep, count, list.data) : keep;
}

// Which rows: all that are given must be true. `sql` can be NULL, or a condition.
static const char *put_which(Node *n, const char *query, const char *id, const char *extras, DbValues *own) {
  const char *which = new_name(), *user = NULL;
  if (n->b) {
    *own = new_values(2);
    own->types[0] = n->b->type;
    own->values[0] = value(n->b);
    own->texts[0] = (Value){"", PLAIN};
    own->count = 1;
    user = own->values[0].c;
  }
  const char *link = NULL;
  if (n->link) { // ali.orders()
    if (!own->values) *own = new_values(1);
    Value v = value(n->link);
    own->types[own->count] = n->link->type;
    own->texts[own->count] = (Value){"", PLAIN};
    own->values[own->count++] = v;
    link = text_format("an_sql_value(%s, (%s[]){%s})", type_ref(n->link->type), c_type(n->link->type), v.c);
  }
  EMIT("an_data_which %s = {.where = %s", which, query);
  if (id) EMIT(", .by_id = true, .id = %s", id);
  for (int i = 0; user && i < n->table->field_count; i++) if (n->table->fields[i].is_owner) EMIT(", .owner = \"%s\"", column_name(n->table->fields[i].name));
  if (user) EMIT(", .own = true, .user = %s", user);
  if (link) EMIT(", .link = \"%s\", .link_value = %s", n->link_to, link);
  if (n->op == DB_ALL || n->op == DB_ONE) if (n->declared->class->related_count) EMIT(", .nested = &view%d", n->declared->class->id);
  EMIT("%s};\n", extras);
  return text_format("&%s", which);
}

static Value db_all(Node *n, int line, const char *base) {
  static const char *const ends[] = {"", "sort", "", "page", "size", "take"};
  DbValues all = {0}, own = {0}, more = {0};
  Value extra[6] = {{0}};
  const char *order = NULL; // the field in: sort: "-price"
  Node *sql = NULL, *sortable = NULL;
  for (int i = 0; i < n->arg_count; i++) {
    Arg *arg = &n->args[i];
    if (!arg->input) sql = arg->value;
    else if (arg->input >= EXTRA_SEARCH) continue;
    else if (arg->input == 2) sortable = arg->value;
    else {
      extra[arg->input] = value(arg->value);
      const Node *text = arg->value->kind == N_CONVERT ? arg->value->a : arg->value;
      if (arg->input == 1) order = text->kind == N_TEXT ? text->name : text->kind == N_STRING && text->item_count == 1 && text->items[0]->kind == N_TEXT ? text->items[0]->name : NULL;
    }
  }
  const char *query = put_query(sql, &all, line), *view = "NULL", *name = new_name(), *table = n->table ? text_format("&table%d", n->table->id) : "NULL";
  const char *where = sql && sql->var ? query : "NULL";
  if (sql && sql->var) sql = NULL, query = "NULL";
  // Without SQL, the order is by id.
  const char *id = n->table ? column_name(n->table->fields[n->table->auto_field].name) : NULL;
  if (sortable) order = NULL;
  if (sortable || order || extra[3].c || extra[5].c || !sql) {
    view = new_name();
    Buf names = {0}, columns = {0};
    for (int i = 0; sortable && i < sortable->item_count; i++) {
      const Node *item = sortable->items[i];
      const char *field = item->kind == N_TEXT ? item->name : item->items[0]->name;
      buf_format(&names, "%s\"%s\"", i ? ", " : "", field);
      buf_format(&columns, "%s\"%s\"", i ? ", " : "", column_name(field));
    }
    if (order) order += *order == '-', buf_format(&names, "\"%s\"", order), buf_format(&columns, "\"%s\"", column_name(order));
    else if (!sortable) names = columns = (Buf){0}, buf_format(&names, "\"%s\"", id ? id : ""), buf_format(&columns, "\"%s\"", id ? id : "");
    EMIT("an_data_view %s = {.count = %d, .can = (const char *[]){%s}, .columns = (const char *[]){%s}", view, sortable ? sortable->item_count : order || !sql, names.data, columns.data);
    if (id) EMIT(", .id = \"%s\"", id);
    if (n->declared->class->related_count) EMIT(", .nested = &view%d", n->declared->class->id);
    for (int i = 1; i < 6; i++) if (extra[i].c) EMIT(", .%s = %s", ends[i], extra[i].c);
    if (n->op == DB_ONE) EMIT(", .limited = true, .take = 1");
    EMIT("%s%s};\n", extra[3].c ? n->data ? ", .paged = true, .many = true" : ", .paged = true" : "", extra[5].c ? ", .limited = true" : "");
    view = text_format("&%s", view);
  }
  const char *extras = put_extras(n, &more, line);
  const char *which = sql && !n->declared->class->related_count ? "NULL" : put_which(n, where, NULL, extras, &own);
  if (n->op == DB_ONE) EMIT("an_head *%s = an_data_one(%s, %s, %s, NULL, %s, %s, %d);\n", name, base, type_ref(n->declared), table, which, view, line);
  else EMIT("an_list *%s = an_data_all(%s, %s, %s, %s, %s, %s, %d);\n", name, base, type_ref(n->type), table, query, which, view, line);
  end_values(&own);
  end_values(&more);
  end_values(&all);
  for (int i = 0; i < n->arg_count; i++) if (n->args[i].input == 1) done_with(extra[1], n->args[i].value->type);
  check_failure();
  return hold(name, n->type);
}

// testData { add 50 User (city: "Lahore") }: one row at a time, so each has its own values.
static Value add_samples(Node *n, const char *base, const char *table, int line) {
  DbValues given;
  Value number = value(n->by->a);
  int row = next_id++, start = held_count;
  EMIT("an_samples_start(%s, %s, %s, %d);\n", table, type_ref(n->declared), number.c, n->by->op);
  EMIT("for (int row%d = 0; row%d < %s; row%d++) {\n", row, row, n->by->name, row);
  const char *fields = put_fields(n, 0, true, &given);
  EMIT("an_samples_add(%s, %d);\n", fields, line);
  end_values(&given);
  check_failure();
  release_down_to(start);
  held_count = start;
  EMIT("}\nan_samples_same = false;\n");
  (void)base;
  return (Value){"", PLAIN};
}

static Value call_db(Node *n) {
  int line = place_of(n->loc.pos);
  if (n->op == DB_TRANSACTION) return db_transaction(n);
  const char *base = put_base(n);
  bool sorted = false;
  for (int i = 0; n->op == DB_ONE && i < n->arg_count; i++) sorted |= n->args[i].input == 1;
  if (n->op == DB_ALL || sorted) return db_all(n, line, base);
  DbValues query_values = {0}, field_values = {0}, own = {0}, more = {0};
  const char *name = new_name(), *query = "NULL", *id = NULL, *which = NULL, *table = n->table ? text_format("&table%d", n->table->id) : "NULL";
  if (n->op == DB_VERSION) {
    EMIT("an_str *%s = an_data_version(%s, %d);\n", name, base, line);
    check_failure();
    return hold(name, n->type);
  }
  if (n->op == DB_KIND) {
    EMIT("an_str *%s = an_data_kind_of(%s);\n", name, base);
    return hold(name, n->type);
  }
  if (n->op == DB_STATUS) {
    const char *state = new_name(), *type = text_format("c%d", status_class.id);
    EMIT("an_data_state %s = an_data_status(%s, %d);\n", state, base, line);
    EMIT("an_head *%s = an_new(%s, sizeof(%s));\n", name, type_ref(status_class.type), type);
    EMIT("*(%s *)%s = (%s){*%s, .f_isConnected = %s.works, .f_error = %s.error, .f_kind = an_data_kind_of(%s), .f_version = %s.version, .f_host = an_from_c(%s->host), .f_port = %s->port, .f_name = an_from_c(%s->place), .f_user = an_from_c(%s->user), .f_ping = %s.ping, .f_connections = %s.connections};\n", type, name, type, name, state, state, base, state, base, base, base, base, state, state);
    return hold(name, n->type);
  }
  if (n->op == DB_BACKUP) {
    Value path = value(n->args[0].value);
    EMIT("an_data_backup(%s, %s, %d);\n", base, path.c, line);
    done_with(path, &type_string);
    check_failure();
    return (Value){"", PLAIN};
  }
  if (n->op == DB_INSERT && n->by) return add_samples(n, base, table, line);
  int at = n->op == DB_SUM || n->op == DB_AVERAGE || n->op == DB_MIN || n->op == DB_MAX;
  bool adds = n->op == DB_INSERT || n->op == DB_SAVE || n->op == DB_INSERT_ALL;
  if (!adds && n->arg_count > at && !(n->op != DB_UPDATE && n->op != DB_ADD && n->op != DB_DELETE && n->args[at].input >= EXTRA_SEARCH)) {
    Node *first = n->args[at].value;
    if (first->kind == N_SQL) query = put_query(first, &query_values, line); else id = value(first).c;
  }
  bool complete = n->op == DB_RUN || (n->op == DB_ONE && !id && !n->link && !n->args[0].value->var); // a whole command, not a condition
  if (adds && n->op != DB_INSERT) which = put_which(n, "NULL", NULL, "", &own);
  else if (!adds && (!complete || (n->op == DB_ONE && n->declared->class->related_count))) which = put_which(n, complete ? "NULL" : query, id, n->op != DB_UPDATE && n->op != DB_ADD && n->op != DB_DELETE && n->op != DB_RUN && n->op < DB_TRASH ? put_extras(n, &more, line) : "", &own);
  switch (n->op) {
    case DB_RUN: EMIT("an_data_run(%s, %s, %d);\n", base, query, line); break;
    case DB_ONE: EMIT("an_head *%s = an_data_one(%s, %s, %s, %s, %s, NULL, %d);\n", name, base, type_ref(n->declared), table, complete ? query : "NULL", which ? which : "NULL", line); break;
    case DB_EXISTS: EMIT("bool %s = an_data_exists(%s, %s, %s, %d);\n", name, base, table, which, line); break;
    case DB_AVERAGE: case DB_MIN: case DB_MAX: EMIT("%s %s = {0};\n%s.has = an_data_pick(%s, %s, %d, '%c', %s, &%s.v, %d);\n", c_type(n->type), name, name, base, table, n->args[0].input, n->op == DB_AVERAGE ? 'a' : n->op == DB_MIN ? 'i' : 'x', which, name, line); break;
    case DB_INSERT: {
      const char *fields = put_fields(n, 0, true, &field_values);
      EMIT("an_head *%s = an_data_insert(%s, %s, %s, %s, %d);\n", name, base, type_ref(n->declared), table, fields, line);
      break;
    }
    case DB_SAVE: {
      const char *fields = put_fields(n, 0, true, &field_values), *split = strchr(fields, '}');
      const Class *c = n->declared->class;
      Buf by = {0}, given = {0};
      for (int i = 0; n->items[i]; i++) buf_format(&by, "%d, ", n->items[i]->op);
      for (int i = 0; i < c->field_count; i++) {
        bool is_given = false;
        for (int k = 0; k < n->arg_count; k++) is_given |= n->args[k].input == i;
        if (is_given || (c->fields[i]->fallback && i != n->table->auto_field && !n->table->fields[i].is_now)) buf_text(&given, is_given ? "true, " : "false, ");
      }
      int by_count = 0;
      while (n->items[by_count]) by_count++;
      EMIT("an_head *%s = an_data_save(%s, %s, %s, %s, %d, (int[]){%s}, %.*s, (bool[]){%s}%s, %d);\n", name, base, type_ref(n->declared), table, which, by_count, by.data, (int)(split + 1 - fields), fields, given.data, split + 1, line);
      break;
    }
    case DB_INSERT_ALL: {
      Value list = value(n->args[0].value);
      EMIT("an_data_insert_all(%s, %s, %s, %s, %d);\n", base, table, list.c, which, line);
      done_with(list, n->args[0].value->type);
      break;
    }
    case DB_UPDATE: case DB_ADD: {
      const char *fields = put_fields(n, 1, false, &field_values);
      EMIT("int64_t %s = an_data_change_rows(%s, %s, %s, %s, %s, %d);\n", name, base, table, which, n->op == DB_ADD ? "true" : "false", fields, line);
      break;
    }
    case DB_TRASH: EMIT("an_list *%s = an_data_trash(%s, %s, %s, %s, %d);\n", name, base, type_ref(n->type), table, which, line); break;
    case DB_HISTORY: EMIT("an_list *%s = an_data_history(%s, %s, %s, %s, %s, %d);\n", name, base, type_ref(n->type), type_ref(n->declared), table, which, line); break;
    case DB_RESTORE: EMIT("int64_t %s = an_data_restore(%s, %s, %s, %d);\n", name, base, table, which, line); break;
    case DB_DELETE_FOREVER: EMIT("int64_t %s = an_data_delete_forever(%s, %s, %s, %d);\n", name, base, table, which, line); break;
    case DB_DELETE: EMIT("int64_t %s = an_data_delete(%s, %s, %s, %d);\n", name, base, table, which, line); break;
    default: EMIT("%s %s = 0;\nan_data_total(%s, %s, %d, %s, &%s, %d);\n", c_type(n->type), name, base, table, at ? n->args[0].input : -1, which, name, line);
  }
  end_values(&field_values);
  end_values(&own);
  end_values(&more);
  end_values(&query_values);
  check_failure();
  return n->op == DB_RUN || n->op == DB_INSERT_ALL ? (Value){"", PLAIN} : hold(name, n->type);
}

// ---------- Tables and changes ----------

// The default value of a field, for rows that are older than the field.
static void describe_fallback(const Table *t, int i) {
  const Field *f = t->class->fields[i];
  Type *type = f->type;
  EMIT("static an_db_value fill%d_%d(void) {\n", t->id, i);
  if (is_plain_column(type)) EMIT("return an_sql_value(%s, (%s[]){d%d()});\n}\n", type_ref(type), c_type(type), f->fallback->id);
  else EMIT("%s v = d%d();\nan_str *s = an_data_json(%s, &v, 0);\nan_drop(v);\nreturn an_sql_text(s);\n}\n", c_type(type), f->fallback->id, type_ref(type));
}

static void describe_table(const Table *t) {
  static const char *const types[] = {[TY_BOOL] = "AN_DB_BOOL", [TY_INT] = "AN_DB_INT", [TY_FLOAT] = "AN_DB_FLOAT", [TY_DECIMAL] = "AN_DB_DECIMAL", [TY_TIME] = "AN_DB_INT", [TY_STRING] = "AN_DB_TEXT"};
  for (int i = 0; i < t->field_count; i++) if (t->class->fields[i]->fallback) EMIT("static %s d%d(void);\n", c_type(t->class->fields[i]->type), t->class->fields[i]->fallback->id), describe_fallback(t, i);
  EMIT("static const an_db_table table%d = {.name = \"%s\", .count = %d, .fields = (const an_db_field[]){", t->id, t->name, t->field_count);
  for (int i = 0; i < t->field_count; i++) {
    const TableField *f = &t->fields[i];
    const Type *type = t->class->fields[i]->type;
    EMIT("\n  {.name = \"%s\", .type = %s", column_name(f->name), is_plain_column(type) ? types[plain(type)->kind] : "AN_DB_TEXT");
    if (f->is_auto) EMIT(", .automatic = true");
    if (f->is_unique) EMIT(", .unique = true");
    if (type->kind == TY_OPTIONAL) EMIT(", .nullable = true");
    if (f->max) EMIT(", .max = %d", f->max);
    if (f->is_now) EMIT(", .now = true");
    if (f->is_changed) EMIT(", .changed = true");
    if (f->is_index) EMIT(", .index = true");
    if (f->was) EMIT(", .was = \"%s\"", column_name(f->was));
    if (t->class->fields[i]->fallback) EMIT(", .fallback = fill%d_%d", t->id, i);
    if (is_db_page || uses_samples || t->history) EMIT(", .secret = %s, .value = %s", t->class->fields[i]->is_secret ? "true" : "false", type_ref(t->class->fields[i]->type));
    if (f->references) {
      const Table *other = NULL;
      for (int k = 0; k < program->table_count; k++)
        if (!strcmp(program->tables[k]->name, f->references)) other = program->tables[k];
      EMIT(", .references = \"%s\", .references_field = \"%s\"", f->references, column_name(other->fields[other->auto_field].name));
    }
    EMIT("},");
  }
  EMIT("\n}");
  if (t->index_count) {
    EMIT(", .index_count = %d, .indexes = (const an_db_index[]){", t->index_count);
    for (int i = 0; i < t->index_count; i++) {
      EMIT("{%s, %d, (const int[]){", t->indexes[i].is_unique ? "true" : "false", t->indexes[i].count);
      for (int k = 0; k < t->indexes[i].count; k++) EMIT("%s%d", k ? ", " : "", t->indexes[i].fields[k]);
      EMIT("}}, ");
    }
    EMIT("}");
  }
  int children = 0;
  for (int i = 0; i < program->table_count; i++) for (int k = 0; k < program->tables[i]->field_count; k++) {
    const TableField *f = &program->tables[i]->fields[k];
    if (!f->together || program->tables[i]->base != t->base || strcmp(f->references, t->name)) continue;
    EMIT(children++ ? "{&table%d, %d}, " : ", .children = (const an_db_child[]){{&table%d, %d}, ", program->tables[i]->id, k);
  }
  if (children) EMIT("}, .child_count = %d", children);
  if (t->removed_count) {
    EMIT(", .removed_count = %d, .removed = (const char *const[]){", t->removed_count);
    for (int i = 0; i < t->removed_count; i++) EMIT("%s\"%s\"", i ? ", " : "", t->removed[i]);
    EMIT("}");
  }
  for (int i = 0; i < t->field_count; i++) if (t->fields[i].limit) for (int k = 0; k < program->table_count; k++) {
    const Table *c = program->tables[k];
    if (c->class && !strcmp(c->class->name, "Company")) EMIT(", .limit = &(const an_db_limit){%d, \"%s\", \"%s\", \"%s\"}", i, c->name, column_name(c->class->fields[c->auto_field]->name), column_name(t->fields[i].limit));
  }
  if (t->history) EMIT(", .history = %lldLL", t->history < 0 ? -1LL : t->history * 1000LL);
  if (t->trash) EMIT(", .trash = %lldLL", t->trash * 1000LL);
  for (int i = 0; i < t->field_count; i++) if (t->fields[i].is_owner) EMIT(", .owner = %d", i + 1);
  EMIT("};\n");
}

// What a class with data of other tables needs. Those inside it come first.
static void describe_view(Class *c) {
  if (c->view_written || !c->related_count) return;
  c->view_written = true;
  const Table *own = table_for(c);
  for (int i = 0; i < c->related_count; i++) if (c->related[i].class) describe_view(c->related[i].class);
  EMIT("static const an_db_view view%d = {.table = &table%d, .id = %d, .count = %d, .related = (const an_db_related[]){", c->id, own->id, own->auto_field, c->related_count);
  for (int i = 0; i < c->related_count; i++) {
    static const char *const kinds[] = {"AN_DB_ONE", "AN_DB_MANY", "AN_DB_COUNT", "AN_DB_LATEST"};
    const Related *r = &c->related[i];
    EMIT("\n  {.kind = %s, .field = %d, .name = \"%s\", .table = &table%d, .key = %d", kinds[r->kind], r->field, c->fields[r->field]->name, r->table->id, r->key);
    for (int k = 0; k < r->table->field_count; k++) if (r->table->fields[k].is_owner) EMIT(", .owner = \"%s\"", column_name(r->table->fields[k].name));
    if (r->class) EMIT(", .type = %s", type_ref(r->class->type));
    if (r->class && r->class->related_count) EMIT(", .nested = &view%d", r->class->id);
    if (r->kind == RELATED_ONE && c->fields[r->field]->type->kind == TY_OPTIONAL) EMIT(", .maybe = true");
    EMIT("},");
  }
  EMIT("\n}};\n");
}

static void change_list(void) {
  const Program *p = program;
  for (int i = 0; i < p->change_count; i++) {
    start_code(p->changes[i], &type_nothing);
    EMIT("\nstatic void change%d(void) ", i);
    block(p->changes[i]->body);
  }
  if (!p->change_count) return;
  EMIT("static const an_data_change changes[] = {");
  for (int i = 0; i < p->change_count; i++) EMIT("{"), c_string(out, p->changes[i]->name), EMIT(", change%d}, ", i);
  EMIT("};\n");
}
