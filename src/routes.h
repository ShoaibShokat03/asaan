// asaan routes site.an: all addresses of a website, and who may use them. And asaan logs: what went wrong while it ran.
// A part of main.c.

static void put_cell(const char *s, size_t width) {
  size_t letters = 0;
  for (const char *c = s; *c; c++) letters += ((unsigned char)*c & 0xC0) != 0x80;
  fputs(s, stdout);
  for (; letters < width + 2; letters++) putchar(' ');
}

static const char *line_text(int pos) { return text_format("%s, line %d", files[file_of(pos)].name, line_of(pos)); }

static int show_routes(const Program *p) {
  enum { METHOD, ADDRESS, KIND, WHO, PLACE, COLUMNS };
  const char *(*rows)[COLUMNS] = mem(sizeof *rows * (size_t)(p->route_count + 1));
  size_t widths[COLUMNS] = {0};
  int count = 0, open = 0;
  for (int i = 0; i < p->route_count; i++) {
    const Route *r = p->routes[i];
    const Fn *fn = r->fn;
    if (r->special || r->task) continue; // only the queue visits the steps of a task. People start it with its action
    const char **row = rows[count++];
    row[METHOD] = r->is_socket ? "SOCKET" : r->is_call ? "CALL" : r->method;
    row[ADDRESS] = r->is_call ? text_format("%s()", fn->name) : r->path;
    row[KIND] = r->is_call ? r->fn->is_offline ? "offline fn" : "server fn" : r->is_socket ? "socket" : r->is_hook ? "webhook" : r->is_action ? "action" : r->tool ? "tool" : r->is_fixed ? "static page" : fn->is_page ? "page" : "api";
    row[WHO] = r->is_hook ? "only with its secret" : fn->role ? !strcmp(fn->role, MEMBER_ROLE) ? "members" : !strncmp(fn->role, MEMBER_ROLE, strlen(MEMBER_ROLE)) ? text_format("member \"%s\"", fn->role + strlen(MEMBER_ROLE)) : text_format("role \"%s\"", fn->role) : fn->needs_token ? "a token" : fn->needs_user ? "signed-in users" : "everybody";
    row[PLACE] = r->limit ? text_format("%s, limit %d in %d s", line_text(r->loc.pos), r->limit, r->limit_seconds) : line_text(r->loc.pos);
    for (int k = 0; k < p->step_count; k++) if (step_covers(p->steps[k], r)) row[PLACE] = text_format("%s, %s in %s", row[PLACE], p->steps[k]->fn->name, line_text(p->steps[k]->fn->loc.pos));
    for (const Group *g = r->group; g; g = g->outer) if (g->limit) row[PLACE] = text_format("%s, limit %d in %d s for the group", row[PLACE], g->limit, g->limit_seconds);
    open += !r->is_hook && !fn->needs_user;
    for (int k = 0; k < COLUMNS; k++) if (strlen(row[k]) > widths[k]) widths[k] = strlen(row[k]);
  }
  if (!count) return puts("This program has no pages and no apis"), 0;
  for (int i = 0; i < count; i++) {
    for (int k = 0; k < PLACE; k++) put_cell(rows[i][k], widths[k]);
    puts(rows[i][PLACE]);
  }
  printf("\n%d address%s. Everybody can use %d of them.\n", count, count == 1 ? "" : "es", open);
  return 0;
}

// For `asaan check`: what happens at each event.
static void show_events(const Program *p) {
  for (int i = 0; i < p->event_count; i++) {
    const Event *e = p->events[i];
    if (e->count) printf("%s%s:\n", i ? "" : "\n", e->fn->name);
    for (int k = 0; k < e->count; k++) {
      const char *does = strstr(e->on[k]->name, ": ");
      if (does) does += 2;
      printf("  %s%s%.*s%s\n", line_text(e->on[k]->loc.pos), does ? ", " : "", does ? (int)strcspn(does, "#") : 0, does ? does : "", e->on[k]->queue ? "" : ", now");
    }
  }
}

// ---------- asaan logs ----------

typedef struct { const char *when, *kind, *address, *place, *text; int times; long long most; } LogLine;

static char *cut(char **rest) {
  char *from = *rest, *end = strchr(from, '\t');
  if (end) *end = 0, *rest = end + 1; else *rest = from + strlen(from);
  return from;
}

// Each line of the file: when, error or slow, the address, the place in the code, milliseconds, and the text.
static int read_logs(const char *path, LogLine **all, int *cap, int count) {
  FILE *f = open_file(path, "rb");
  if (!f) return count;
  static char line[4096];
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    char *rest = text_copy(line, strlen(line));
    LogLine one = {.when = cut(&rest), .kind = cut(&rest), .address = cut(&rest), .place = cut(&rest), .times = 1};
    one.most = strtoll(cut(&rest), NULL, 10);
    one.text = rest;
    if (strcmp(one.kind, "error") && strcmp(one.kind, "slow")) continue;
    int same = 0;
    while (same < count && (strcmp((*all)[same].kind, one.kind) || strcmp((*all)[same].address, one.address) || strcmp((*all)[same].place, one.place) || strcmp((*all)[same].text, one.text))) same++;
    if (same < count) { // the newest is last
      one.times += (*all)[same].times;
      if ((*all)[same].most > one.most) one.most = (*all)[same].most;
      memmove(*all + same, *all + same + 1, sizeof **all * (size_t)(count - same - 1));
      (*all)[count - 1] = one;
    } else LIST_ADD(*all, count, *cap, one);
  }
  fclose(f);
  return count;
}

static int show_logs(const char *given) {
  const char *path = "app.log";
  if (given) {
    size_t n = strlen(given);
    if (n > 4 && !strcmp(given + n - 4, ".log")) path = given;
    else {
      size_t folder = n;
      while (folder && given[folder - 1] != '/' && given[folder - 1] != '\\') folder--;
      const char *beside = text_format("%.*sapp.log", (int)folder, given);
      if (file_exists(beside) || !file_exists(path)) path = beside;
    }
  }
  LogLine *all = NULL;
  int cap = 0, count = read_logs(text_format("%s.old", path), &all, &cap, 0);
  count = read_logs(path, &all, &cap, count);
  if (!count) return printf(file_exists(path) ? "Nothing went wrong\n" : "There is no file %s, so nothing went wrong yet. A website writes it in the folder where it was started\n", path), 0;
  int from = count > 40 ? count - 40 : 0;
  if (from) printf("%d older kinds of problems are in %s\n\n", from, path);
  for (int i = from; i < count; i++) {
    const LogLine *l = &all[i];
    bool slow = !strcmp(l->kind, "slow");
    printf("%s  %s", l->when, l->address);
    if (l->times > 1) printf("  %d times", l->times);
    if (slow) printf("\n  slow: %lld.%lld seconds\n\n", l->most / 1000, l->most % 1000 / 100);
    else printf("\n  %s%s%s\n\n", l->text, *l->place ? "\n  in " : "", l->place);
  }
  puts("The newest is last. Values of visitors are not in this file.");
  return 0;
}
