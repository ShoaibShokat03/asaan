// records<Note>(): the rows of a table on the phone, with a list, details, add, change and delete. Part of parser.c.
// After all files are read, each class that is used this way gets a file of its own, with normal Asaan code for its screens.

#define RECORDS_FILE OWN_FOLDER "records "
#define RECORDS_HELP "Write it like: records<Note>(), or: records<Note>(title: \"text\", text: \"day\", name: \"My notes\")"
bool is_records_file(int n) { return n > 0 && !strncmp(files[n].name, RECORDS_FILE, strlen(RECORDS_FILE)); }

typedef struct { const Field *field; const TableField *rule; const char *label; TypeKind kind; Enum *choices; bool may_be_null, asks; const char *normal; } RecordField;

static Node **pending_records;
static int pending_record_count, pending_record_cap;

static void records_import(int into, int from, const char *own, const char *name, Loc loc) {
  for (int i = 0; i < program->import_count; i++) if (program->imports[i].file == into && !strcmp(program->imports[i].name, name)) return;
  LIST_ADD(program->imports, program->import_count, program->import_cap, ((Import){.name = name, .own = own, .loc = loc, .as_loc = loc, .file = into, .from = from, .door = from}));
}

// Which file makes this name, seen from file `from`?
static int records_home(int from, const char **name) {
  for (int i = 0; i < program->import_count; i++) {
    const Import *m = &program->imports[i];
    if (m->file == from && !strcmp(m->name, *name)) return *name = m->own, m->from;
  }
  return from;
}

static const char *records_label(const char *name) { // isRead: Is read
  Buf b = {0};
  for (const char *c = name; *c; c++) {
    if (*c >= 'A' && *c <= 'Z' && c != name) buf_format(&b, " %c", *c + 32);
    else buf_format(&b, "%c", c == name && *c >= 'a' && *c <= 'z' ? *c - 32 : *c);
  }
  return b.data;
}

// What the program gives as a fixed text, such as title: "text". It is taken out of the call.
static const char *records_word(Node *n, const char *name) {
  for (int i = 0; i < n->arg_count; i++) {
    if (!n->args[i].name || strcmp(n->args[i].name, name)) continue;
    const Node *v = n->args[i].value;
    if (v->kind != N_STRING || v->item_count != 1 || !v->items[0]->name) fatal_at(v->loc, RECORDS_HELP, "`%s` needs the name of a field, as a fixed text", name);
    for (int k = i; k + 1 < n->arg_count; k++) n->args[k] = n->args[k + 1];
    n->arg_count--;
    return v->items[0]->name;
  }
  return NULL;
}

static const char *records_normal(const Node *v) { // a simple default value, as code
  Buf b = {0};
  if (v->kind == N_FIELD && v->a->kind == N_NAME) return text_format("%s.%s", v->a->name, v->name);
  if (v->kind != N_INT && v->kind != N_FLOAT && v->kind != N_BOOL && v->kind != N_STRING) return NULL;
  if (v->kind == N_STRING && v->item_count > 1) return NULL;
  buf_format(&b, "%.*s", v->loc.len, source.text + v->loc.pos);
  return b.data;
}

// The value of a field as text, for a row called `from`. Each field has a function for it.
static const char *records_text(const RecordField *f, const char *from) { return text_format("text_%s(%s, words)", f->field->name, from); }

static void records_text_fn(Buf *b, const char *C, const RecordField *f) {
  const char *value = f->kind == TY_BOOL ? "value ? words.yes : words.no" : f->kind == TY_TIME ? "value.format(\"d MMM yyyy\")" : f->kind == TY_STRING ? "value" : "\"{value}\"";
  buf_format(b, "fn text_%s(one: %s, words: RecordWords): string {\n  let value = one.%s\n  return %s%s\n}\n", f->field->name, C, f->field->name, f->may_be_null ? "value == null ? \"\" : " : "", value);
}

static RecordField *records_find(RecordField *all, int count, const char *name, Loc loc) {
  for (int i = 0; i < count; i++) if (!strcmp(all[i].field->name, name)) return &all[i];
  fatal_at(loc, RECORDS_HELP, "`records` cannot show a field called `%s`", name);
}

static void records_form(Buf *b, const char *C, const char *key, const RecordField *f, int count) {
  buf_format(b, "\nexport screen %sForm(box: %sRows, one: %s?, onDone: (fn(%s))?, words: RecordWords, labels: {string: string}) {\n", C, C, C, C);
  for (int i = 0; i < count; i++) {
    if (!f[i].asks) continue;
    const char *n = f[i].field->name, *first = f[i].normal;
    if (f[i].kind == TY_BOOL) buf_format(b, "  state f_%s = one?.%s ?? %s\n", n, n, first ? first : "false");
    else if (f[i].kind == TY_STRING) buf_format(b, "  state f_%s = one?.%s ?? %s\n", n, n, first ? first : "\"\"");
    else if (f[i].kind == TY_TIME) buf_format(b, f[i].may_be_null ? "  state f_%s = one?.%s?.format(\"yyyy-MM-dd\") ?? \"\"\n" : "  state f_%s = (one?.%s ?? time.now).format(\"yyyy-MM-dd\")\n", n, n);
    else if (f[i].kind == TY_ENUM && f[i].may_be_null) buf_format(b, "  state f_%s = one == null || %s == \"\" ? \"-\" : %s\n", n, records_text(&f[i], "one"), records_text(&f[i], "one"));
    else if (f[i].kind == TY_ENUM) buf_format(b, "  state f_%s = \"{one?.%s ?? %s}\"\n", n, n, first ? first : text_format("%s.%s", f[i].choices->name, f[i].choices->choices[0].name));
    else buf_format(b, "  state f_%s = one == null ? \"%s\" : %s\n", n, first ? first : "", records_text(&f[i], "one"));
  }
  buf_format(b, "  state problem = \"\"\n  title(one == null ? words.add : words.edit)\n");
  for (int i = 0; i < count; i++) {
    if (!f[i].asks) continue;
    const char *n = f[i].field->name, *label = text_format("labels[\"%s\"] ?? \"%s\"", n, f[i].label);
    if (f[i].kind == TY_BOOL) buf_format(b, "  switch(label: %s, bind: f_%s)\n", label, n);
    else if (f[i].kind == TY_TIME) buf_format(b, "  input(label: %s, type: \"date\", bind: f_%s)\n", label, n);
    else if (f[i].kind == TY_STRING) {
      if (f[i].rule && f[i].rule->max > 200) buf_format(b, "  textarea(label: %s, bind: f_%s)\n", label, n);
      else buf_format(b, "  input(label: %s, bind: f_%s)\n", label, n);
    } else if (f[i].kind == TY_ENUM) {
      buf_format(b, "  select(label: %s, options: [", label);
      if (f[i].may_be_null) buf_format(b, "\"-\", ");
      for (int k = 0; k < f[i].choices->choice_count; k++) buf_format(b, "%s\"%s\"", k ? ", " : "", f[i].choices->choices[k].name);
      buf_format(b, "], bind: f_%s)\n", n);
    } else buf_format(b, "  input(label: %s, type: \"number\", bind: f_%s)\n", label, n);
  }
  buf_format(b, "  if problem != \"\" { alert(problem, kind: \"bad\") }\n  button(words.save, kind: \"main\", onClick: async () => {\n    problem = \"\"\n");
  Buf give = {0};
  for (int i = 0; i < count; i++) {
    if (!f[i].asks) continue;
    const char *n = f[i].field->name, *label = text_format("{labels[\"%s\"] ?? \"%s\"}", n, f[i].label);
    buf_format(&give, "%s%s: v_%s", give.len ? ", " : "", n, n);
    bool empty = f[i].may_be_null;
    if (f[i].kind == TY_BOOL) buf_format(b, "    let v_%s = f_%s\n", n, n);
    else if (f[i].kind == TY_STRING) {
      buf_format(b, empty ? "    let v_%s = f_%s.trim() == \"\" ? null : f_%s.trim()\n" : "    let v_%s = f_%s.trim()\n", n, n, n);
      if (!empty && !f[i].field->fallback) buf_format(b, "    if v_%s == \"\" {\n      problem = \"%s: {words.needed}\"\n      return\n    }\n", n, label);
      if (f[i].rule && f[i].rule->max) buf_format(b, "    if f_%s.trim().length > %d {\n      problem = \"%s: {words.tooLong} %d\"\n      return\n    }\n", n, f[i].rule->max, label, f[i].rule->max);
    } else if (f[i].kind == TY_ENUM) {
      buf_format(b, "    let v_%s = ", n);
      if (empty) buf_format(b, "f_%s == \"-\" ? null : ", n);
      for (int k = 1; k < f[i].choices->choice_count; k++) buf_format(b, "f_%s == \"%s\" ? %s.%s : ", n, f[i].choices->choices[k].name, f[i].choices->name, f[i].choices->choices[k].name);
      buf_format(b, "%s.%s\n", f[i].choices->name, f[i].choices->choices[0].name);
    } else {
      const char *type = f[i].kind == TY_TIME ? "time" : f[i].kind == TY_INT ? "int" : f[i].kind == TY_FLOAT ? "float" : "decimal";
      buf_format(b, "    var v_%s: %s%s = %s\n", n, type, empty ? "?" : "", empty ? "null" : f[i].kind == TY_TIME ? "time.now" : "0");
      bool wraps = f[i].kind == TY_TIME || empty;
      if (f[i].kind == TY_TIME) // the hour of the old value stays when the day is the same
        buf_format(b, "    if one != null && f_%s == %s { v_%s = one.%s }\n    else ", n, text_format(empty ? "(one.%s?.format(\"yyyy-MM-dd\") ?? \"\")" : "one.%s.format(\"yyyy-MM-dd\")", n), n, n);
      else if (empty) buf_format(b, "    ");
      if (wraps) buf_format(b, "if f_%s.trim() != \"\" {\n", n);
      buf_format(b, "    v_%s = %s.parse(f_%s.trim()) catch err {\n      problem = \"%s: {words.%s}\"\n      return\n    }\n%s", n, type, n, label, f[i].kind == TY_TIME ? "day" : "number", wraps ? "    }\n" : "");
    }
  }
  const char *given = give.data ? give.data : ""; // empty when the form asks for nothing
  buf_format(b, "    try {\n      if one == null { try await db.insert<%s>(%s) }\n      else {\n        try await db.update<%s>(one.%s, %s)\n", C, given, C, key, given);
  buf_format(b, "        let changed = try await db.one<%s>((row) => row.%s == one.%s)\n        if onDone != null && changed != null { onDone(changed) }\n      }\n", C, key, key);
  buf_format(b, "      box.rows = try await %sAll()\n      close()\n    } catch err { problem = err.message }\n  })\n}\n", C);
}

static int records_file(Node *n, const Class *c, const Table *t) {
  const char *C = c->name, *sort = records_word(n, "sort"), *title = records_word(n, "title"), *text = records_word(n, "text"), *key = "id";
  int home = file_of(c->loc.pos), count = 0;
  const char *file_name = text_format(RECORDS_FILE "%s %d %s %s %s", C, home, title ? title : "", text ? text : "", sort ? sort : "");
  if (c->parent_name.name) fatal_at(n->loc, "Write the screens yourself, or give the class all its fields.", "`records` does not work yet for a class with a parent");
  RecordField *f = mem(sizeof *f * (size_t)(c->field_count + 1));
  for (int i = 0; i < c->field_count; i++) {
    const Field *own = c->fields[i];
    const TableField *rule = NULL;
    for (int k = 0; k < t->field_count; k++) if (!strcmp(t->fields[k].name, own->name)) rule = &t->fields[k];
    if (rule && rule->is_auto) { key = own->name; continue; }
    if (!rule && !strcmp(own->name, "id")) continue;
    const Type *type = own->type->kind == TY_OPTIONAL ? own->type->item : own->type;
    RecordField r = {.field = own, .rule = rule, .label = records_label(own->name), .kind = type->kind, .may_be_null = own->type->kind == TY_OPTIONAL, .asks = true};
    const char *made = type->name;
    int from = type->kind == TY_NAMED ? records_home(home, &made) : 0;
    for (int k = 0; type->kind == TY_NAMED && k < program->enum_count; k++)
      if (!program->enums[k]->is_union && file_of(program->enums[k]->loc.pos) == from && !strcmp(program->enums[k]->name, made)) r.kind = TY_ENUM, r.choices = program->enums[k];
    bool simple = r.kind == TY_ENUM || r.kind == TY_STRING || r.kind == TY_INT || r.kind == TY_FLOAT || r.kind == TY_DECIMAL || r.kind == TY_BOOL || r.kind == TY_TIME;
    bool by_itself = rule && (rule->is_now || rule->is_changed);
    if (own->fallback && (r.kind == TY_ENUM || own->fallback->value->kind != N_FIELD)) r.normal = records_normal(own->fallback->value);
    if (own->is_secret || own->is_private || !simple || (r.kind == TY_BOOL && r.may_be_null)) {
      if (!own->fallback && !r.may_be_null && !by_itself) fatal_at(n->loc, text_format("Give it a normal value in the class `%s`, or write the screens yourself.", C), "`records` cannot ask a person for the field `%s`", own->name);
      continue;
    }
    if (by_itself || (own->fallback && !r.normal && own->fallback->value->kind != N_NULL) || (rule && rule->references)) {
      if (!by_itself && !own->fallback && !r.may_be_null) fatal_at(n->loc, text_format("Give it a normal value in the class `%s`, or write the screens yourself.", C), "`records` cannot ask a person for the field `%s`, because it points to another table", own->name);
      r.asks = false;
    }
    f[count++] = r;
  }
  const RecordField *first = NULL, *second = NULL;
  if (title) first = records_find(f, count, title, n->loc);
  for (int i = 0; i < count && !first; i++) if (f[i].kind == TY_STRING && !f[i].may_be_null) first = &f[i];
  if (!first) fatal_at(n->loc, RECORDS_HELP, "`records` needs a field with text for the title of each row");
  if (text) second = records_find(f, count, text, n->loc);
  for (int i = 0; i < count && !second; i++) if (&f[i] != first && f[i].kind != TY_BOOL) second = &f[i];
  if (sort && !(*sort == '-' ? !strcmp(sort + 1, key) : !strcmp(sort, key))) records_find(f, count, sort + (*sort == '-'), n->loc);

  int made = 0;
  for (int i = 1; i < file_count; i++) if (!strcmp(files[i].name, file_name)) made = i;
  if (!made) {
    Buf b = {0};
    buf_format(&b, "export class %sRows {\n  var rows: [%s]\n  var word: string\n}\n", C, C);
    buf_format(&b, "export async fn %sStart(): %sRows fails { return %sRows(try await %sAll(), \"\") }\nasync fn %sAll(): [%s] fails { return try await db.all<%s>(sort: \"%s\", take: 1000) }\n", C, C, C, C, C, C, C, sort ? sort : text_format("-%s", key));
    for (int i = 0; i < count; i++) records_text_fn(&b, C, &f[i]);
    buf_format(&b, "fn %sFound(one: %s, word: string): bool {\n  let small = word.trim().lower()\n  if small == \"\" { return true }\n", C, C);
    for (int i = 0; i < count; i++) if (f[i].kind == TY_STRING) buf_format(&b, f[i].may_be_null ? "  if (one.%s ?? \"\").lower().contains(small) { return true }\n" : "  if one.%s.lower().contains(small) { return true }\n", f[i].field->name);
    buf_format(&b, "  return false\n}\n");
    buf_format(&b, "export view %sList(box: %sRows, name: string = \"%s\", add: bool = true, change: bool = true, remove: bool = true, words: RecordWords = RecordWords(), labels: {string: string} = {}) {\n", C, C, records_label(t->name));
    buf_format(&b, "  if box.rows.length > 7 || box.word != \"\" { input(label: words.search, type: \"search\", bind: box.word) }\n");
    buf_format(&b, "  list(box.rows.filter((one) => %sFound(one, box.word)), row: (one) => %s, ", C, records_text(first, "one"));
    if (second) buf_format(&b, "text: (one) => %s, ", records_text(second, "one"));
    buf_format(&b, "label: name, empty: words.empty, onOpen: (one) => %sOne(box, one, change, remove, words, labels).open())\n", C);
    buf_format(&b, "  if add { button(words.add, icon: \"plus\", floating: true, kind: \"main\", onClick: () => %sForm(box, null, null, words, labels).open()) }\n}\n", C);
    buf_format(&b, "\nexport screen %sOne(box: %sRows, one: %s, change: bool, remove: bool, words: RecordWords, labels: {string: string}) {\n  state now = one\n  state asks = false\n  title(%s)\n", C, C, C, records_text(first, "now"));
    for (int i = 0; i < count; i++) {
      const char *shown = records_text(&f[i], "now");
      buf_format(&b, "  if %s != \"\" { item(labels[\"%s\"] ?? \"%s\", text: %s) }\n", shown, f[i].field->name, f[i].label, shown);
    }
    buf_format(&b, "  if change { button(words.edit, icon: \"edit\", kind: \"main\", onClick: () => %sForm(box, now, (changed) => now = changed, words, labels).open()) }\n", C);
    buf_format(&b, "  if remove { button(words.remove, icon: \"trash\", kind: \"danger\", onClick: () => asks = true) }\n  sheet(words.sure, bind: asks) {\n    button(words.really, kind: \"danger\", onClick: async () => {\n");
    buf_format(&b, "      try await db.delete<%s>(now.%s)\n      box.rows = try await %sAll()\n      asks = false\n      close()\n    })\n  }\n}\n", C, key, C);
    records_form(&b, C, key, f, count);
    made = add_file(file_name, file_name, b.data, (int)b.len);
    records_import(made, home, C, C, n->loc);
    records_import(made, find_file(OWN_FOLDER "screens" LANG_EXT, n->loc), "RecordWords", "RecordWords", n->loc);
    for (int i = 0; i < count; i++) if (f[i].choices) records_import(made, file_of(f[i].choices->loc.pos), f[i].choices->name, f[i].choices->name, n->loc);
  }
  return made;
}

// All calls in the parts of a screen. Each one gets its own place in the `state` of that screen.
static void records_in(Node *n, int *count) {
  if (!n) return;
  if (n->kind == N_CALL && !strcmp(n->name, "records") && n->type_count == 1) {
    int from = file_of(n->loc.pos);
    const char *name = n->types[0]->name;
    int home = n->types[0]->kind == TY_NAMED ? records_home(from, &name) : -1;
    const Class *c = NULL;
    const Table *t = NULL;
    for (int i = 0; i < program->class_count; i++) if (file_of(program->classes[i]->loc.pos) == home && !strcmp(program->classes[i]->name, name)) c = program->classes[i];
    if (!c) fatal_at(n->loc, RECORDS_HELP, "`records` needs a class with a table");
    for (int i = 0; i < program->table_count; i++) {
      const char *of = program->tables[i]->class_name.name;
      if (of && records_home(file_of(program->tables[i]->loc.pos), &of) == home && !strcmp(of, name)) t = program->tables[i];
    }
    if (!t || !t->on_phone.len) fatal_at(n->loc, text_format("Write: table %s of %s on phone { id: auto }", t ? t->name : "rows", name), "`records` works with a table on the phone, and `%s` has none", name);
    int made = records_file(n, c, t);
    const char *start = text_format("%sStart", name), *hidden = text_format("start of %s %d", name, made), *list = text_format("list of %s %d", name, made), *box = text_format("records_rows_%d", ++*count);
    records_import(from, made, start, hidden, n->loc);
    records_import(from, made, text_format("%sList", name), list, n->loc);
    Node *call = node(N_CALL, n->loc), *wait = node(N_AWAIT, n->loc), *try = node(N_TRY, n->loc), *let = node(N_LET, n->loc), *use = node(N_NAME, n->loc);
    call->name = hidden, wait->a = call, try->a = wait, use->name = box;
    let->name = box, let->a = try, let->op = LET_STATE;
    LIST_ADD(pending_records, pending_record_count, pending_record_cap, let);
    n->name = list, n->types = NULL, n->type_count = 0;
    Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
    args[0] = (Arg){.value = use, .loc = n->loc};
    for (int i = 0; i < n->arg_count; i++) args[i + 1] = n->args[i];
    n->args = args, n->arg_count++;
    return;
  }
  records_in(n->a, count), records_in(n->b, count), records_in(n->c, count);
  for (int i = 0; i < n->item_count; i++) records_in(n->items[i], count);
  for (int i = 0; i < n->arg_count; i++) records_in(n->args[i].value, count);
}

// Before the check, when all files are read. It adds files, so the caller reads those too.
static void records_finish(void) {
  for (int i = 0; i < program->generic_fn_count; i++) if (!strcmp(program->generic_fns[i]->name, "records")) return; // the program has its own
  for (int i = 0, views = program->view_count; i < views; i++) {
    Fn *fn = program->views[i];
    int count = 0;
    if (!fn->is_screen || !fn->body) continue;
    pending_records = NULL, pending_record_count = pending_record_cap = 0;
    records_in(fn->body, &count);
    if (!pending_record_count) continue;
    Node **items = mem(sizeof *items * (size_t)(pending_record_count + fn->body->item_count));
    memcpy(items, pending_records, sizeof *items * (size_t)pending_record_count);
    memcpy(items + pending_record_count, fn->body->items, sizeof *items * (size_t)fn->body->item_count);
    fn->body->items = items, fn->body->item_count += pending_record_count;
  }
}
