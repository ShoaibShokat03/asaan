// Part of check.c: form(signUp) { input(label: "Email", name: "email") }. The rules of the `server fn` stand once. Here they become
// what the browser can check by itself, and each field is compared with the input that it fills.

typedef struct Form {
  Node *part;      // the form
  Route *route;    // of its `server fn`, or NULL for form(to: ...)
  bool *seen;      // which inputs have a field
  bool is_get, not_known; // not_known: some fields are only known when the program runs
  Node *more;      // the text of `rules_`
  struct Form *outer;
} Form;
static Form *form_now;

static const char *const field_parts = " input textarea select radio checkboxes dateRange checkbox switch ";
static bool is_field(const char *part) { return strstr(field_parts, text_format(" %s ", part)) != NULL; }

static const char *form_word(const Node *n) {
  if (!n || n->kind != N_STRING || n->item_count > 1 || (n->item_count && n->items[0]->kind != N_TEXT)) return NULL;
  return n->item_count ? n->items[0]->name : "";
}

static Node *form_text(const char *text, Loc loc) {
  Node *n = new_node(N_STRING, loc), *part = new_node(N_TEXT, loc);
  part->name = text;
  n->items = mem(sizeof *n->items);
  n->items[n->item_count++] = part;
  return n;
}

static Arg *find_arg(const Node *n, const char *name) {
  for (int i = 0; i < n->arg_count; i++) if (n->args[i].name && !strcmp(n->args[i].name, name)) return &n->args[i];
  return NULL;
}

static void remove_arg(Node *n, const Arg *a) {
  int at = (int)(a - n->args);
  memmove(&n->args[at], &n->args[at + 1], sizeof *n->args * (size_t)(n->arg_count - at - 1));
  n->arg_count--;
}

static void add_flag(Node *n, const char *name) {
  if (find_arg(n, name)) return;
  Node *yes = new_node(N_BOOL, n->loc);
  yes->flag = true;
  add_arg(n, name, n->loc, yes);
}

static bool is_file(Type *t) { return is_upload(plain(t)) || (plain(t)->kind == TY_LIST && is_upload(plain(t)->item)); }

#include "form_more_check.h"

// Before the parts of the form are checked.
static void start_form(Node *n) {
  Form *f = mem(sizeof *f);
  *f = (Form){.part = n, .outer = form_now};
  form_now = f;
  Arg *method = find_arg(n, "method"), *again = find_arg(n, "rules_");
  if (again) { // this code is checked a second time
    f->more = again->value;
    const char *to = find_arg(n, "to") ? form_word(find_arg(n, "to")->value) : NULL;
    for (int i = 0; to && i < program->route_count; i++)
      if (program->routes[i]->is_call && !strcmp(to, text_format("/_an/call/%s", call_name(program->routes[i]->fn)))) f->route = program->routes[i], f->seen = mem(sizeof *f->seen * (size_t)(f->route->fn->input_count + 1));
    return;
  }
  f->is_get = method && form_word(method->value) && !strcmp(form_word(method->value), "get");
  Buf more = {0};
  form_flags(n, &more);
  Arg *first = n->arg_count && !n->args[0].name ? &n->args[0] : NULL;
  if (first) {
    const Node *name = first->value;
    Fn *fn = name->kind == N_NAME && !find_var(name->name) ? find_fn_to_use(name->name) : NULL;
    static const char *const help = "Write it like: form(save) { input(label: \"Name\", name: \"name\") button(\"Save\") }, with: server fn save(name: string) fails allow public { }";
    if (!fn || !fn->is_server) {
      if (name->kind == N_NAME && !fn && !find_var(name->name)) error_at(name->loc, did_you_mean(name->name, true), "There is no `server fn` called `%s`", name->name);
      else error_at(name->loc, fn ? text_format("Write `server` before it: server fn %s(...) allow public { }", fn->name) : help, "`form` needs a `server fn`, or: to: \"/address\"");
      f->not_known = true;
      remove_arg(n, first);
      add_arg(n, "to", n->loc, form_text("/", n->loc));
    } else {
      for (int i = 0; i < program->route_count; i++) if (program->routes[i]->fn == fn) f->route = program->routes[i];
      f->route->is_form = true;
      if (fn->is_offline) error_at(first->loc, text_format("Use inputs with `bind`, and: button(\"Save\", onClick: async () => { await %s(...) catch err { ... } })", fn->name), "A `form` cannot send an `offline fn`, because it also works without JavaScript, which has to keep the change");
      f->seen = mem(sizeof *f->seen * (size_t)(fn->input_count + 1));
      Loc loc = first->loc;
      bool has_files = false;
      for (int i = 0; i < fn->input_count; i++) has_files |= is_file(fn->inputs[i].type);
      static const char *const other[] = {"to", "method", "onSubmit"};
      for (int i = 0; i < 3; i++) if (find_arg(n, other[i])) error_at(find_arg(n, other[i])->loc, "Remove it.", "This form goes to `%s`, always with POST, so it needs no `%s`", fn->name, other[i]);
      f->is_get = false;
      first->name = "to";
      first->loc = loc;
      first->value = form_text(text_format("/_an/call/%s", call_name(fn)), name->loc);
      buf_text(&more, " data-an-form");
      if (has_files) buf_text(&more, " enctype=\"multipart/form-data\""), uses_form_more = true;
      uses_form = true;
    }
  } else for (int i = 0; i < 2; i++) {
    Arg *a = find_arg(n, i ? "onDone" : "done");
    if (a) error_at(a->loc, "Write it like: form(save, done: \"Saved\"), or use goTo(\"/thanks\") in the `api`.", "`%s` is only for a form that goes to a `server fn`", a->name);
  }
  f->more = form_text(more.len ? more.data : "", n->loc);
  add_arg(n, "rules_", n->loc, f->more);
}

static void end_form(void) {
  Form *f = form_now;
  form_now = f->outer;
  when_depth = 0;
  if (!f->route || f->not_known) return;
  const Fn *fn = f->route->fn;
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    if (f->seen[i] || in->fallback || in->type->kind == TY_OPTIONAL || has_error(in->type)) continue;
    const char *label = title_of_field(in->name);
    Type *t = in->type;
    const char *write = t->kind == TY_BOOL ? "checkbox" : t->kind == TY_ENUM ? "select" : t->kind == TY_LIST && !is_file(t) ? "checkboxes" : "input";
    error_at(f->part->loc, text_format("Add it: %s(label: \"%s\", name: \"%s\"%s). Or give it a normal value in `%s`.", write, label, in->name, strcmp(write, "checkboxes") ? "" : ", options: [\"One\", \"Two\"]", fn->name), "This form has no field for `%s`, and `%s` needs it", in->name, fn->name);
  }
}

static const char *limit_text(const char *digits, bool minus) { return text_format("%s%s", minus ? "-" : "", digits); }

// The words of `fill` and `keyboard`, and what the browser calls them.
static const char *browser_word(const char *list, const char *word) {
  for (const char *p = list; *p; p += strcspn(p, ";"), p += *p == ';') {
    size_t len = strcspn(p, "=;");
    if (strlen(word) != len || memcmp(p, word, len)) continue;
    p += len;
    return *p == '=' ? text_copy(p + 1, strcspn(p + 1, ";")) : word;
  }
  return NULL;
}

// fill: "email", keyboard: "number" and focus: true are the same on every visit, so they become plain HTML here.
static void fixed_settings(Node *n, Buf *more) {
  static const struct { const char *name, *html, *words; } all[] = {
    {"fill", "autocomplete", "on;off;name;email;username;phone=tel;address=street-address;city=address-level2;country=country-name;postcode=postal-code;birthday=bday;company=organization;code=one-time-code;password=current-password;new password=new-password;card=cc-number;"},
    {"keyboard", "inputmode", "text;number=numeric;decimal;phone=tel;email;url;search;none;"},
  };
  for (int i = 0; i < 2; i++) {
    Arg *a = find_arg(n, all[i].name);
    if (!a) continue;
    const char *word = form_word(a->value), *html = word ? browser_word(all[i].words, word) : NULL;
    if (!html) {
      Buf words = {0};
      for (const char *p = all[i].words; *p; p = strchr(p, ';') + 1) buf_format(&words, "%s%.*s", words.len ? ", " : "", (int)strcspn(p, "=;"), p);
      error_at(a->value->loc, text_format("Use one of these, in quotes: %s", words.data), word ? "`%s` cannot be \"%s\"" : "`%s` must be one of a few words", all[i].name, word);
    } else buf_format(more, " %s=\"%s\"", all[i].html, html);
    remove_arg(n, a);
  }
  Arg *a = find_arg(n, "focus");
  if (!a) return;
  if (a->value->kind != N_BOOL) error_at(a->value->loc, "Write: focus: true", "`focus` must be true or false");
  else if (a->value->flag) buf_text(more, " autofocus");
  remove_arg(n, a);
}

static const char *type_for(Type *t, const Rules *r, const Rules *own) {
  if (is_file(t)) return "file";
  if (is_number(t)) return "number";
  if (t->kind == TY_TIME) return "date";
  int text = r && r->text ? r->text : own ? own->text : 0;
  if (text == AN_RULE_URL) return "url";
  if (text == AN_RULE_PHONE) return "tel";
  if (text == AN_RULE_DATE) return "date";
  if (text == AN_RULE_TIME) return "time";
  if (r && r->same) return "password";
  return (r && r->email) || (own && own->email) ? "email" : "text";
}

static bool type_fits(Type *t, const char *type) {
  const char *fits = is_file(t) ? " file " : is_number(t) ? " number range text hidden tel " : t->kind == TY_TIME ? " date datetime text hidden "
                     : t->kind == TY_BOOL || t->kind == TY_LIST ? " hidden " : t->kind == TY_ENUM ? " text hidden search " : " text email password search tel url number date time color month week datetime hidden ";
  return strstr(fits, text_format(" %s ", type)) != NULL;
}

// What the browser checks by itself. The server checks all of it again.
static void rules_for_browser(Node *n, const Input *in, const char *type, Buf *more) {
  Type *t = plain(in->type);
  const Rules *all[2] = {in->rules, t->rules};
  bool wide = strcmp(n->name, "input") && strcmp(n->name, "textarea"), needs = !in->fallback && in->type->kind != TY_OPTIONAL;
  const char *min = NULL, *max = NULL, *step = NULL;
  const Rules *text = NULL;
  for (int i = 1; i >= 0; i--) {
    const Rules *r = all[i];
    if (!r) continue;
    if (r->min) min = limit_text(r->min, r->min_minus);
    if (r->max) max = limit_text(r->max, r->max_minus);
    if (r->email && in->type->kind != TY_OPTIONAL) needs = true;
    if (r->step) step = r->step;
    if (r->text) text = r;
    if (r->same) buf_format(more, " data-an-same=\"%s\"", r->same);
    if (r->only && type && !strcmp(type, "file")) {
      if (strcmp(r->only, "*")) {
        Buf ends = {0};
        for (const char *p = r->only; *p; p++) buf_format(&ends, "%c", *p == ' ' ? ',' : *p);
        buf_format(more, " accept=\"%s\"", ends.data);
      }
      long long most = r->max_bytes ? r->max_bytes : 5LL << 20;
      buf_format(more, " data-an-max=\"%lld\"", most);
      if (plain(in->type)->kind == TY_LIST) buf_text(more, " multiple");
    }
  }
  bool filled = min && strspn(min, "0") != strlen(min);
  if (t->kind == TY_STRING) needs = in->type->kind != TY_OPTIONAL && (filled || text || (all[0] && all[0]->email) || (all[1] && all[1]->email));
  if (t->kind == TY_LIST && !is_file(t)) needs = false; // a browser cannot ask for one of many boxes
  if (needs && t->kind != TY_BOOL && strcmp(n->name, "checkboxes") && t->kind != TY_LIST && !(type && !strcmp(type, "hidden"))) add_flag(n, "required");
  if (wide || (type && !strcmp(type, "hidden"))) return;
  if (t->kind == TY_STRING) {
    if (min && filled && strcmp(min, "1")) buf_format(more, " minlength=\"%s\"", min);
    if (max) buf_format(more, " maxlength=\"%s\"", max);
  } else if (is_number(t)) {
    if (min) buf_format(more, " min=\"%s\"", min);
    if (max) buf_format(more, " max=\"%s\"", max);
    buf_text(more, t->kind == TY_INT ? " step=\"1\"" : " step=\"any\"");
  }
  if (step) more->len -= t->kind == TY_INT ? 9 : 11, more->data[more->len] = 0, buf_format(more, " step=\"%s\"", step);
  if (!text) return;
  if (text->from) buf_format(more, " min=\"%s\"", text->from);
  if (text->until) buf_format(more, " max=\"%s\"", text->until);
  if (strcmp(n->name, "input")) return; // a textarea has no `pattern`
  if (text->text <= AN_RULE_LIKE) {
    char room[200];
    buf_text(more, " data-an-rule=\"This ");
    for (const char *p = an_rule_text(text->text, text->words, NULL, NULL, "\001", 1, room, sizeof room); *p; p++) buf_format(more, *p == '"' || *p == '&' || *p == '<' ? "&#%d;" : "%c", *p);
    buf_text(more, "\"");
  }
  if (text->text == AN_RULE_LETTERS) buf_text(more, " pattern=\"\\p{L}+\"");
  if (text->text == AN_RULE_DIGITS) buf_text(more, " pattern=\"[0-9]+\" inputmode=\"numeric\"");
  if (text->text == AN_RULE_PHONE) buf_text(more, " pattern=\"[+\\(]?[0-9][0-9 \\(\\)\\-.\\/]{4,}\"");
  if (text->text == AN_RULE_URL) buf_text(more, " pattern=\"https?:\\/\\/.+\" placeholder=\"https://\"");
  if (text->text == AN_RULE_LIKE) {
    if (!strpbrk(text->words, "\"&<")) buf_format(more, " data-an-like=\"%s\"", text->words), uses_form = uses_form_more = true;
    buf_text(more, " pattern=\"");
    for (const char *p = text->words; *p; p++) {
      if (*p == 'A') buf_text(more, "[A-Za-z]");
      else if (*p == '0') buf_text(more, "[0-9]");
      else if (*p == '"' || *p == '&' || *p == '<') buf_format(more, "&#%d;", *p);
      else if (strchr("^$\\.*+?()[]{}|/", *p)) buf_format(more, "\\%c", *p);
      else buf_format(more, "%c", *p);
    }
    buf_text(more, "\"");
  }
}

static void enum_options(Node *n, const Type *t, const Rules *r) {
  if (find_arg(n, "options")) return;
  if (r && r->text == AN_RULE_ONE) {
    Node *words = new_node(N_LIST, n->loc);
    words->items = mem(sizeof *words->items * (strlen(r->words) + 1));
    for (const char *p = r->words; *p; p += strcspn(p, "\n"), p += *p == '\n') words->items[words->item_count++] = form_text(text_copy(p, strcspn(p, "\n")), n->loc);
    add_arg(n, "options", n->loc, words);
    return;
  }
  if (!is_plain_enum(t)) return;
  Node *list = new_node(N_LIST, n->loc);
  list->items = mem(sizeof *list->items * (size_t)(t->choices->choice_count + 1));
  for (int i = 0; i < t->choices->choice_count; i++) list->items[list->item_count++] = form_text(t->choices->choices[i].name, n->loc);
  add_arg(n, "options", n->loc, list);
}

#include "pick_check.h"

// Before a field is checked.
static void check_field(Node *n) {
  Buf more = {0};
  Arg *typed = !strcmp(n->name, "input") ? find_arg(n, "type") : NULL, *named = find_arg(n, "name");
  const char *type = typed ? form_word(typed->value) : NULL, *name = named ? form_word(named->value) : NULL;
  Form *f = form_now;
  if (!strcmp(n->name, "input")) {
    own_type(n, typed, &more);
    typed = find_arg(n, "type"), type = typed ? form_word(typed->value) : NULL, named = find_arg(n, "name");
  }
  if (type && !strcmp(type, "password") && f && f->is_get) error_at(typed->value->loc, "Remove `method: \"get\"` from the form.", "A form with `get` writes everything into the address, so it cannot have a password");
  if (type && !strcmp(type, "hidden") && !find_arg(n, "label")) add_arg(n, "label", n->loc, form_text("", n->loc)), named = find_arg(n, "name");
  if (type && !strcmp(type, "file") && f && !f->route && !strstr(f->more->items[0]->name, "enctype")) f->more->items[0]->name = text_format("%s enctype=\"multipart/form-data\"", f->more->items[0]->name);
  fixed_settings(n, &more);
  check_pick(n, &more);
  Arg *many_arg = find_arg(n, "many");
  bool many = !strcmp(n->name, "checkboxes") || (!strcmp(n->name, "select") && many_arg && !(many_arg->value->kind == N_BOOL && !many_arg->value->flag));
  named = find_arg(n, "name");
  static const char *const with_code[] = {"message", "showCount", "clear", "show", "maxRows"};
  for (int i = 0; i < 5; i++) if (find_arg(n, with_code[i])) uses_form = true;
  if (f && f->route && !f->not_known && named && !name) f->not_known = true;
  if (f && f->route && !named && !find_arg(n, "bind")) error_at(n->loc, text_format("Write it like: name: \"%s\"", f->route->fn->input_count ? f->route->fn->inputs[0].name : "title"), "`%s` needs a `name`: the input of `%s` that it fills", n->name, f->route->fn->name);
  bool range = !strcmp(n->name, "dateRange");
  const Input *found = NULL;
  for (int side = 0; f && f->route && name && side <= range && (!rows_now || rows_now->fn); side++) {
    const Fn *fn = rows_now ? rows_now->fn : f->route->fn;
    bool *seen = rows_now ? rows_now->seen : f->seen;
    const char *full = range ? text_format("%s%s", name, side ? "To" : "From") : name, *best = NULL;
    int at = 0, limit = 3;
    while (at < fn->input_count && strcmp(fn->inputs[at].name, full)) at++;
    if (at == fn->input_count) {
      Buf all = {0};
      for (int i = 0; i < fn->input_count; i++) closer(full, fn->inputs[i].name, &best, &limit), buf_format(&all, "%s%s", i ? ", " : "", fn->inputs[i].name);
      error_at(named->value->loc, best ? text_format("Did you mean `%s`?", best) : all.len ? text_format("It has: %s", all.data) : "It has no inputs.", "`%s` has no input called `%s`", fn->name, full);
      if (best) for (int i = 0; i < fn->input_count; i++) seen[i] |= !strcmp(fn->inputs[i].name, best);
      continue;
    }
    const Input *in = &fn->inputs[at];
    Type *t = plain(in->type);
    seen[at] = true;
    found = in;
    if (has_error(in->type)) continue;
    bool list = t->kind == TY_LIST && !is_file(t), flag = !strcmp(n->name, "checkbox") || !strcmp(n->name, "switch");
    const char *wrong = NULL;
    if (rows_now && (list || is_file(t))) { error_at(n->loc, "Use text, numbers, bool, time or an enum in a row.", "A row cannot have `%s`, because it is `%s`", in->name, in->type->name); continue; }
    if (t->kind == TY_LIST && plain(t->item)->kind == TY_CLASS && !is_file(t)) { error_at(n->loc, text_format("Write: rows(\"%s\") { input(label: \"Name\", name: \"name\") }", in->name), "`%s` is a list of `%s`, so it needs rows with fields", in->name, plain(t->item)->name); continue; }
    if (!is_text_input(t) && !is_file(t) && !(list && is_text_input(t->item))) wrong = NULL, error_at(named->value->loc, "Use text, numbers, bool, time, an enum, an Upload, or a list of those.", "A form cannot fill `%s`, because it is `%s`", in->name, in->type->name);
    else if (list && !strcmp(n->name, "select") && !many) { error_at(n->loc, "Write: many: true", "`%s` is a list, so the visitor must be able to choose several", in->name); continue; }
    else if (list != many && !(type && !strcmp(type, "hidden"))) wrong = list ? "checkboxes" : t->kind == TY_BOOL ? "checkbox" : t->kind == TY_ENUM ? "select" : "input";
    else if ((t->kind == TY_BOOL) != flag && !(type && !strcmp(type, "hidden"))) wrong = flag ? t->kind == TY_ENUM ? "select" : "input" : "checkbox";
    else if (is_file(t) && strcmp(n->name, "input")) wrong = "input";
    else if (!strcmp(n->name, "textarea") && t->kind != TY_STRING) wrong = t->kind == TY_ENUM ? "select" : "input";
    else if (range && t->kind != TY_TIME && t->kind != TY_STRING) wrong = "input";
    if (wrong) {
      error_at(n->loc, text_format("Use: %s(label: \"%s\", name: \"%s\")", wrong, title_of_field(in->name), in->name), "`%s` does not fit `%s`, which is `%s`", n->name, in->name, in->type->name);
      continue;
    }
    if (!strcmp(n->name, "input")) {
      if (!typed) {
        type = type_for(t, in->rules, t->rules);
        add_arg(n, "type", n->loc, form_text(type, n->loc));
        if (strstr(in->name, "assword")) warn_at(n->loc, "Write: type: \"password\"", "Everybody near the screen can read this field");
      } else if (type && !type_fits(t, type)) error_at(typed->value->loc, text_format("Remove `type`. Then it is \"%s\" by itself.", type_for(t, in->rules, t->rules)), "The type \"%s\" does not fit `%s`, which is `%s`", type, in->name, in->type->name);
    }
    if (!strcmp(n->name, "select") || !strcmp(n->name, "radio")) enum_options(n, t, in->rules ? in->rules : t->rules);
    if (list) enum_options(n, t->item, in->rules ? in->rules : t->item->rules);
    rules_for_browser(n, in, type, &more);
  }
  if (strstr(more.data ? more.data : "", "data-an-as=\"stars\"") && !strstr(more.data, " max=")) buf_text(&more, " min=\"1\" max=\"5\"");
  if (found && found->rules && found->rules->check && !rows_now) buf_format(&more, " data-an-ask=\"%s\"", call_name(ask_fn(f->route->fn, found))), uses_form = uses_form_more = true;
  field_in_when(n, found, &more);
  if (more.len) add_arg(n, "rules_", n->loc, form_text(more.data, n->loc));
  field_of_row(n, find_arg(n, "name"), name);
}

static void form_part(Node *n) {
  if (program->window_count) return;
  if (!strcmp(n->name, "form")) start_form(n);
  else if (!strcmp(n->name, "rows")) start_rows(n);
  else if (!strcmp(n->name, "showWhen")) start_when(n);
  else if (is_field(n->name)) check_field(n);
}

static void form_part_over(const Node *n) {
  if (program->window_count) return;
  if (!strcmp(n->name, "form")) end_form();
  else if (!strcmp(n->name, "rows")) end_rows();
  else if (!strcmp(n->name, "showWhen") && when_depth) when_depth--;
}
