// before "/admin/*" (request) { } and after. Part of check.c.

static const Fn *called_from_page(const Node *n) { // the first `server fn` in it, or NULL
  const Fn *found = NULL;
  if (!n) return NULL;
  if (n->kind == N_CALL && n->fn && n->fn->is_server) return n->fn;
  const Node *const parts[] = {n->a, n->b, n->c, n->by};
  for (int i = 0; i < 4 && !found; i++) found = called_from_page(parts[i]);
  for (int i = 0; i < n->item_count && !found; i++) found = called_from_page(n->items[i]);
  for (int i = 0; i < n->arg_count && !found; i++) found = called_from_page(n->args[i].value);
  for (int i = 0; i < n->arm_count && !found; i++) found = called_from_page(n->arms[i].body);
  return found || !n->fn || !(n->kind == N_LAMBDA || n->kind == N_LOCAL_FN) ? found : called_from_page(n->fn->body);
}

static void check_steps(void) {
  if (program->step_count && !program->route_count) error_at(program->steps[0]->fn->loc, "Add a page, like: page \"/\" () allow public { }", "`%s` needs a website", program->steps[0]->fn->name);
  for (int i = 0; i < program->step_count && !error_count; i++) {
    const Step *s = program->steps[i];
    bool any = false, all = s->path && !strcmp(s->path, "/*");
    for (int k = 0; k < program->route_count; k++) {
      const Route *r = program->routes[k];
      if (!step_covers(s, r)) continue;
      any = true;
      const Fn *call = s->fn->step == STEP_BEFORE && !all && r->fn->is_page ? called_from_page(r->fn->body) : NULL;
      if (call) warn_at(s->fn->loc, text_format("Check it in `%s` too. Only `before (request) { }` outside a group is also for each `server fn`.", call->name), "The page \"%s\" calls `%s`, and this `before` does not run for that call", r->path, call->name);
    }
    if (any || all) continue;
    const char *folder = s->path ? text_format("%spublic%.*s", main_folder ? main_folder : "", (int)strlen(s->path) - (strchr(s->path, '*') ? 2 : 0), s->path) : NULL;
    if (folder && file_exists(folder)) continue; // it is for files
    warn_at(s->fn->loc, "Look at the address again.", s->path ? "No page or api has the address \"%s\"" : "There is no page or api in the group of this step", s->path);
  }
}
