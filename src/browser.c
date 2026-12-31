// Writes the JavaScript of pages that change in the browser.
//
// Only code that a page with `state` or an event needs is written. Everything else stays on the
// server: a value that comes from there is sent as data, and a function is only written when code
// in the browser calls it. What cannot run in a browser, such as the database, is an error here.
// tests/screens/SPEC.md says what each part of the language becomes.
#include "asaan.h"
#include "library.h"
#include <string.h>

typedef const char *Js;

const char *browser_js_text = "", *library_js_text = "", *hot_js_text = "", *move_js_text = "";
bool uses_library_js; // does the browser need library.js?
bool uses_browser; // is there a page that needs JavaScript?
static Buf app;    // app.js

static Program *program;
static Buf *out;     // the lines of the function that is written now
static int depth, next_temp;
static bool awaits;  // the function that is written now uses `await`
static bool follows; // the last value reads something that can change
static bool compound; // the last value needs ( ) before something can come after it
static const Fn *owner; // the page or view
static Buf icon_list; // the pictures that app.js needs
static bool all_icons;
static Buf *head;    // the values that the server sends to this page
static Fn **wanted;  // functions that the browser needs
static int wanted_count, wanted_cap;

static Js value(Node *n);
static void statement(Node *n);
static void block(Node *n);
static void parts(Node *block, int from);

#define LINE(...) ({ const char *line_ = text_format(__VA_ARGS__); buf_format(out, "%*s%s\n", depth * 2, "", line_); }) // a value in it can write lines of its own first

static Type *plain(Type *t) { return t->kind == TY_OPTIONAL ? t->item : t; }

static Js cannot(const Node *n, const char *what) {
  error_at(n->loc, "Save it in a `let` at the top of the page, before the first part, or do it in a `server fn`.", "%s only works on the server, but this code runs in the browser", what);
  return "null";
}

// ---------- Looking through code ----------

static bool any(const Node *n, bool (*test)(const Node *));

bool any_node(const Node *n, bool (*test)(const Node *)) { return any(n, test); }

static bool any(const Node *n, bool (*test)(const Node *)) {
  if (!n) return false;
  if (test(n) || any(n->a, test) || any(n->b, test) || any(n->c, test) || any(n->by, test) || any(n->link, test)) return true;
  for (int i = 0; i < n->item_count; i++) if (any(n->items[i], test)) return true;
  for (int i = 0; i < n->arg_count; i++) if (any(n->args[i].value, test)) return true;
  for (int i = 0; i < n->arm_count; i++) if (any(n->arms[i].test, test) || any(n->arms[i].guard, test) || any(n->arms[i].body, test)) return true;
  return n->kind == N_LAMBDA && any(n->fn->body, test);
}

// stylesheet(...), description(...) and others for the top of the page: only the server does them.
static bool is_head_part(const Node *n) { return n->kind == N_CALL && n->builtin > B_GO_TO && n->builtin < B_PART; }
static bool is_part(const Node *n) { return n->kind == N_CALL && (n->builtin == B_PART || n->builtin == B_TITLE || n->builtin == B_RAW || n->builtin == B_CONTENT || (n->fn && n->fn->is_view)); }

static bool runs_code(const Node *n) {
  switch (n->kind) {
    case N_CALL: return n->fn != NULL || n->builtin == B_ENV;
    case N_CALL_VALUE: case N_SUPER: case N_DB: case N_AUTH: case N_FILE: case N_JSON: case N_ALL: case N_HTTP: case N_SLEEP: case N_MORE: return true;
    case N_METHOD: return n->fn != NULL;
    case N_LOG: case N_QUEUE: return true;
    case N_LIBRARY: return n->lib->flags & L_WAITS || (n->lib->flags & L_STD && strncmp(n->lib->name, "add", 3)); // time.now() in a `let`: the browser gets the value of the server
    default: return false;
  }
}

static bool is_changing_field(const Node *n) {
  if (n->kind != N_FIELD || n->method || !n->a || !n->a->type || n->a->type->kind != TY_CLASS) return false;
  const Class *c = n->a->type->class;
  for (int i = 0; i < c->field_count; i++)
    if (!strcmp(c->fields[i]->name, n->name)) return c->fields[i]->is_var;
  return false;
}
static bool can_change(const Node *n) { return (n->kind == N_NAME && n->var && n->var->follows) || is_changing_field(n); }

static bool is_ai_fn(const Fn *fn) { return !strcmp(files[file_of(fn->loc.pos)].name, OWN_FOLDER "ai" LANG_EXT); } // the key stays on the server

static const ScreenPart *part_of(const Node *n) { return n->builtin == B_PART ? &screen_parts[n->op] : NULL; }

static const PartInput *input_of(const Node *n, int i) {
  const ScreenPart *part = part_of(n);
  return part && n->args[i].input >= 0 ? &part->inputs[n->args[i].input] : NULL;
}

static bool needs_browser(const Node *n) {
  if ((n->kind == N_LET && (n->op == LET_STATE || (n->op == LET_COMPUTED && n->b) || n->is_live)) || n->kind == N_WATCH || (n->kind == N_TEMP && n->name2)) return true;
  if (n->kind != N_CALL) return false;
  if (n->fn && n->fn->is_view) return n->fn->is_live;
  for (int i = 0; i < n->arg_count; i++) {
    const PartInput *in = input_of(n, i);
    if (part_of(n) && n->args[i].input == LOOK_EVENT) return true;
    if (in && (in->kind == PART_EVENT || in->kind == PART_BIND || in->kind >= PART_KEY)) return true;
  }
  return false;
}

int first_part(const Fn *fn) {
  int i = 0;
  while (i < fn->body->item_count && !any(fn->body->items[i], is_part)) i++;
  return i;
}

bool only_in_browser(const Fn *fn) {
  if (program_now->window_count) return false; // a Windows app
  for (; fn; fn = fn->outer)
    if (fn->is_event || (fn->is_local && (fn->is_async || fn->changes))) return true;
  return false;
}

// ---------- Names ----------

static bool in_list(const char *list, const char *name) { // " a b c "
  const char *at = strstr(list, text_format(" %s ", name));
  return at != NULL;
}

// Every JavaScript object already has these.
static Js member_name(const char *name) {
  name = code_name(name); // of a sign
  return in_list(" then prototype constructor toString toLocaleString valueOf hasOwnProperty isPrototypeOf propertyIsEnumerable __proto__ __defineGetter__ __defineSetter__ __lookupGetter__ __lookupSetter__ ", name) ? text_format("%s$", name) : name;
}

static Js safe_name(const char *name) {
  return in_list(" an p at e arguments await async break case catch class const continue debugger default delete do else enum eval export extends finally for function get if implements import in instanceof interface let new null of package private protected public return set static super switch this throw true false try typeof undefined NaN Infinity var void while with yield Map Array Object Promise BigInt console String Number ", name) ? text_format("%s$", name) : name;
}

// Two files can use the same name.
static Js global_name(const char *name, Loc loc) {
  int file = file_of(loc.pos);
  return file ? text_format("%s$%d", name, file) : safe_name(name);
}

static Js new_temp(void) { return text_format("t$%d", ++next_temp); }

static Js fn_name(Fn *fn) {
  if (!fn->js && fn->on) {
    fn->js = text_format("%s$on%d", strrchr(fn->name, '.') + 1, fn->own_number); // [int].total
    LIST_ADD(wanted, wanted_count, wanted_cap, fn);
  }
  if (!fn->js) {
    char *name = (char *)text_format("%s", fn->name);
    if (strchr(name, '.')) *strchr(name, '.') = '$'; // Box.square
    fn->js = global_name(name, fn->loc);
    if (fn->copy) fn->js = text_format("%s$c%d", fn->js, fn->copy);
    LIST_ADD(wanted, wanted_count, wanted_cap, fn);
  }
  return fn->js;
}

static Js class_name(Class *c) {
  if (c == &error_class) return "an.Failure";
  for (Class *k = c; k; k = k->parent) k->in_browser = true;
  return c->copy ? text_format("%s$c%d", global_name(c->short_name, c->loc), c->copy) : global_name(c->name, c->loc);
}
static Js enum_name(Enum *e) {
  e->in_browser = true;
  return global_name(e->name, e->loc);
}

// ---------- Text ----------

static void put_text(Buf *b, const char *s, char quote) {
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '\n') buf_text(b, "\\n");
    else if (c == '\t') buf_text(b, "\\t");
    else if (c < 32 || c == 127) buf_format(b, "\\x%02x", c);
    else if (c == '\\' || c == (unsigned char)quote || (quote == '`' && c == '$')) buf_format(b, "\\%c", c);
    else buf_add(b, s, 1);
  }
}

static Js quoted(const char *s) {
  Buf b = {0};
  buf_text(&b, "\"");
  put_text(&b, s, '"');
  buf_text(&b, "\"");
  return b.data;
}

// ---------- Types ----------

static void cannot_send(Loc loc, const Type *t, const char *why) { error_at(loc, t->kind == TY_BYTES ? "Send it as text: photo.toBase64()" : "Send a value, a list, a map, an enum or a class without children.", "`%s` cannot go to the browser%s", t->name, why); }

static Js union_type(const Type *t, Loc loc);

static Js type_name(Type *t, Loc loc) {
  switch (t->kind) {
    case TY_NOTHING: return "an.nothing";
    case TY_BOOL: return "an.bool";
    case TY_INT: return "an.int";
    case TY_FLOAT: return "an.float";
    case TY_DECIMAL: return "an.decimal";
    case TY_TIME: return "an.time";
    case TY_STRING: return "an.string";
    case TY_LIST:
      if (t->small) return error_at(loc, text_format("Send a normal list: [...numbers], with the type [%s]", t->item->name), "A page cannot get a `%s`", t->name), "an.nothing";
      return text_format("an.list(%s)", type_name(t->item, loc));
    case TY_MAP: return text_format("an.map(%s, %s)", type_name(t->key, loc), type_name(t->item, loc));
    case TY_SET: return text_format("an.set(%s)", type_name(t->item, loc));
    case TY_OPTIONAL: return text_format("an.maybe(%s)", type_name(t->item, loc));
    case TY_ENUM: return is_union(t) ? union_type(t, loc) : enum_name(t->choices);
    case TY_CLASS: {
      // The browser would make an object of the parent, which does other things.
      bool has_child = t->class->is_interface;
      for (int i = 0; i < program->class_count; i++) has_child |= program->classes[i]->parent == t->class;
      if (is_many(t)) return cannot_send(loc, t, ". Make a class with a field for each value"), "an.nothing";
      if (t->class == &pdf_class) return cannot_send(loc, t, ". Make it in an `api`, and send it with: try sendPdf(doc)"), "an.nothing";
      if (t->class == &run_class) return cannot_send(loc, t, ". Send the parts that you need, like: result.text"), "an.nothing";
      if (t->class == &database_class) return cannot_send(loc, t, ". Use it in a `server fn` or an `api`, and send the rows"), "an.nothing";
      if (t->class == &status_class) return cannot_send(loc, t, ". Send the parts that you need, like: status.isConnected"), "an.nothing";
      if (t->class->is_handle) return cannot_send(loc, t, ", because it is a handle of C code"), "an.nothing";
      if (t->class == &json_class) return cannot_send(loc, t, ". Send the parts that you need, like: data[\"name\"].text"), "an.nothing";
      if (t->class == &picture_class) return cannot_send(loc, t, ". Save it in the folder `public`, and send its address"), "an.nothing";
      if (has_child || t->class == &error_class || t->class->is_error) cannot_send(loc, t, t->class->is_error ? ", because it is an error" : has_child ? ", because other classes are made from it" : "");
      else t->class->js_type = true;
      return text_format("%sType", class_name(t->class));
    }
    default: cannot_send(loc, t, ""); return "an.nothing";
  }
}

#include "browser_union.h"

static bool is_hidden(const Field *f);
// For `asaan dev`: can a value of this type be kept as text, for the next version of the page?
static bool can_keep(const Type *t, int deep) {
  if (deep > 6) return false; // such as a class with a list of itself
  switch (t->kind) {
    case TY_BOOL: case TY_INT: case TY_FLOAT: case TY_DECIMAL: case TY_TIME: case TY_STRING: return true;
    case TY_LIST: case TY_SET: case TY_OPTIONAL: return can_keep(t->item, deep + 1);
    case TY_MAP: return can_keep(t->key, deep + 1) && can_keep(t->item, deep + 1);
    case TY_ENUM: return !is_union(t);
    case TY_CLASS: {
      const Class *c = t->class;
      if (!c->loc.pos || c->is_interface || c->is_error || c->is_handle || c->parent || !c->in_browser) return false;
      for (int i = 0; i < program->class_count; i++) if (program->classes[i]->parent == c) return false;
      for (int i = 0; i < c->field_count; i++) if (is_hidden(c->fields[i]) || c->fields[i]->is_var || !can_keep(c->fields[i]->type, deep + 1)) return false;
      return true;
    }
    default: return false;
  }
}

// ---------- Pieces of code ----------

typedef struct { Buf *out; bool awaits; } Outer;

static Outer enter(Buf *b) {
  Outer before = {out, awaits};
  *b = (Buf){0};
  out = b;
  awaits = false;
  depth++;
  return before;
}
static bool leave(Outer before) { // did it use `await`?
  bool used = awaits;
  out = before.out;
  awaits = before.awaits;
  depth--;
  return used;
}

static void insert(size_t at, const char *text) {
  Buf b = {0};
  buf_add(&b, out->data, at);
  buf_text(&b, text);
  buf_add(&b, out->data + at, out->len - at);
  *out = b;
}

// Can it wait, while other code runs first?
static bool stays(const Node *n) {
  switch (n->kind) {
    case N_INT: case N_FLOAT: case N_BOOL: case N_NULL: case N_TEXT: case N_LAMBDA: return true;
    case N_STRING: return !n->item_count || (n->item_count == 1 && n->items[0]->kind == N_TEXT);
    case N_NAME: return n->var && n->var->kind != VAR_VAR && !n->var->follows;
    case N_CONVERT: return stays(n->a);
    default: return false;
  }
}

// Works out several values, in this order. When a later one needs its own lines, the ones before it
// are saved first.
static void many(Node **nodes, int count, Js *result, bool as_operands) {
  bool any_follows = false, *saved = mem((size_t)count + 1);
  for (int i = 0; i < count; i++) {
    size_t before = out->len;
    result[i] = value(nodes[i]);
    if (as_operands && compound) result[i] = text_format("(%s)", result[i]);
    any_follows |= follows;
    if (out->len == before) continue;
    Buf lines = {0};
    for (int k = 0; k < i; k++) {
      if (saved[k] || stays(nodes[k])) continue;
      Js name = new_temp();
      buf_format(&lines, "%*sconst %s = %s\n", depth * 2, "", name, result[k]);
      result[k] = name;
      saved[k] = true;
    }
    if (lines.len) insert(before, lines.data);
  }
  follows = any_follows;
  compound = false;
}

static Js operand(Node *n) {
  Js v = value(n);
  if (compound) v = text_format("(%s)", v);
  compound = false;
  return v;
}

// A value that can be written twice.
static Js again(Node *n) {
  Js v = operand(n);
  if (stays(n) || (n->kind == N_NAME && n->var)) return v;
  Js name = new_temp();
  LINE("const %s = %s", name, v);
  return name;
}

static bool one_line(const Buf *b) { return b->len > 1 && b->len < 110 && !memchr(b->data, '\n', b->len - 1); }

// { lines }, on one line when it is short.
static Js braces(const Buf *b) {
  if (!b->len) return "{ }";
  if (one_line(b)) return text_format("{ %.*s }", (int)(b->len - 1 - strspn(b->data, " ")), b->data + strspn(b->data, " "));
  return text_format("{\n%s%*s}", b->data, depth * 2, "");
}

// () => value
static Js later(Node *n, const char *inputs) {
  Buf b;
  Outer before = enter(&b);
  Js v = value(n);
  bool reads = follows;
  if (b.len && *v) LINE("return %s", v);
  if (leave(before)) cannot(n, "`await`");
  follows = reads;
  compound = true;
  return text_format("%s => %s", inputs, b.len ? braces(&b) : v);
}

// A value between the parts of the screen. When it can change, it is written as a function.
static Js on_part(Node *n) {
  Buf b;
  Outer before = enter(&b);
  int temp = next_temp;
  Js v = value(n);
  bool reads = follows, lines = b.len > 0;
  int errors_before = error_count;
  if (leave(before)) cannot(n, "`await`");
  if (error_count > errors_before || error_count) return "null"; // each mistake is only shown once
  if (!reads && !lines) return v;
  next_temp = temp;
  return later(n, "()");
}

static Js inputs_of(const Fn *fn) {
  Buf b = {0};
  buf_text(&b, "(");
  for (int i = 0; i < fn->input_count; i++) buf_format(&b, "%s%s", i ? ", " : "", safe_name(fn->inputs[i].name));
  buf_text(&b, ")");
  return b.data;
}

static Js short_function(Fn *fn) {
  Buf b, copies = {0}, names = {0};
  Node *line = fn->is_line && fn->body->item_count == 1 ? fn->body->items[0] : NULL;
  Outer before = enter(&b);
  bool reads = false;
  Js v = NULL;
  if (line && (line->kind == N_EXPR || line->kind == N_RETURN) && line->a->kind != N_IF && line->a->kind != N_MATCH && line->a->kind != N_CATCH) {
    v = value(line->a);
    // Nothing comes after it, so the caller can wait instead.
    if (!b.len && !strncmp(v, "await ", 6) && !strstr(v + 6, "await ")) v += 6, awaits = false;
    if (b.len && *v) LINE(line->kind == N_RETURN ? "return %s" : "%s", v);
    reads = follows;
  } else {
    block(fn->body);
    reads = true;
  }
  bool is_async = leave(before);
  // It keeps its own copy of a `var` that is outside it.
  for (int i = 0; i < fn->capture_count; i++) {
    const Var *var = fn->captures[i];
    if (var->kind != VAR_VAR || var->owner == owner) continue;
    buf_format(&names, "%s%s", names.len ? ", " : "", safe_name(var->name));
  }
  follows = reads;
  compound = true;
  Js code = text_format("%s%s => %s", is_async ? "async " : "", inputs_of(fn), b.len || !v ? braces(&b) : v);
  if (names.len) buf_format(&copies, "((%s) => %s)(%s)", names.data, code, names.data);
  return copies.len ? copies.data : code;
}

// ---------- Names of the program ----------

// A page works this out on the server, and sends it along when the browser uses it.
static void send(Var *var, Loc loc, bool changes) {
  if (var->sent) return;
  var->sent = true;
  buf_format(head, "  const %s = p.%s(%s, %s)\n", safe_name(var->name), var->live ? "live" : changes ? "load" : "get", quoted(var->name), type_name(var->type, loc));
}

static Js var_name(Var *var, const Node *n) {
  if (owner && owner->is_layout && var->owner == owner && !var->follows && !var->here && !var->js) { // another page can have another value, and the layout stays
    if (var->type->kind == TY_HTML) error_at(n->loc, text_format("Write it alone, like: raw(%s)", var->name), "The page can only be shown as it is, between parts that change in the browser");
    send(var, n->loc, true);
    var->follows = true;
  }
  if (var->follows || var->js) follows = true;
  if (!strcmp(var->name, "this")) return var->type->kind == TY_ENUM || (var->owner && var->owner->on) ? safe_name("this") : "this"; // there it is an input
  if (var->js) return var->js;
  if (owner && owner->is_page && var->owner == owner && !var->follows && !var->here) send(var, n->loc, false);
  return var->follows ? text_format("%s.v", safe_name(var->name)) : safe_name(var->name);
}

// ---------- Places that change ----------

typedef struct Place Place;
struct Place { Node *n; Js object, key; Place *base; };

static Place *find_place(Node *n) {
  Place *p = mem(sizeof *p);
  p->n = n;
  if (n->kind == N_FIELD) p->object = again(n->a);
  if (n->kind == N_INDEX) {
    p->base = find_place(n->a);
    p->key = again(n->b);
  }
  return p;
}

static Js read_place(const Place *p) {
  if (p->n->kind == N_NAME) return var_name(p->n->var, p->n);
  if (p->n->kind == N_FIELD) return text_format("%s.%s", p->object, member_name(p->n->name));
  return text_format("an.at(%s, %s)", read_place(p->base), p->key);
}

static void write_place(const Place *p, Js v) {
  if (p->n->kind != N_INDEX) LINE("%s = %s", read_place(p), v);
  else write_place(p->base, text_format("an.put(%s, %s, %s)", read_place(p->base), p->key, v));
}

static Js change(Node *n) {
  Place *p = find_place(n->a);
  Js in[2] = {"", ""};
  Node *nodes[2] = {n->args[0].value, n->arg_count > 1 ? n->args[1].value : NULL};
  many(nodes, n->arg_count, in, false);
  Js old = read_place(p);
  if (n->method == M_ADD || n->method == M_SET_ADD) write_place(p, text_format("an.add(%s, %s)", old, in[0]));
  else if (n->method == M_SET) write_place(p, text_format("an.put(%s, %s, %s)", old, in[0], in[1]));
  else write_place(p, text_format("an.remove(%s, %s)", old, in[0]));
  return "";
}

// ---------- Values ----------

static bool is_null(const Node *n) { return n->kind == N_NULL || (n->kind == N_CONVERT && n->a->kind == N_NULL); }

static Js written_number(const Node *n, const Type *t, bool minus) {
  const char *s = n->name + strspn(n->name, "0");
  if (!*s || *s == '.' || *s == 'e') s = n->name + (s > n->name ? s - n->name - 1 : 0);
  if (t->kind == TY_DECIMAL) {
    unsigned __int128 d = 0;
    char digits[48];
    int i = 47;
    digits[i] = 0;
    parse_decimal(n->name, &d);
    do digits[--i] = (char)('0' + (int)(d % 10)), d /= 10; while (d);
    return text_format("%s%sn", minus ? "-" : "", digits + i);
  }
  unsigned __int128 d = 0;
  if (t->kind == TY_INT && (!parse_decimal(n->name, &d) || d / 1000000000000u > 9007199254740991u))
    error_at(n->loc, "The largest `int` in a browser is 9007199254740991. Use `decimal` or text.", "This number is too big for the browser");
  return text_format("%s%s", minus ? "-" : "", s);
}

static bool has_time(const Type *t, int deep) {
  if (!t || deep > 8) return false;
  if (t->kind == TY_CLASS) {
    for (int i = 0; i < t->class->field_count; i++) if (has_time(t->class->fields[i]->type, deep + 1)) return true;
    return false;
  }
  return t->kind == TY_TIME || ((t->kind == TY_LIST || t->kind == TY_MAP || t->kind == TY_OPTIONAL) && (has_time(t->item, deep + 1) || has_time(t->key, deep + 1)));
}

// The text of a value. In the browser a time is only a number, so it needs its own function.
static Js show_value(const Node *n, Js v) {
  const Type *t = n->type;
  if (t->kind == TY_STRING) return v;
  if (t->kind == TY_TIME) {
    uses_library_js = true;
    return text_format("lib.timeText(%s)", v);
  }
  if (has_time(t, 0)) error_at(n->loc, "Show the times inside it one by one.", "The browser cannot show a `%s` that has a `time` inside", t->name);
  return text_format("an.show(%s)", v);
}

// t"Hello {name}": all languages are in the code, and browser.js chooses.
static Js translated(Node *n) {
  Node **nodes = mem(sizeof *nodes * (size_t)(n->item_count + 1));
  Js *values = mem(sizeof *values * (size_t)(n->item_count + 1));
  int count = 0;
  for (int i = 0; i < n->item_count; i++) if (n->items[i]->kind != N_TEXT) nodes[count++] = n->items[i];
  many(nodes, count, values, false);
  Buf b = {0};
  buf_format(&b, "an.translated(%s, {", quoted(translated_text(n->name, -1)));
  const char *before = " ";
  for (int i = 0; i < program->language_count; i++) {
    const char *s = translated_text(n->name, i);
    if (s) buf_format(&b, "%s%s: %s", before, quoted(program->languages[i].code), quoted(s)), before = ", ";
  }
  buf_text(&b, " }, [");
  for (int i = 0; i < count; i++) buf_format(&b, "%s%s", i ? ", " : "", show_value(nodes[i], values[i]));
  buf_text(&b, "])");
  return b.data;
}

static Js text_value(Node *n) {
  if (!n->item_count) return "\"\"";
  if (n->item_count == 1 && n->items[0]->kind == N_TEXT) return quoted(n->items[0]->name);
  Node **nodes = mem(sizeof *nodes * (size_t)n->item_count);
  Js *values = mem(sizeof *values * (size_t)n->item_count);
  int count = 0, k = 0;
  for (int i = 0; i < n->item_count; i++) if (n->items[i]->kind != N_TEXT) nodes[count++] = n->items[i];
  many(nodes, count, values, false);
  for (int i = 0; i < count; i++) values[i] = show_value(nodes[i], values[i]);
  if (n->item_count == 1) return values[0];
  Buf b = {0};
  buf_text(&b, "`");
  for (int i = 0; i < n->item_count; i++)
    if (n->items[i]->kind == N_TEXT) put_text(&b, n->items[i]->name, '`'); else buf_format(&b, "${%s}", values[k++]);
  buf_text(&b, "`");
  return b.data;
}

static Js html_value(Node *n) {
  Node **nodes = mem(sizeof *nodes * (size_t)(n->item_count + 1));
  Js *values = mem(sizeof *values * (size_t)(n->item_count + 1));
  int count = 0, k = 0;
  for (int i = 0; i < n->item_count; i++) if (n->items[i]->kind != N_TEXT) nodes[count++] = n->items[i];
  many(nodes, count, values, true);
  Buf b = {0};
  buf_text(&b, "`");
  for (int i = 0; i < n->item_count; i++) {
    if (n->items[i]->kind == N_TEXT) {
      put_text(&b, n->items[i]->name, '`');
      continue;
    }
    const Node *shown = nodes[k];
    const Type *t = shown->type;
    char place = n->name[k];
    Js v = values[k++];
    if (place <= 'Z') { // a whole attribute: attr={value}, which is left out for null and false
      int at = b.len;
      while (at && !strchr(" \n\t", b.data[at - 1])) at--;
      const char *name = text_copy(b.data + at, (size_t)(b.len - at - 1));
      b.len = at ? at - 1 : 0;
      b.data[b.len] = 0;
      bool text = t->kind == TY_STRING || t->kind == TY_BOOL;
      buf_format(&b, "${an.attribute(\"%s\", %s, %s)}", name, text || t->kind == TY_OPTIONAL ? v : show_value(shown, v), place == 'U' ? "true" : place == 'W' ? "null" : "false");
      continue;
    }
    if (t->kind == TY_HTML) buf_format(&b, "${%s}", v);
    else if (t->kind == TY_LIST) buf_format(&b, "${%s.join(\"\")}", v);
    else buf_format(&b, "${an.%s(%s)}", place == 'u' ? "address" : place == 'p' ? "addressPart" : "escape", show_value(shown, v));
  }
  buf_text(&b, "`");
  return b.data;
}

static void use_method(Class *c, Fn *fn);

// `==` between two values of this type: the browser needs the own `==` of the classes in it. Is there one?
static bool use_equal(Type *t, int deep) {
  bool found = false;
  t = plain(t);
  if (deep > 8) return false;
  if (is_many(t)) {
    for (int i = 0; i < t->class->field_count; i++) use_equal(t->class->fields[i]->type, deep + 1);
    return true;
  }
  for (int i = 0; t->kind == TY_CLASS && i < program->class_count; i++) {
    Class *c = program->classes[i];
    Fn *fn = c->is_interface || !is_same_class(c, t->class) ? NULL : find_method(c, "==");
    if (fn) use_method(c, fn), found = true;
  }
  for (int i = 0; t->kind == TY_ENUM && i < t->choices->choice_count; i++)
    for (int k = 0; k < t->choices->choices[i].make.input_count; k++) found |= use_equal(t->choices->choices[i].make.inputs[k].type, deep + 1);
  if (t->kind == TY_LIST || t->kind == TY_MAP) found |= use_equal(t->item, deep + 1);
  return found;
}

static Js binary(Node *n) {
  static const struct { int op; const char *js; } compares[] = {{T_EQ, "==="}, {T_NE, "!=="}, {T_LE, "<="}, {T_GE, ">="}, {'<', "<"}, {'>', ">"}};
  Js v[2];
  if (n->op == T_AND || n->op == T_OR) {
    Js a = operand(n->a);
    bool reads = follows;
    Buf b;
    Outer before = enter(&b);
    Js right = operand(n->b);
    if (!b.len) {
      bool used = leave(before);
      awaits |= used;
      follows |= reads;
      compound = true;
      return text_format("%s %s %s", a, n->op == T_AND ? "&&" : "||", right);
    }
    Js name = new_temp();
    LINE("%s = %s", name, right);
    bool used = leave(before);
    awaits |= used;
    LINE("let %s = %s", name, a);
    LINE("if (%s%s) %s", n->op == T_AND ? "" : "!", name, braces(&b));
    follows |= reads;
    return name;
  }
  Type *t = n->a->type;
  bool equality = n->op == T_EQ || n->op == T_NE, null = is_null(n->a) || is_null(n->b);
  Type *simple = plain(t);
  bool by_content = equality && !null && (simple->kind == TY_LIST || simple->kind == TY_MAP || simple->kind == TY_SET || simple->kind == TY_ENUM);
  bool own = equality && !null && use_equal(simple, 0);
  by_content |= own;
  bool by_letters = !equality && t->kind == TY_STRING;
  bool compare = false;
  for (size_t i = 0; i < sizeof compares / sizeof *compares; i++) {
    if (compares[i].op != n->op) continue;
    compare = true;
    many((Node *[]){n->a, n->b}, 2, v, !by_content && !by_letters);
    compound = !by_content || n->op == T_NE;
    follows |= own; // it can read fields that change
    if (by_content) return text_format("%san.same(%s, %s)", n->op == T_NE ? "!" : "", v[0], v[1]);
    if (by_letters) return text_format("an.compare(%s, %s) %s 0", v[0], v[1], compares[i].js);
    return text_format("%s %s %s", v[0], compares[i].js, v[1]);
  }
  (void)compare;
  many((Node *[]){n->a, n->b}, 2, v, false);
  const char *op = n->op == '&' ? "and" : n->op == '|' ? "or" : n->op == '^' ? "xor" : n->op == T_SHL ? "left" : n->op == T_SHR ? "right" : n->op == '+' ? "add" : n->op == '-' ? "sub" : n->op == '*' ? "mul" : n->op == '%' ? "rest" : "divide";
  const char *kind = t->kind == TY_DECIMAL ? "Dec" : t->kind == TY_FLOAT || n->op == '/' ? "Float" : "Int";
  return text_format("an.%s%s(%s, %s)", op, kind, v[0], v[1]);
}

// Puts the value of a block into `target`.
static void value_block(Node *n, Js target) {
  for (int i = 0; i < n->item_count; i++) {
    Node *line = n->items[i];
    if (i < n->item_count - 1 || line->kind != N_EXPR || n->type->kind == TY_NEVER) {
      statement(line);
      continue;
    }
    Js v = value(line->a);
    LINE("%s = %s", target, v);
  }
}

static void branch(const char *start, Node *n, Js target, const char *end) {
  LINE("%s {", start);
  depth++;
  if (target) value_block(n, target); else block(n);
  depth--;
  LINE("}%s", end);
}

static Js if_value(Node *n) {
  Js c = operand(n->a);
  if (n->b->item_count == 1 && n->c->item_count == 1 && n->b->items[0]->kind == N_EXPR && n->c->items[0]->kind == N_EXPR && n->b->type->kind != TY_NEVER && n->c->type->kind != TY_NEVER) {
    bool reads = follows, used = false;
    Js v[2];
    Buf lines[2];
    int temp = next_temp;
    for (int i = 0; i < 2; i++) {
      Outer before = enter(&lines[i]);
      v[i] = operand((i ? n->c : n->b)->items[0]->a);
      used |= leave(before);
      reads |= follows;
    }
    if (!lines[0].len && !lines[1].len) {
      awaits |= used;
      follows = reads;
      compound = true;
      return text_format("%s ? %s : %s", c, v[0], v[1]);
    }
    next_temp = temp;
  }
  Js name = new_temp();
  LINE("let %s", name);
  branch(text_format("if (%s)", c), n->b, name, "");
  branch("else", n->c, name, "");
  follows = true;
  return name;
}

static bool has_guards(const Node *n) {
  for (int i = 0; i < n->arm_count; i++) if (n->arms[i].guard) return true;
  return false;
}

static void match(Node *n, Js target) {
  Js m = again(n->a), done = !n->c && has_guards(n) ? new_temp() : NULL; // has a line been used?
  if (done) LINE("let %s = false", done);
  if (n->c) n->c->name = m;
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    bool last = i == n->arm_count - 1;
    // The checker made sure that every choice is here, so the last one needs no test.
    if (done) LINE("if (!%s && %s%s === %s) {", done, m, dot_name(n), arm_name(arm));
    else if (last) LINE(i ? "else {" : "{");
    else if (n->c) {
      Js test = value(arm->test);
      LINE("%sif (%s) {", i ? "else " : "", test);
    } else LINE("%sif (%s%s === %s) {", i ? "else " : "", m, dot_name(n), arm_name(arm));
    depth++;
    for (int k = 0; k < arm->name_count; k++)
      if (arm->vars[k]) arm->vars[k]->here = true, LINE("const %s = %s.values[%d]", safe_name(arm->names[k]), m, k);
    if (done && arm->guard) {
      Js test = value(arm->guard);
      LINE("if (%s) {", test);
      depth++;
    }
    if (done) LINE("%s = true", done);
    if (target) value_block(arm->body, target); else block(arm->body);
    if (done && arm->guard) {
      depth--;
      LINE("}");
    }
    depth--;
    LINE("}");
  }
}

static Js catch_value(Node *n, bool as_value) {
  Js name = as_value && n->type->kind != TY_NOTHING ? new_temp() : NULL;
  if (name) LINE("let %s", name);
  LINE("try {");
  depth++;
  Js v = value(n->a);
  if (name) LINE("%s = %s", name, v); else if (*v) LINE("%s", v);
  depth--;
  LINE("} catch (e) {");
  depth++;
  if (n->op) {
    LINE("an.mustNot(e)");
  } else if (n->flag) {
    n->var->here = true;
    LINE("const %s = an.caught(e)", safe_name(n->name));
    block(n->b);
  } else {
    LINE("an.caught(e)");
    LINE("%s = %s", name, value(n->b));
  }
  depth--;
  LINE("}");
  follows = true;
  compound = false;
  return name ? name : "";
}

// The inputs of a call, in the order of the function. What is not given is left to the function.
static Js call_inputs(Node *n, const Fn *fn) {
  int count = n->arg_count, most = 0, before = -1;
  bool in_order = true;
  Node **nodes = mem(sizeof *nodes * (size_t)(count + 1));
  Js *values = mem(sizeof *values * (size_t)(count + 1)), *all = mem(sizeof *all * (size_t)(fn->input_count + 1));
  for (int i = 0; i < count; i++) nodes[i] = n->args[i].value;
  many(nodes, count, values, false);
  for (int i = 0; i < count; i++) in_order &= n->args[i].input > before, before = n->args[i].input;
  for (int i = 0; i < count; i++) {
    int at = n->args[i].input;
    if (!in_order && !stays(nodes[i])) {
      Js name = new_temp();
      LINE("const %s = %s", name, values[i]);
      values[i] = name;
    }
    all[at] = values[i];
    if (at >= most) most = at + 1;
  }
  Buf b = {0};
  buf_text(&b, "");
  for (int i = 0; i < most; i++) buf_format(&b, "%s%s", i ? ", " : "", all[i] ? all[i] : "undefined");
  return b.data ? b.data : "";
}

static Js call(Js function, Node *n, Fn *fn) {
  Js inputs = call_inputs(n, fn);
  bool waits = fn->is_async;
  awaits |= waits;
  follows = true; // it can read a field that changes
  compound = waits;
  return text_format("%s%s(%s)", waits ? "await " : "", function, inputs);
}

// showMap(place, 31.5) of a browser library. Its answer is looked at, because nobody knows what JavaScript gives.
static Js js_call(Node *n) {
  const Fn *fn = n->fn;
  Js *values = mem(sizeof *values * (size_t)(n->arg_count + 1)), all[64] = {0};
  Node **nodes = mem(sizeof *nodes * (size_t)(n->arg_count + 1));
  Buf b = {0};
  int most = 0;
  for (int i = 0; i < n->arg_count; i++) nodes[i] = n->args[i].value;
  many(nodes, n->arg_count, values, false);
  for (int i = 0; i < n->arg_count; i++) {
    int at = n->args[i].input;
    const Type *t = fn->inputs[at].type;
    if (at >= 64) continue;
    all[at] = t == &type_part ? text_format("%s.el", safe_name(nodes[i]->name)) : t->kind == TY_FN ? values[i] : text_format("%s.write(%s)", type_name(fn->inputs[at].type, n->loc), values[i]);
    if (at >= most) most = at + 1;
  }
  for (int i = 0; i < most; i++) buf_format(&b, "%s%s", i ? ", " : "", all[i] ? all[i] : "undefined");
  program->js_libraries[fn->js_library->number - 1]->used = true;
  Js made = text_format("%sjs%d.%s(%s)", fn->is_async ? "await " : "", fn->js_library->number, fn->name, b.len ? b.data : "");
  awaits |= fn->is_async;
  follows = true;
  compound = fn->is_async;
  if (fn->result->kind == TY_NOTHING) return made;
  compound = false;
  return text_format("an.fromLibrary(%s, %s, %s)", type_name(fn->result, n->loc), made, quoted(fn->name));
}

// These fields never leave the server.
static bool is_hidden(const Field *f) { return f->is_private || f->is_secret; }

// Every class that can be behind this call needs the function.
static void use_method(Class *c, Fn *fn) {
  fn->js = member_name(fn->name);
  for (int i = 0; i < program->class_count; i++) {
    const Class *child = program->classes[i];
    if (child->is_interface || !is_same_class(child, c)) continue;
    Fn *own = find_method(child, fn->name);
    if (own) own->js = member_name(own->name);
  }
}

static Js new_object(Node *n) {
  for (int i = 0; i < n->class->field_count; i++)
    if (is_hidden(n->class->fields[i])) {
      error_at(n->loc, "Make it in a `server fn`.", "`%s` has the %s field `%s`, so it cannot be made in the browser", n->class->name, n->class->fields[i]->is_secret ? "secret" : "private", n->class->fields[i]->name);
      return "null";
    }
  return text_format("new %s(%s)", class_name(n->class), call_inputs(n, &n->class->make));
}

// shape is Circle. JavaScript knows no interfaces, so there every class that has it is asked for.
static Js is_value(Node *n) {
  Js v = operand(n->a);
  if (n->flag) { // id is int
    compound = true;
    return text_format("%s%s === %s", v, dot_name(n), quoted(plain(n->a->type)->inputs[n->op]->name));
  }
  bool followed = follows;
  if (!n->class->is_interface) {
    v = text_format("%s instanceof %s", v, class_name(n->class));
  } else {
    Js saved = new_temp();
    Buf b = {0};
    LINE("const %s = %s", saved, v);
    for (int i = 0; i < program->class_count; i++) {
      Class *c = program->classes[i];
      if (c->is_interface || !is_same_class(c, n->class) || (c->parent && is_same_class(c->parent, n->class))) continue;
      buf_format(&b, "%s%s instanceof %s", b.len ? " || " : "", saved, class_name(c));
    }
    v = b.len ? text_format("(%s)", b.data) : "false";
  }
  follows = followed;
  compound = true;
  return v;
}

// user with { age: 31 }
static Js changed_copy(Node *n) {
  Node **nodes = mem(sizeof *nodes * (size_t)(n->arg_count + 1));
  Js *v = mem(sizeof *v * (size_t)(n->arg_count + 1));
  Buf b = {0};
  nodes[0] = n->a;
  for (int i = 0; i < n->arg_count; i++) {
    const Field *f = n->class->fields[n->args[i].input];
    if (is_hidden(f)) error_at(n->args[i].loc, "Do it in a `server fn`.", "`%s` never leaves the server, so the browser cannot set it", f->name);
    nodes[i + 1] = n->args[i].value;
  }
  many(nodes, n->arg_count + 1, v, false);
  for (int i = 0; i < n->arg_count; i++) buf_format(&b, "%s%s: %s", i ? ", " : "", member_name(n->args[i].name), v[i + 1]);
  follows = true; // it reads every field
  return text_format("an.changedCopy(%s, { %s })", v[0], b.data);
}

static Js go_to(Node *n) {
  Node **nodes = mem(sizeof *nodes * (size_t)n->arg_count);
  Js *values = mem(sizeof *values * (size_t)n->arg_count);
  for (int i = 0; i < n->arg_count; i++) nodes[i] = n->args[i].value;
  many(nodes, n->arg_count, values, false);
  Js to = values[0];
  Buf b = {0};
  bool tab = false;
  for (int i = 1; i < n->arg_count; i++)
    if (!strcmp(n->args[i].name, "newTab")) tab = true;
    else if (strcmp(n->args[i].name, "permanent")) buf_format(&b, "%s[%s, %s, %s]", b.len ? ", " : "", quoted(n->args[i].name), type_name(nodes[i]->type, nodes[i]->loc), values[i]);
  if (b.len) to = text_format("an.addressWith(%s, [%s])", to, b.data);
  if (tab) return text_format("an.openTab(%s)", to);
  return text_format("%s.goTo(%s)", owner && owner->is_page ? "p" : "at.page", to);
}

static Js call_builtin(Node *n) {
  Node *first = n->arg_count ? n->args[0].value : NULL;
  switch (n->builtin) {
    case B_PRINT: {
      Js v = value(first);
      return text_format("console.log(%s)", show_value(first, v));
    }
    case B_DIV: {
      Js v[2];
      many((Node *[]){first, n->args[1].value}, 2, v, false);
      return text_format("an.div(%s, %s)", v[0], v[1]);
    }
    case B_TO_INT: case B_TO_FLOAT: case B_TO_DECIMAL: {
      static const char *const from[] = {[TY_INT] = "int", [TY_FLOAT] = "float", [TY_DECIMAL] = "dec"}, *const to[] = {[TY_INT] = "Int", [TY_FLOAT] = "Float", [TY_DECIMAL] = "Dec"};
      Js v = value(first);
      if (first->type == n->type) return v;
      compound = false;
      return text_format("an.%sTo%s(%s)", from[first->type->kind], to[n->type->kind], v);
    }
    case B_GO_TO: return go_to(n);
    case B_TOAST: return text_format("an.toast(%s)", value(first));
    case B_IS_LOADING: case B_ERROR_OF: case B_RELOAD:
      follows = true;
      compound = false;
      return text_format("%s.%s", safe_name(first->var->name), n->builtin == B_IS_LOADING ? "loading.v" : n->builtin == B_ERROR_OF ? "error.v" : "again()");
    case B_ENV: return cannot(n, "`env`");
    default: return cannot(n, text_format("`%s`", n->name));
  }
}

static Js item_function(Node *n) {
  if (n->kind == N_CONVERT) n = n->a;
  Js f = operand(n);
  if (n->kind == N_LAMBDA) return f[0] == '(' ? text_copy(f + 1, strlen(f) - 2) : f;
  return text_format("(x$) => %s(x$)", f);
}

// a.name(inputs) with the function of library.js.
static Js call_library(Node *n) {
  const LibFn *f = n->lib;
  if (!f->js) return cannot(n, text_format("`%s`", f->name));
  uses_library_js = true;
  int count, first = n->a && !(f->flags & L_CHANGES);
  library_inputs(f, &count);
  Place *place = f->flags & L_CHANGES ? find_place(n->a) : NULL;
  Node **nodes = mem(sizeof *nodes * (size_t)(n->arg_count + 1));
  Js *v = mem(sizeof *v * (size_t)(n->arg_count + 1)), *in = mem(sizeof *in * (size_t)(count + 1));
  if (first) nodes[0] = n->a;
  for (int i = 0; i < n->arg_count; i++) nodes[first + i] = n->args[i].value;
  many(nodes, first + n->arg_count, v, false);
  bool reads = follows;
  if (f->needs == NEEDS_EQUAL && n->a) {
    reads |= use_equal(n->a->type, 0);
    for (int i = 0; i < n->arg_count; i++) if (n->args[i].value->type->kind == TY_FN) reads |= use_equal(n->args[i].value->type->result, 0);
  }
  for (int i = 0; i < n->arg_count; i++) in[n->args[i].input] = v[first + i];
  Buf b = {0};
  buf_format(&b, "lib.%s(", f->js);
  if (n->a) buf_text(&b, place ? read_place(place) : v[0]);
  for (int i = 0; i < count; i++) buf_format(&b, "%s%s", i || n->a ? ", " : "", in[i] ? in[i] : "null");
  if (strchr(f->c, '%')) { // one function for all types of numbers
    TypeKind k = plain(n->type)->kind;
    buf_format(&b, ", \"%s\"", k == TY_INT ? "int" : k == TY_FLOAT ? "float" : "dec");
  }
  buf_text(&b, ")");
  follows = reads;
  compound = false;
  if (!place) return b.data;
  write_place(place, b.data); // insert and addAll give the new list
  return "";
}

static Js builtin_method(Node *n) {
  Js v[3] = {"", "", ""};
  if (n->method == M_ADD || n->method == M_LIST_REMOVE || n->method == M_SET || n->method == M_MAP_REMOVE || n->method == M_SET_ADD || n->method == M_SET_REMOVE) return change(n);
  if (n->method == M_PARSE) return text_format("an.parse%s(%s)", n->type->kind == TY_INT ? "Int" : n->type->kind == TY_FLOAT ? "Float" : "Dec", value(n->args[0].value));
  if (n->method == M_ONE_OF) {
    Js text = value(n->args[0].value);
    Buf b = {0};
    buf_format(&b, "an.fromName(%s, [", text);
    for (int i = 0; i < n->item_count; i++) buf_format(&b, "%s[\"%s\", %s]", i ? ", " : "", n->items[i]->name2, value(n->items[i]));
    buf_text(&b, "])");
    compound = false;
    return b.data;
  }
  if (n->method == M_EACH || n->method == M_FILTER) {
    Js list = operand(n->a);
    bool reads = follows;
    Js f = n->arg_count ? item_function(n->args[0].value) : NULL;
    follows |= reads;
    compound = false;
    return text_format("%s.%s(%s)", list, n->method == M_EACH ? "map" : "filter", f);
  }
  many((Node *[]){n->a, n->arg_count ? n->args[0].value : NULL, n->arg_count > 1 ? n->args[1].value : NULL}, n->arg_count + 1, v, true);
  Js s = v[0], a = v[1];
  switch (n->method) {
    case M_TEXT_LENGTH: case M_LIST_LENGTH: case M_MAP_LENGTH: return text_format("an.length(%s)", s);
    case M_TRIM: return text_format("an.trim(%s)", s);
    case M_UPPER: return text_format("an.upper(%s)", s);
    case M_LOWER: return text_format("an.lower(%s)", s);
    case M_SPLIT: return text_format("an.splitText(%s, %s)", s, a);
    case M_REPLACE: return text_format("an.replace(%s, %s, %s)", s, a, v[2]);
    case M_TEXT_CONTAINS: return text_format("%s.includes(%s)", s, a);
    case M_STARTS_WITH: return text_format("%s.startsWith(%s)", s, a);
    case M_ENDS_WITH: return text_format("%s.endsWith(%s)", s, a);
    case M_LIST_GET: case M_MAP_GET: return text_format("an.get(%s, %s)", s, a);
    case M_LIST_CONTAINS:
      follows |= use_equal(n->a->type, 0);
      return text_format("an.contains(%s, %s)", s, a);
    case M_JOIN: return text_format("%s.join(%s)", s, a);
    case M_HAS: return text_format("%s.has(%s)", s, a);
    default: return text_format("an.keys(%s)", s);
  }
}

static Js read_field(Node *n) {
  const Class *c = n->a->type->class;
  for (int i = 0; i < c->field_count; i++)
    if (!strcmp(c->fields[i]->name, n->name) && is_hidden(c->fields[i])) {
      error_at(n->loc, "Use it in a `server fn`, and send only what the visitor may see.", "`%s` is %s, so it never goes to the browser", n->name, c->fields[i]->is_secret ? "secret" : "private");
      return "null";
    }
  Js object = operand(n->a);
  if (is_changing_field(n)) follows = true;
  return text_format("%s.%s", object, member_name(n->name));
}

static Js list_value(Node *n) {
  Js *v = mem(sizeof *v * (size_t)(n->item_count + 1));
  Node **nodes = mem(sizeof *nodes * (size_t)(n->item_count + 1));
  int count = 0;
  bool map = n->kind == N_MAP;
  for (int i = 0; i < n->item_count; i++) { // the second part of `...other` in a map has no value
    if (n->items[i]->kind != N_SPREAD) nodes[count++] = n->items[i];
    else if (n->items[i]->a) nodes[count++] = n->items[i]->a;
  }
  many(nodes, count, v, false);
  Buf b = {0};
  buf_text(&b, map ? "new Map([" : "[");
  for (int i = 0, k = 0; i < n->item_count; i++) {
    if (i) buf_text(&b, ", ");
    if (n->items[i]->kind == N_SPREAD) buf_format(&b, "...%s", v[k++]), i += map;
    else if (map) buf_format(&b, "[%s, %s]", v[k], v[k + 1]), k += 2, i++;
    else buf_text(&b, v[k++]);
  }
  buf_text(&b, map ? "])" : "]");
  return b.data;
}

// a?.name
static Js safe_value(Node *n) {
  Js a = again(n->a);
  bool reads = follows;
  n->c->name = a;
  Buf b;
  Outer before = enter(&b);
  Js v = operand(n->b);
  if (!b.len && *v) {
    awaits |= leave(before);
    follows |= reads;
    compound = true;
    return text_format("%s === null ? null : %s", a, v);
  }
  Js name = n->type->kind == TY_NOTHING ? NULL : new_temp();
  if (name) LINE("%s = %s", name, v); else if (*v) LINE("%s", v);
  bool used = leave(before);
  awaits |= used;
  if (name) LINE("let %s = null", name);
  LINE("if (%s !== null) %s", a, braces(&b));
  follows |= reads;
  return name ? name : "";
}

static Js default_value(Node *n) {
  Js a = operand(n->a);
  bool reads = follows;
  Buf b;
  Outer before = enter(&b);
  Js other = operand(n->b);
  if (!b.len) {
    awaits |= leave(before);
    follows |= reads;
    compound = true;
    return text_format("%s ?? %s", a, other);
  }
  Js name = new_temp();
  LINE("%s = %s", name, other);
  bool used = leave(before);
  awaits |= used;
  LINE("let %s = %s", name, a);
  LINE("if (%s === null) %s", name, braces(&b));
  follows |= reads;
  return name;
}

static Js value_of(Node *n) {
  switch (n->kind) {
    case N_INT: case N_FLOAT: return written_number(n, plain(n->type), false);
    case N_BOOL: return n->flag ? "true" : "false";
    case N_NULL: return "null";
    case N_TEXT: return quoted(n->name);
    case N_STRING: return text_value(n);
    case N_TRANSLATE: return translated(n);
    case N_HTML: return html_value(n);
    case N_TEMP:
      if (n->name2) return follows = true, n->name2; // form.isValid
      return n->c ? n->c->name : n->name;
    case N_NAME: return out_of_union(var_name(n->var, n), n->var, n->type);
    case N_FIELD: return n->method ? builtin_method(n) : read_field(n);
    case N_INDEX: {
      Js v[2];
      many((Node *[]){n->a, n->b}, 2, v, false);
      return text_format("an.%s(%s, %s)", n->a->type->kind == TY_MAP ? "get" : "at", v[0], v[1]);
    }
    case N_LIST: case N_MAP:
      if (n->type->small) error_at(n->loc, text_format("Use [%s] here.", n->type->item->name), "`%s` is only for the server and for programs", n->type->name);
      return list_value(n);
    case N_NEW_SET: {
      Js list = n->a ? value_of(n->a) : "";
      compound = false;
      return text_format("new Set(%s)", list);
    }
    case N_CALL:
      if (n->builtin) return call_builtin(n);
      if (n->fn->library) return cannot(n, text_format("The C function `%s`", n->fn->name));
      if (is_ai_fn(n->fn)) return cannot(n, "`ai`");
      if (n->fn->js_library) return js_call(n);
      return call(n->fn->is_local ? safe_name(n->fn->name) : fn_name(n->fn), n, n->fn);
    case N_CALL_VALUE: {
      Js *v = mem(sizeof *v * (size_t)(n->arg_count + 2));
      Node **nodes = mem(sizeof *nodes * (size_t)(n->arg_count + 1));
      nodes[0] = n->a;
      for (int i = 0; i < n->arg_count; i++) nodes[i + 1] = n->args[i].value;
      many(nodes, n->arg_count + 1, v, true);
      Buf b = {0};
      if (n->a->type->is_async) awaits = true;
      buf_format(&b, "%s%s(", n->a->type->is_async ? "await " : "", v[0]);
      for (int i = 1; i <= n->arg_count; i++) buf_format(&b, "%s%s", i > 1 ? ", " : "", v[i]);
      buf_text(&b, ")");
      follows = true;
      return b.data;
    }
    case N_METHOD: {
      if (!n->fn) return builtin_method(n);
      if (is_ai_fn(n->fn)) return cannot(n, "`ai`");
      if (n->fn->is_async) return cannot(n, text_format("`%s`", n->name));
      use_method(n->class, n->fn);
      if (n->op == SIGN_SWAPPED) { // a > b runs b < a, but `a` is still worked out first
        Js v[2];
        many((Node *[]){n->args[0].value, n->a}, 2, v, true);
        if (!stays(n->args[0].value) && !stays(n->a)) {
          Js name = new_temp();
          LINE("const %s = %s", name, v[0]);
          v[0] = name;
        }
        follows = true;
        return text_format("%s.%s(%s)", v[1], member_name(n->name), v[0]);
      }
      Js object = operand(n->a);
      return call(text_format("%s.%s", object, member_name(n->name)), n, n->fn);
    }
    case N_SUPER: n->fn->js = member_name(n->fn->name); return call(text_format("super.%s", member_name(n->name)), n, n->fn);
    case N_NEW: return new_object(n);
    case N_WITH: return changed_copy(n);
    case N_CHOICE: {
      Js name = text_format("%s.make.%s", enum_name(n->type->choices), n->name);
      return n->fn->input_count ? text_format("%s(%s)", name, call_inputs(n, n->fn)) : name;
    }
    case N_LAMBDA: return short_function(n->fn);
    case N_FN_VALUE: return fn_name(n->fn);
    case N_RULED: return cannot(n, text_format("`%s.from`", n->declared->name));
    case N_CONVERT:
      if (is_null(n)) return "null";
      if (is_union(plain(n->type)) && plain(n->type) != plain(n->a->type)) {
        Js v = value(n->a);
        compound = false;
        return into_union(v, n->a->type, n->type);
      }
      return value(n->a);
    case N_TRY: return value(n->a);
    case N_CATCH: return catch_value(n, true);
    case N_DEFAULT: return default_value(n);
    case N_SAFE: return safe_value(n);
    case N_IF: return if_value(n);
    case N_MATCH: {
      Js name = new_temp();
      LINE("let %s", name);
      match(n, name);
      follows = true;
      return name;
    }
    case N_IS: return is_value(n);
    case N_NOT: {
      Js v = operand(n->a);
      compound = true;
      return text_format("!%s", v);
    }
    case N_NEGATE:
      if (n->a->kind == N_INT || n->a->kind == N_FLOAT) {
        compound = true;
        return written_number(n->a, plain(n->type), true);
      } else {
        const Type *t = plain(n->type);
        Js v = operand(n->a);
        compound = t->kind == TY_FLOAT;
        return t->kind == TY_FLOAT ? text_format("-%s", v) : text_format("an.sub%s, %s)", t->kind == TY_INT ? "Int(0" : "Dec(0n", v);
      }
    case N_BINARY: return binary(n);
    case N_SLEEP: {
      Js ms = value(n->args[0].value);
      awaits = true;
      return text_format("await new Promise((done) => setTimeout(done, %s))", ms);
    }
    case N_ALL: return cannot(n, n->op == GROUP_FIRST ? "`first`" : n->op == GROUP_WITHIN ? "`within`" : "`all`");
    case N_HTTP: return cannot(n, "`http`");
    case N_LIBRARY: return call_library(n);
    case N_LOG: return cannot(n, "`log`");
    case N_SERVER:
      if (!strcmp(n->name, "line_send")) return text_format("%s.send(%s)", safe_name(n->items[0]->name), value(n->items[1]));
      if (!strncmp(n->name, "browser", 7)) { // see browser_words.h
        bool waits = n->name[7] == '_';
        Js v[2] = {"", ""};
        many(n->items, n->item_count, v, false);
        awaits |= waits;
        return text_format("%san.%s(%s%s%s)", waits ? "await " : "", strchr(n->name, ' ') + 1, v[0], n->item_count > 1 ? ", " : "", v[1]);
      }
      if (!strncmp(n->name, "part_get ", 9)) return text_format("%s.%s", safe_name(n->items[0]->name), n->name + 9);
      if (!strncmp(n->name, "part_do ", 8)) return text_format("%s.%s(%s)", safe_name(n->items[0]->name), n->name + 8, n->item_count > 1 ? value(n->items[1]) : "");
      if (!strcmp(n->name, "line_close")) return text_format("%s.close()", safe_name(n->items[0]->name));
      return strcmp(n->name, "set_language") ? cannot(n, "This") : text_format("an.chooseLanguage(%s)", value(n->items[0]));
    case N_QUEUE: return cannot(n, n->fn->on_event ? text_format("`on %s`", n->fn->on_event) : text_format("The job `%s`", n->fn->name));
    case N_DB: case N_DATABASE: return cannot(n, "The database");
    case N_AUTH: return cannot(n, "`auth`");
    case N_FILE: return cannot(n, "`file`");
    case N_JSON: return cannot(n, "`json`");
    case N_MORE: return cannot(n, n->op < MORE_ARGS ? "`Json`" : n->op == MORE_VISIT ? "`visit`" : n->op <= MORE_RUN ? "`program`" : n->op == MORE_PARALLEL ? "`parallel`" : n->op <= MORE_JOB_STOP ? "`background`" : n->op <= MORE_SHARED_CHANGE ? "`shared`" : n->op >= MORE_EXCEL_READ ? "`excel`" : n->op >= MORE_PDF_NEW ? "`Pdf`" : n->op >= MORE_IMAGE_READ ? "`image`" : n->op == MORE_EMAIL ? "`email`" : n->op == MORE_IN_LANGUAGE ? "`inLanguage`" : "`cache`");
    default: return cannot(n, "This");
  }
}

static Js value(Node *n) {
  follows = compound = false;
  return value_of(n);
}

// ---------- Statements ----------

static void line_value(Node *n) {
  Js v = value(n);
  if (*v) LINE("%s%s", strchr("([`", *v) ? ";" : "", v); // JavaScript would join it with the line before
}

// The values of a function with `yield`. In JavaScript that is a function*.
static Js each_values(Node *n, Js list) {
  const Node *call = n->a;
  while (call->kind == N_TRY) call = call->a;
  if (call->fn && call->fn->is_async) return cannot(n->a, "An `async` function that gives its values one by one");
  return n->b ? text_format("an.take(%s, %s)", list, value(n->b)) : list;
}

static void for_each(Node *n) {
  if (n->op == FOR_RANGE) {
    Js ends[3], end = new_temp(), name = safe_name(n->name);
    many((Node *[]){n->a, n->b, n->by}, n->by ? 3 : 2, ends, false);
    if (n->by && n->by->kind == N_INT) LINE("for (let %s = %s, %s = %s; %s <= %s; %s += %s) {", name, ends[0], end, ends[1], name, end, name, ends[2]);
    else if (n->by) {
      Js step = new_temp();
      LINE("for (let %s = %s, %s = %s, %s = an.step(%s); %s > 0 ? %s <= %s : %s >= %s; %s += %s) {", name, ends[0], end, ends[1], step, ends[2], step, name, end, name, end, name, step);
    } else LINE("for (let %s = %s, %s = %s; %s <= %s; %s++) {", name, ends[0], end, ends[1], name, end, name);
  } else {
    Js list = value(n->a);
    if (n->op == FOR_EACH) list = each_values(n, list);
    if (!n->var2) LINE("for (const %s of %s) {", safe_name(n->name), list);
    else LINE("for (const [%s, %s] of %s%s) {", safe_name(n->name), safe_name(n->name2), compound ? text_format("(%s)", list) : list, n->op == FOR_MAP ? "" : ".entries()");
  }
  n->var->here = true;
  if (n->var2) n->var2->here = true;
  depth++;
  block(n->c);
  depth--;
  LINE("}");
}

static void statement(Node *n) {
  switch (n->kind) {
    case N_LET: {
      Js v = value(n->a);
      n->var->here = true;
      LINE("%s %s = %s", n->flag ? "let" : "const", safe_name(n->name), v);
      break;
    }
    case N_LET_GROUP: {
      Js v = value(n->a); // `all` is an error: it is only for the server
      if (!is_many(n->a->type)) break;
      Js all = new_temp();
      LINE("const %s = %s", all, v);
      for (int i = 0; i < n->item_count; i++) {
        if (!n->items[i]->var) continue;
        n->items[i]->var->here = true;
        LINE("%s %s = %s.v%d", n->flag ? "let" : "const", safe_name(n->items[i]->name), all, i + 1);
      }
      break;
    }
    case N_SET: {
      Place *p = find_place(n->b);
      if (n->c) n->c->name = n->b->kind == N_NAME ? out_of_union(read_place(p), n->b->var, n->c->type) : read_place(p);
      Js v = value(n->a);
      write_place(p, v);
      break;
    }
    case N_EXPR:
      if (n->a->kind == N_IF) {
        Js c = value(n->a->a);
        LINE("if (%s) {", c);
        depth++;
        block(n->a->b);
        depth--;
        if (n->a->c) {
          LINE("} else {");
          depth++;
          block(n->a->c);
          depth--;
        }
        LINE("}");
      } else if (n->a->kind == N_MATCH) match(n->a, NULL);
      else if (n->a->kind == N_CATCH && (n->a->flag || n->a->type->kind == TY_NOTHING)) catch_value(n->a, false);
      else line_value(n->a);
      break;
    case N_YIELD: {
      Js v = value(n->a);
      LINE("yield %s", v);
      break;
    }
    case N_TRY_BLOCK: {
      Js undo = n->flag ? new_temp() : NULL;
      if (undo) LINE("const %s = an.optimistic()", undo);
      LINE("try {");
      depth++;
      block(n->b);
      depth--;
      LINE("} catch (e) {");
      depth++;
      n->var->here = true;
      if (undo) LINE("%s()", undo);
      LINE("const %s = an.caught(e)", safe_name(n->name));
      block(n->c);
      depth--;
      LINE("}");
      break;
    }
    case N_WHILE: {
      Buf b;
      Outer before = enter(&b);
      if (n->op) depth++;
      Js c = value(n->a);
      if (n->op) depth--;
      bool lines = b.len > 0;
      if (n->op) { // do { } while. With more lines for the condition, the first turn leaves them out
        awaits |= leave(before);
        Js first = lines ? new_temp() : NULL;
        if (lines) LINE("for (let %s = true;; %s = false) {", first, first); else LINE("do {");
        depth++;
        if (lines) {
          LINE("if (!%s) {", first);
          buf_text(out, b.data);
          LINE("  if (!(%s)) break", c);
          LINE("}");
        }
        block(n->b);
        depth--;
        if (lines) LINE("}"); else LINE("} while (%s)", c);
        break;
      }
      if (lines) LINE("if (!(%s)) break", c);
      awaits |= leave(before);
      LINE("while (%s) {", lines ? "true" : c);
      if (lines) buf_text(out, b.data);
      depth++;
      block(n->b);
      depth--;
      LINE("}");
      break;
    }
    case N_FOR: for_each(n); break;
    case N_BLOCK:
      LINE("{");
      depth++;
      block(n);
      depth--;
      LINE("}");
      break;
    case N_BREAK: LINE("break"); break;
    case N_CONTINUE: LINE("continue"); break;
    case N_FAIL:
      if (n->a->type->kind == TY_CLASS) LINE("an.failWith(%s)", value(n->a)); else LINE("an.fail(%s%s)", value(n->a), n->flag ? ", \"PublicError\"" : ""); break;
    case N_RETURN:
      if (n->a) LINE("return %s", value(n->a)); else LINE("return");
      break;
    default: break;
  }
}

static void lines_of(Node *n, int from) {
  for (int i = from; i < n->item_count; i++) {
    if (n->items[i]->kind != N_DEFER) {
      statement(n->items[i]);
      continue;
    }
    LINE("try {");
    depth++;
    lines_of(n, i + 1);
    depth--;
    LINE("} finally {");
    depth++;
    block(n->items[i]->b);
    depth--;
    LINE("}");
    return;
  }
}

static void block(Node *n) { lines_of(n, 0); }

// ---------- Functions and classes ----------

// (a, b = 5), with what an input is when it is not given.
static Js input_list(const Fn *fn, const char *first, bool on_view) {
  Buf b = {0};
  buf_format(&b, "(%s", first);
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    if (in->var) in->var->here = true;
    buf_format(&b, "%s%s", b.len > 1 ? ", " : "", safe_name(in->name));
    if (!in->fallback) continue;
    Js v = later(in->fallback->value, "()");
    if (on_view) v = text_format("an.computed(%s)", v);
    else if (!strncmp(v, "() => {", 7)) v = text_format("(%s)()", v);
    else v += 6;
    buf_format(&b, " = %s", v);
  }
  buf_text(&b, ")");
  return b.data;
}

static void function(Fn *fn, const char *start) {
  Buf b;
  Js inputs = input_list(fn, "", false);
  Outer before = enter(&b);
  block(fn->body);
  leave(before);
  if (fn->result && fn->result->kind == TY_EACH) start = !strncmp(start, "function ", 9) ? text_format("function* %s", start + 9) : text_format("*%s", start);
  LINE("%s%s%s {", fn->is_async ? "async " : "", start, inputs);
  if (b.len) buf_text(out, b.data);
  LINE("}");
}

static void class_code(Class *c) {
  int from = c->parent ? c->parent->make.input_count : 0;
  LINE("class %s%s {", class_name(c), c->parent ? text_format(" extends %s", class_name(c->parent)) : "");
  depth++;
  // Private fields never go to the browser.
  Fn make = {0};
  Buf parents = {0};
  if (c->is_error) buf_text(&parents, quoted(c->name)); // its `kind`
  int cap = 0;
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (is_hidden(f) || (c->is_error && i == 1)) continue; // 1: `kind`
    LIST_ADD(make.inputs, make.input_count, cap, ((Input){.name = f->name, .loc = f->loc, .type = f->type, .fallback = f->fallback}));
    if (f->class != c) buf_format(&parents, "%s%s", parents.len ? ", " : "", safe_name(f->name));
  }
  (void)from;
  LINE("constructor%s {", input_list(&make, "", false));
  depth++;
  if (c->parent) LINE("super(%s)", parents.len ? parents.data : "");
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (is_hidden(f) || f->class != c) continue;
    if (f->is_var) LINE("this.%s$ = an.state(%s)", f->name, safe_name(f->name));
    else LINE("this.%s = %s", member_name(f->name), safe_name(f->name));
  }
  depth--;
  LINE("}");
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (is_hidden(f) || f->class != c || !f->is_var) continue;
    LINE("get %s() { return this.%s$.v }", member_name(f->name), f->name);
    LINE("set %s(value) { this.%s$.v = value }", member_name(f->name), f->name);
  }
  for (int i = 0; i < c->method_count; i++) if (c->methods[i]->js && c->methods[i]->body) function(c->methods[i], member_name(c->methods[i]->name));
  for (int i = 0; i < c->interface_count; i++) // ready code of its interfaces
    for (int k = 0; k < c->interfaces[i]->method_count; k++) {
      Fn *fn = c->interfaces[i]->methods[k];
      if (fn->js && fn->body && find_method(c, fn->name) == fn) function(fn, member_name(fn->name));
    }
  if (c->is_many) {
    Buf all = {0};
    for (int i = 0; i < c->field_count; i++) buf_format(&all, " && an.same(this.%s, other.%s)", member_name(c->fields[i]->name), member_name(c->fields[i]->name));
    LINE("$equal(other) { return other instanceof %s%s }", class_name(c), all.data);
  }
  if (find_method(c, "==") && find_method(c, "==")->js) { // for an.same
    Fn *fn = find_method(c, "==");
    Buf fits = {0};
    for (int i = 0; i < program->class_count; i++) {
      Class *k = program->classes[i];
      if (k->in_browser && !k->is_interface && is_same_class(k, fn->inputs[0].type->class)) buf_format(&fits, "%sother instanceof %s", fits.len ? " || " : "", class_name(k));
    }
    LINE("$equal(other) { return (%s) && this.%s(other) }", fits.len ? fits.data : "false", member_name("=="));
  }
  depth--;
  LINE("}");
}

static void class_type(Class *c) {
  Buf b = {0};
  for (int i = 0; i < c->field_count; i++)
    if (!is_hidden(c->fields[i])) buf_format(&b, "%s[%s, %s]", b.len ? ", " : "", quoted(c->fields[i]->name), type_name(c->fields[i]->type, c->loc));
  LINE("const %sType = an.object(() => %s, () => [%s])", class_name(c), class_name(c), b.len ? b.data : "");
}

static void enum_code(Enum *e) {
  Buf b = {0};
  for (int i = 0; i < e->choice_count; i++) {
    const Choice *c = &e->choices[i];
    buf_format(&b, "%s[%s%s", i ? ", " : "", quoted(c->name), c->make.input_count ? ", () => [" : "");
    for (int k = 0; k < c->make.input_count; k++) {
      Type *t = c->make.inputs[k].type;
      buf_format(&b, "%s[%s, %s]", k ? ", " : "", quoted(c->make.inputs[k].name), plain(t)->kind == TY_FN || plain(t)->kind == TY_HTML || (plain(t)->kind == TY_CLASS && plain(t)->class->is_interface) ? "null" : type_name(t, c->make.inputs[k].loc));
    }
    buf_text(&b, c->make.input_count ? "]]" : "]");
  }
  LINE("const %s = an.choices(%s)", enum_name(e), b.data);
}

// [the number of the input with the row, the table, the name of its id], or null
static Js offline_row(const Fn *fn) {
  for (int i = 0; i < program->route_count; i++) {
    const Route *r = program->routes[i];
    if (r->fn != fn || !r->row_now) continue;
    const Class *c = plain(fn->inputs[r->row_input].type)->class;
    for (int k = 0; k < program->table_count; k++) {
      const Table *t = program->tables[k];
      if (t->class == c) return text_format("[%d, %s, %s]", r->row_input, quoted(t->name), quoted(c->fields[t->auto_field]->name));
    }
  }
  return "null";
}

static void server_function(Fn *fn) {
  Buf b = {0};
  for (int i = 0; i < fn->input_count; i++) buf_format(&b, "%s[%s, %s]", i ? ", " : "", quoted(fn->inputs[i].name), type_name(fn->inputs[i].type, fn->inputs[i].loc));
  if (fn->is_offline) LINE("const %s = an.offline(%s, [%s], %s, %s)", fn->js, quoted(call_name(fn)), b.len ? b.data : "", offline_row(fn), fn->user_var || fn->needs_user ? "true" : "false");
  else LINE("const %s = an.server(%s, [%s], %s)", fn->js, quoted(call_name(fn)), b.len ? b.data : "", type_name(fn->result, fn->loc));
}

// The last part of the address of a `server fn`.
const char *call_name(const Fn *fn) {
  int file = file_of(fn->loc.pos);
  return file ? text_format("%s-%d", fn->name, file) : fn->name;
}

// ---------- The screen ----------

static Js event(Node *n) {
  if (n->kind == N_CONVERT) n = n->a;
  int count = n->type->input_count;
  Js v = value(n);
  if (n->kind == N_LAMBDA) return v;
  return count ? text_format("(...x$) => %s(...x$)", v) : text_format("() => %s()", v);
}

// [does it want an int?, the function]
static Js drop_event(Node *n) {
  const Node *f = n->kind == N_CONVERT ? n->a : n;
  return text_format("[%s, %s]", f->type->inputs[0]->kind == TY_INT ? "true" : "false", event(n));
}

static Js inside(Node *n, const char *inputs) {
  Buf b;
  Outer before = enter(&b);
  parts(n, 0);
  leave(before);
  return text_format("%s => {\n%s%*s}", inputs, b.len ? b.data : "", depth * 2, "");
}

static Js bind(Node *n) {
  Js read = later(n, "()");
  Buf b;
  Outer before = enter(&b);
  write_place(find_place(n), "x$");
  leave(before);
  return text_format("[%s, (x$) => %s]", read, braces(&b));
}

static void use_icon(const char *name) {
  const char *path = icon_path(name), *entry = path ? text_format("%s: %s, ", quoted(name), quoted(path)) : NULL;
  if (entry && (!icon_list.len || !strstr(icon_list.data, entry))) buf_text(&icon_list, entry);
}

static void use_icons(const Node *n, const ScreenPart *part) {
  static const char *const own[][4] = {{"menu", "menu"}, {"accordion", "plus"}, {"dialog", "close"}, {"alert", "check", "info", "warning"}, {"darkMode", "moon", "sun"}};
  for (size_t i = 0; i < sizeof own / sizeof *own; i++)
    for (int k = 1; k < 4 && !strcmp(own[i][0], part->name); k++) if (own[i][k]) use_icon(own[i][k]);
  for (int i = 0; i < n->arg_count; i++) {
    const PartInput *in = input_of(n, i);
    const Node *v = n->args[i].value;
    if (in && !strcmp(in->name, "clear")) use_icon("close");
    if (!in || in->kind != PART_ICON) continue;
    if (v->kind == N_STRING && v->item_count == 1 && v->items[0]->kind == N_TEXT) use_icon(v->items[0]->name); else all_icons = true;
  }
}

static void screen_part(Node *n) {
  const ScreenPart *part = part_of(n);
  if (n->data) {
    error_at(n->loc, "Put it on a page without `state`, `timer` and events such as `onClick`. It already changes without loading the page again.", "`dataTable` is made on the server, but this page has code for the browser");
    return;
  }
  if (!strcmp(part->name, "rows")) {
    error_at(n->loc, "Put it on a page without `state` and events. Or keep the rows in a `state`, and show them with `for`.", "`rows` is made on the server, but this page has code for the browser");
    return;
  }
  use_icons(n, part);
  bool on_button = !strcmp(part->name, "button");
  Buf props = {0}, css = {0}, classes = {0};
  for (int i = 0; i < n->arg_count; i++)
    if (n->args[i].input == LOOK_LATER) buf_format(&css, "%s%s: %s", css.len ? ", " : "", on_button && !strcmp(n->args[i].name, "color") ? "fill" : n->args[i].name, on_part(n->args[i].value));
#define PROP(name, v) buf_format(&props, "%s%s: %s", props.len ? ", " : "", name, v)
  for (int i = 0; i < n->arg_count; i++) {
    if (n->args[i].input == LOOK_CLASS) buf_format(&classes, ", %s", on_part(n->args[i].value));
    if (n->args[i].input == LOOK_ATTRIBUTES) PROP("attributes", on_part(n->args[i].value));
  }
  if (classes.len) PROP("class", text_format("an.classes(%s%s)", quoted(n->look ? n->look : ""), classes.data));
  else if (n->look) PROP("class", quoted(n->look));
  if (css.len) PROP("css", text_format("{ %s }", css.data));
  for (int k = 0; part->inputs[k].name; k++)
    for (int i = 0; i < n->arg_count; i++) {
      if (n->args[i].input != k) continue;
      Node *v = n->args[i].value;
      PartKind kind = part->inputs[k].kind;
      PROP(part->inputs[k].name, kind == PART_EVENT || kind == PART_KEY ? event(v) : kind == PART_DROP ? drop_event(v) : kind == PART_BIND ? bind(v) : on_part(v));
    }
  Buf heard = {0}; // see src/events.h
  for (int i = 0; i < n->arg_count; i++)
    if (n->args[i].input == LOOK_EVENT && !strcmp(n->args[i].name, "as")) PROP("partName", safe_name(n->args[i].value->name));
    else if (n->args[i].input == LOOK_EVENT) buf_format(&heard, "%s%s: %s", heard.len ? ", " : "", n->args[i].name, n->args[i].name[0] == 'o' && n->args[i].name[2] != 'l' ? event(n->args[i].value) : later(n->args[i].value, "()"));
  if (heard.len) PROP("partEvents", text_format("{ %s }", heard.data));
#undef PROP
  Js all = props.len ? text_format("{ %s }", props.data) : "{}";
  if (n->b) LINE("at.%s(%s, %s)", part->name, all, inside(n->b, "(at)"));
  else LINE("at.%s(%s)", part->name, all);
}

static void show_view(Node *n) {
  const Fn *fn = n->fn;
  Js *all = mem(sizeof *all * (size_t)(fn->input_count + 1));
  int most = 0;
  for (int i = 0; i < n->arg_count; i++) {
    int at = n->args[i].input;
    Node *v = n->args[i].value, *place = v->kind == N_CONVERT ? v->a : v;
    if (place->kind == N_LAMBDA && place->fn->is_place) place->fn->is_live = true, all[at] = inside(place->fn->body, "(at)");
    else if (fn->inputs[at].type->kind == TY_OPTIONAL && fn->inputs[at].type->item->is_parts) all[at] = "null";
    else all[at] = fn->inputs[at].type->kind == TY_FN ? text_format("an.computed(() => %s)", event(v)) : text_format("an.computed(%s)", later(v, "()"));
    if (at >= most) most = at + 1;
  }
  Buf b = {0};
  for (int i = 0; i < most; i++) buf_format(&b, ", %s", all[i] ? all[i] : "undefined");
  LINE("%s(at%s)", fn_name(n->fn), b.len ? b.data : "");
}

// The number of the line of a `match` on values that fits.
static Js match_number(Node *n) {
  Buf b, tests = {0};
  Outer before = enter(&b);
  Js m = new_temp(), subject = value(n->a);
  LINE("const %s = %s", m, subject);
  n->c->name = m;
  for (int i = 0; i < n->arm_count - 1; i++) {
    Js test = value(n->arms[i].test);
    buf_format(&tests, "%s ? %d : ", test, i);
  }
  LINE("return %s%d", tests.len ? tests.data : "", n->arm_count - 1);
  bool reads = follows;
  if (leave(before)) cannot(n, "`await`");
  follows = reads;
  return text_format("() => %s", braces(&b));
}

// The same for an enum with conditions. `m` follows the value.
static Js guarded_number(Node *n, Js m) {
  Buf b;
  Outer before = enter(&b);
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    if (!arm->guard) {
      LINE("if (%s.v%s === %s) return %d", m, dot_name(n), arm_name(arm), i);
      continue;
    }
    LINE("if (%s.v%s === %s) {", m, dot_name(n), arm_name(arm));
    depth++;
    Js test = value(arm->guard);
    LINE("if (%s) return %d", test, i);
    depth--;
    LINE("}");
  }
  if (leave(before)) cannot(n, "`await`");
  return text_format("() => %s", braces(&b));
}

static void show_match(Node *n) {
  if (n->c) {
    Js number = match_number(n);
    Buf fills = {0};
    depth++;
    for (int i = 0; i < n->arm_count; i++) buf_format(&fills, "%*s%s,\n", depth * 2, "", inside(n->arms[i].body, "(at)"));
    depth--;
    LINE("at.match(%s, [\n%s%*s])", number, fills.data, depth * 2, "");
    return;
  }
  Js m = new_temp();
  LINE("const %s = an.computed(%s)", m, later(n->a, "()"));
  Buf names = {0}, arms = {0};
  depth++;
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    buf_format(&names, "%s%s", i ? ", " : "", arm_name(arm));
    for (int k = 0; k < arm->name_count; k++) if (arm->vars[k]) arm->vars[k]->js = text_format("%s.v.values[%d]", m, k);
    buf_format(&arms, "%*s%s,\n", depth * 2, "", inside(arm->body, "(at)"));
  }
  depth--;
  if (has_guards(n)) {
    Js number = guarded_number(n, m);
    LINE("at.match(%s, [\n%s%*s])", number, arms.data, depth * 2, "");
    return;
  }
  LINE("at.match(() => [%s].indexOf(%s.v%s), [\n%s%*s])", names.data, m, dot_name(n), arms.data, depth * 2, "");
}

static void show_each(Node *n) {
  Js list, key = "null", inputs, e = NULL;
  Var *item = n->var2 && n->op == FOR_LIST ? n->var2 : n->var, *index = n->var2 && n->op == FOR_LIST ? n->var : NULL;
  if (n->op == FOR_RANGE) {
    Buf b;
    Outer before = enter(&b);
    Js ends[3];
    many((Node *[]){n->a, n->b, n->by}, n->by ? 3 : 2, ends, false);
    Js range = text_format(n->by ? "an.range(%s, %s, %s)" : "an.range(%s, %s)", ends[0], ends[1], n->by ? ends[2] : "");
    if (b.len) LINE("return %s", range);
    leave(before);
    list = b.len ? text_format("() => %s", braces(&b)) : text_format("() => %s", range);
    key = "(x$) => x$";
  } else list = later(n->a, "()");
  if (n->op == FOR_MAP) {
    e = new_temp();
    n->var->js = text_format("%s[0]", e);
    n->var2->js = text_format("%s[1]", e);
    key = n->by ? later(n->by, text_format("(%s)", e)) : text_format("(%s) => %s[0]", e, e);
    n->var->js = text_format("%s.v[0]", e);
    n->var2->js = text_format("%s.v[1]", e);
    inputs = text_format("(at, %s)", e);
  } else {
    item->here = true;
    if (index) index->here = true;
    if (n->by && n->op != FOR_RANGE) key = later(n->by, index ? text_format("(%s, %s)", safe_name(item->name), safe_name(index->name)) : text_format("(%s)", safe_name(item->name)));
    item->follows = true;
    if (index) index->follows = true;
    inputs = index ? text_format("(at, %s, %s)", safe_name(item->name), safe_name(index->name)) : text_format("(at, %s)", safe_name(item->name));
  }
  LINE("at.each(%s, %s, %s)", list, key, inside(n->c, inputs));
}

#define FN_HELP "Work it out in a `computed` or in a `fn`, or put it before the first part."

static void show_let(Node *n) {
  if (n->flag) {
    error_at(n->loc, FN_HELP, "A `var` cannot be between the parts of a page that changes in the browser");
    return;
  }
  Js v = on_part(n->a);
  bool changes = !strncmp(v, "() =>", 5) && n->a->kind != N_LAMBDA;
  n->var->here = true;
  n->var->follows = changes;
  LINE(changes ? "const %s = an.computed(%s)" : "const %s = %s", safe_name(n->name), v);
}

// let (low, high) = minMax(count), where `count` can change
static void show_let_group(Node *n) {
  if (n->flag) {
    error_at(n->loc, FN_HELP, "A `var` cannot be between the parts of a page that changes in the browser");
    return;
  }
  Js v = on_part(n->a), all = new_temp();
  bool changes = !strncmp(v, "() =>", 5);
  LINE(changes ? "const %s = an.computed(%s)" : "const %s = %s", all, v);
  for (int i = 0; i < n->item_count; i++) {
    Var *var = n->items[i]->var;
    if (!var) continue;
    var->here = true;
    var->follows = changes;
    LINE(changes ? "const %s = an.computed(() => %s.v.v%d)" : "const %s = %s.v%d", safe_name(var->name), all, i + 1);
  }
}

// let chat = connect("/chat", room: room, onMessage: (text) => all.add(text))
static void connect_line(const Node *n, Js name) {
  const Node *call = n->by;
  const Fn *socket = call->fn;
  Buf inputs = {0}, events = {0};
  if (!socket) return; // there is an error
  for (int i = 1; i < call->arg_count; i++) {
    const Arg *a = &call->args[i];
    bool message = !strcmp(a->name, "onMessage"), is_event = message || !strcmp(a->name, "onMissed") || !strcmp(a->name, "onClose");
    if (!is_event) { buf_format(&inputs, "%s[%s, %s, %s]", inputs.len ? ", " : "", quoted(a->name), type_name(a->value->type, a->loc), value(a->value)); continue; }
    buf_format(&events, "%s%s: %s", events.len ? ", " : "", a->name, event(a->value));
    const Node *f = a->value->kind == N_CONVERT ? a->value->a : a->value;
    if (message && f->type->inputs[0]->kind != TY_STRING) buf_format(&events, ", gets: %s", type_name(f->type->inputs[0], a->loc));
  }
  Type *sends = socket->inputs[0].type;
  if (sends->kind != TY_STRING) buf_format(&events, "%ssends: %s", events.len ? ", " : "", type_name(sends, call->loc));
  LINE("const %s = an.connect(%s, () => [%s], { %s })", name, quoted(call->args[0].value->items[0]->name), inputs.len ? inputs.data : "", events.len ? events.data : "");
}

static void live_line(Node *n) {
  Js name = n->var ? safe_name(n->name) : "";
  if (n->kind == N_LET && n->var && n->var->line) { connect_line(n, name); return; }
  if (n->kind == N_LET && n->var && n->var->part) { LINE("const %s = an.partName(%s)", name, quoted(n->name)); return; }
  if (n->kind == N_LOCAL_FN) function(n->fn, text_format("function %s", safe_name(n->fn->name)));
  else if (n->kind == N_WATCH && n->op == WATCH_SHORTCUT) LINE("an.shortcut(%s, %s)", quoted(n->a->items[0]->name), event(n->b));
  else if (n->kind == N_WATCH && n->op) LINE("an.%s(%s)", n->op == WATCH_MOUNT ? "onMount" : n->op == WATCH_LEAVE ? "onLeave" : "onDestroy", event(n->b));
  else if (n->kind == N_WATCH) {
    Js what = later(n->a, "()");
    LINE("an.%s(%s, %s)", n->flag ? "timer" : "watch", what, event(n->b));
  } else if (n->op == LET_COMPUTED && n->b) {
    Buf b;
    Outer before = enter(&b);
    Js v = value(n->b);
    LINE("return %s", v);
    leave(before);
    LINE("const %s = an.asked(async () => %s)", name, braces(&b));
  } else if (n->op == LET_COMPUTED) LINE("const %s = an.computed(%s)", name, later(n->a, "()"));
  else if (n->shared == SHARED_ADDRESS) {
    send(n->var, n->loc, true);
    for (int i = 0; i < owner->input_count; i++)
      if (owner->inputs[i].of_state && !strcmp(owner->inputs[i].name, n->name)) LINE("an.addressState(%s, %s, %s, %s)", quoted(n->name), name, value(owner->inputs[i].fallback->value), type_name(n->var->type, n->loc));
  } else if (n->shared) {
    if (any(n->a, runs_code)) error_at(n->a->loc, "Start with a value such as 0, \"\", [] or null, and change it in an event or in onMount.", "A `state` outside the pages must start with a fixed value");
    Js v = later(n->a, "()"), t = n->shared == SHARED_SAVED ? type_name(n->var->type, n->loc) : "null";
    if (*hot_js_text && n->shared != SHARED_SAVED && can_keep(n->var->type, 0)) {
      LINE("const %s = an.hotShared(%s, %s, %s%s)", name, quoted(n->name), type_name(n->var->type, n->loc), v, n->shared == SHARED_PAGE ? ", true" : "");
      return;
    }
    LINE("const %s = an.shared(%s, %s, %s%s)", name, quoted(n->name), v, t, n->shared == SHARED_PAGE ? ", true" : "");
  }
  // When the browser could get another value than the server, it gets the one of the server.
  else if (n->op == LET_LOAD || (owner->is_page && any(n->a, runs_code))) send(n->var, n->loc, true);
  else {
    Js v = value(n->a);
    if (*hot_js_text && can_keep(n->var->type, 0)) LINE("const %s = an.hotState(%s, %s, %s)", name, quoted(text_format("%s %s", owner->name ? owner->name : "", n->name)), type_name(n->var->type, n->loc), v);
    else LINE("const %s = an.state(%s)", name, v);
  }
}

static bool is_live_line(const Node *n) { return (n->kind == N_LET && n->op) || n->kind == N_LOCAL_FN || n->kind == N_WATCH; }

static void parts(Node *body, int from) {
  for (int i = from; i < body->item_count; i++) {
    Node *n = body->items[i], *a = n->kind == N_EXPR ? n->a : n;
    if (is_live_line(n)) error_at(n->loc, "Move it above the first part.", "`state`, `computed`, `load`, `watch`, `timer`, `onMount`, `onDestroy` and `fn` must come before what the page shows");
    else if (n->kind == N_LET) show_let(n);
    else if (n->kind == N_LET_GROUP && is_many(n->a->type)) show_let_group(n);
    else if (n->kind == N_FOR) show_each(n);
    else if (a->kind == N_MATCH) show_match(a);
    else if (a->kind == N_IF) {
      Js test = later(a->a, "()"), yes = inside(a->b, "(at)");
      if (a->c) LINE("at.if(%s, %s, %s)", test, yes, inside(a->c, "(at)")); else LINE("at.if(%s, %s)", test, yes);
    } else if (is_head_part(a)) continue;
    else if (!is_part(a)) error_at(n->loc, a->kind == N_RETURN ? "Put the rest inside an `if`." : FN_HELP, "This cannot be between the parts of a page that changes in the browser");
    else if (a->fn) show_view(a);
    else if (a->builtin == B_RAW && owner->is_layout && a->args[0].value->kind == N_NAME && a->args[0].value->var && a->args[0].value->var->kind == VAR_INPUT && a->args[0].value->type->kind == TY_HTML) LINE("at.content()");
    else if (a->builtin == B_CONTENT) LINE("%s?.(at)", safe_name(a->name));
    else if (a->builtin == B_PART) screen_part(a);
    else LINE("at.%s(%s)", a->name, on_part(a->args[0].value));
  }
}

static void view_code(Fn *fn) {
  Buf b;
  int first = first_part(fn);
  owner = fn;
  fn->is_live = true; // the browser looks for its marks
  for (int i = 0; i < fn->input_count; i++) fn->inputs[i].var->here = true;
  Js inputs = input_list(fn, "at", true);
  Outer before = enter(&b);
  for (int i = 0; i < first; i++) {
    Node *n = fn->body->items[i];
    if (is_live_line(n)) live_line(n);
    else if (n->kind == N_LET) show_let(n);
    else if (n->kind == N_LET_GROUP && is_many(n->a->type)) show_let_group(n);
    else error_at(n->loc, FN_HELP, "This cannot be in a view that changes in the browser");
  }
  parts(fn->body, first);
  leave(before);
  LINE("function %s%s {", fn->js, inputs);
  if (b.len) buf_text(out, b.data);
  LINE("}");
  owner = NULL;
}

// Of a `layout`, only the lines that change go to the browser. The others stay as the server wrote them.
static void islands(Fn *fn, int first) {
  int count = 0;
  for (int i = first; i < fn->body->item_count; i++) {
    Node *n = fn->body->items[i];
    if (n->kind == N_LET || n->kind == N_LET_GROUP) {
      if (is_live_line(n) || any(n->a, can_change)) parts(&(Node){.kind = N_BLOCK, .items = &n, .item_count = 1}, 0);
      continue;
    }
    if (!any(n, needs_browser) && !any(n, can_change)) continue;
    n->island = ++count;
    LINE("p.around(%d, %s)", count, inside(&(Node){.kind = N_BLOCK, .items = &n, .item_count = 1}, "(at)"));
  }
}

static void page_code(Fn *fn) {
  Buf b, sent = {0};
  int first = first_part(fn);
  bool live = false;
  owner = fn;
  head = &sent;
  Outer before = enter(&b);
  for (int i = 0; i < first; i++) {
    Node *n = fn->body->items[i];
    live |= n->is_live;
    if (is_live_line(n)) live_line(n);
    // Other lines only run on the server. A value that follows a `state` must follow it here too.
    else if (n->kind == N_LET && any(n->a, can_change)) show_let(n);
    else if (n->kind == N_LET_GROUP && is_many(n->a->type) && any(n->a, can_change)) show_let_group(n);
  }
  if (live) {
    Buf states = {0};
    for (int i = 0; i < first; i++) {
      const Node *n = fn->body->items[i];
      if (n->kind == N_LET && n->var && n->var->followed) buf_format(&states, "%s%s: %s.write(%s.v)", states.len ? ", " : "", quoted(n->name), type_name(n->var->type, n->loc), safe_name(n->name));
    }
    LINE("p.follow(() => ({%s}))", states.len ? text_format(" %s ", states.data) : "");
  }
  if (fn->is_layout) islands(fn, first);
  else LINE("p.show(%s)", first < fn->body->item_count ? text_format("(at) => {\n%s%*s}", ({ Buf in; Outer o = enter(&in); parts(fn->body, first); leave(o); in.len ? in.data : ""; }), depth * 2, "") : "(at) => { }");
  leave(before);
  LINE("an.%s(%d, (p) => {", fn->is_layout ? "around" : "page", fn->page_number);
  if (sent.len) buf_text(out, sent.data);
  buf_text(out, b.data);
  LINE("})");
  owner = NULL;
  head = NULL;
}

// Finds the pages and views that need JavaScript.
static void find_live(void) {
  int count = 0;
  for (bool again = true; again;) {
    again = false;
    for (int i = 0; i < program->view_count; i++) {
      Fn *fn = program->views[i];
      bool live = fn->is_live || any(fn->body, needs_browser);
      for (int k = 0; k < fn->input_count; k++) live |= fn->inputs[k].type->kind == TY_FN && !fn->inputs[k].type->is_parts;
      again |= live != fn->is_live;
      fn->is_live = live;
    }
  }
  for (int i = 0; i < program->route_count; i++) {
    Fn *fn = program->routes[i]->fn;
    if (!fn->is_page || !any(fn->body, needs_browser)) continue;
    if (fn->is_layout) program->single_page = true; // it stays, also when a page without `state` comes
    else if (program->routes[i]->special) error_at(fn->loc, "Put that part in the pages, or in a `view` that they use.", "`state` and events cannot be in `%s`", fn->name);
    fn->is_live = true, fn->page_number = ++count;
  }
  for (int i = 0; i < program->route_count; i++) {
    const Route *r = program->routes[i];
    if (r->show_fn && r->show_fn->is_live) error_at(r->show_loc, "Leave out `state` and events such as `onClick` in this view. A link or a normal form is possible.", "`%s` runs in the browser, and a tool can only show parts that are ready", r->show);
  }
  if (program->offline_fn_count) program->single_page = true; // what is not sent yet goes from whatever page the visitor opens
  uses_browser = count > 0 || (program->single_page && program->route_count);
  uses_library_js = false;
}

void browser(Program *p) {
  Buf pages = {0}, functions = {0}, classes = {0}, types = {0}, servers = {0}, enums = {0};
  program = p;
  app = icon_list = (Buf){0};
  all_icons = false;
  out = head = NULL;
  owner = NULL;
  wanted = NULL;
  awaits = false;
  depth = next_temp = wanted_count = wanted_cap = 0;
  if (p->window_count) return;
  find_live();
  if (!uses_browser) return;
  for (int i = 0; i < p->route_count; i++)
    if (p->routes[i]->fn->is_live) out = &pages, buf_text(out, "\n"), page_code(p->routes[i]->fn);
  // Each function can need others, and classes with functions of their own.
  int done = 0;
  for (size_t before = 1, after = 0; before != after;) {
    for (; done < wanted_count; done++) {
      Fn *fn = wanted[done];
      out = fn->is_server ? &servers : &functions;
      if (fn->is_server) { server_function(fn); continue; }
      if (functions.len || fn->is_view) buf_text(out, "\n");
      if (fn->is_view) view_code(fn); else function(fn, text_format("function %s", fn->js));
    }
    before = classes.len + types.len + enums.len + (size_t)wanted_count;
    classes = types = enums = (Buf){0};
    for (int i = 0; i < p->class_count; i++) p->classes[i]->written = false;
    for (int i = 0; i < p->class_count; i++) {
      Class *line[64];
      int n = 0;
      for (Class *c = p->classes[i]; c && !c->written && n < 64; c = c->parent) line[n++] = c;
      while (n--) {
        if (line[n] == &error_class || !line[n]->in_browser || line[n]->is_interface) continue;
        line[n]->written = true;
        out = &classes, buf_text(out, "\n"), class_code(line[n]);
        if (line[n]->js_type) out = &types, class_type(line[n]);
      }
    }
    out = &enums;
    for (int i = 0; i < p->enum_count; i++) if (p->enums[i]->in_browser) enum_code(p->enums[i]);
    after = classes.len + types.len + enums.len + (size_t)wanted_count;
    if (done < wanted_count) after = before + 1;
    if (error_count) break;
  }
  for (int i = 0; i < p->class_count; i++) p->classes[i]->written = false;
  buf_text(&app, "import * as an from \"./browser.js\"\n");
  if (uses_library_js) buf_text(&app, "import * as lib from \"./library.js\"\n");
  for (int i = 0; i < p->js_library_count; i++) if (p->js_libraries[i]->used) buf_format(&app, "import * as js%d from \"./js%d.js\"\n", i + 1, i + 1);
  for (int i = 0; all_icons && icon_name(i); i++) use_icon(icon_name(i));
  if (icon_list.len) buf_format(&app, "an.icons({ %.*s })\n", (int)icon_list.len - 2, icon_list.data);
  const Buf *const all[] = {&classes, &enums, &types, &servers, &functions, &pages};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (all[i]->len) buf_add(&app, all[i]->data, all[i]->len);
}

const char *app_js(void) { return app.data; }
