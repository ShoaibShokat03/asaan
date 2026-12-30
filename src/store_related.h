// Data of other tables in one call. A part of store-check.h, which includes it.
//   class OrderView extends Order { customer: User  items: [OrderItem]  itemsCount: int  latestPayment: Payment? }
// Order has a table. The other fields are found through `references`, and read with a few commands, never one for each row.

// The table of this class, or of its nearest parent with a table.
Table *table_for(const Class *c) {
  Table *t = NULL;
  for (; c && !t; c = c->parent) t = find_table_of(c);
  return t;
}

// Which field of `from` points to `to`? With more than one, `name` decides: customer means customerId. -1: none, -2: not clear.
static int link_between(const Table *from, const Table *to, const char *name) {
  int found = -1;
  for (int i = 0; i < from->field_count; i++) {
    const TableField *f = &from->fields[i];
    if (!f->references || strcmp(f->references, to->name) || from->base != to->base) continue;
    if (name && !strcmp(f->name, text_format("%sId", name))) return i;
    found = found == -1 ? i : -2;
  }
  return found;
}

static Class *class_inside(const Type *t) {
  const Type *p = plain((Type *)t);
  return p->kind == TY_CLASS ? p->class : p->kind == TY_LIST && p->item->kind == TY_CLASS ? p->item->class : NULL;
}

// ordersCount: the table `orders`, or the list `orders` of this class.
static Table *counted_table(const Class *c, const Table *own, const char *name) {
  size_t len = strlen(name);
  if (len < 6 || strcmp(name + len - 5, "Count")) return NULL;
  const char *word = text_format("%.*s", (int)len - 5, name), *column = column_name(word);
  for (int i = 0; i < program->table_count; i++)
    if (program->tables[i]->base == own->base && (!strcmp(program->tables[i]->name, column) || !strcmp(program->tables[i]->name, word))) return program->tables[i];
  int k = field_place(c, word);
  const Class *item = k >= 0 && plain(c->fields[k]->type)->kind == TY_LIST ? class_inside(c->fields[k]->type) : NULL;
  return item ? table_for(item) : NULL;
}

static bool is_free_code(void);

#define RELATED_HELP "It can have: customer: User (this table points to it), items: [OrderItem] (they point to this table), itemsCount: int, and latestOrder: Order?"

// Finds what field `i` means. NULL: it is not data of another table. `report`: say what is wrong.
static Related *find_related(Class *c, Table *own, int i, bool report) {
  const Field *f = c->fields[i];
  Type *t = f->type;
  Class *class = class_inside(t);
  Related r = {.field = i, .class = class};
  bool many = plain(t)->kind == TY_LIST;
  const char *base = own->class->name;
  if (f->type == &type_int && (r.table = counted_table(c, own, f->name))) {
    r.kind = RELATED_COUNT;
    r.class = NULL;
  } else if (!class || !(r.table = table_for(class))) {
    if (report) error_at(f->loc, class ? text_format("Add a table: table notes of %s { }", class->name) : RELATED_HELP, class ? "`%s` has no table, so `%s` cannot be read" : "The table of `%s` has no field `%s`", class ? class->name : base, f->name);
    return NULL;
  }
  const Table *other = r.table;
  const char *how = NULL;
  if (r.kind == RELATED_COUNT) r.key = link_between(other, own, NULL);
  else if (many) {
    r.kind = RELATED_MANY;
    r.key = link_between(other, own, NULL);
    if (t->kind == TY_OPTIONAL) how = "A list is never `null`: without rows it is empty. Remove the `?`";
  } else if (!strncmp(f->name, "latest", 6) && link_between(own, other, f->name) < 0) {
    r.kind = RELATED_LATEST;
    r.key = link_between(other, own, NULL);
    if (t->kind != TY_OPTIONAL) how = text_format("There may be none yet, so write: %s: %s?", f->name, class->name);
  } else {
    r.key = link_between(own, other, f->name);
    if (r.key >= 0) {
      bool may_be_null = own->class->fields[r.key]->type->kind == TY_OPTIONAL;
      if (may_be_null && t->kind != TY_OPTIONAL) how = text_format("`%s` can be `null`, so write: %s: %s?", own->fields[r.key].name, f->name, class->name);
    } else if (r.key == -1 && link_between(other, own, NULL) >= 0) how = text_format("Many rows of `%s` can belong to one `%s`. Write a list: %s: [%s], or only the newest one: latest%s: %s?", other->name, base, f->name, class->name, class->name, class->name);
  }
  if (r.key < 0 && !how) {
    bool here_first = r.kind == RELATED_ONE;
    const Table *from = here_first ? own : other, *to = here_first ? other : own;
    how = r.key == -2 ? here_first ? text_format("Name it like the field that points there: customer for customerId") : "Read these rows with their own call, like: db.all<OrderItem>((item) => item.orderId == order.id)"
      : text_format("Add to the table `%s` a field like: %sId: references %s", from->name, here_first ? f->name : "other", to->name);
    if (report) error_at(f->loc, how, r.key == -2 ? "More than one field of `%s` points to `%s`, so `%s` is not clear" : "No field of `%s` points to `%s`, so `%s` cannot be read", from->name, to->name, f->name);
    return NULL;
  }
  if (how) {
    if (report) error_at(f->loc, how, "`%s` cannot be read like this", f->name);
    return NULL;
  }
  Related *made = mem(sizeof *made);
  *made = r;
  return made;
}

// Finds the data of other tables that this class wants. Also for the classes inside it.
static void look_at_view(Class *c) {
  if (c->view) return;
  c->view = 2;
  Table *own = table_for(c);
  if (!own || !own->class || own->class == c) return;
  c->view = 1;
  c->related = mem(sizeof *c->related * (size_t)(c->field_count + 1));
  for (int i = own->class->field_count; i < c->field_count; i++) {
    const Related *r = find_related(c, own, i, false);
    if (!r) continue;
    c->related[c->related_count++] = *r;
    if (!r->class) continue;
    if (r->class->view == 1) error_at(c->fields[i]->loc, text_format("Use the class of the table here, without the other data: %s", r->table->class->name), "`%s` would be inside itself without end", r->class->name);
    else look_at_view(r->class);
  }
  c->view = 2;
}

static const Related *related_field(Class *c, int field) {
  look_at_view(c);
  for (int i = 0; i < c->related_count; i++) if (c->related[i].field == field) return &c->related[i];
  return NULL;
}

// A table whose rows belong to one user, somewhere inside this class.
static const Table *owned_inside(Class *c) {
  look_at_view(c);
  for (int i = 0; i < c->related_count; i++) {
    const Table *t = c->related[i].table;
    for (int k = 0; k < t->field_count; k++) if (t->fields[k].is_owner) return t;
    const Table *deeper = c->related[i].class ? owned_inside(c->related[i].class) : NULL;
    if (deeper) return deeper;
  }
  return NULL;
}

// Without SQL, every field must be known.
static bool check_view_fields(Node *n, Class *c) {
  Table *own = table_for(c);
  int errors = error_count, file = here;
  look_at_view(c);
  for (int i = own->class->field_count; i < c->field_count; i++) {
    if (related_field(c, i)) continue;
    here = file_of(c->loc.pos);
    find_related(c, own, i, true);
    here = file;
  }
  (void)n;
  return error_count == errors;
}

// ---------- search, filter and after ----------

// The names of fields in quotes, like: in: ["name", "email"]
static void check_search_fields(const Node *list, const Class *c, const Table *t) {
  bool right = list->kind == N_LIST && list->item_count;
  for (int i = 0; right && i < list->item_count; i++) {
    const char *name = plain_text(list->items[i]);
    int k = name ? field_place(c, name) : -1;
    if (!name) right = false;
    else if (k < 0) error_at(list->items[i]->loc, did_you_mean_member(name, c->type), "`%s` has no field called `%s`", c->name, name);
    else if (k >= t->field_count || plain(c->fields[k]->type)->kind != TY_STRING) error_at(list->items[i]->loc, "Use `filter` or a condition for other fields.", "`search` looks only in fields of type string, but `%s` is `%s`", name, c->fields[k]->type->name);
    else if (c->fields[k]->is_secret) error_at(list->items[i]->loc, NULL, "`%s` is secret, so nobody can search in it", name);
  }
  if (!right) error_at(list->loc, "Write it like: in: [\"name\", \"email\"]", "`in` must be a list of field names in quotes");
}

// filter: { city: city, categoryId: ids }
static void check_filter(Node *map, const Class *c, const Table *t) {
  if (map->kind != N_MAP || !map->item_count) {
    if (map->kind != N_MAP) check_value(map, NULL);
    error_at(map->loc, "Write it like: filter: { city: city, categoryId: ids }", "`filter` needs the names of fields with their values");
    return;
  }
  for (int i = 0; i + 1 < map->item_count; i += 2) {
    const Node *key = map->items[i];
    Node *v = map->items[i + 1];
    const char *name = plain_text(key);
    int k = name ? field_place(c, name) : -1;
    const char *wrong = NULL;
    for (int j = 0; name && j < i; j += 2) if (plain_text(map->items[j]) && !strcmp(plain_text(map->items[j]), name) && map->items[j]->op == key->op) wrong = "The field `%s` is written twice";
    if (wrong) error_at(key->loc, NULL, wrong, name);
    else if (k < 0) error_at(key->loc, did_you_mean_member(name ? name : "", c->type), "`%s` has no field called `%s`", c->name, name ? name : "");
    else if (k >= t->field_count) error_at(key->loc, "Use a condition, like: (o) => o.customer.city == city", "`%s` is not a field of the table `%s`", name, t->name);
    else if (t->fields[k].is_owner) error_at(key->loc, "Remove it. Inside `allow user`, only the rows of the visitor are used. A filter with `null` is left out, so it can never protect rows.", "`%s` says who owns a row, so it cannot be in `filter`", name), k = -1;
    else if (c->fields[k]->is_secret) error_at(key->loc, NULL, "`%s` is secret, so it cannot be in `filter`", name), k = -1;
    else if (!is_sql_value(plain(c->fields[k]->type))) error_at(key->loc, NULL, "`%s` is saved as JSON, so the database cannot compare it", name), k = -1;
    if (k < 0 || k >= t->field_count) {
      check_value(v, NULL);
      continue;
    }
    Type *want = plain(c->fields[k]->type);
    Type *is = check_needed(v, v->kind == N_LIST ? list_of(want) : optional_of(want));
    if (has_error(is) || (is->kind == TY_LIST && is->item == want)) continue;
    if (is->kind == TY_LIST) error_at(v->loc, NULL, "This must be a list of `%s`, but it is `%s`", want->name, is->name);
    else require(v, optional_of(want));
  }
}

// `found`: the arguments by their number.
static void check_extras(Node *n, const Class *c, Arg *const *found, const char *order) {
  const Table *t = n->table;
  if (found[EXTRA_KEEP]) {
    check_needed(found[EXTRA_KEEP]->value, &type_int);
    require(found[EXTRA_KEEP]->value, &type_int);
    uses_task = uses_cache = true;
  }
  if (found[EXTRA_SEARCH]) {
    Node *word = found[EXTRA_SEARCH]->value;
    check_needed(word, optional_of(&type_string));
    require(word, optional_of(&type_string));
    if (!found[EXTRA_IN]) error_at(found[EXTRA_SEARCH]->loc, "Add the fields to look in, like: in: [\"name\", \"email\"]", "`search` needs `in`");
  } else if (found[EXTRA_IN]) error_at(found[EXTRA_IN]->loc, "Add the word, like: search: word", "`in` needs `search`");
  if (found[EXTRA_IN]) check_search_fields(found[EXTRA_IN]->value, c, t);
  if (found[EXTRA_FILTER]) check_filter(found[EXTRA_FILTER]->value, c, t);
  if (!found[EXTRA_AFTER]) return;
  Node *after = found[EXTRA_AFTER]->value;
  const char *id = t->fields[t->auto_field].name;
  check_needed(after, optional_of(&type_int));
  require(after, optional_of(&type_int));
  if (!found[5]) error_at(found[EXTRA_AFTER]->loc, "Add how many rows you want, like: after: lastId, take: 20", "`after` needs `take`");
  if (found[1] && (!order || strcmp(order + (*order == '-'), id))) error_at(found[1]->value->loc, text_format("Remove `sort`, or write: sort: \"-%s\" to begin with the newest. For another order, use `page` and `size`.", id), "`after` works only in the order of `%s`", id);
}

// The place of search, in, after and filter in the call. 0: it is another name.
static int extra_named(const char *name) {
  static const char *const words[] = {"search", "in", "after", "filter", "keep"};
  for (int i = 0; name && i < 5; i++) if (!strcmp(name, words[i])) return EXTRA_SEARCH + i;
  return 0;
}
