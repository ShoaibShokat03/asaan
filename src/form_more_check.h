// Part of form_check.h: rows("items") { }, showWhen("kind", is: "company") { }, and the fields rating, stepper, tags, code, money and phone.

typedef struct Rows {
  Fn *fn;      // its inputs are the fields of the class
  bool *seen;
  Node *part;
  bool has_values;
  struct Rows *outer;
} Rows;
static Rows *rows_now;
static int when_depth;

static Node *temp_node(Loc loc, const char *c, Type *type);

static long long whole_number(const Node *n, bool *ok) {
  bool minus = n->kind == N_NEGATE;
  if (minus) n = n->a;
  *ok = n->kind == N_INT;
  return *ok ? minus ? -strtoll(n->name, NULL, 10) : strtoll(n->name, NULL, 10) : 0;
}

// The same words as on phones: here they become an input, which form.js makes nicer.
static void phone_field(Node *n) {
  static const char *const all[][2] = {{"rating", "input"}, {"stepper", "input"}, {"tags", "select"}, {"signature", "input"}};
  int i = 0;
  while (i < 4 && strcmp(n->name, all[i][0])) i++;
  if (i == 4) return;
  Loc loc = n->loc;
  if (i == 2) {
    add_flag(n, "many"), add_flag(n, "add");
    if (!find_arg(n, "options")) { Node *none = new_node(N_LIST, loc); add_arg(n, "options", loc, none); }
  } else if (i == 3) add_arg(n, "as_", loc, form_text(" autocomplete=\"off\" data-an-as=\"signature\"", loc));
  else {
    Buf rules = {0};
    buf_format(&rules, " data-an-as=\"%s\"", i ? "steps" : "stars");
    static const char *const limits[] = {"min", "max", "step"};
    for (int k = 0; k < 3; k++) {
      Arg *a = find_arg(n, limits[k]);
      if (!a) continue;
      bool ok;
      long long v = whole_number(a->value, &ok);
      if (!ok) error_at(a->value->loc, text_format("Write it like: %s: 5", limits[k]), "`%s` must be a whole number here", limits[k]);
      buf_format(&rules, " %s=\"%lld\"", limits[k], v);
      remove_arg(n, a);
    }
    if (!find_arg(n, "type")) add_arg(n, "type", loc, form_text("number", loc));
    add_arg(n, "as_", loc, form_text(rules.data, loc));
    if (i && !find_arg(n, "before")) add_arg(n, "before", loc, form_text("\xE2\x88\x92", loc));
    if (i && !find_arg(n, "after")) add_arg(n, "after", loc, form_text("+", loc));
  }
  n->name = all[i][1];
  n->op = find_screen_part(n->name);
  uses_form = uses_form_more = true;
}

// type: "code", "money" and "phone". The browser knows them as text or tel.
static void own_type(Node *n, Arg *type, Buf *more) {
  const char *word = type ? form_word(type->value) : NULL;
  Arg *as = find_arg(n, "as_"), *country = find_arg(n, "country");
  if (as) buf_text(more, form_word(as->value)), remove_arg(n, as);
  type = find_arg(n, "type");
  bool phone = word && !strcmp(word, "phone");
  country = find_arg(n, "country");
  if (country && !phone) error_at(country->loc, "Write it like: input(label: \"Phone\", name: \"phone\", type: \"phone\", country: \"PK\")", "`country` is only for `type: \"phone\"`"), remove_arg(n, country);
  if (!word) return;
  const char *is = NULL;
  if (!strcmp(word, "code")) is = "text", buf_text(more, " inputmode=\"numeric\" autocomplete=\"one-time-code\" data-an-as=\"code\"");
  if (!strcmp(word, "money")) is = "text", buf_text(more, " inputmode=\"decimal\" data-an-as=\"money\"");
  if (phone) {
    is = "tel";
    buf_text(more, " autocomplete=\"tel\" data-an-as=\"phone\"");
    if ((country = find_arg(n, "country"))) {
      const char *code = form_word(country->value);
      if (!code || strlen(code) != 2 || !isupper((unsigned char)code[0]) || !isupper((unsigned char)code[1])) error_at(country->value->loc, "Use the two big letters of the country, like: country: \"PK\"", "This is not the short name of a country");
      else buf_format(more, " data-an-country=\"%s\"", code);
      remove_arg(n, country);
    }
    if (!find_arg(n, "before")) add_arg(n, "before", n->loc, form_text("", n->loc));
  }
  if (!is) return;
  find_arg(n, "type")->value = form_text(is, type->value->loc);
  uses_form = uses_form_more = true;
}

static const char *form_fields(const Fn *fn) {
  Buf all = {0};
  for (int i = 0; i < fn->input_count; i++) buf_format(&all, "%s%s", i ? ", " : "", fn->inputs[i].name);
  return all.len ? text_format("It has: %s", all.data) : "It has no inputs.";
}

// See ask_routes in parser.c.
static const Fn *ask_fn(const Fn *fn, const Input *in) {
  const char *name = text_format("%s_%s_ask_", fn->name, in->name);
  for (int i = 0; i < program->fn_count; i++) if (program->fns[i]->asks && !strcmp(program->fns[i]->name, name)) return program->fns[i];
  return fn;
}

static const Input *input_called(const Fn *fn, const char *name) {
  for (int i = 0; i < fn->input_count; i++) if (!strcmp(fn->inputs[i].name, name)) return &fn->inputs[i];
  return NULL;
}

// rows("items", max: 20) { input(label: "Name", name: "name") }, with: server fn save(items: [Item])
static void start_rows(Node *n) {
  static const char *const help = "Write it like: rows(\"items\") { input(label: \"Name\", name: \"name\") }, with: server fn save(items: [Item])";
  Rows *r = mem(sizeof *r);
  *r = (Rows){.part = n, .outer = rows_now, .has_values = find_arg(n, "values") != NULL};
  uses_form = uses_form_more = true;
  const char *name = n->arg_count && !n->args[0].name ? form_word(n->args[0].value) : find_arg(n, "name") ? form_word(find_arg(n, "name")->value) : NULL;
  if (rows_now) error_at(n->loc, "Make a second form for it, or a page of its own.", "`rows` cannot be inside other `rows`");
  rows_now = r;
  if (!form_now || !form_now->route) {
    if (!form_now || !form_now->not_known) error_at(n->loc, "Put it in a form that goes to a `server fn`: form(save) { rows(\"items\") { } }", "`rows` works only in `form(save)`");
    return;
  }
  if (!name) { if (n->arg_count) error_at(n->loc, help, "The name of `rows` must be written in quotes, without values in it"); return; }
  const Fn *fn = form_now->route->fn;
  const Input *in = input_called(fn, name);
  if (!in) { error_at(n->loc, form_fields(fn), "`%s` has no input called `%s`", fn->name, name); return; }
  form_now->seen[in - fn->inputs] = true;
  Type *t = plain(in->type);
  if (has_error(t)) return;
  if (t->kind != TY_LIST || plain(t->item)->kind != TY_CLASS) { error_at(n->loc, text_format("Write a class with the fields of one row: class Item { name: string }, and in `%s`: %s: [Item]", fn->name, name), "`%s` must be a list of a class, but it is `%s`", name, t->name); return; }
  const Class *c = plain(t->item)->class;
  Fn *row = r->fn = mem(sizeof *row);
  *row = (Fn){.name = c->name, .loc = n->loc, .inputs = mem(sizeof *row->inputs * (size_t)(c->field_count + 1))};
  for (int i = 0; i < c->field_count; i++) {
    if (c->fields[i]->is_secret) continue;
    row->inputs[row->input_count++] = (Input){.name = c->fields[i]->name, .loc = n->loc, .type = c->fields[i]->type, .fallback = c->fields[i]->fallback};
  }
  r->seen = mem(sizeof *r->seen * (size_t)(row->input_count + 1));
  const Rules *all[2] = {t->rules, in->rules};
  for (int i = 0; i < 2; i++) for (int side = 0; all[i] && side < 2; side++) { // items: [Item] min 1 max 20
    const char *limit = side ? all[i]->max : all[i]->min;
    if (!limit || find_arg(n, side ? "max" : "min")) continue;
    Node *number = new_node(N_INT, n->loc);
    number->name = limit;
    add_arg(n, side ? "max" : "min", n->loc, number);
  }
}

static void end_rows(void) {
  Rows *r = rows_now;
  rows_now = r->outer;
  for (int i = 0; r->fn && !form_now->not_known && i < r->fn->input_count; i++) {
    const Input *in = &r->fn->inputs[i];
    if (r->seen[i] || in->fallback || in->type->kind == TY_OPTIONAL || has_error(in->type)) continue;
    error_at(r->part->loc, text_format("Add it: input(label: \"%s\", name: \"%s\"). Or give it a normal value in `%s`.", title_of_field(in->name), in->name, r->fn->name), "These rows have no field for `%s` of `%s`", in->name, r->fn->name);
  }
}

// In a row, the name is items.2.price, and the value comes from `values`.
static void field_of_row(Node *n, Arg *named, const char *name) {
  if (!rows_now || !name) return;
  static const char *const has[] = {"value", "checked", "values"};
  bool flag = !strcmp(n->name, "checkbox") || !strcmp(n->name, "switch");
  Arg *type = find_arg(n, "type");
  bool secret = type && form_word(type->value) && !strcmp(form_word(type->value), "password");
  bool given = false;
  for (int i = 0; i < 3; i++) given |= find_arg(n, has[i]) != NULL;
  named->value = temp_node(named->value->loc, text_format("an_rows_name(an_ui, \"%s\")", name), &type_string);
  if (!rows_now->has_values || given || secret || !strcmp(n->name, "dateRange")) return;
  add_arg(n, flag ? "checked" : "value", n->loc, temp_node(n->loc, text_format("an_rows_%s(an_ui, \"%s\")", flag ? "yes" : "value", name), flag ? &type_bool : &type_string));
}

// showWhen("kind", is: "company") { }: the fields inside can be missing, so the `server fn` must allow it.
static void start_when(Node *n) {
  when_depth++;
  uses_form = uses_form_more = true;
  Arg *is = find_arg(n, "is"), *field = n->arg_count && !n->args[0].name ? &n->args[0] : find_arg(n, "field");
  if (!form_now) { error_at(n->loc, "Put it in a form. In other places use `if`.", "`showWhen` works only in a `form`"); return; }
  const char *name = field ? form_word(field->value) : NULL;
  const Fn *fn = rows_now ? rows_now->fn : form_now->route ? form_now->route->fn : NULL;
  const Input *in = fn && name ? input_called(fn, name) : NULL;
  if (!in && rows_now && form_now->route && name) in = input_called(form_now->route->fn, name);
  if (fn && name && !in) error_at(field->value->loc, form_fields(fn), "`%s` has no input called `%s`", fn->name, name);
  if (!is) return;
  const Node *list = is->value;
  if (list->kind == N_LIST) { // is: ["a", "b"]
    Buf all = {0};
    for (int i = 0; i < list->item_count; i++) {
      const char *one = form_word(list->items[i]);
      if (!one) { error_at(list->items[i]->loc, "Write it like: is: [\"company\", \"school\"]", "The values of `is` must be written in quotes"); return; }
      buf_format(&all, "%s%s", i ? "\n" : "", one);
    }
    is->value = form_text(all.len ? all.data : "", list->loc);
  }
  const Type *t = in ? plain(in->type) : NULL;
  if (t && t->kind == TY_BOOL) error_at(is->loc, text_format("Remove `is`: showWhen(\"%s\") { }", name), "`%s` is a box to tick, so it needs no `is`", name);
  const char *word = form_word(is->value);
  bool known = !t || !is_plain_enum(t) || !word;
  for (const char *p = known ? "" : word; *p && t; p += strcspn(p, "\n"), p += *p == '\n') {
    const char *one = text_copy(p, strcspn(p, "\n"));
    bool there = false;
    for (int i = 0; i < t->choices->choice_count; i++) there |= !strcmp(t->choices->choices[i].name, one);
    if (!there) error_at(is->value->loc, NULL, "`%s` can never be \"%s\"", name, one);
  }
}

// A field that is not always shown cannot be `required` without JavaScript.
static void field_in_when(Node *n, const Input *in, Buf *more) {
  if (!when_depth) return;
  if (in && !in->fallback && in->type->kind != TY_OPTIONAL && plain(in->type)->kind != TY_BOOL && plain(in->type)->kind != TY_LIST)
    error_at(n->loc, text_format("Write: %s: %s?", in->name, in->type->name), "`%s` is not always shown, so it must also work without it", in->name);
  Arg *needs = find_arg(n, "required");
  if (!needs || needs->value->kind != N_BOOL) return;
  if (needs->value->flag) buf_text(more, " data-an-need");
  remove_arg(n, needs);
}

// form.isValid, form.isSending, form.isChanged and form.mistakes. Only the browser knows them, so the first page says what is usual.
static Type *check_form_word(Node *n) {
  static const char *const all[][2] = {{"isValid", "true"}, {"isSending", "false"}, {"isChanged", "false"}, {"mistakes", "0"}};
  if (n->kind != N_FIELD || n->a->kind != N_NAME || strcmp(n->a->name, "form") || find_var("form") || find_constant("form") || !is_in(true) || program->window_count) return NULL;
  int i = 0;
  while (i < 4 && strcmp(n->name, all[i][0])) i++;
  if (i == 4) return error_at(n->loc, "It has: isValid, isSending, isChanged and mistakes (how many fields are wrong).", "`form` has nothing called `%s`", n->name), &type_error;
  n->kind = N_TEMP;
  n->a = NULL;
  n->name2 = text_format("an.form(\"%s\")", n->name);
  n->name = all[i][1];
  uses_form = uses_form_more = true;
  return n->type = i == 3 ? &type_int : &type_bool;
}

// form(save, draft: true, askToLeave: true)
static void form_flags(Node *n, Buf *more) {
  static const char *const all[][2] = {{"draft", " data-an-draft"}, {"askToLeave", " data-an-ask-leave"}};
  for (int i = 0; i < 2; i++) {
    Arg *a = find_arg(n, all[i][0]);
    if (!a) continue;
    if (a->value->kind != N_BOOL) error_at(a->value->loc, text_format("Write: %s: true", all[i][0]), "`%s` must be true or false", all[i][0]);
    else if (a->value->flag) buf_text(more, all[i][1]), uses_form = uses_form_more = true;
    remove_arg(n, a);
  }
}
