// Excel files: excel.read<Product>(path), excel.from<Product>(bytes), excel.write(path, rows) and excel.toBytes(rows). Part of check.c.
// excel.rows and excel.sheets are in library.c. The code is written by excel_generate.h, and the work is done in runtime/excel.h.

#define EXCEL_READ_HELP "Write it like: let products = try await excel.read<Product>(\"products.xlsx\")"
#define EXCEL_FROM_HELP "Write it like: let products = try await excel.from<Product>(upload.bytes)"
#define EXCEL_WRITE_HELP "Write it like: try await excel.write(\"orders.xlsx\", orders). With more sheets: try await excel.write(\"shop.xlsx\", orders: orders, products: products)"
#define EXCEL_BYTES_HELP "Write it like: let data = try excel.toBytes(orders)"

static bool is_cell(Type *t) {
  t = plain(t);
  bool simple = is_simple_value(t) || t->kind == TY_ENUM;
  for (int i = 0; t->kind == TY_ENUM && i < t->choices->choice_count; i++) simple &= !t->choices->choices[i].make.input_count;
  return simple;
}

// A class of which each field fits in a cell.
static bool fits_in_row(Type *t, Loc loc) {
  if (t->kind != TY_CLASS || t->class->is_interface || !t->class->field_count) return error_at(loc, "Use a class with a field for each column, like: class Product { name: string, price: decimal }", "`%s` cannot be a row of an Excel file", t->name), false;
  for (int i = 0; i < t->class->field_count; i++) {
    const Field *f = t->class->fields[i];
    if (f->is_private || f->is_secret || is_cell(f->type)) continue;
    return error_at(loc, "A cell can hold a string, int, float, decimal, bool, time, or an enum without data.", "The field `%s` of `%s` is `%s`, and that does not fit in a cell", f->name, t->name, f->type->name), false;
  }
  return true;
}

// A size that is written in the program must be right, like "50 mb".
static void check_size(const Node *n) {
  if (n->kind == N_STRING && n->item_count == 1) n = n->items[0];
  if (n->kind != N_TEXT) return;
  const char *s = n->name;
  size_t digits = strspn(s, "0123456789"), i = digits + strspn(s + digits, " ");
  if (!digits || digits > 6 || strspn(s, "0") == digits || !strchr("kKmMgG", s[i]) || !s[i] || (s[i + 1] | 32) != 'b' || s[i + 2]) error_at(n->loc, "Write it like: max: \"50 mb\". It can end with kb, mb or gb.", "`%s` is not a size", s);
}

static Type *wrong_excel(Node *n, const char *help, Type *result) {
  check_args_only(n);
  error_at(n->loc, help, "`excel.%s` is not used correctly", n->name);
  if (awaited == n) awaited = NULL;
  fail_seen = true;
  return result;
}

static Type *check_excel_read(Node *n) {
  bool from = !strcmp(n->name, "from");
  const char *help = from ? EXCEL_FROM_HELP : EXCEL_READ_HELP;
  static const char *const words[] = {NULL, "sheet", "max"};
  Arg *given = mem(sizeof *given * 3);
  bool right = n->kind == N_METHOD && !n->flag && n->declared && n->arg_count;
  for (int i = 0; right && i < n->arg_count; i++) {
    int at = 0;
    if (n->args[i].name) for (at = 1; at < 3 && strcmp(words[at], n->args[i].name);) at++;
    right = at < 3 && !given[at].value;
    if (right) given[at] = n->args[i];
  }
  if (!right || !given[0].value) return wrong_excel(n, help, &type_error);
  takes_time(n, text_format("excel.%s", n->name));
  for (int i = 1; i < 3; i++) if (!given[i].value) given[i] = (Arg){.loc = n->loc, .value = library_default(n, i == 1 ? "\"\"" : "\"100 mb\"")};
  n->args = given;
  n->arg_count = 3;
  for (int i = 0; i < 3; i++) check_arg(n, i, i || !from ? &type_string : &type_bytes);
  check_size(given[2].value);
  can_fail(n, text_format("`excel.%s`", n->name));
  if (has_error(n->declared) || !fits_in_row(n->declared, n->loc) || !can_come_from_json(n->declared, n->loc)) return &type_error;
  uses_std = uses_task = uses_excel = true;
  n->a = NULL;
  return more(n, from ? MORE_EXCEL_FROM : MORE_EXCEL_READ, list_of(n->declared));
}

// widths: [8, 30] is no sheet: a list of numbers can never be one.
bool is_excel_widths(const Arg *a) { return a->name && !strcmp(a->name, "widths") && a->value->type->kind == TY_LIST && a->value->type->item->kind == TY_INT; }

static Type *check_excel_write(Node *n) {
  bool write = !strcmp(n->name, "write"), right = n->kind == N_METHOD && !n->flag && !n->declared && n->arg_count > write;
  const char *help = write ? EXCEL_WRITE_HELP : EXCEL_BYTES_HELP;
  Type *result = write ? &type_nothing : &type_bytes;
  if (right && write) right = !n->args[0].name;
  int widths = -1;
  for (int i = write; i < n->arg_count; i++) if (n->args[i].name && !strcmp(n->args[i].name, "widths")) widths = i;
  for (int i = write; right && i < n->arg_count; i++) right = n->args[i].name || n->arg_count == write + 1 + (widths >= 0);
  if (!right) return wrong_excel(n, help, result);
  if (write) takes_time(n, "excel.write"), check_arg(n, 0, &type_string);
  for (int i = write; i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    Type *t = check_needed(a->value, i == widths && a->value->kind == N_LIST && !a->value->item_count ? list_of(&type_int) : NULL);
    if (i == widths && is_excel_widths(a)) {
      const Node *v = a->value;
      if (n->arg_count == write + 1) error_at(a->loc, help, "`widths` needs a sheet");
      for (int k = 0; v->kind == N_LIST && k < v->item_count; k++)
        if (v->items[k]->kind == N_NEGATE || (v->items[k]->kind == N_INT && strtod(v->items[k]->name, NULL) > 255)) error_at(v->items[k]->loc, "0 means: as wide as the longest text.", "The width of a column is a number from 0 to 255");
      continue;
    }
    if (i == widths) for (int k = write; k < n->arg_count; k++) if (!n->args[k].name) { error_at(a->value->loc, "Write how many letters each column has, like: widths: [8, 30]. 0 means: as wide as the longest text.", "`widths` must be a list of whole numbers"); break; }
    if (has_error(t)) continue;
    if (t->kind == TY_OPTIONAL) may_be_null(a->value);
    else if (t->kind != TY_LIST) error_at(a->value->loc, help, "This must be a list, but it is `%s`", t->name);
    else if (t->item->kind == TY_LIST ? !is_cell(t->item->item) : t->item->kind != TY_CLASS) error_at(a->value->loc, "Use a list of a class, or a list of rows, like: [[\"Name\", \"Price\"], [\"Pen\", \"2\"]]", "`%s` cannot be written to an Excel file", t->name);
    else if (t->item->kind == TY_CLASS) fits_in_row(t->item, a->value->loc);
    if (a->name && strlen(a->name) > 31) error_at(a->loc, NULL, "The name of a sheet can have at most 31 letters");
    if (a->name && !strcasecmp(a->name, "history")) error_at(a->loc, "Choose another name.", "Excel does not allow a sheet with the name `%s`", a->name);
    for (int k = write; a->name && k < i; k++) if (n->args[k].name && !is_excel_widths(&n->args[k]) && !strcasecmp(a->name, n->args[k].name)) error_at(a->loc, "Excel sees no difference between big and small letters.", "Two sheets have the name `%s`", a->name);
  }
  can_fail(n, text_format("`excel.%s`", n->name));
  uses_std = uses_task = uses_excel = true;
  n->a = NULL;
  return more(n, write ? MORE_EXCEL_WRITE : MORE_EXCEL_BYTES, result);
}

// NULL for the other functions, which are in library.c.
static Type *check_excel(Node *n) {
  return !strcmp(n->name, "read") || !strcmp(n->name, "from") ? check_excel_read(n) : !strcmp(n->name, "write") || !strcmp(n->name, "toBytes") ? check_excel_write(n) : NULL;
}
