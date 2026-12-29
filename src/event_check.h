// event OrderPaid(order: Order), and on OrderPaid { }. Part of check.c.

typedef struct { const Fn *wanted; const Fn **seen; int count, cap; } EventWalk;

static bool leads_to(const Node *n, EventWalk *w);

static bool fn_leads_to(const Fn *fn, EventWalk *w) {
  if (!fn) return false;
  if (fn == w->wanted) return true;
  for (int i = 0; i < w->count; i++) if (w->seen[i] == fn) return false;
  LIST_ADD(w->seen, w->count, w->cap, fn);
  bool found = leads_to(fn->body, w);
  for (int i = 0; fn->class && i < program->class_count && !found; i++) { // the same function in a child, or in a class with this interface
    Class *c = program->classes[i];
    if (c == fn->class || !is_same_class(c, fn->class)) continue;
    for (int k = 0; k < c->method_count && !found; k++) if (!strcmp(c->methods[k]->name, fn->name)) found = fn_leads_to(c->methods[k], w);
  }
  return found;
}

static bool leads_to(const Node *n, EventWalk *w) {
  if (!n) return false;
  if (leads_to(n->a, w) || leads_to(n->b, w) || leads_to(n->c, w) || leads_to(n->by, w) || fn_leads_to(n->fn, w)) return true;
  for (int i = 0; i < n->item_count; i++) if (leads_to(n->items[i], w)) return true;
  for (int i = 0; i < n->arg_count; i++) if (leads_to(n->args[i].value, w)) return true;
  for (int i = 0; i < n->arm_count; i++) {
    const Arm *arm = &n->arms[i];
    if (leads_to(arm->test, w) || leads_to(arm->guard, w) || leads_to(arm->body, w)) return true;
  }
  return false;
}

static void check_events(void) {
  for (int i = 0; i < program->event_count && !error_count; i++) {
    const Event *e = program->events[i];
    if (!e->count) warn_at(e->fn->loc, text_format("Write what must happen: on %s { }", e->fn->name), "Nobody listens to the event `%s`", e->fn->name);
    for (int k = 0; k < e->count; k++) {
      EventWalk w = {.wanted = e->fn};
      if (fn_leads_to(e->on[k], &w)) error_at(e->on[k]->loc, text_format("Take `%s(...)` out of it, also out of the functions, jobs and events that it uses.", e->fn->name), "This makes `%s` happen again, so it would never end", e->fn->name);
    }
  }
}
