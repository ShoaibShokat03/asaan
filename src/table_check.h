// Checks dataTable<Product>(columns: ["name", "price"], search: ["name"]). A part of check.c, which includes it.
// The table asks the database with the same calls that a program writes: db.count and db.all. They are made here and checked
// like all others, so owners, companies, secret fields and the names of fields follow the same rules everywhere.
// Then table_generate.h writes the C code, and runtime/table.h reads the address and makes the HTML.

#define TABLE_USAGE "Use it like: dataTable<Product>(columns: [\"name\", \"price\"], search: [\"name\"], size: 20)"

static Node *temp_node(Loc loc, const char *c, Type *type) {
  Node *n = new_node(N_TEMP, loc);
  n->name = c;
  n->type = type;
  return n;
}

static void give_arg(Node *call, const char *name, Node *value) {
  Arg *args = mem(sizeof *args * (size_t)(call->arg_count + 1));
  if (call->arg_count) memcpy(args, call->args, sizeof *args * (size_t)call->arg_count);
  args[call->arg_count++] = (Arg){.name = name, .loc = call->loc, .value = value};
  call->args = args;
}

static Node *word_node(Loc loc, const char *text) {
  Node *n = new_node(N_TEXT, loc);
  n->name = text;
  return n;
}

static Node *names_node(Loc loc, const char *const *fields, int count) {
  Node *list = new_node(N_LIST, loc);
  list->items = mem(sizeof *list->items * (size_t)(count + 1));
  for (int i = 0; i < count; i++) list->items[list->item_count++] = word_node(loc, fields[i]);
  return list;
}

// createdAt becomes "Created at".
const char *title_of_field(const char *field) {
  Buf b = {0};
  for (const char *p = field; *p; p++) {
    bool big = *p >= 'A' && *p <= 'Z';
    if (big && p > field) buf_text(&b, " ");
    char c = p == field && *p >= 'a' && *p <= 'z' ? (char)(*p - 32) : big && p > field ? (char)(*p + 32) : *p == '_' ? ' ' : *p;
    buf_add(&b, &c, 1);
  }
  return b.data;
}

// The names in: columns: ["name", "price"]. Gives false when it is something else.
static bool table_names(const Arg *arg, const Class *c, const char ***list_names, int *count, bool any_name) {
  const Node *list = arg->value;
  bool right = list->kind == N_LIST && list->item_count;
  *list_names = mem(sizeof **list_names * (size_t)(list->item_count + 1));
  for (int i = 0; right && i < list->item_count; i++) {
    const char *name = plain_text(list->items[i]);
    if (!name || !*name) { right = false; break; }
    for (int k = 0; k < *count; k++) if (!strcmp((*list_names)[k], name)) error_at(list->items[i]->loc, "Remove one of them.", "`%s` is written twice in `%s`", name, arg->name);
    if (!any_name && field_place(c, name) < 0) { error_at(list->items[i]->loc, did_you_mean_member(name, c->type), "`%s` has no field called `%s`", c->name, name); continue; }
    (*list_names)[(*count)++] = name;
  }
  if (!right) error_at(list->loc, text_format("Write it like: %s: [\"name\", \"price\"]. The compiler checks each name.", arg->name), "`%s` must be a list of field list_names in quotes", arg->name);
  return right;
}

// A field that never goes to a visitor.
static bool table_hides(const Class *c, int field, Loc loc, const char *what) {
  const Field *f = c->fields[field];
  if (!f->is_secret && !f->is_private) return false;
  error_at(loc, "Remove it.", "`%s` is %s, so %s", f->name, f->is_secret ? "secret" : "private", what);
  return true;
}

static int table_column(const DataTable *d, const char *name) {
  int i = d->column_count - 1;
  while (i >= 0 && strcmp(d->columns[i].name, name)) i--;
  return i;
}

// titles: { price: "Price in rupees" } and cells: { price: (p) => "{p.price} Rs" }
static bool table_map(const Arg *arg, const char *example) {
  if (arg->value->kind == N_MAP && arg->value->item_count) return true;
  if (arg->value->kind != N_MAP) check_value(arg->value, NULL);
  error_at(arg->value->loc, text_format("Write it like: %s: %s", arg->name, example), "`%s` is not used correctly", arg->name);
  return false;
}

// Does this line show something, or is it a value?
static bool shows_part(const Node *n) {
  if (n->kind == N_MATCH) return n->arm_count && n->arms[0].body && shows_part(n->arms[0].body);
  if (n->kind == N_IF) return n->b && shows_part(n->b);
  if (n->kind == N_BLOCK) return !n->item_count || shows_part(n->items[n->item_count - 1]);
  if (n->kind == N_EXPR) return shows_part(n->a);
  if (n->kind == N_FOR || n->kind == N_HTML || is_tag(n)) return true;
  if (n->kind != N_CALL) return false;
  const Fn *fn = find_fn(n->name);
  return fn ? fn->is_view : !strcmp(n->name, "raw") || find_screen_part(n->name) >= 0;
}

// cells: { state: (p) => badge(p.state) }. The code is written into the loop over the rows, so nothing is called for each cell.
static void check_cell(Node *n, DataTable *d, TableColumn *column, Node *lambda) {
  const char *help = text_format("Write it like: cells: { %s: (row) => \"{row.%s}\" }, or with a part: (row) => badge(row.%s)", column->name, d->class->fields[0]->name, d->class->fields[0]->name);
  if (lambda->kind != N_LAMBDA || lambda->fn->input_count != 1 || lambda->fn->is_async || lambda->fn->inner_name) {
    if (lambda->kind != N_LAMBDA) check_value(lambda, NULL);
    error_at(lambda->loc, help, "The cell of `%s` must be a short function that gets the row", column->name);
    return;
  }
  Fn *fn = lambda->fn;
  Input *in = &fn->inputs[0];
  if (in->type && in->type != d->class->type && !has_error(in->type)) error_at(in->loc, text_format("Write only: (%s) => ...", in->name), "The row is a `%s`, not a `%s`", d->class->name, in->type->name);
  Node *outer_loop = current_loop;
  bool outer_cell = in_cell;
  int start = name_count;
  Safe *before = safe_names;
  current_loop = NULL;
  in_cell = true;
  screen_enter(n);
  column->row = declare(in->name, in->loc, d->class->type, VAR_LOOP);
  column->row->used = true;
  Node *line = fn->is_line ? fn->body->items[0] : NULL;
  if (!line || line->kind != N_EXPR || shows_part(line->a)) check_block(fn->body), column->cell = fn->body;
  else {
    Type *t = check_needed(line->a, NULL);
    if (t->kind == TY_NOTHING) error_at(line->a->loc, help, "This cell shows nothing");
    else if (t->kind != TY_HTML) require_text(line->a);
    column->cell = line->a;
    column->is_value = true;
  }
  screen_leave();
  end_names(start);
  safe_names = before;
  in_cell = outer_cell;
  current_loop = outer_loop;
}

// choose: { "Delete": "/products/delete" }. The chosen ids go to this `api POST`.
static void check_choose(DataTable *d, const Arg *arg) {
  if (!table_map(arg, "{ \"Delete\": \"/products/delete\" }, with the text of the button and the address of an `api POST`")) return;
  const Node *map = arg->value;
  d->choose = mem(sizeof *d->choose * (size_t)(map->item_count + 1));
  for (int i = 0; i + 1 < map->item_count; i += 2) {
    Node *label = map->items[i];
    const char *path = plain_text(map->items[i + 1]);
    check_needed(label, &type_string);
    require(label, &type_string);
    if (!path) {
      check_value(map->items[i + 1], NULL);
      error_at(map->items[i + 1]->loc, "Write it like: choose: { \"Delete\": \"/products/delete\" }", "The address of `choose` must be written in quotes, without values in it");
      continue;
    }
    const Route *r = NULL;
    for (int k = 0; k < program->route_count && !r; k++) if (!strcmp(program->routes[k]->method, "POST") && !program->routes[k]->is_call && !strcmp(program->routes[k]->path, path)) r = program->routes[k];
    const char *help = text_format("Write: api POST \"%s\" (ids: [int]) fails allow user { ... }", *path == '/' ? path : "/products/delete");
    if (!r) { error_at(map->items[i + 1]->loc, help, "There is no `api POST` with the address \"%s\"", path); continue; }
    const Input *ids = NULL;
    for (int k = 0; k < r->fn->input_count; k++) {
      const Input *in = &r->fn->inputs[k];
      if (in->type->kind == TY_LIST && in->type->item->kind == TY_INT && !in->type->small && !ids) ids = in;
      else if (!in->is_flash && !may_be_left_out(in)) error_at(map->items[i + 1]->loc, "Give it a default value there, or take it out.", "\"%s\" also needs `%s`, and the table sends only the chosen ids", path, in->name);
    }
    if (!ids) { error_at(map->items[i + 1]->loc, help, "\"%s\" has no input of type `[int]` for the chosen ids", path); continue; }
    if (d->choose_name && strcmp(d->choose_name, ids->name)) error_at(map->items[i + 1]->loc, text_format("Call it `%s` there too.", d->choose_name), "The ids are called `%s` in one address, and `%s` in \"%s\"", d->choose_name, ids->name, path);
    d->choose_name = ids->name;
    d->choose[d->choose_count++] = (TableChoice){label, path};
  }
}

// filter: ["brand", "done"]. The visitor chooses one value. between: ["price"]: a lowest and a highest one.
static void check_table_filters(DataTable *d, const Arg *arg, bool between, int room) {
  const char **fields;
  int count = 0;
  if (!table_names(arg, d->class, &fields, &count, false)) return;
  if (!d->filters) d->filters = mem(sizeof *d->filters * (size_t)(room + 1));
  for (int i = 0; i < count; i++) {
    int k = field_place(d->class, fields[i]);
    Loc loc = arg->value->items[i]->loc;
    if (table_hides(d->class, k, loc, "visitors cannot filter by it")) continue;
    Type *t = plain(d->class->fields[k]->type);
    if (k >= d->table->field_count) { error_at(loc, "Use a field of the table itself.", "`%s` is not a field of the table `%s`, so it cannot be a filter", fields[i], d->table->name); continue; }
    if (d->table->fields[k].is_owner) { error_at(loc, "Remove it. The table shows only the rows of the visitor.", "`%s` says who owns a row, so it cannot be a filter", fields[i]); continue; }
    if (between) {
      if (t->kind != TY_INT && t->kind != TY_FLOAT && t->kind != TY_DECIMAL && t->kind != TY_TIME) { error_at(loc, text_format("Use it for numbers and days. For this one, write: filter: [\"%s\"]", fields[i]), "`%s` is `%s`, so it has no lowest and highest value", fields[i], t->name); continue; }
      for (int side = 0; side < 2; side++) d->filters[d->filter_count++] = (TableFilter){fields[i], text_format("%s%s%s", d->name, fields[i], side ? "To" : "From"), k, t, side ? '<' : '>'};
      continue;
    }
    if (t->kind != TY_STRING && t->kind != TY_INT && t->kind != TY_BOOL && !is_simple_enum(t)) {
      error_at(loc, "Use a field of type string, int, bool or an enum. For numbers and days, write: between: [\"price\"]", "A visitor cannot choose a value of `%s` from a list, because it is `%s`", fields[i], d->class->fields[k]->type->name);
      continue;
    }
    const char *in_address = fields[i];
    static const char *const ours[] = {"search", "sort", "page", "hide", "save"};
    for (size_t j = 0; j < sizeof ours / sizeof *ours; j++) if (!strcmp(ours[j], in_address)) in_address = text_format("%s_", in_address);
    d->filters[d->filter_count++] = (TableFilter){fields[i], text_format("%s%s", d->name, in_address), k, t, 0};
    d->needs_options = true;
  }
}

// db.all<Product>(condition, ...) or db.count: the call that the program itself would write.
static Node *table_call(Node *n, const DataTable *d, const char *name, const Node *condition) {
  Node *call = new_node(N_METHOD, n->loc);
  call->name = name;
  call->loc2 = n->loc;
  call->declared = d->class->type;
  call->a = new_node(N_NAME, n->loc);
  call->a->name = d->table->base == COMPANY_BASE ? "db" : database_name(d->table->base); // see find_company_database
  if (condition) give_arg(call, NULL, copy_node(condition, NULL));
  return call;
}

static Node *check_table_call(Node *n, DataTable *d, Node *call, const Arg *any) {
  if (any->name) give_arg(call, any->name, copy_node(any->value, NULL));
  Node *wait = new_node(N_AWAIT, n->loc), *try = new_node(N_TRY, n->loc);
  wait->a = call, try->a = wait;
  check_value(try, NULL);
  if (wait->kind == N_DB) wait->data = d;
  return try;
}

static void table_extras(Node *call, const DataTable *d, const char *const *search, int search_count) {
  Loc loc = call->loc;
  if (search_count) {
    give_arg(call, "search", temp_node(loc, text_format("grid%d->search", d->id), optional_of(&type_string)));
    give_arg(call, "in", names_node(loc, search, search_count));
  }
  if (!d->filter_count) return;
  Node *map = new_node(N_MAP, loc);
  map->items = mem(sizeof *map->items * (size_t)(2 * d->filter_count + 1));
  for (int i = 0; i < d->filter_count; i++) {
    const TableFilter *f = &d->filters[i];
    const char *part = f->type->kind == TY_STRING ? "text" : f->type->kind == TY_INT ? "number" : f->type->kind == TY_BOOL ? "yes" : f->type->kind == TY_FLOAT ? "part" : f->type->kind == TY_DECIMAL ? "exact" : f->type->kind == TY_TIME ? "when" : "choice";
    map->items[map->item_count] = word_node(loc, f->field);
    map->items[map->item_count++]->op = f->side;
    map->items[map->item_count++] = temp_node(loc, text_format("grid%d->filters[%d].%s", d->id, i, part), optional_of(f->type));
  }
  give_arg(call, "filter", map);
}

static bool table_can_be_here(const Node *n) {
  const char *help = NULL;
  bool is_layout = false;
  for (int i = 0; i < program->route_count; i++) is_layout |= program->routes[i]->fn == current && program->routes[i]->special == ROUTE_LAYOUT;
  if (!current->is_page) help = current->is_view || current->is_place ? "Put it directly in the `page`, not in your own part or its { }." : "Put it directly in a `page`.";
  else if (is_layout) help = "Put it in a `page`.";
  else if (current_loop) help = "Put it outside of the loop. One table can show the rows of all, with a filter.";
  else if (screen_part_inside("form")) help = "Close the form before it. The table has its own forms.";
  else if (in_cell) help = "Link to another page with the second table.";
  if (help) error_at(n->loc, help, "`dataTable` cannot be used here");
  return !help;
}

static void table_leaves(Node *n) { // after an error, so that names are not called unused
  for (int i = 0; i < n->arg_count; i++) {
    const Node *v = n->args[i].value;
    if (v->kind != N_LAMBDA && v->kind != N_MAP && v->kind != N_LIST) check_value(n->args[i].value, NULL);
  }
  n->type = &type_nothing;
}

static Type *check_data_table(Node *n) {
  static const char *const own[] = {"", "columns", "titles", "cells", "search", "filter", "sortable", "hideable", "sort", "size", "choose", "csv", "label", "empty", "name", "anyUser", "anyCompany", "between", "show"};
  enum { CONDITION, COLUMNS, TITLES, CELLS, SEARCH, FILTER, SORTABLE, HIDEABLE, SORT, SIZE, CHOOSE, CSV, LABEL, EMPTY, NAME, ANY_USER, ANY_COMPANY, BETWEEN, SHOW, OWN_COUNT };
  Type *t = n->type_count == 1 ? n->types[0] : NULL;
  int errors = mistakes();
  if (!t || (t->kind != TY_CLASS && !has_error(t))) return error_at(n->loc, TABLE_USAGE, "`dataTable` needs the name of a class between `<` and `>`"), table_leaves(n), &type_nothing;
  if (has_error(t) || !table_can_be_here(n) || !fits_database(t->class, n->loc)) return table_leaves(n), &type_nothing;
  Class *c = t->class;
  DataTable *d = mem(sizeof *d);
  *d = (DataTable){.id = next_id++, .class = c, .table = table_for(c), .name = "", .size = 20};
  if (!d->table) return error_at(n->loc, text_format("Add a table: table notes of %s { id: auto }", c->name), "`%s` has no table", c->name), table_leaves(n), &type_nothing;

  Arg given[OWN_COUNT] = {{0}};
  int left = 0;
  for (int i = 0; i < n->arg_count; i++) { // what stays is the look: padding, style, class ...
    Arg a = n->args[i];
    int k = 0;
    if (a.name) for (k = OWN_COUNT - 1; k && strcmp(own[k], a.name); k--) {}
    if (a.name && !k) { n->args[left++] = a; continue; }
    if (given[k].value) error_at(a.loc, "Remove one of them.", k ? "`%s` is given twice" : "`dataTable` takes only one condition%s", k ? a.name : "");
    given[k] = a;
  }
  n->arg_count = left;
  check_screen_part(n);
  uses_table = true;

  if (given[NAME].value) {
    const char *name = plain_text(given[NAME].value);
    if (!name || !*name || strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != strlen(name)) error_at(given[NAME].value->loc, "Write it like: name: \"orders\"", "The `name` of a table must be letters and digits in quotes. It stands in the address");
    else d->name = text_format("%s_", name);
  }
  if (program->page_tables.page != current) program->page_tables.page = current, program->page_tables.count = 0;
  for (int i = 0; i < program->page_tables.count; i++) if (!strcmp(program->page_tables.names[i], d->name)) { error_at(n->loc, "Give this one a name, like: name: \"orders\". Then each has its own search and pages in the address.", "This page has two tables with the same name"); break; }
  if (program->page_tables.count < 8) program->page_tables.names[program->page_tables.count++] = d->name;

  const Arg any = given[ANY_COMPANY].value ? given[ANY_COMPANY] : given[ANY_USER];
  const Table *owned = NULL;
  for (int k = 0; k < d->table->field_count; k++) if (d->table->fields[k].is_owner) owned = d->table;
  const Fn *page = outer_fn();
  if (owned && !any.value && page && !page->user_var) {
    bool company = in_company(owned);
    error_at(n->loc, company ? "Use `allow user`: then it shows only the rows of the visitor's company. Only for your own staff, add: anyCompany: true" : "Use `allow user`: then it shows only the rows of the visitor. If everyone may see all of them, add: anyUser: true",
             "Every row of `%s` belongs to one %s, but this page is for everybody", owned->name, company ? "company" : "user");
    return table_leaves(n), &type_nothing;
  }

  const char **fields = NULL, **search = NULL, **sortable = NULL, **hideable = NULL;
  int name_total = 0, search_count = 0, sortable_count = 0, hideable_count = 0;
  if (given[SHOW].value) {
    d->show.name = "show";
    check_cell(n, d, &d->show, given[SHOW].value);
    if (!d->show.cell) d->show.cell = new_node(N_BLOCK, n->loc); // it has an error already
    if (d->show.is_value && d->show.cell->type->kind != TY_HTML) error_at(d->show.cell->loc, "Write it like: show: (p) => card { heading(p.name) }", "`show` needs a part, such as a card"), d->show.is_value = false;
    static const int only[] = {TITLES, CELLS, HIDEABLE, CHOOSE};
    for (int i = 0; i < 4; i++) if (given[only[i]].value) error_at(given[only[i]].loc, "Remove `show`, or remove this.", "`%s` is for the columns of a table, and `show` makes something else of each row", own[only[i]]);
    if (given[CSV].value && !given[COLUMNS].value) error_at(given[CSV].loc, "Add: columns: [\"name\", \"price\"]", "`csv` needs `columns`: what the file has");
  }
  if (!given[COLUMNS].value && given[SHOW].value && given[SORTABLE].value) given[COLUMNS] = given[SORTABLE]; // to choose the order
  if (!given[COLUMNS].value) { if (!given[SHOW].value) error_at(n->loc, TABLE_USAGE, "`dataTable` needs `columns`"); }
  else table_names(&given[COLUMNS], c, &fields, &name_total, true);
  d->columns = mem(sizeof *d->columns * (size_t)(name_total + 1));
  for (int i = 0; i < name_total; i++) d->columns[d->column_count++] = (TableColumn){.name = fields[i], .field = field_place(c, fields[i]), .title = word_node(n->loc, title_of_field(fields[i]))};

  if (given[CELLS].value && table_map(&given[CELLS], "{ price: (p) => \"{p.price} Rs\" }")) for (int i = 0; i + 1 < given[CELLS].value->item_count; i += 2) {
    const Node *key = given[CELLS].value->items[i];
    const char *name = plain_text(key);
    int k = name ? table_column(d, name) : -1;
    if (k < 0) error_at(key->loc, "Write the same name in `columns`.", "There is no column `%s`", name ? name : "?");
    else if (d->columns[k].cell) error_at(key->loc, "Remove one of them.", "The cell of `%s` is given twice", name);
    else check_cell(n, d, &d->columns[k], given[CELLS].value->items[i + 1]);
    if (k >= 0 && !d->columns[k].cell) d->columns[k].cell = new_node(N_BLOCK, n->loc); // it has an error already
  }
  for (int i = 0; i < d->column_count; i++) {
    TableColumn *column = &d->columns[i];
    Loc loc = given[COLUMNS].value->items[i]->loc;
    if (column->field < 0) {
      const char *near = did_you_mean_member(column->name, c->type);
      if (!column->cell) error_at(loc, text_format("%s%sFor something else, say what it shows: cells: { %s: (row) => link(\"Change\", to: \"/edit/{row.%s}\") }", near ? near : "", near ? " " : "", column->name, d->table->fields[d->table->auto_field].name), "`%s` has no field called `%s`", c->name, column->name);
      continue;
    }
    if (table_hides(c, column->field, loc, "it can never be a column")) { column->is_bad = true; continue; }
    const Related *r = related_field(c, column->field);
    column->is_plain = (!r && is_sql_value(plain(c->fields[column->field]->type))) || (r && r->kind == RELATED_COUNT);
    if (!column->is_plain && !column->cell) error_at(loc, text_format("Say what it shows, like: cells: { %s: (row) => ... }", column->name), "`%s` is `%s`, so a cell cannot show it by itself", column->name, c->fields[column->field]->type->name);
    column->sortable = column->is_plain && !given[SORTABLE].value;
  }
  if (given[TITLES].value && table_map(&given[TITLES], "{ price: \"Price in rupees\" }")) for (int i = 0; i + 1 < given[TITLES].value->item_count; i += 2) {
    Node *key = given[TITLES].value->items[i], *title = given[TITLES].value->items[i + 1];
    const char *name = plain_text(key);
    int k = name ? table_column(d, name) : -1;
    check_needed(title, &type_string);
    require(title, &type_string);
    if (k >= 0) d->columns[k].title = title;
    else error_at(key->loc, "Write the same name in `columns`.", "There is no column `%s`", name ? name : "?");
  }
  if (given[SORTABLE].value && table_names(&given[SORTABLE], c, &sortable, &sortable_count, true)) for (int i = 0; i < sortable_count; i++) {
    int k = table_column(d, sortable[i]);
    Loc loc = given[SORTABLE].value->items[i]->loc;
    if (k < 0) error_at(loc, "Write the same name in `columns`.", "There is no column `%s`, so nobody can sort by it", sortable[i]);
    else if (!d->columns[k].is_plain && !d->columns[k].is_bad) error_at(loc, "Remove it.", "The database cannot sort by `%s`", sortable[i]);
    else d->columns[k].sortable = true;
  }
  if (given[HIDEABLE].value && table_names(&given[HIDEABLE], c, &hideable, &hideable_count, true)) for (int i = 0; i < hideable_count; i++) {
    int k = table_column(d, hideable[i]);
    if (k < 0) error_at(given[HIDEABLE].value->items[i]->loc, "Write the same name in `columns`.", "There is no column `%s`, so nobody can hide it", hideable[i]);
    else d->columns[k].hideable = d->can_hide = true;
  }
  if (hideable_count && hideable_count >= d->column_count) error_at(given[HIDEABLE].value->loc, "Leave one out.", "One column must always stay");
  if (given[SEARCH].value && table_names(&given[SEARCH], c, &search, &search_count, false)) d->can_search = search_count > 0;
  int room = (given[FILTER].value ? given[FILTER].value->item_count : 0) + (given[BETWEEN].value ? 2 * given[BETWEEN].value->item_count : 0);
  if (given[FILTER].value) check_table_filters(d, &given[FILTER], false, room);
  if (given[BETWEEN].value) check_table_filters(d, &given[BETWEEN], true, room);
  if (given[SIZE].value) {
    const Node *size = given[SIZE].value;
    d->size = size->kind == N_INT && strlen(size->name) < 5 ? atoi(size->name) : 0;
    if (size->kind != N_INT) check_value(given[SIZE].value, NULL);
    if (d->size < 1 || d->size > 200) error_at(size->loc, "Write it like: size: 20", "`size` must be a number from 1 to 200: how many rows a page has"), d->size = 20;
  }
  if (given[SORT].value) {
    const char *order = plain_text(given[SORT].value);
    int k = order ? field_place(c, order + (*order == '-')) : -1;
    if (!order) check_value(given[SORT].value, NULL), error_at(given[SORT].value->loc, "Write it like: sort: \"-price\". The `-` puts the biggest first. The visitor can choose another order.", "`sort` must be the name of a field in quotes");
    else if (k < 0) error_at(given[SORT].value->loc, did_you_mean_member(order + (*order == '-'), c->type), "`%s` has no field called `%s`", c->name, order + (*order == '-'));
    else if (!table_hides(c, k, given[SORT].value->loc, "the order of the rows would tell about it")) d->sort = order;
  }
  if (given[CSV].value) {
    d->csv = given[CSV].value->flag;
    if (given[CSV].value->kind != N_BOOL) check_value(given[CSV].value, NULL), error_at(given[CSV].value->loc, "Write: csv: true", "`csv` must be `true` or `false`");
  }
  if (given[CHOOSE].value) check_choose(d, &given[CHOOSE]);
  d->label = given[LABEL].value ? given[LABEL].value : word_node(n->loc, title_of_field(d->table->name));
  check_needed(d->label, &type_string), require(d->label, &type_string);
  if (given[EMPTY].value) d->empty = given[EMPTY].value, check_needed(d->empty, &type_string), require(d->empty, &type_string);

  const Arg *condition = given[CONDITION].value ? &given[CONDITION] : NULL;
  if (condition && condition->value->kind != N_LAMBDA) {
    if (condition->value->kind != N_SQL) check_value(condition->value, NULL);
    error_at(condition->value->loc, "Write a condition in normal code, like: dataTable<Product>((p) => p.stock > 0, columns: ...)", "`dataTable` takes a condition for the rows, and nothing else without a name");
  }
  if (mistakes() > errors) return n->type = &type_nothing;

  // What the visitor may sort by, and the order that the table has by itself.
  const char **orders = mem(sizeof *orders * (size_t)(d->column_count + 2)), *id = d->table->fields[d->table->auto_field].name;
  int order_count = 0;
  orders[order_count++] = d->sort ? d->sort + (*d->sort == '-') : id;
  for (int i = 0; i < d->column_count; i++) if (d->columns[i].sortable && strcmp(orders[0], d->columns[i].name)) orders[order_count++] = d->columns[i].name;
  if (!d->sort) d->sort = id;
  const char *state = text_format("grid%d", d->id);
  Node *rows = table_call(n, d, "all", condition ? condition->value : NULL);
  table_extras(rows, d, search, search_count);
  give_arg(rows, "sort", temp_node(n->loc, text_format("%s->sort", state), optional_of(&type_string)));
  give_arg(rows, "sortable", names_node(n->loc, orders, order_count));
  give_arg(rows, "page", temp_node(n->loc, text_format("%s->page", state), &type_int));
  give_arg(rows, "size", temp_node(n->loc, text_format("%s->size", state), &type_int));
  d->rows = check_table_call(n, d, rows, &any);
  if (mistakes() > errors) return n->type = &type_nothing;
  Node *count = table_call(n, d, "count", condition ? condition->value : NULL);
  table_extras(count, d, search, search_count);
  d->count = check_table_call(n, d, count, &any);
  if (d->needs_options) { // how many rows each choice would find, together with the other filters
    Node *options = table_call(n, d, "count", condition ? condition->value : NULL);
    table_extras(options, d, search, search_count);
    d->options = check_table_call(n, d, options, &any);
  }

  // For all code that goes over the program.
  n->data = d;
  n->items = mem(sizeof *n->items * (size_t)(2 * d->column_count + d->choose_count + 7));
  n->items[n->item_count++] = d->count;
  n->items[n->item_count++] = d->rows;
  if (d->options) n->items[n->item_count++] = d->options;
  n->items[n->item_count++] = d->label;
  if (d->empty) n->items[n->item_count++] = d->empty;
  if (d->show.cell) n->items[n->item_count++] = d->show.cell;
  for (int i = 0; i < d->column_count; i++) {
    n->items[n->item_count++] = d->columns[i].title;
    if (d->columns[i].cell) n->items[n->item_count++] = d->columns[i].cell;
  }
  for (int i = 0; i < d->choose_count; i++) n->items[n->item_count++] = d->choose[i].label;
  return n->type = &type_nothing;
}
