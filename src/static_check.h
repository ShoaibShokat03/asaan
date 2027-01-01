// Part of check.c: what a `static page` uses, also through its layout, views and functions. Everybody gets the same page, so
// nothing in it may be about one visitor. What changes by itself, such as the time, needs `every "10 minutes"`.
// runtime/static_page.h also makes the page for a request without a visitor, so a mistake here never shows private data.

static struct {
  const Route *page;
  const Node *first; // not a page, but the calls of this `first`: does one of them change something?
  const Node *live; // not a page, but the lines before the first part of a page with this `live` line
  bool changing; // look for what changes by itself. Else: for what is about a visitor, or does something
  Fn **seen;
  int count, cap;
} fixed;

static void look_fixed(const Node *n);

static void not_fixed(const Node *n, const char *what, bool changes) {
  if (fixed.live) {
    bool ai = !strcmp(what, "an answer of the AI");
    if (!ai && (changes || (n->kind != N_DB && n->kind != N_FILE && n->kind != N_QUEUE && n->kind != N_MORE))) return;
    error_at(n->loc, program->window_count ? "Do it in the function of a button, and only read in the `live` line." : "Put it in a `server fn`, and call that in `onMount` or in an event.", ai ? "This would ask the AI again after each change, because the page has `live`" : program->window_count ? "This would be done again after each change, because a `live` line calls it" : "This would be done again after each change, because the page has `live`");
    return;
  }
  if (fixed.first) {
    if (changes || fixed.count < 0 || (n->kind != N_DB && n->kind != N_FILE && n->kind != N_QUEUE && n->kind != N_MORE)) return;
    warn_at(fixed.first->loc, "Use `first` only for reading. To save, call one after the other.", "A call in this `first` changes something. The slower one may have saved too before it stops");
    fixed.count = -1; // one message is enough
    return;
  }
  if (changes != fixed.changing) return;
  if (changes) error_at(n->loc, "Say how long the page can stay the same, after `allow public`: every \"10 minutes\". Or make it a normal `page`.", "The static page \"%s\" uses %s, which changes by itself", fixed.page->path, what);
  else error_at(n->loc, "Everybody gets the same page. Leave this out of it (also out of the layout), or make it a normal `page`.", "The static page \"%s\" cannot use %s", fixed.page->path, what);
}

static void look_default(const Default *d) { if (d && d->value) look_fixed(d->value); }

static void look_fixed_fn(Fn *fn) {
  if (!fn || fn->is_event || fn->library) return;
  if (fixed.count < 0) return;
  for (int i = 0; i < fixed.count; i++) if (fixed.seen[i] == fn) return;
  LIST_ADD(fixed.seen, fixed.count, fixed.cap, fn);
  for (int i = 0; i < fn->input_count; i++) look_default(fn->inputs[i].fallback);
  look_fixed(fn->body);
  for (int i = 0; fn->class && !fn->is_private && i < program->class_count; i++) { // the same function in a child class
    Class *c = program->classes[i];
    for (int k = 0; k < c->method_count; k++) if (c->methods[k]->is_override && !strcmp(c->methods[k]->name, fn->name)) look_fixed_fn(c->methods[k]);
  }
}

static bool time_moves(const char *name) {
  static const char *const words[] = {"now", "today", "tomorrow", "yesterday", "secondsUntil", "minutesUntil", "hoursUntil", "daysUntil", "monthsUntil", "yearsUntil",
    "isToday", "isTomorrow", "isYesterday", "isPast", "isFuture", "ago"};
  for (size_t i = 0; i < sizeof words / sizeof *words; i++) if (!strcmp(words[i], name)) return true;
  return false;
}

static void look_fixed_here(const Node *n) {
  switch (n->kind) {
    case N_SERVER:
      if (!strcmp(n->name, "status") || !strcmp(n->name, "db_kind") || !strcmp(n->name, "server_port") || !strcmp(n->name, "server_system") || !strcmp(n->name, "server_version")) break;
      if (!strncmp(n->name, "server_", 7)) not_fixed(n, "a number about the running server", true);
      else if (!strncmp(n->name, "cookie_", 7)) not_fixed(n, "a cookie", false);
      else if (!strncmp(n->name, "visitor_", 8) || !strncmp(n->name, "request_", 8)) not_fixed(n, "something about the visitor", false);
      else if (!strcmp(n->name, "mistake") || !strncmp(n->name, "sent", 4)) not_fixed(n, "`mistake` or `sent`, because these are for the visitor who sent the form", false);
      else not_fixed(n, text_format("`%s`", !strcmp(n->name, "send_message") ? "messages.send" : n->name), false);
      break;
    case N_AUTH:
      if (n->op == AUTH_NEW_CODE) not_fixed(n, "a code for one person", false);
      else if (n->op != AUTH_HASH && n->op != AUTH_CODE_IMAGE) not_fixed(n, "the login of the visitor", false);
      break;
    case N_DB:
      if (n->op == DB_RUN || n->op == DB_INSERT || n->op == DB_UPDATE || n->op == DB_DELETE || n->op == DB_SAVE || n->op == DB_ADD || n->op == DB_INSERT_ALL || n->op == DB_RESTORE || n->op == DB_DELETE_FOREVER || n->op == DB_BACKUP || n->op == DB_TRANSACTION)
        not_fixed(n, "a change of the database, because the page is not made for each visit", false);
      break;
    case N_FILE:
      if (n->op == FILE_READ || n->op == FILE_READ_BYTES || n->op == FILE_EXISTS || n->op == FILE_LIST) not_fixed(n, "a file", true);
      else not_fixed(n, "a change of a file, because the page is not made for each visit", false);
      break;
    case N_CALL: if (n->data) not_fixed(n, "`dataTable`, because each visitor can search and sort in it", false); break;
    case N_HTTP: not_fixed(n, "another website", true); break;
    case N_QUEUE: not_fixed(n, "a job, because the page is not made for each visit", false); break;
    case N_MORE:
      if (n->op == MORE_EMAIL) not_fixed(n, "an email, because the page is not made for each visit", false);
      if (n->op == MORE_CACHE_GET) not_fixed(n, "`cache.get`", true);
      if (n->op == MORE_IN_LANGUAGE && n->args[0].value->type->kind == TY_INT) not_fixed(n, "the language of a user", true);
      if (n->op == MORE_RUN) not_fixed(n, "another program", true);
      if (n->op == MORE_IMAGE_READ || n->op == MORE_EXCEL_READ) not_fixed(n, "a file", true);
      break;
    case N_LIBRARY:
      if (!n->lib) break;
      if (!strcmp(n->lib->on, "time") && time_moves(n->lib->name)) not_fixed(n, "the time", true);
      if (!strcmp(n->lib->on, "zip") || !strcmp(n->lib->on, "excel") || !strcmp(n->lib->on, "word") || !strcmp(n->lib->on, "pdf")) not_fixed(n, "a file", true);
      if (!strcmp(n->lib->on, "random")) not_fixed(n, "something random", true);
      if (!strcmp(n->lib->on, "sock")) not_fixed(n, "another computer", true);
      break;
    default: break;
  }
}

static void look_fixed(const Node *n) {
  if (!n || n->kind == N_LOCAL_FN || n->kind == N_WATCH) return; // these run in the browser, or when they are called
  if (n->fn && n->fn->is_event) return;
  look_fixed_here(n);
  look_fixed(n->a), look_fixed(n->b), look_fixed(n->c), look_fixed(n->by);
  for (int i = 0; i < n->item_count; i++) look_fixed(n->items[i]);
  for (int i = 0; i < n->arg_count; i++) look_fixed(n->args[i].value);
  for (int i = 0; i < n->arm_count; i++) {
    const Arm *arm = &n->arms[i];
    look_fixed(arm->test), look_fixed(arm->guard), look_fixed(arm->body);
    for (int k = 0; k < arm->value_count; k++) look_fixed(arm->values[k]);
  }
  for (int i = 0; n->kind == N_NEW && n->class && i < n->class->field_count; i++) if (n->class->fields[i]->is_private) look_default(n->class->fields[i]->fallback);
  if (n->fn && n->fn->needs_user) not_fixed(n, text_format("`%s`, because it is for a user who is signed in", n->fn->name), false);
  else if (n->fn && !strcmp(files[file_of(n->fn->loc.pos)].name, OWN_FOLDER "markdown" LANG_EXT)) {
    if (strcmp(n->fn->name, "toHtml")) not_fixed(n, "a file", true);
  } else if (n->fn && !strcmp(files[file_of(n->fn->loc.pos)].name, OWN_FOLDER "video" LANG_EXT)) not_fixed(n, "a file", true);
  else if (n->fn && !strcmp(files[file_of(n->fn->loc.pos)].name, OWN_FOLDER "ai" LANG_EXT)) not_fixed(n, "an answer of the AI", true);
  else look_fixed_fn(n->fn);
}

static void check_firsts(void) {
  memset(&fixed, 0, sizeof fixed);
  for (int i = 0; !error_count && i < first_count; i++) {
    fixed.first = firsts[i];
    fixed.count = 0;
    for (int k = 0; k < firsts[i]->item_count; k++) look_fixed(firsts[i]->items[k]);
  }
  firsts = NULL, first_count = first_cap = 0; // their memory ends with this program
}

static void check_static_pages(void) {
  memset(&fixed, 0, sizeof fixed); // its memory ended with the last program
  if (error_count) return;
  for (int turn = 0; turn < 2; turn++) { // first what no static page may use, then what needs `every`
    fixed.changing = turn;
    fixed.count = 0; // each function is looked at once, so there is one message for each mistake
    for (int i = 0; i < program->route_count; i++) {
      Route *r = program->routes[i];
      if (!r->is_fixed || (turn && r->renew)) continue;
      fixed.page = r;
      look_fixed_fn(r->fn);
      for (int k = 0; k < program->route_count; k++) if (program->routes[k]->special == ROUTE_LAYOUT) look_fixed_fn(program->routes[k]->fn);
    }
  }
}

// ---------- live orders = try await db.all<Order>() ----------

static const Fn *live_page;

static bool reads_user(const Node *n) {
  if (!n) return false;
  if (n->kind == N_NAME && n->var && n->var == live_page->user_var) return true;
  bool found = reads_user(n->a) || reads_user(n->b) || reads_user(n->c);
  for (int i = 0; i < n->item_count && !found; i++) found = reads_user(n->items[i]);
  for (int i = 0; i < n->arg_count && !found; i++) found = reads_user(n->args[i].value);
  return found;
}

static bool can_follow(const Type *t) {
  if (t->kind == TY_OPTIONAL || t->kind == TY_LIST) t = t->item;
  if (t->kind == TY_ENUM) return true;
  return t->kind == TY_INT || t->kind == TY_FLOAT || t->kind == TY_DECIMAL || t->kind == TY_BOOL || t->kind == TY_STRING || t->kind == TY_TIME;
}

// Which `state` does a `live` line use, also through a `let` or `computed` before it?
static void look_live(const Node *n) {
  if (!n) return;
  for (int i = 0; n->kind == N_NAME && n->var && i < live_page->body->item_count; i++) {
    const Node *made = live_page->body->items[i];
    if (made->kind != N_LET || made->var != n->var || n->var->followed) continue;
    if (made->op == LET_STATE) {
      if (!can_follow(n->var->type)) error_at(n->loc, "Use a number, a text, a time, true or false, a choice of an enum, or a list of these.", "A `live` line cannot follow `%s`, because it is a `%s`", n->name, n->var->type->name);
      if (reads_user(made->a)) error_at(made->loc, "Use `user` in the `live` line itself.", "A visitor can change `%s` in their browser, so it cannot say who they are", n->name);
      n->var->followed = true;
    } else if (made->op == LET_COMPUTED && made->b) error_at(n->loc, "Ask for it in the `live` line itself.", "A `live` line cannot follow a `computed` with `await`");
    else look_live(made->a);
  }
  look_live(n->a), look_live(n->b), look_live(n->c), look_live(n->by), look_live(n->company), look_live(n->link);
  for (int i = 0; i < n->item_count; i++) look_live(n->items[i]);
  for (int i = 0; i < n->arg_count; i++) look_live(n->args[i].value);
  for (int i = 0; i < n->arm_count; i++) look_live(n->arms[i].test), look_live(n->arms[i].guard), look_live(n->arms[i].body);
}

// Do the lines before the first part surely give the same to everybody who sends the same inputs? Then one run is enough for all
// open pages, see live.h. This is a list of what is allowed: what it does not know is run for each visitor. A mistake here would
// show the rows of one person to another one, so in doubt it says no.
static bool same_fn(Fn *fn);
static bool same_for_all(const Node *n) {
  if (!n) return true;
  switch (n->kind) {
    case N_INT: case N_FLOAT: case N_BOOL: case N_NULL: case N_TEXT: case N_STRING: case N_NEGATE: case N_NOT: case N_BINARY: case N_IF: case N_IS: case N_LIST: case N_MAP:
    case N_FIELD: case N_INDEX: case N_SAFE: case N_TEMP: case N_CONVERT: case N_DEFAULT: case N_RULED: case N_CHOICE: case N_TRY: case N_CATCH: case N_MATCH: case N_AWAIT:
    case N_SQL: case N_ALL: case N_SPREAD: case N_NEW_SET: case N_MANY: case N_WITH: case N_LET_GROUP: case N_BLOCK: case N_LET: case N_EXPR: case N_WHILE: case N_FOR: case N_BREAK:
    case N_CONTINUE: case N_RETURN: case N_FAIL: case N_TRY_BLOCK: case N_TRANSLATE: break; // the language is a part of what they send
    case N_NAME: if (n->var && n->var->owner && n->var == n->var->owner->user_var) return false; break;
    case N_SET: if (!n->b || n->b->kind != N_NAME || !n->b->var || !n->b->var->owner) return false; break;
    case N_CALL: case N_METHOD:
      if (n->data || n->is_unsafe || (n->kind == N_CALL && !n->fn && n->builtin != B_DIV && n->builtin != B_TO_INT && n->builtin != B_TO_FLOAT && n->builtin != B_TO_DECIMAL)) return false;
      break;
    case N_LAMBDA: if (!n->fn || n->fn->is_event || !same_for_all(n->fn->body)) return false; break;
    case N_NEW:
      for (int i = 0; n->class && i < n->class->field_count; i++) if (n->class->fields[i]->fallback && !same_for_all(n->class->fields[i]->fallback->value)) return false;
      break;
    case N_DB:
      if (n->company || (n->op != DB_ALL && n->op != DB_ONE && n->op != DB_COUNT && n->op != DB_SUM && n->op != DB_EXISTS && n->op != DB_AVERAGE && n->op != DB_MIN && n->op != DB_MAX)) return false;
      break;
    case N_LIBRARY: {
      static const char *const known[] = {"string", "list", "map", "set", "int", "float", "decimal", "math", "time"};
      bool found = false;
      for (size_t i = 0; n->lib && i < sizeof known / sizeof *known; i++) found |= !strcmp(n->lib->on, known[i]);
      if (!found) return false;
      break;
    }
    default: return false;
  }
  if (n->fn && n->kind != N_LAMBDA && !same_fn(n->fn)) return false;
  if (!same_for_all(n->a) || !same_for_all(n->b) || !same_for_all(n->c) || !same_for_all(n->by) || !same_for_all(n->link)) return false;
  for (int i = 0; i < n->item_count; i++) if (!same_for_all(n->items[i])) return false;
  for (int i = 0; i < n->arg_count; i++) if (!same_for_all(n->args[i].value)) return false;
  for (int i = 0; i < n->arm_count; i++) {
    const Arm *arm = &n->arms[i];
    if (!same_for_all(arm->test) || !same_for_all(arm->guard) || !same_for_all(arm->body)) return false;
    for (int k = 0; k < arm->value_count; k++) if (!same_for_all(arm->values[k])) return false;
  }
  return true;
}

static bool same_fn(Fn *fn) {
  if (fn->library || fn->is_event || fn->needs_user || fn->user_var || fn->is_server || !strncmp(files[file_of(fn->loc.pos)].name, OWN_FOLDER, sizeof OWN_FOLDER - 1)) return false;
  for (int i = 0; i < fixed.count; i++) if (fixed.seen[i] == fn) return true; // it is looked at already
  LIST_ADD(fixed.seen, fixed.count, fixed.cap, fn);
  for (int i = 0; i < fn->input_count; i++) if (fn->inputs[i].fallback && !same_for_all(fn->inputs[i].fallback->value)) return false;
  if (fn->class && !fn->is_private) for (int i = 0; i < program->class_count; i++) { // the same function in a child class
    const Class *c = program->classes[i];
    for (int k = 0; k < c->method_count; k++) if (c->methods[k]->is_override && !strcmp(c->methods[k]->name, fn->name)) return false;
  }
  return fn->body && same_for_all(fn->body);
}

static void check_live_pages(void) {
  memset(&fixed, 0, sizeof fixed);
  if (error_count) return;
  for (int i = 0; i < program->window_count; i++) for (int k = 0; k < program->windows[i]->body->item_count; k++) {
    const Node *n = program->windows[i]->body->items[k];
    if (n->kind != N_LET || !n->is_live) continue;
    fixed.live = n, fixed.count = 0;
    look_fixed(n->a);
  }
  fixed.live = NULL;
  for (int i = 0; i < program->route_count; i++) {
    const Fn *fn = program->routes[i]->fn;
    int count = 0, first = fn->is_page && (!program->routes[i]->special || fn->is_layout) ? first_part(fn) : 0;
    live_page = fn;
    fixed.live = NULL;
    for (int k = 0; k < first; k++) {
      const Node *n = fn->body->items[k];
      if (!n->is_live) continue;
      if (!fixed.live) fixed.live = n;
      if (++count == 17) error_at(n->loc, "Put values together in a class, and get them with one function.", "A page can have at most 16 `live` lines");
      look_live(n->a);
    }
    fixed.count = 0;
    for (int k = 0; fixed.live && k < first; k++) look_fixed(fn->body->items[k]);
    bool same = fixed.live && !fn->needs_user && !fn->user_var && !program->step_count && !company_field();
    fixed.count = 0;
    for (int k = 0; same && k < first; k++) same = same_for_all(fn->body->items[k]);
    program->routes[i]->fn->is_shared = same;
  }
  fixed.live = NULL;
}
