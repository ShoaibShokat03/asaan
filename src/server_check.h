// Part of check.c: what an `api` or `page` can say about its answer and its visitor.

typedef struct {
  const char *group, *name; // cookie.set, or only status
  const char *code;         // an_server_...
  const char *inputs[3];    // the letter is the type: s string, i int, r rows, p Pdf, d bytes, S list of string
  int needed;
  char result;              // s string, o string or null, l list of string, i int, b bool, u Upload or null, U list of Upload, 0 nothing
  bool page_only, api_only;
  const char *usage;
} ServerCall;

static const ServerCall server_calls[] = {
  {NULL, "status", "status", {"i:code"}, 1, 0, false, false, "status(404)"},
  {NULL, "header", "header", {"s:name", "s:value"}, 2, 0, false, false, "header(\"Cache-Control\", \"max-age=60\")"},
  {NULL, "sendText", "send_text", {"s:text", "s:type"}, 1, 0, false, true, "sendText(\"Hello\"), or: sendText(calendar, type: \"text/calendar\")"},
  {NULL, "sendCsv", "send_csv", {"r:rows", "s:name"}, 1, 0, false, true, "sendCsv(notes, name: \"notes.csv\")"},
  {NULL, "sendPdf", "send_pdf", {"p:doc", "s:name"}, 1, 0, false, true, "try sendPdf(doc, name: \"invoice.pdf\")"},
  {NULL, "sendBytes", "send_bytes", {"d:data", "s:name"}, 1, 0, false, true, "sendBytes(data, name: \"orders.xlsx\")"},
  {NULL, "sendFile", "send_file", {"s:folder", "s:file", "s:name"}, 2, 0, false, true, "sendFile(\"uploads\", file), or: sendFile(\"bills\", \"7.pdf\", name: \"bill.pdf\")"},
  {NULL, "sendZip", "send_zip", {"s:folder", "S:files", "s:name"}, 1, 0, false, true, "try sendZip(\"uploads\", files, name: \"photos.zip\"), or the whole folder: try sendZip(\"bills/may\")"},
  {"messages", "listen", "listen", {"s:room"}, 1, 0, false, true, "messages.listen(\"news\")"},
  {"messages", "send", "send_message", {"s:room", "s:text"}, 2, 0, false, false, "messages.send(\"news\", \"Hello\")"},
  {NULL, "mistake", "mistake", {"s:input"}, 0, 'o', true, false, "mistake(\"title\"), or: mistake()"},
  {NULL, "sent", "sent", {"s:input"}, 1, 'o', true, false, "sent(\"title\")"},
  {NULL, "sentAll", "sent_all", {"s:input"}, 1, 'l', true, false, "sentAll(\"colors\")"},
  {"cookie", "get", "cookie_get", {"s:name"}, 1, 'o', false, false, "cookie.get(\"color\")"},
  {"cookie", "set", "cookie_set", {"s:name", "s:value", "i:days"}, 2, 0, false, false, "cookie.set(\"color\", \"blue\", days: 30)"},
  {"cookie", "remove", "cookie_remove", {"s:name"}, 1, 0, false, false, "cookie.remove(\"color\")"},
  {"visitor", "goOutside", "go_outside", {"s:address"}, 1, 0, false, false, "visitor.goOutside(address)"},
  {"visitor", "address", "visitor_address", {NULL}, 0, 's', false, false, "visitor.address()"},
  {"visitor", "header", "visitor_header", {"s:name"}, 1, 'o', false, false, "visitor.header(\"User-Agent\")"},
  {"visitor", "isAiAgent", "visitor_is_ai", {NULL}, 0, 'b', false, false, "visitor.isAiAgent()"},
  {"visitor", "isSecure", "visitor_is_secure", {NULL}, 0, 'b', false, false, "visitor.isSecure()"},
  {"visitor", "method", "visitor_method", {NULL}, 0, 's', false, false, "visitor.method()"},
  {"visitor", "path", "visitor_path", {NULL}, 0, 's', false, false, "visitor.path()"},
  {"visitor", "query", "visitor_query", {NULL}, 0, 's', false, false, "visitor.query()"},
  {"visitor", "url", "visitor_url", {NULL}, 0, 's', false, false, "visitor.url()"},
  {"visitor", "host", "visitor_host", {NULL}, 0, 's', false, false, "visitor.host()"},
  {"visitor", "language", "visitor_language", {NULL}, 0, 'o', false, false, "visitor.language()"},
  {"visitor", "isPhone", "visitor_is_phone", {NULL}, 0, 'b', false, false, "visitor.isPhone()"},
  {"visitor", "browser", "visitor_browser", {NULL}, 0, 'o', false, false, "visitor.browser()"},
  {"visitor", "system", "visitor_system", {NULL}, 0, 'o', false, false, "visitor.system()"},
  {"visitor", "cameFrom", "visitor_came_from", {NULL}, 0, 'o', false, false, "visitor.cameFrom()"},
  {"visitor", "headers", "visitor_headers", {NULL}, 0, 'l', false, false, "visitor.headers()"},
  {"server", "port", "server_port", {NULL}, 0, 'i', false, false, "server.port()"},
  {"server", "uptime", "server_uptime", {NULL}, 0, 'i', false, false, "server.uptime()"},
  {"server", "visits", "server_visits", {NULL}, 0, 'i', false, false, "server.visits()"},
  {"server", "connections", "server_connections", {NULL}, 0, 'i', false, false, "server.connections()"},
  {"server", "system", "server_system", {NULL}, 0, 's', false, false, "server.system()"},
  {"server", "version", "server_version", {NULL}, 0, 's', false, false, "server.version()"},
  {"db", "kind", "db_kind", {NULL}, 0, 's', false, false, "db.kind()"},
  {"request", "get", "request_get", {"s:name"}, 1, 'o', false, false, "request.get(\"page\")"},
  {"request", "post", "request_post", {"s:name"}, 1, 'o', false, false, "request.post(\"email\")"},
  {"request", "value", "request_value", {"s:name"}, 1, 'o', false, false, "request.value(\"email\")"},
  {"request", "all", "request_all", {"s:name"}, 1, 'l', false, false, "request.all(\"colors\")"},
  {"request", "give", "request_give", {"s:name", "s:value"}, 2, 0, false, false, "request.give(\"shop\", \"12\")"},
  {"request", "given", "request_given", {"s:name"}, 1, 'o', false, false, "request.given(\"shop\")"},
  {"request", "status", "request_status", {NULL}, 0, 'i', false, false, "request.status()"},
  {"request", "body", "request_body", {NULL}, 0, 's', false, false, "request.body()"},
  {"request", "file", "request_file", {"s:name", "s:only", "i:maxMb"}, 1, 'u', false, false, "try request.file(\"photo\", only: \".jpg .png\", maxMb: 5)"},
  {"request", "files", "request_files", {"s:name", "s:only", "i:maxMb"}, 1, 'U', false, false, "try request.files(\"photos\", only: \".jpg .png\", maxMb: 5)"},
  {"request", "method", "visitor_method", {NULL}, 0, 's', false, false, "request.method()"},
  {"request", "path", "visitor_path", {NULL}, 0, 's', false, false, "request.path()"},
  {"request", "query", "visitor_query", {NULL}, 0, 's', false, false, "request.query()"},
  {"request", "url", "visitor_url", {NULL}, 0, 's', false, false, "request.url()"},
  {"request", "header", "visitor_header", {"s:name"}, 1, 'o', false, false, "request.header(\"User-Agent\")"},
  {"request", "headers", "visitor_headers", {NULL}, 0, 'l', false, false, "request.headers()"},
  {NULL, "remake", "remake", {"s:path"}, 1, 0, false, false, "remake(\"/prices\")"},
  {NULL, "setLanguage", "set_language", {"s:code"}, 1, 0, false, true, "setLanguage(\"ur\")"},
};
#define SERVER_CALL_COUNT (int)(sizeof server_calls / sizeof *server_calls)

static bool is_simple_value(const Type *t);
static bool has_no_answer(const Node *n, const char *what, const char *code);
static void check_arg(Node *n, int i, Type *want);
static void can_fail(Node *n, const char *what);

// For the editor: status(404), cookie.get("a") and others.
bool server_name(int i, const char **group, const char **name, const char **usage) {
  if (i >= SERVER_CALL_COUNT) return false;
  *group = server_calls[i].group;
  *name = server_calls[i].name;
  *usage = server_calls[i].usage;
  return true;
}

static bool same_group(const char *a, const char *b) { return a && b ? !strcmp(a, b) : a == b; }

static bool is_server_group(const char *name) {
  for (int i = 0; i < SERVER_CALL_COUNT; i++)
    if (server_calls[i].group && !strcmp(server_calls[i].group, name)) return true;
  return false;
}

static const ServerCall *find_server_call(const char *group, const char *name) {
  for (int i = 0; i < SERVER_CALL_COUNT; i++)
    if (same_group(server_calls[i].group, group) && !strcmp(server_calls[i].name, name)) return &server_calls[i];
  return NULL;
}

// Rows of a table for other programs: a list of objects with plain values.
static Type *check_rows(Node *n) {
  Type *t = check_needed(n, NULL);
  if (has_error(t)) return t;
  bool right = t->kind == TY_LIST && t->item->kind == TY_CLASS && !t->item->class->is_interface && t->item->class->field_count;
  for (int i = 0; right && i < t->item->class->field_count; i++) right = t->item->class->fields[i]->is_private || t->item->class->fields[i]->is_secret || is_simple_value(plain(t->item->class->fields[i]->type));
  if (!right) error_at(n->loc, "Use a list of one class, with fields of type bool, int, float, decimal or string.", "`%s` cannot be sent as CSV", t->name);
  return right ? t : &type_error;
}

// `n` is a call, or a member such as cookie.get("color").
static Type *check_server(Node *n, const char *group) {
  const ServerCall *call = find_server_call(group, n->name);
  Type *result = call && call->result == 's' ? &type_string : call && call->result == 'u' ? optional_of(upload_class.type) : call && call->result == 'U' ? list_of(upload_class.type) : call && call->result == 'i' ? &type_int : call && call->result == 'b' ? &type_bool : call && call->result == 'l' ? list_of(&type_string) : call && call->result ? optional_of(&type_string) : &type_nothing;
  if (!call) {
    Buf all = {0};
    for (int i = 0; i < SERVER_CALL_COUNT; i++)
      if (same_group(server_calls[i].group, group)) buf_format(&all, "%s%s", all.len ? ", " : "", server_calls[i].name);
    check_args_only(n);
    error_at(n->loc2, text_format("`%s` has: %s.", group, all.data), "`%s` has nothing called `%s`", group, n->name);
    return &type_error;
  }
  int count = 0;
  while (count < 3 && call->inputs[count]) count++;
  Node *given[3] = {0};
  bool right = n->kind != N_FIELD && !n->flag;
  for (int i = 0; i < n->arg_count; i++) {
    int at = n->args[i].name ? 0 : i;
    while (n->args[i].name && at < count && strcmp(call->inputs[at] + 2, n->args[i].name)) at++;
    if (at >= count || given[at]) right = false;
    else given[at] = n->args[i].value;
  }
  for (int i = 0; i < call->needed; i++) right &= given[i] != NULL;
  if (!right) {
    check_args_only(n);
    error_at(n->loc, text_format("Use it like: %s", call->usage), "`%s%s%s` is not used correctly", group ? group : "", group ? "." : "", n->name);
    return result;
  }
  if (!strcmp(call->code, "go_outside") && !is_own_file(here)) {
    check_args_only(n);
    error_at(n->loc2, NULL, "`visitor` has nothing called `goOutside`");
    return result;
  }
  bool timed = current && (current->seconds || current->queue || is_own_file(here)) && !strcmp(call->code, "send_message");
  bool remake = !strcmp(call->code, "remake");
  bool anywhere = remake || (group && (!strcmp(group, "server") || !strcmp(group, "db"))); // about the program, not about a visit
  if (anywhere) uses_web = true;
  if ((!is_in(call->page_only) && !timed && !anywhere) || (call->api_only && is_in(true))) {
    check_args_only(n);
    if (!strcmp(call->code, "set_language")) error_at(n->loc, "Write it like: button(\"English\", onClick: () => setLanguage(\"en\"))", "`setLanguage` can only be used in an event or an `api`");
    else error_at(n->loc, NULL, call->page_only ? "`%s%s%s` can only be used inside a `page`" : call->api_only ? "`%s%s%s` can only be used inside an `api`" : "`%s%s%s` can only be used inside an `api` or a `page`", group ? group : "", group ? "." : "", n->name);
    return result;
  }
  if (remake) {
    const Node *path = given[0]->kind == N_STRING && given[0]->item_count == 1 && given[0]->items[0]->kind == N_TEXT ? given[0]->items[0] : NULL;
    bool any = false, found = false;
    for (int i = 0; i < program->route_count; i++) any |= program->routes[i]->is_fixed, found |= program->routes[i]->is_fixed && (!path || strchr(program->routes[i]->path, '{') || !strcmp(program->routes[i]->path, path->name));
    if (!any || !found) error_at(n->loc, "Use the path of a page that is written as: static page \"/prices\" () allow public { }", any ? "There is no `static page` with this address" : "This program has no `static page`");
  }
  if (has_no_answer(n, group ? text_format("%s.%s", group, n->name) : n->name, call->code)) return check_args_only(n), result;
  n->items = mem(sizeof *n->items * 3);
  for (int i = 0; i < count; i++) {
    char type = *call->inputs[i];
    if (!given[i]) {
      given[i] = new_node(type == 'i' ? N_INT : N_NULL, n->loc);
      given[i]->type = type == 'i' ? &type_int : &type_null;
      given[i]->name = "0";
    } else if (type == 'r') n->declared = check_rows(given[i]);
    else {
      Type *want = type == 'i' ? &type_int : type == 'p' ? pdf_class.type : type == 'd' ? &type_bytes : type == 'S' ? list_of(&type_string) : &type_string;
      check_needed(given[i], want);
      require(given[i], want);
    }
    n->items[i] = given[i];
  }
  if (!strcmp(call->code, "listen") || !strcmp(call->code, "send_message")) check_company_name(given[0], "This room");
  if (!strcmp(call->code, "send_file")) check_company_file(given[0], given[1]);
  if (!strcmp(call->code, "send_zip")) check_company_file(given[0], given[1]->kind == N_NULL ? NULL : given[1]), can_fail(n, "`sendZip`");
  if (call->page_only) {
    Fn *fn = current;
    while (fn->outer) fn = fn->outer;
    fn->shows_mistakes = true;
  }
  if (!strcmp(call->code, "send_pdf")) uses_std = uses_pdf = true, can_fail(n, "`sendPdf`");
  if (call->result == 'l' || call->result == 'u' || call->result == 'U') n->declared = result;
  if (call->result == 'u' || call->result == 'U') {
    const Node *most = given[2];
    long mb = most->kind == N_INT ? strtol(most->name, NULL, 10) : most->kind == N_NEGATE ? -1 : 100; // 100: known only while the program runs
    if (!mb) mb = 5;
    if (mb < 0 || mb > 1000) error_at(most->loc, NULL, "`maxMb` must be 1 to 1000"), mb = 5;
    Fn *fn = current;
    while (fn->outer) fn = fn->outer;
    int64_t bytes = (int64_t)mb << 20;
    fn->file_bytes += call->result == 'U' ? bytes * 10 : bytes;
    can_fail(n, text_format("`request.%s`", call->name));
  }
  n->kind = N_SERVER;
  n->item_count = count;
  n->arg_count = 0;
  n->a = NULL;
  n->name = call->code;
  return result;
}

// fail PublicError("This email is already used", field: "email")
static bool check_public_error(Node *n) {
  Node *a = n->a;
  if (a->kind != N_CALL || strcmp(a->name, "PublicError") || a->arg_count < 1 || a->args[0].name) return false;
  if (a->arg_count == 2) {
    const Arg *field = &a->args[1];
    const Node *text = field->value;
    const char *name = field->name && !strcmp(field->name, "field") && text->kind == N_STRING && text->item_count == 1 && text->items[0]->kind == N_TEXT ? text->items[0]->name : NULL;
    bool found = name != NULL && current && !current->is_api;
    for (int i = 0; name && current && i < current->input_count; i++) found |= !strcmp(current->inputs[i].name, name);
    if (!name) return false;
    if (!found) error_at(field->value->loc, "Write the name of one of its inputs.", "This `api` has no input called `%s`", name);
    n->name = name;
    uses_web = true;
  } else if (a->arg_count != 1) return false;
  n->flag = true;
  n->a = a->args[0].value;
  return true;
}

// ---------- Inputs of an api or page ----------

static bool is_plain_enum(const Type *t) {
  if (t->kind != TY_ENUM) return false;
  for (int i = 0; i < t->choices->choice_count; i++)
    if (t->choices->choices[i].make.input_count) return false;
  return true;
}

static bool is_text_input(const Type *t) { return is_simple_value(t) || is_plain_enum(t); }

static const Type *not_for_json(Type *t);
static bool can_come_from_json(Type *t, Loc loc);

// try await photo.save("uploads")
static Type *check_upload_save(Node *n) {
  // photo.save("uploads", replaces: old, type: "jpg", maxWidth: 1200, quality: 80)
  enum { NAME = 2, REPLACES, KIND, WIDTH, HEIGHT, QUALITY, COMPRESS, ALL };
  static const char *const options[ALL] = {NULL, NULL, "name", "replaces", "type", "maxWidth", "maxHeight", "quality", "compress"};
  Node *given[ALL] = {n->a};
  bool right = n->kind == N_METHOD && !n->flag && n->arg_count && !n->args[0].name;
  if (right) given[1] = n->args[0].value;
  for (int i = 1; i < n->arg_count && right; i++) {
    int at = NAME;
    while (at < ALL && (!n->args[i].name || strcmp(options[at], n->args[i].name))) at++;
    if (at == ALL || given[at]) right = false; else given[at] = n->args[i].value;
  }
  if (!right) {
    check_args_only(n);
    error_at(n->loc, "Use it like: let name = try await photo.save(\"uploads\"). It can also have: name, replaces, type, maxWidth, maxHeight, quality and compress.", "`save` is not used correctly");
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  takes_time(n, "save");
  check_arg(n, 0, &type_string);
  can_fail(n, "`save`");
  bool picture = given[KIND] || given[WIDTH] || given[HEIGHT] || given[QUALITY];
  if (picture && given[COMPRESS]) error_at(given[COMPRESS]->loc, "Pictures get smaller with maxWidth and quality.", "`compress` is for other files, and not for pictures");
  if (picture) uses_task = uses_std = uses_image = shrinks_uploads = true;
  for (int i = NAME; i < ALL; i++) {
    Type *want = i == REPLACES ? optional_of(&type_string) : i < WIDTH ? &type_string : i == COMPRESS ? &type_bool : &type_int;
    if (given[i]) { check_needed(given[i], want), require(given[i], want); continue; }
    given[i] = new_node(i < WIDTH ? N_NULL : i == COMPRESS ? N_BOOL : N_INT, n->loc);
    given[i]->type = i < WIDTH ? &type_null : want;
    given[i]->name = "0";
  }
  n->items = mem(sizeof *n->items * ALL);
  memcpy(n->items, given, sizeof given);
  n->item_count = ALL;
  n->arg_count = 0;
  n->a = NULL;
  n->kind = N_SERVER;
  n->name = "upload_save";
  return &type_string;
}

static bool is_upload(const Type *t) { return t->kind == TY_CLASS && t->class == &upload_class; }

static void check_rules(const Input *in) {
  const Rules *r = in->rules;
  Type *t = plain(in->type);
  if (has_error(t)) return;
  bool upload = is_upload(t) || (t->kind == TY_LIST && is_upload(t->item));
  if (upload && (!r || !r->only)) error_at(in->loc, text_format("Write it like: %s: %s only \".jpg .png\"", in->name, in->type->name), "Say which kinds of files visitors may send");
  if (!r) return;
  if (!upload && (r->only || r->max_bytes)) error_at(r->loc, NULL, "%s is only for `Upload`, but `%s` is `%s`", r->only ? "`only`" : "A size in mb or kb", in->name, in->type->name);
  bool counts = t->kind == TY_STRING || t->kind == TY_LIST;
  if (r->email && t->kind != TY_STRING) error_at(in->loc, NULL, "`email` is only for `string`, but `%s` is `%s`", in->name, in->type->name);
  if (r->text && t->kind != TY_STRING && !(t->kind == TY_LIST && r->text == AN_RULE_ONE && t->item->kind == TY_STRING)) error_at(in->loc, r->text == AN_RULE_DATE ? "A value with the type `time` can only be a day already. For the rule, write: string date" : NULL, "`%s` is only for `string`, but `%s` is `%s`", text_rules[r->text], in->name, in->type->name);
  if (r->same && t->kind != TY_STRING) error_at(in->loc, NULL, "`same as` is only for `string`, but `%s` is `%s`", in->name, in->type->name);
  if (r->step) {
    unsigned __int128 step;
    if (t->kind != TY_INT && t->kind != TY_DECIMAL) error_at(in->loc, t->kind == TY_FLOAT ? "Use `decimal`. A `float` is never exact." : NULL, "`step` is for `int` and `decimal`, but `%s` is `%s`", in->name, in->type->name);
    else if (!parse_decimal(r->step, &step) || (t->kind == TY_INT && strchr(r->step, '.'))) error_at(in->loc, NULL, "The `step` of an `int` must be a whole number");
  }
  if (!r->min && !r->max) return;
  if (!counts && !is_number(t)) {
    error_at(in->loc, NULL, "`min` and `max` are for text, numbers and lists, but `%s` is `%s`", in->name, in->type->name);
    return;
  }
  unsigned __int128 values[2] = {0};
  for (int i = 0; i < 2; i++) {
    const char *digits = i ? r->max : r->min;
    Loc loc = i ? r->max_loc : r->min_loc;
    if (!digits) continue;
    if (!parse_decimal(digits, &values[i])) error_at(loc, NULL, "This number is too big, or has too many digits");
    else if ((counts || t->kind == TY_INT) && strchr(digits, '.')) error_at(loc, NULL, "This must be a whole number");
    else if (counts && (i ? r->max_minus : r->min_minus)) error_at(loc, NULL, "A length cannot be less than 0");
  }
  if (!r->min || !r->max) return;
  __int128 low = r->min_minus ? -(__int128)values[0] : (__int128)values[0], high = r->max_minus ? -(__int128)values[1] : (__int128)values[1];
  if (low > high) error_at(r->min_loc, NULL, "`min` is more than `max`, so nothing could be right");
}

static void check_route_input(const Route *r, const Input *in, bool in_path) {
  Type *t = in->type;
  if (has_error(t)) return;
  check_rules(in);
  if (is_text_input(plain(t))) return;
  Type *many = plain(t)->kind == TY_LIST ? plain(t)->item : NULL; // name=a&name=b
  if (is_upload(plain(t)) || (many && is_upload(many))) {
    if (in_path || r->is_socket || !strcmp(r->method, "GET")) error_at(in->loc, "Use an `api POST`, and a form with enctype=\"multipart/form-data\".", "A file cannot be sent in an address");
    return;
  }
  const Type *bad = not_for_json(t);
  if (bad) error_at(in->loc, is_union(bad) ? union_json_help(bad) : bad->kind == TY_BYTES ? "For a file from a form, use: photo: Upload. Its content is photo.bytes" : "Use values, lists, maps, classes and enums.", "An input cannot be `%s`", bad->name);
  else if (in_path) error_at(in->loc, "Use bool, int, float, decimal, string, or an enum without data.", "`%s` is in the path, so it cannot be `%s`", in->name, t->name);
  else if (many && is_text_input(many)) return;
  else if ((r->is_socket || !strcmp(r->method, "GET"))) error_at(in->loc, r->is_socket ? "Send it in a message, or use a simple value such as its id." : "Use an `api POST` that gets JSON.", "`%s` cannot be written in an address", t->name);
  else if (can_come_from_json(t, in->loc)) not_sent_company(t, in->loc);
}

// ---------- An api that gives `json` ----------

static bool has_spread(const Node *n) {
  for (int i = 0; i < n->item_count; i++) if (n->items[i]->kind == N_SPREAD) return true;
  return false;
}

// Objects and lists that are written here may hold values of different types. Everything else is a
// normal value with one type, so this does not make an "any" type.
static void check_answer_part(Node *n) {
  if ((n->kind == N_LIST || n->kind == N_MAP) && !has_spread(n)) { // with `...` it is a normal list or map
    for (int i = 0; i < n->item_count; i++) {
      Node *item = n->items[i];
      if (n->kind == N_LIST || i % 2) { check_answer_part(item); continue; }
      const char *name = item->kind == N_STRING && item->item_count == 1 && item->items[0]->kind == N_TEXT ? item->items[0]->name : NULL;
      for (int k = 0; name && k < i; k += 2) {
        const Node *other = n->items[k];
        if (other->kind == N_STRING && other->item_count == 1 && other->items[0]->kind == N_TEXT && !strcmp(other->items[0]->name, name)) {
          error_at(item->loc, NULL, "`%s` is in this object twice", name);
          break;
        }
      }
      Type *t = check_needed(item, NULL);
      if (!has_error(t) && t->kind != TY_STRING) error_at(item->loc, "Write the names in quotes, like: { \"text\": \"hello\" }", "A name in JSON is text, but this is `%s`", t->name);
    }
    n->type = &type_null; // it has no type of its own
    return;
  }
  Type *t = check_needed(n, NULL);
  const Type *bad = has_error(t) || t->kind == TY_NULL ? NULL : not_for_json(t);
  if (bad) error_at(n->loc, json_help(bad, "JSON can have values, lists, maps, classes and enums."), "`%s` cannot become JSON", bad->name);
}

static void check_answer(Node *statement) {
  Node *n = new_node(N_ANSWER, statement->a->loc);
  n->a = statement->a;
  n->type = &type_string;
  check_answer_part(n->a);
  statement->a = n;
}
