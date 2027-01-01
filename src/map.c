// asaan map shop.an: the whole project in a few lines, with file and line. asaan map shop.an total: where it is used.
// For people in a new project, and for AI tools, so that they do not read every file.
#include "editor.h"
#include "tools.h"
#include <stdlib.h>
#include <string.h>

typedef struct { Loc loc; const char *name, *text; int file, line, number; bool is_test; } Made; // one thing at the top of a file
static Made *made;
static int made_count, made_cap;

static bool is_ours(Loc loc) { return loc.len && files[file_of(loc.pos)].name[0] != '<' && !in_package(file_of(loc.pos)); }

static void add(Loc loc, const char *name, const char *text) {
  if (!is_ours(loc) || strchr(name, '$')) return;
  LIST_ADD(made, made_count, made_cap, ((Made){loc, name, text, file_of(loc.pos), line_of(loc.pos), made_count, false}));
}

// At most `most` bytes, and never half a letter.
static const char *cut_text(const char *text, size_t most) {
  size_t n = strlen(text);
  if (n <= most) return text;
  while (most && ((unsigned char)text[most] & 0xC0) == 0x80) most--;
  return text_format("%.*s...", (int)most, text);
}

static const char *inputs_of(const Fn *fn) {
  Buf b = {0};
  buf_text(&b, "(");
  int shown = 0;
  for (int i = fn->of_enum || fn->on; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    if (in->is_look || !in->type) continue;
    buf_format(&b, "%s%s%s: %s%s", shown++ ? ", " : "", in->is_rest ? "..." : "", in->name, in->is_rest && in->type->item ? in->type->item->name : in->type->name, in->fallback ? " = ..." : "");
  }
  buf_text(&b, ")");
  return b.data;
}

static const char *result_of(const Fn *fn) {
  return text_format("%s%s%s", fn->gives_json ? ": json" : fn->result && fn->result->kind != TY_NOTHING ? ": " : "", !fn->gives_json && fn->result && fn->result->kind != TY_NOTHING ? fn->result->name : "", fn->fails ? " fails" : "");
}

static const char *who(const Route *r) {
  const Fn *fn = r->fn;
  if (r->is_hook) return "only with its secret";
  const char *limit = r->limit ? text_format(" limit %d in %d s", r->limit, r->limit_seconds) : "";
  if (fn->role) return text_format("allow %s%s", allow_text(fn->role), limit);
  return text_format("allow %s%s", fn->needs_token ? "token" : fn->needs_user ? "user" : "public", limit);
}

static const Route *steps_of(const Program *p, const char *task) {
  for (int i = 0; task && i < p->route_count; i++)
    if (p->routes[i]->task && !strcmp(p->routes[i]->task, task)) return p->routes[i];
  return NULL;
}

static void add_route(const Program *p, const Route *r) {
  const Fn *fn = r->fn;
  if (r->special || r->task) return;
  const char *in = inputs_of(fn), *does = r->about ? text_format("  \"%s\"", cut_text(r->about, 80)) : "";
  if (r->is_call) return add(r->loc, fn->name, text_format("server fn %s%s%s  %s", fn->name, in, result_of(fn), who(r)));
  if (r->tool) {
    const Route *task = r->is_action ? steps_of(p, r->tool) : NULL;
    const char *goal = task && task->turns && r->about ? strchr(r->about, ':') : NULL;
    if (goal) { // ai.agent("Buyer", goal: "...")
      const char *name = text_copy(r->about, (size_t)(goal - r->about));
      return add(r->loc, name, text_format("ai.%s \"%s\"  %s  \"%s\"", task->is_team ? "team" : "agent", name, who(r), cut_text(goal + 2, 80)));
    }
    const char *starts = !task ? "" : task->when_row ? text_format(" when row %s", task->when_row) : task->when_file ? " when file" : task->is_timed ? " every" : "";
    return add(r->loc, r->tool, text_format("%s %s%s%s%s  %s%s", task ? task->turns ? "agent" : "task" : r->is_action ? "action" : "tool", r->tool, in, task ? "" : result_of(fn), starts, who(r), does));
  }
  const char *kind = r->is_socket ? "socket" : r->is_hook ? "webhook" : r->is_fixed ? "static page" : fn->is_page ? "page" : text_format("api %s", r->method);
  add(r->loc, r->path ? r->path : "", text_format("%s \"%s\" %s%s  %s", kind, r->path ? r->path : "", in, fn->is_page || r->is_socket || r->is_hook ? "" : result_of(fn), who(r)));
}

static void add_class(const Class *c) {
  if (c->is_many) return;
  Buf b = {0};
  buf_format(&b, "%s%s %s", c->is_exported ? "export " : "", c->is_interface ? "interface" : c->is_error ? "error" : c->is_struct ? "struct" : c->is_handle ? "handle" : "class", c->name);
  for (int i = 0; i < c->param_count; i++) buf_format(&b, "%s%s%s", i ? ", " : "<", c->params[i].name, i + 1 == c->param_count ? ">" : "");
  if (c->parent && !c->is_error) buf_format(&b, " extends %s", c->parent->name);
  buf_text(&b, " { ");
  int shown = 0;
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (c->parent && f->class && f->class != c) continue; // it stands in the parent
    buf_format(&b, "%s%s%s: %s", shown++ ? ", " : "", f->is_secret ? "secret " : f->is_private ? "private " : "", f->name, f->type ? f->type->name : "?");
  }
  for (int i = 0; i < c->method_count; i++)
    if (!c->methods[i]->is_private && c->methods[i]->class == c) buf_format(&b, "%s%s%s%s", shown++ ? ", " : "", c->methods[i]->name, c->methods[i]->is_getter ? "" : inputs_of(c->methods[i]), result_of(c->methods[i]));
  buf_text(&b, shown ? " }" : "}");
  add(c->loc, c->name, b.data);
}

static void add_table(const Table *t) {
  Buf b = {0};
  buf_format(&b, "%stable %s of %s", t->is_exported ? "export " : "", t->name, t->class_name.name);
  for (int i = 0; i < t->field_count; i++) {
    const TableField *f = &t->fields[i];
    if (!strcmp(f->name, "id")) continue;
    if (f->is_owner) buf_format(&b, ", %s: %s", f->name, f->is_company ? "company" : "owner");
    else if (f->is_member) buf_format(&b, ", %s: member", f->name);
    else if (f->references) buf_format(&b, ", %s: references %s", f->name, f->references);
    else if (f->is_unique) buf_format(&b, ", %s: unique", f->name);
  }
  buf_format(&b, "%s%s", t->trash ? ", trash" : "", t->history ? ", history" : "");
  add(t->loc, t->name, b.data);
}

static void add_fn(const Fn *fn) {
  if (fn->is_loose || fn->is_test_data || fn->is_change || fn->is_test || fn->is_short || fn->owner || fn->copy || fn->is_server || fn->is_page || fn->is_api || !fn->loc.len || !fn->name) return;
  const char *kind = fn->queue ? "job" : fn->event ? "event" : fn->is_async ? "async fn" : "fn", *name = fn->name;
  if (fn->on_event) kind = "on", name = fn->on_event;
  add(fn->loc, name, text_format("%s%s %s%s%s", fn->is_exported ? "export " : "", kind, name, fn->on_event ? "" : inputs_of(fn), fn->on_event || fn->event || fn->queue ? "" : result_of(fn)));
}

static int in_order(const void *a, const void *b) {
  const Made *x = a, *y = b;
  return x->file != y->file ? x->file - y->file : x->loc.pos != y->loc.pos ? x->loc.pos - y->loc.pos : x->number - y->number;
}

static void collect(const Program *p) {
  made = NULL, made_count = made_cap = 0;
  for (int i = 0; i < p->route_count; i++) add_route(p, p->routes[i]);
  for (int i = 0; i < p->ai_app_count; i++) if (p->ai_apps[i].loc.len) {
    const char *use = p->ai_apps[i].use;
    add(p->ai_apps[i].loc, p->ai_apps[i].no_name ? "ai.config" : p->ai_apps[i].name, text_format("ai.config%s%s%s%s", p->ai_apps[i].no_name ? "" : text_format(" \"%s\"", p->ai_apps[i].name), use ? "  use " : "", use ? use : "", ""));
  }
  for (int i = 0; i < p->table_count; i++) add_table(p->tables[i]);
  for (int i = 0; i < p->class_count; i++) if (!p->classes[i]->copy) add_class(p->classes[i]);
  for (int i = 0; i < p->generic_class_count; i++) add_class(p->generic_classes[i]);
  for (int i = 0; i < p->enum_count; i++) {
    Buf b = {0};
    buf_format(&b, "%senum %s { ", p->enums[i]->is_exported ? "export " : "", p->enums[i]->name);
    for (int k = 0; k < p->enums[i]->choice_count; k++) buf_format(&b, "%s%s", k ? ", " : "", p->enums[i]->choices[k].name);
    buf_text(&b, " }");
    add(p->enums[i]->loc, p->enums[i]->name, b.data);
  }
  for (int i = 0; i < p->alias_count; i++) add(p->aliases[i]->loc, p->aliases[i]->name, text_format("%stype %s", p->aliases[i]->is_exported ? "export " : "", p->aliases[i]->name));
  for (int i = 0; i < p->constant_count; i++) add(p->constants[i]->loc, p->constants[i]->name, text_format("%sconst %s", p->constants[i]->is_exported ? "export " : "", p->constants[i]->name));
  for (int i = 0; i < p->fn_count; i++) add_fn(p->fns[i]);
  for (int i = 0; i < p->generic_fn_count; i++) add_fn(p->generic_fns[i]);
  for (int i = 0; i < p->view_count; i++) {
    const Fn *v = p->views[i];
    if (!v->is_place && !v->copy) add(v->loc, v->name, text_format("%s%s %s%s", v->is_exported ? "export " : "", v->is_layout ? "layout" : v->is_screen ? "screen" : v->is_window ? "window" : "view", v->name, inputs_of(v)));
  }
  for (int i = 0; i < p->test_count; i++) {
    int before = made_count;
    add(p->tests[i]->loc, "", text_format("test \"%s\"", cut_text(p->tests[i]->name, 60)));
    if (made_count > before) made[before].is_test = true;
  }
  qsort(made, (size_t)made_count, sizeof *made, in_order);
  int n = 0;
  for (int i = 0; i < made_count; i++) // one place can have made several things for the compiler
    if (!n || made[n - 1].loc.pos != made[i].loc.pos) made[n++] = made[i];
  made_count = n;
}

static const char *file_name(int file) { return files[file].name; }

static int show_all(void) {
  int last = -1, tests = 0, shown = 0;
  const char *example = "name";
  for (int i = 0; i < made_count; i++) {
    if (made[i].is_test) { tests++; continue; }
    if (made[i].file != last) printf("%s%s\n", last < 0 ? "" : "\n", file_name(made[i].file));
    last = made[i].file;
    if (!shown++ || !strcmp(example, "name")) if (made[i].name[0] && made[i].name[0] != '/') example = made[i].name;
    printf("  %-5d %s\n", made[i].line, cut_text(made[i].text, 400));
  }
  if (!shown) puts("Nothing here has a name yet: no page, table, class or function");
  else printf("\n%d in all, and %d test%s. Where one is used: " LANG " map %s %s\n", shown, tests, tests == 1 ? "" : "s", file_name(0), example);
  return 0;
}

// ---------- Where is it used? ----------

typedef struct { int file, line; const char *in; } Use;
static Use *uses;
static int use_count, use_cap;

static void add_use(Loc at) {
  if (!is_ours(at)) return;
  Use u = {file_of(at.pos), line_of(at.pos), ""};
  for (int i = 0; i < made_count; i++)
    if (made[i].file == u.file && made[i].loc.pos <= at.pos) u.in = made[i].text;
  LIST_ADD(uses, use_count, use_cap, u);
}

static int by_place(const void *a, const void *b) {
  const Use *x = a, *y = b;
  return x->file != y->file ? x->file - y->file : x->line - y->line;
}

static const int *wanted_at; // where the fields and functions of classes were made
static int wanted_count;
static void member_use(Loc at, Loc from) {
  for (int i = 0; i < wanted_count; i++)
    if (from.len && from.pos == wanted_at[i] && at.pos != from.pos) add_use(at);
}

// The words of a file, also inside the { } of a text. `total: 5` and `order.total` are something else than the function `total`.
static void words_in(int start, int end, bool inside, const char *name, int not_at) {
  int count = 0;
  Token *t = lex(start, end, inside, &count);
  for (int i = 0; i < count; i++) {
    if (t[i].kind == T_NAME && t[i].loc.pos != not_at && !strcmp(t[i].text, name) && !(i && t[i - 1].kind == '.') && !(i + 1 < count && t[i + 1].kind == ':')) add_use(t[i].loc);
    for (int k = 0; k < t[i].part_count; k++) if (!t[i].parts[k].text) words_in(t[i].parts[k].start, t[i].parts[k].end, true, name, not_at);
  }
}

static void find_words(const Program *p, const Made *m) {
  for (int file = 0; file < file_count; file++) {
    const char *name = file == m->file ? m->name : NULL;
    for (int i = 0; !name && i < p->import_count; i++)
      if (p->imports[i].file == file && p->imports[i].from == m->file && !strcmp(p->imports[i].own, m->name)) name = p->imports[i].name;
    if (name && files[file].name[0] != '<' && !in_package(file)) words_in(files[file].start, files[file].end, false, name, file == m->file ? m->loc.pos : -1);
  }
}

static void show_uses(void) {
  qsort(uses, (size_t)use_count, sizeof *uses, by_place);
  int n = 0;
  for (int i = 0; i < use_count; i++)
    if (!n || uses[n - 1].file != uses[i].file || uses[n - 1].line != uses[i].line) uses[n++] = uses[i];
  if (!n) { puts("  Not used in this program"); return; }
  printf("  Used in %d line%s:\n", n, n == 1 ? "" : "s");
  for (int i = 0; i < n && i < 200; i++) {
    const char *in = uses[i].in;
    printf("  %s:%d", file_name(uses[i].file), uses[i].line);
    size_t len = strncmp(in, "test ", 5) ? strcspn(in, "({,") : strlen(in);
    while (len && in[len - 1] == ' ') len--;
    if (len) printf("  in %.*s", (int)len, in);
    puts("");
  }
  if (n > 200) printf("  and %d more\n", n - 200);
}

static bool same_name(const char *a, const char *b) { return !strcmp(a, b); }

static bool show_member(Program *p, const char *of, const char *name) {
  bool any = false;
  for (int i = 0; i < p->class_count + p->generic_class_count; i++) {
    const Class *c = i < p->class_count ? p->classes[i] : p->generic_classes[i - p->class_count];
    if (c->copy || !is_ours(c->loc) || (of && !same_name(c->name, of))) continue;
    for (int k = 0; k < c->field_count + c->method_count; k++) {
      const Field *f = k < c->field_count ? c->fields[k] : NULL;
      const Fn *m = f ? NULL : c->methods[k - c->field_count];
      if (!same_name(f ? f->name : m->name, name) || (f ? f->class && f->class != c && !of : m->class != c && !of)) continue;
      Loc loc = f ? f->loc : m->loc;
      printf("%s%s:%d  %s.%s%s\n", any ? "\n" : "", file_name(file_of(loc.pos)), line_of(loc.pos), c->name, name, f ? text_format(": %s", f->type ? f->type->name : "?") : text_format("%s%s", inputs_of(m), result_of(m)));
      any = true, use_count = 0, wanted_at = &loc.pos, wanted_count = 1;
      editor_uses(p, member_use);
      show_uses();
    }
  }
  return any;
}

int show_map(Program *p, const char *name) {
  collect(p);
  if (!name) return show_all();
  const char *dot = name[0] == '/' ? NULL : strchr(name, '.');
  bool any = false;
  for (int i = 0; i < made_count; i++) {
    if (made[i].is_test || !same_name(made[i].name, name)) continue;
    printf("%s%s:%d  %s\n", any ? "\n" : "", file_name(made[i].file), made[i].line, made[i].text);
    any = true, use_count = 0;
    if (name[0] != '/') find_words(p, &made[i]), show_uses();
  }
  if (!any) any = show_member(p, dot ? text_copy(name, (size_t)(dot - name)) : NULL, dot ? dot + 1 : name);
  if (!any) return fprintf(stderr, "Nothing in this project has the name %s. See all names with: " LANG " map %s\n", name, file_name(0)), 1;
  return 0;
}
