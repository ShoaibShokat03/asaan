// Writes the C code for `dataTable`. A part of generate.c, which includes it. table_check.h made the calls of the database.

// The information that never changes. The program and the address of the visitor only choose from it.
static void table_info(const DataTable *d) {
  EMIT("static const an_table_column columns%d[] = {", d->id);
  bool can_sort = false;
  for (int i = 0; i < d->column_count; i++) {
    const TableColumn *c = &d->columns[i];
    can_sort |= c->sortable;
    EMIT("{\"%s\", %s, %s, %s, %s}, ", c->name, c->is_plain || (c->cell && c->is_value && c->cell->type->kind != TY_HTML) ? "true" : "false", c->sortable ? "true" : "false", c->hideable ? "true" : "false", c->cell ? "true" : "false");
  }
  EMIT("};\n");
  if (d->filter_count) {
    EMIT("static const an_table_filter filters%d[] = {", d->id);
    for (int i = 0; i < d->filter_count; i++) EMIT("{\"%s\", %s, %d, %d}, ", d->filters[i].in_address, type_ref(d->filters[i].type), d->filters[i].place, d->filters[i].side);
    EMIT("};\n");
  }
  if (d->choose_count) {
    EMIT("static const char *const paths%d[] = {", d->id);
    for (int i = 0; i < d->choose_count; i++) c_string(out, d->choose[i].path), EMIT(", ");
    EMIT("};\n");
  }
  EMIT("static const an_table_info info%d = {.prefix = \"%s\", .sort = \"%s\", .file = \"%s.csv\", .id = \"%s\", .row = %s, .column_count = %d, .columns = columns%d, .size = %d", d->id, d->name, d->sort, d->table->name,
       d->table->fields[d->table->auto_field].name, type_ref(d->class->type), d->column_count, d->id, d->size);
  if (d->filter_count) EMIT(", .filter_count = %d, .filters = filters%d", d->filter_count, d->id);
  if (d->choose_count) EMIT(", .choose_count = %d, .paths = paths%d, .choose_name = \"%s\"", d->choose_count, d->id, d->choose_name);
  EMIT(", .csv = %s, .can_search = %s, .can_sort = %s, .can_hide = %s, .is_list = %s};\n", d->csv ? "true" : "false", d->can_search ? "true" : "false", can_sort ? "true" : "false", d->can_hide ? "true" : "false", d->show.cell ? "true" : "false");
}

// try await db.count<Product>(...): the call itself, for the values that a filter can have.
static const Node *table_db(const Node *n) {
  while (n->kind != N_DB) n = n->a;
  return n;
}

static void table_options(const DataTable *d) {
  Node *n = (Node *)table_db(d->options);
  DbValues query_values = {0}, own = {0}, more = {0};
  int line = place_of(n->loc.pos);
  const char *base = put_base(n), *query = "NULL";
  if (n->arg_count && n->args[0].value->kind == N_SQL) query = put_query(n->args[0].value, &query_values, line);
  const char *extras = put_extras(n, &more, line);
  const char *which = put_which(n, query, NULL, extras, &own);
  for (int i = 0; i < d->filter_count; i++) {
    if (d->filters[i].side) continue;
    EMIT("an_table_options(grid%d, %d, %s, &table%d, %s, %d);\n", d->id, i, base, d->table->id, which, line);
    check_failure();
  }
  end_values(&more);
  end_values(&own);
  end_values(&query_values);
}

static Value data_table(Node *n) {
  const DataTable *d = n->data;
  int start = held_count;
  EMIT("{\n");
  table_info(d);
  Buf titles = {0}, labels = {0};
  const char **shown = mem(sizeof *shown * (size_t)(d->column_count + 1));
  for (int i = 0; i < d->column_count; i++) buf_format(&titles, "%s, ", shown[i] = value(d->columns[i].title).c);
  for (int i = 0; i < d->filter_count; i++) {
    int k = d->column_count - 1;
    while (k >= 0 && strcmp(d->columns[k].name, d->filters[i].field)) k--;
    buf_format(&titles, "%s, ", k >= 0 ? shown[k] : constant_text(title_of_field(d->filters[i].field)).c);
  }
  for (int i = 0; i < d->choose_count; i++) buf_format(&labels, "%s, ", value(d->choose[i].label).c);
  const char *label = value(d->label).c, *empty = d->empty ? value(d->empty).c : "NULL";
  Value *all = mem(sizeof *all * (size_t)(n->arg_count + 1));
  for (int i = 0; i < n->arg_count; i++) if (n->args[i].input != LOOK_FIXED) all[i] = value(n->args[i].value);
  const char *look = later_look(n, all);
  EMIT("an_table *grid%d = an_table_new(an_ui, &info%d, %s, %s, %s, (const an_str *const[]){%s}, ", d->id, d->id, look, label, empty, titles.data);
  EMIT(labels.len ? "(const an_str *const[]){%s});\n" : "NULL%s);\n", labels.len ? labels.data : "");
  Value count = value(d->count);
  EMIT("an_table_total(grid%d, %s);\n", d->id, count.c);
  if (d->options) table_options(d);
  Value rows = value(d->rows);
  EMIT("an_table_start(grid%d);\n", d->id);
  int id = next_id++;
  EMIT("for (int64_t i%d = 0; i%d < %s->len; i%d++) {\nan_head *row%d = ((an_head **)%s->data)[i%d];\n", id, id, rows.c, id, id, rows.c, id);
  if (d->show.cell) {
    int here = held_count;
    EMIT("if (!grid%d->in_csv) {\n%s %s = row%d;\n(void)%s;\n", d->id, c_type(d->show.row->type), var_name(d->show.row), id, var_name(d->show.row));
    if (!d->show.is_value) block(d->show.cell);
    else {
      Value v = value(d->show.cell);
      EMIT("an_table_html(grid%d, %s);\n", d->id, v.c);
    }
    release_down_to(here);
    held_count = here;
    EMIT("continue;\n}\n");
  }
  EMIT("an_table_row(grid%d, row%d);\n", d->id, id);
  for (int i = 0; i < d->column_count; i++) {
    const TableColumn *c = &d->columns[i];
    if (!c->cell) {
      EMIT("an_table_cell(grid%d, %d);\n", d->id, i);
      continue;
    }
    int here = held_count;
    EMIT("if (an_table_cell(grid%d, %d)) {\n%s %s = row%d;\n(void)%s;\n", d->id, i, c_type(c->row->type), var_name(c->row), id, var_name(c->row));
    if (!c->is_value) block(c->cell);
    else {
      Value v = to_text(value(c->cell), c->cell->type);
      EMIT("an_table_%s(grid%d, %s);\n", c->cell->type->kind == TY_HTML ? "html" : "text", d->id, v.c);
    }
    release_down_to(here);
    held_count = here;
    EMIT("an_table_cell_end(grid%d);\n}\n", d->id);
  }
  EMIT("an_table_row_end(grid%d);\n}\nan_table_end(grid%d);\n", d->id, d->id);
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
  return (Value){"", PLAIN};
}
