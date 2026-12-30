// visit("/shop") in a test: opens a page of this program. Part of check.c. The work is done in runtime/visit.h.

Class visit_class; // what it gives
static Field visit_status = {.name = "status", .type = &type_int, .class = &visit_class};
static Field visit_text = {.name = "text", .type = &type_string, .class = &visit_class};
static Field visit_html = {.name = "html", .type = &type_string, .class = &visit_class};
static Field visit_path = {.name = "path", .type = &type_string, .class = &visit_class};
static Field *visit_fields[] = {&visit_status, &visit_text, &visit_html, &visit_path};

static void start_visit_class(void) {
  visit_class = (Class){.name = "VisitResult", .fields = visit_fields, .field_count = 4, .order = 2};
  visit_class.type = named_type("VisitResult", (Loc){0, 1}, JSON_FILE);
  visit_class.type->kind = TY_CLASS;
  visit_class.type->class = &visit_class;
}

#define VISIT_HELP "Write it like: let page = try await visit(\"/add\", send: { \"text\": \"Milk\" }). It can have: send, json, user, token, method, and for an action: yes"

static Type *check_visit(Node *n) {
  enum { PATH, METHOD, SEND, JSON, TOKEN, USER, YES, COUNT }; // the same order as in generate_more.h
  static const char *const parts[] = {NULL, "method", "send", "json", "token", "user", "yes"};
  takes_time(n, "visit");
  bool right = n->arg_count && !n->args[0].name;
  Arg *inputs = mem(sizeof *inputs * COUNT);
  for (int i = 0; i < n->arg_count && right; i++) {
    int k = i ? METHOD : PATH;
    while (i && k < COUNT && (!n->args[i].name || strcmp(parts[k], n->args[i].name))) k++;
    right = k < COUNT && !inputs[k].value;
    if (right) inputs[k] = n->args[i];
  }
  const Fn *fn = current;
  while (fn && fn->outer) fn = fn->outer;
  if (!right || !fn || !fn->is_test || !program->route_count) {
    check_args_only(n);
    if (!right) error_at(n->loc, VISIT_HELP, "`visit` is not used correctly");
    else if (!fn || !fn->is_test) error_at(n->loc, "Write it like: test \"the shop opens\" { let page = try await visit(\"/shop\") }. For another website, use: http.get(...)", "`visit` can only be used in a `test`");
    else error_at(n->loc, "Import the file that has the pages.", "This program has no pages to visit");
    fail_seen = true;
    return visit_class.type;
  }
  n->args = inputs;
  n->arg_count = COUNT;
  check_arg(n, PATH, &type_string);
  if (inputs[METHOD].value) check_arg(n, METHOD, &type_string);
  if (inputs[SEND].value) check_arg(n, SEND, map_of(&type_string, &type_string));
  if (inputs[JSON].value) {
    Type *t = check_needed(inputs[JSON].value, NULL);
    if (inputs[SEND].value) error_at(inputs[JSON].loc, "`send` is for a form, and `json` for an api.", "Use `send` or `json`, not both");
    else if (!has_error(t) && not_for_json(t)) error_at(inputs[JSON].value->loc, NULL, "`%s` cannot be sent as JSON", not_for_json(t)->name);
  }
  if (inputs[TOKEN].value) check_arg(n, TOKEN, &type_string);
  if (inputs[YES].value) check_arg(n, YES, &type_string);
  if (inputs[USER].value) {
    if (program->users) check_arg(n, USER, program->users->class->type);
    else check_value(inputs[USER].value, NULL), error_at(inputs[USER].loc, "See the guide about logins.", "This program has no table of users");
  }
  uses_visit = true;
  can_fail(n, "`visit`");
  return more(n, MORE_VISIT, visit_class.type);
}
