// One file can have a server and an app for phones: `page`, `api`, `server fn` ... beside `screen Main() { }`. Part of parser.c.
// These are two programs. The one for the phone must never have code, addresses or secrets of the server, so what only the
// server uses is taken out here, before anything is checked. `program_side` says which of the two is made now.

typedef struct { const char **names; int count, cap; } Names;

static bool has_name(const Names *all, const char *name) {
  const char *point = strrchr(name, '.'); // Box.square, string.shout
  for (int i = 0; i < all->count; i++) if (!strcmp(all->names[i], point ? point + 1 : name)) return true;
  return false;
}

static void add_name(Names *all, const char *name) {
  if (!name || has_name(all, name)) return;
  LIST_ADD(all->names, all->count, all->cap, name);
  for (int i = 0; i < program->import_count; i++) // import { total as shopTotal }
    if (!strcmp(program->imports[i].name, name) && strcmp(program->imports[i].own, name)) add_name(all, program->imports[i].own);
}

static bool on_phone; // are the names of the app read now?

// A job is put in the queue by the server.
static void no_job_call(const Node *n) {
  for (int i = 0; on_phone && n->kind == N_CALL && i < program->fn_count; i++) {
    const Fn *fn = program->fns[i];
    if (strcmp(fn->name, n->name) || !fn->queue) continue;
    if (fn->on_event) error_at(n->loc, text_format("Write `on %s now { }`, or let a `server fn` say that it happened.", fn->on_event), "`on %s` runs on the server, so a screen cannot start it", fn->on_event);
    else error_at(n->loc, "Make a `server fn` that puts it in the queue, and call that one.", "`%s` is a job of the server, so a screen cannot start it", n->name);
    return;
  }
}

static void add_names(Names *all, const Node *n) { // every name that this code uses
  if (!n) return;
  if (n->kind == N_CALL || n->kind == N_NAME || n->kind == N_METHOD || n->kind == N_FIELD || n->kind == N_NEW) add_name(all, n->name);
  no_job_call(n);
  add_names(all, n->a), add_names(all, n->b), add_names(all, n->c), add_names(all, n->by);
  for (int i = 0; i < n->item_count; i++) add_names(all, n->items[i]);
  for (int i = 0; i < n->arg_count; i++) add_names(all, n->args[i].value);
  for (int i = 0; i < n->arm_count; i++) {
    const Arm *arm = &n->arms[i];
    add_names(all, arm->test), add_names(all, arm->guard), add_names(all, arm->body);
    for (int k = 0; k < arm->value_count; k++) add_names(all, arm->values[k]);
  }
  if (n->fn) add_names(all, n->fn->body);
}

// The app never gets the code of a `server fn`. A default value is filled in by the app, so it must be a plain one.
static void plain_defaults(const Fn *fn) {
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    Names used = {0};
    if (in->fallback) add_names(&used, in->fallback->value);
    if (used.count) error_at(in->loc, "A screen calls it. So use a plain value, like: limit: int = 10. Or leave out the default value.", "The default value of `%s` belongs to the server", in->name);
  }
}

typedef struct { Fn **all; int count; } FnList;

// Marks each function that this side uses, also through other functions.
static void reach(Names *all, int side) {
  Program *p = program;
  for (bool more = true; more;) {
    more = false;
    FnList lists[] = {{p->fns, p->fn_count}, {p->generic_fns, p->generic_fn_count}, {p->views, p->view_count}};
    for (int k = 0; k < 3; k++)
      for (int i = 0; i < lists[k].count; i++) {
        Fn *fn = lists[k].all[i];
        if (fn->side & side || fn->is_window || (side == SIDE_APP && fn->queue) || !has_name(all, fn->name)) continue;
        fn->side |= side, more = true;
        if (side == SIDE_APP && fn->is_server) plain_defaults(fn);
        else add_names(all, fn->body);
      }
    for (int k = 0; k < p->class_count + p->generic_class_count; k++) {
      Class *c = k < p->class_count ? p->classes[k] : p->generic_classes[k - p->class_count];
      for (int i = 0; i < c->method_count; i++) {
        Fn *fn = c->methods[i];
        if (fn->side & side || !has_name(all, fn->name)) continue;
        fn->side |= side, more = true;
        add_names(all, fn->body);
      }
    }
  }
}

static bool uses_database(const Node *n) {
  if (!n) return false;
  if (n->kind == N_DB || uses_database(n->a) || uses_database(n->b) || uses_database(n->c)) return true;
  for (int i = 0; i < n->item_count; i++) if (uses_database(n->items[i])) return true;
  for (int i = 0; i < n->arg_count; i++) if (uses_database(n->args[i].value)) return true;
  for (int i = 0; i < n->arm_count; i++) if (uses_database(n->arms[i].body)) return true;
  return n->fn && uses_database(n->fn->body);
}

// Leaves out what only the other side uses. What nobody uses stays on the server, so that it is checked once.
static bool stays(const Fn *fn, bool app) { return app ? fn->side & SIDE_APP : fn->side != SIDE_APP; }

static int keep_fns(Fn **all, int count, bool app) {
  int kept = 0;
  for (int i = 0; i < count; i++) {
    if (stays(all[i], app)) all[kept++] = all[i];
    else LIST_ADD(program->others, program->other_count, program->other_cap, ((Import){.own = all[i]->name, .from = file_of(all[i]->loc.pos)}));
  }
  return kept;
}

static void choose_side(void) {
  Program *p = program;
  int screens = 0, servers = p->route_count + p->timed_count + p->change_count, kept = 0;
  for (int i = 0; i < p->window_count; i++) screens += p->windows[i]->is_screen;
  for (int i = 0; i < p->fn_count; i++) servers += p->fns[i]->queue != 0;
  for (int i = 0; i < p->table_count && !screens; i++)
    if (p->tables[i]->on_phone.len) fatal_at(p->tables[i]->on_phone, "Leave out `on phone`, or make a screen: screen Main() { }", "This program has no `screen`, so it has no phone");
  if (!screens && p->phone_job_count) fatal_at(p->phone_jobs[0]->loc, "Leave out `on phone`, or make a screen: screen Main() { }", "This program has no `screen`, so it has no phone");
  if (!screens && p->app_server) fatal_at(p->app_server_loc, "Leave it out. The pages of a website always ask their own server.", "`app.server` is only for phone apps");
  if (!screens) return;
  if (screens != p->window_count) {
    int i = 0;
    while (p->windows[i]->is_screen) i++;
    fatal_at(p->windows[i]->loc, "Write `screen` for a phone, or make two programs. What both need can be in files that they import.", "A program has `window` or `screen`, not both");
  }
  has_two_sides = servers > 0;
  bool app = !has_two_sides || program_side == SIDE_APP;
  if (p->test_data && !has_two_sides) fatal_at(p->test_data->loc, "Remove it.", "`testData` fills the database of a server, and this program has none");
  if (app) p->test_data = NULL;
  Names of_app = {0}, of_server = {0};
  on_phone = true;
  for (int i = 0; i < p->window_count; i++) add_names(&of_app, p->windows[i]->body);
  for (int i = 0; i < p->phone_job_count; i++) p->phone_jobs[i]->side = SIDE_APP, add_names(&of_app, p->phone_jobs[i]->body);
  if (p->login_screen) add_names(&of_app, p->login_screen);
  reach(&of_app, SIDE_APP);
  on_phone = false;
  if (has_two_sides) {
    for (int i = 0; i < p->route_count; i++) {
      Fn *parts[] = {p->routes[i]->fn, p->routes[i]->open, p->routes[i]->close};
      for (int k = 0; k < 3; k++) if (parts[k]) parts[k]->side |= SIDE_SERVER, add_names(&of_server, parts[k]->body);
    }
    for (int i = 0; i < p->timed_count; i++) add_names(&of_server, p->timed[i]->body);
    for (int i = 0; i < p->step_count; i++) add_names(&of_server, p->steps[i]->fn->body);
    for (int i = 0; i < p->change_count; i++) add_names(&of_server, p->changes[i]->body);
    for (int i = 0; i < p->test_count; i++) add_names(&of_server, p->tests[i]->body);
    for (int i = 0; i < p->fn_count; i++) if (p->fns[i]->queue || p->fns[i]->is_loose || p->fns[i]->is_test_data || !strcmp(p->fns[i]->name, "main")) p->fns[i]->side |= SIDE_SERVER, add_names(&of_server, p->fns[i]->body);
    reach(&of_server, SIDE_SERVER);
    p->fn_count = keep_fns(p->fns, p->fn_count, app);
    p->own_fn_count = keep_fns(p->own_fns, p->own_fn_count, app);
    p->generic_fn_count = keep_fns(p->generic_fns, p->generic_fn_count, app);
    for (int i = 0; i < p->window_count; i++) p->windows[i]->side = SIDE_APP;
    p->view_count = keep_fns(p->views, p->view_count, app);
    for (int k = 0; k < p->class_count; k++) { // a function of a class with a table of the other side
      Class *c = p->classes[k];
      int left = 0;
      for (int i = 0; i < c->method_count; i++) if (stays(c->methods[i], app) || !uses_database(c->methods[i]->body)) c->methods[left++] = c->methods[i];
      c->method_count = left;
    }
  }
  for (int i = 0; i < p->table_count; i++) {
    Table *t = p->tables[i];
    if (!t->on_phone.len && !has_two_sides) error_at(t->loc, text_format("Write it like: table %s of %s on phone { id: auto }", t->name, t->class_name.name), "The table `%s` must say that it is on the phone", t->name);
    if (t->on_phone.len && t->base_name.name) error_at(t->base_name.loc, "Leave out the part with `in`.", "A phone has one database of its own");
    if ((t->on_phone.len != 0) == app) p->tables[kept++] = t;
    else LIST_ADD(p->others, p->other_count, p->other_cap, ((Import){.name = t->class_name.name, .own = t->name, .from = file_of(t->loc.pos)}));
  }
  p->table_count = kept;
  phone_words = app;
  p->is_phone = app;
  if (!app) {
    p->window_count = 0, uses_window = false;
    p->app_window_loc.len = 0, p->app_icon = p->app_version = p->app_maker = p->app_id = p->app_color = NULL;
    p->app_update = NULL, uses_update = false, p->takes_shared = p->login_screen = NULL, p->shortcut_count = p->lock_after = p->phone_job_count = 0, p->phone_only_loc.len = 0;
    p->uses_db = p->table_count || p->change_count || p->database_count || p->connect_loc.len;
    return;
  }
  uses_window = uses_task = true;
  uses_web = p->uses_db = p->table_count > 0;
  p->uses_env = false;
  if (!has_two_sides) return;
  for (int i = 0; i < p->fn_count; i++) {
    Fn *fn = p->fns[i];
    if (!fn->is_server) continue;
    uses_calls = fn->is_remote = fn->fails = true;
    fn->needs_user = false, fn->role = NULL; // the server looks at that
    fn->body->item_count = 0;
  }
  p->route_count = p->step_count = p->timed_count = p->change_count = p->test_count = p->job_count = p->hook_count = p->offline_fn_count = p->offline_count = p->shared_count = p->style_count = p->theme_count = p->database_count = 0;
  p->connect_loc.len = p->theme_loc.len = p->single_page_loc.len = 0;
  p->has_app = p->single_page = false, p->app_install = NULL;
  kept = 0;
  for (int i = 0; i < p->constant_count; i++) if (p->constants[i]->value->kind != N_DATABASE) p->constants[kept++] = p->constants[i];
  p->constant_count = kept, kept = 0;
  for (int i = 0; i < p->app_count; i++) if (!strcmp(p->app[i].name, "APP_NAME")) p->app[kept++] = p->app[i];
  p->app_count = kept;
}

bool on_other_side(int from, const char *own) {
  for (int i = 0; i < program->other_count; i++) if (program->others[i].from == from && !strcmp(program->others[i].own, own)) return true;
  return false;
}

bool table_on_other_side(const char *class_name) {
  for (int i = 0; i < program->other_count; i++) if (program->others[i].name && !strcmp(program->others[i].name, class_name)) return true;
  return false;
}
