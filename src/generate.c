// Writes C code for a checked program.
//
// Every value is computed into its own C variable, one step at a time. This keeps the
// order of work exact, and makes it clear who must release each counted value.
//
// Who owns a value:
// - A name (`let` or `var`) owns one count. C releases it by itself when the name goes away.
// - A temporary value that owns a count is in the `held` list, until it is released or handed
//   over to a new owner. `return`, `break`, `fail` and others release everything in the list
//   that they leave behind.
// - A borrowed value owns nothing. It is safe because something else keeps it alive.
#include <stdlib.h>
#include "asaan.h"
#include "library.h"
#include <string.h>

typedef enum {
  PLAIN,  // not counted, or it always exists
  HELD,   // in the `held` list
  STABLE, // borrowed, and safe to use until the current scope ends
  LOOSE   // borrowed, and only safe until other code of the program runs
} Owner;

typedef struct {
  const char *c; // C variable or constant
  Owner owner;
} Value;

typedef struct {
  const char *c;
  bool is_text;
} Held;

typedef struct {
  bool has_label;
  int id, held_start;
  bool is_each; // its block is a C function. See generate_each.h
} Loop;

// Where to go when something fails inside the left side of a `catch`.
typedef struct {
  int id, held_start;
} Catcher;

static Program *program;
static Buf *out;
static Buf constants, definitions;
static int next_id;
static Held *held;
static int held_count, held_cap;
static Loop loop;
static Catcher *catcher;
static Catcher *transaction; // the block of `db.transaction` or `try { }` that the code is in
static const Fn *current;     // NULL in a default value
static bool in_tests;         // for `asaan test`
static bool on_screen;        // between the parts of a page with JavaScript
static bool quiet;            // in a function that only looks at objects: nothing is counted, see is_quiet_fn
static const Type *result_type;
static Type **used_types;     // each has a C variable that describes it
static int used_count, used_cap;
typedef struct { Class *class; Fn *fn; } Dispatch;
static Dispatch *dispatches; // functions of a class that are picked when the program runs
static int dispatch_count, dispatch_cap;

static void block(Node *n);
static void start_code(const Fn *fn, const Type *result);
static void statement(Node *n);
static Value value(Node *n);
static Value look(Node *n);
static int count_values(const Node *n);

#define EMIT(...) buf_format(out, __VA_ARGS__)

static const Type *plain(const Type *t) { return t->kind == TY_OPTIONAL ? t->item : t; }

static const char *short_type(const Type *t) {
  switch (t->kind) {
    case TY_INT: return "int";
    case TY_FLOAT: return "float";
    case TY_DECIMAL: return "dec";
    case TY_TIME: return "time";
    default: return "bool";
  }
}

static const char *c_type(const Type *t) {
  if (t->kind == TY_OPTIONAL && !is_counted(t)) return text_format("an_maybe_%s", short_type(t->item));
  switch (plain(t)->kind) {
    case TY_NOTHING: case TY_EACH: return "void";
    case TY_BOOL: return "bool";
    case TY_INT: case TY_TIME: return "int64_t";
    case TY_FLOAT: return "double";
    case TY_DECIMAL: return "an_dec";
    case TY_STRING: case TY_HTML: case TY_BYTES: return "an_str *";
    case TY_LIST: return "an_list *";
    case TY_MAP: case TY_SET: return "an_map *"; // a set is a map where every value is true
    case TY_GROUP: return text_format("group%d", t->id);
    default: return "an_head *";
  }
}

// Is it kept as an an_str?
static bool is_text(const Type *t) { return plain(t)->kind == TY_STRING || plain(t)->kind == TY_HTML || plain(t)->kind == TY_BYTES; }

static const struct { const char *c, *least, *most, *range; } c_kinds[] = {
  [C_NONE] = {"void", 0, 0, 0},
  [C_INT8] = {"int8_t", "-128", "127", "from -128 to 127"},
  [C_INT16] = {"int16_t", "-32768", "32767", "from -32768 to 32767"},
  [C_INT32] = {"int32_t", "INT32_MIN", "INT32_MAX", "from -2147483648 to 2147483647"},
  [C_INT64] = {"int64_t", 0, 0, 0},
  [C_UINT8] = {"uint8_t", "0", "255", "from 0 to 255"},
  [C_UINT16] = {"uint16_t", "0", "65535", "from 0 to 65535"},
  [C_UINT32] = {"uint32_t", "0", "UINT32_MAX", "from 0 to 4294967295"},
  [C_UINT64] = {"uint64_t", "0", "INT64_MAX", "0 or more"},
  [C_FLOAT32] = {"float", 0, 0, 0}, [C_FLOAT64] = {"double", 0, 0, 0}, [C_BOOL] = {"bool", 0, 0, 0},
  [C_STRING] = {"const char *", 0, 0, 0}, [C_TEXT16] = {"const uint16_t *", 0, 0, 0}, [C_BYTES] = {"const void *", 0, 0, 0},
  [C_HANDLE] = {"void *", 0, 0, 0}, [C_STRUCT] = {0, 0, 0, 0}, [C_CALL] = {"void *", 0, 0, 0},
};

static const char *item_type(const Type *list);
static const char *new_name(void) { return text_format("t%d", next_id++); }
#include "generate_each.h"

// Two files can each have a function with the same name.
static const char *own_name(const Fn *fn) {
  int file = file_of(fn->loc.pos);
  if (fn->on) return text_format("o%d$%s", fn->own_number, strrchr(fn->name, '.') + 1); // [int].total
  if (fn->owner || fn->of_enum) { // Box.square
    const char *dot = strrchr(fn->name, '.');
    return text_format("o%d_%.*s$%s", file, (int)(dot - fn->name), fn->name, dot + 1);
  }
  if (fn->copy) return text_format("c%d_%d_%s", fn->copy, file, fn->name);
  return file ? text_format("%d_%s", file, fn->name) : text_format("_%s", fn->name);
}

static const char *fn_name(const Fn *fn) {
  if (fn->is_short) return text_format("l%d", fn->id);
  if (fn->is_socket) return text_format("route%d_%s", fn->id, fn->socket_part);
  if (fn->step) return text_format("step%d", fn->id);
  if (fn->on_event) return text_format("on%d", fn->id);
  if (fn->is_page || fn->is_api) return text_format("route%d", fn->id);
  if (fn->is_local) return text_format("s%d_%s", fn->id, fn->name);
  if (fn->class) return text_format("m%d_%s", fn->class->id, code_name(fn->name));
  return text_format("f%s", own_name(fn));
}

static const char *type_ref(Type *t) {
  if (!t->id) {
    LIST_ADD(used_types, used_count, used_cap, t);
    t->id = used_count;
  }
  return text_format("(&ty%d)", t->id);
}

// ---------- Who owns what ----------

static Value hold(const char *c, const Type *t) {
  if (!is_counted(t)) return (Value){c, PLAIN};
  if (quiet) return (Value){c, STABLE};
  LIST_ADD(held, held_count, held_cap, ((Held){c, is_text(t)}));
  return (Value){c, HELD};
}

// Takes a value off the held list without releasing it.
static void hand_over(Value v) {
  if (v.owner != HELD) return;
  int i = held_count - 1;
  while (strcmp(held[i].c, v.c)) i--;
  for (held_count--; i < held_count; i++) held[i] = held[i + 1];
}

static void release(Held h) { if (!quiet) EMIT("%s(%s);\n", h.is_text ? "an_release" : "an_drop", h.c); }

static void done_with(Value v, const Type *t) {
  if (v.owner != HELD) return;
  hand_over(v);
  release((Held){v.c, is_text(t)});
}

static void release_down_to(int start) {
  for (int i = held_count - 1; i >= start; i--) release(held[i]);
}

static const char *share(const char *c, const Type *t) { return quiet ? c : text_format("%s(%s)", is_text(t) ? "an_keep" : "an_share", c); }

// Gives a value that the caller owns, and that is no longer held.
static const char *take(Value v, const Type *t) {
  hand_over(v);
  if (v.owner != STABLE && v.owner != LOOSE) return v.c;
  const char *name = new_name();
  EMIT("%s %s = %s;\n", c_type(t), name, share(v.c, t));
  return name;
}

// ---------- For the debugger ----------
// Each function has a list with the places of its names, and each line says which of them exist there. See runtime/debug.h

#define DEBUG_MOST 100 // names in one function

static struct { const Var **vars; int count, cap, base; bool on; int *lines, line_count, line_cap; const char **line_names, *name; int name_count, name_cap; } debug;

static void debug_name(const Var *var) {
  if (!debug.on || is_profile || !var || !var->name || !*var->name || *var->name == '_' || debug.count - debug.base >= DEBUG_MOST) return;
  EMIT("dbg_at[%d] = (void *)&%s;\n", debug.count - debug.base, var_name(var));
  LIST_ADD(debug.vars, debug.count, debug.cap, var);
}

static void debug_enter(const char *name, int line) {
  debug.base = debug.count;
  if (!debug.on) return;
  if (is_profile) {
    debug.name = text_copy(name, strlen(name));
    LIST_ADD(debug.lines, debug.line_count, debug.line_cap, line);
    LIST_ADD(debug.line_names, debug.name_count, debug.name_cap, debug.name);
    EMIT("AN_PROFILE_ENTER(%d);\n", line);
    return;
  }
  EMIT("void *dbg_at[%d];\nan_debug_frame dbg __attribute__((cleanup(an_debug_leave)));\nan_debug_enter(&dbg, \"%s\", dbg_at, %d);\n", DEBUG_MOST, name, line);
}

static void debug_line(const Node *n) {
  if (!debug.on || n->kind == N_BLOCK || !n->loc.pos) return;
  int line = place_of(n->loc.pos), count = debug.count - debug.base;
  LIST_ADD(debug.lines, debug.line_count, debug.line_cap, line);
  if (is_profile) {
    LIST_ADD(debug.line_names, debug.name_count, debug.name_cap, debug.name ? debug.name : "");
    EMIT("AN_PROFILE_LINE(%d);\n", line);
    return;
  }
  if (!count) {
    EMIT("an_debug_line(&dbg, %d, NULL, 0);\n", line);
    return;
  }
  EMIT("{\nstatic const an_debug_name names[] = {");
  for (int i = debug.base; i < debug.count; i++) EMIT("{\"%s\", %s}, ", debug.vars[i]->name, type_ref(debug.vars[i]->type));
  EMIT("};\nan_debug_line(&dbg, %d, names, %d);\n}\n", line, count);
}

static void declare(const Var *var, const char *c) {
  const char *end = quiet || !is_counted(var->type) ? "" : is_text(var->type) ? " AN_TEXT_NAME" : " AN_NAME";
  EMIT("%s %s%s = %s;\n", c_type(var->type), var_name(var), end, c);
  debug_name(var);
}

// ---------- Leaving ----------

static int leaving, leaving_start, leaving_result; // the last `defer` (0: none), what is held around it, and the first `defer`

static void leave_with_nothing(void) {
  if (leaving) {
    release_down_to(leaving_start);
    EMIT("goto defer%d;\n", leaving);
    return;
  }
  release_down_to(0);
  if (each_body) EMIT("return 1;\n");
  else if (result_type->kind == TY_NOTHING) EMIT("return;\n");
  else EMIT("return (%s){0};\n", c_type(result_type));
}

// After a call that can fail.
static void check_failure(void) {
  EMIT("if (__builtin_expect(an_failure != NULL, 0)) {\n");
  if (catcher) {
    release_down_to(catcher->held_start);
    EMIT("goto catch%d;\n", catcher->id);
  } else {
    leave_with_nothing();
  }
  EMIT("}\n");
}

// ---------- Constants ----------

static void c_string(Buf *b, const char *s) {
  buf_text(b, "\"");
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c < 32 || c > 126 || c == '"' || c == '\\' || c == '?') buf_format(b, "\\%03o", c);
    else buf_add(b, s, 1);
  }
  buf_text(b, "\"");
}

// For app.log: the fixed words of a `fail`, without the values in it, which can be private.
static Buf fail_texts;

static void note_fail(const Node *n) {
  buf_format(&fail_texts, "\n  {%d, ", place_of(n->loc.pos));
  if (n->a->kind == N_STRING) {
    Buf b = {0};
    for (int i = 0; i < n->a->item_count; i++) buf_text(&b, n->a->items[i]->kind == N_TEXT ? n->a->items[i]->name : "...");
    c_string(&fail_texts, b.len ? b.data : "");
  } else buf_text(&fail_texts, "NULL");
  buf_text(&fail_texts, "},");
}

static Value constant_text(const char *s) {
  int id = next_id++;
  buf_format(&constants, "static an_str s%d = {-1, %zu, ", id, strlen(s));
  c_string(&constants, s);
  buf_text(&constants, "};\n");
  return (Value){text_format("(&s%d)", id), PLAIN};
}

// Reads the digits of a decimal, scaled by 10^12. False when it does not fit.
bool parse_decimal(const char *digits, unsigned __int128 *result) {
  const unsigned __int128 limit = ~(unsigned __int128)0 >> 1;
  unsigned __int128 n = 0;
  int after = -1;
  for (; *digits; digits++) {
    if (*digits == '.') { after = 0; continue; }
    unsigned d = (unsigned)(*digits - '0');
    if (after == 12) {
      if (d) return false;
      continue;
    }
    if (n > (limit - d) / 10) return false;
    n = n * 10 + d;
    if (after >= 0) after++;
  }
  for (int i = after < 0 ? 0 : after; i < 12; i++) {
    if (n > limit / 10) return false;
    n *= 10;
  }
  *result = n;
  return true;
}

static const char *number(const Node *n) {
  if (n->type->kind == TY_INT) return text_format("INT64_C(%s)", n->name + strspn(n->name, "0") - (strspn(n->name, "0") == strlen(n->name)));
  if (n->type->kind == TY_FLOAT) return text_format("%s%s", n->name, n->kind == N_INT ? ".0" : "");
  unsigned __int128 d = 0;
  parse_decimal(n->name, &d);
  return text_format("AN_DEC(0x%llxu, 0x%llxu)", (unsigned long long)(d >> 64), (unsigned long long)d);
}

static const char *null_of(const Type *t) { return is_counted(t) ? "NULL" : text_format("((%s){0})", c_type(t)); }
static const char *has_value(const char *c, const Type *t) { return text_format(is_counted(t) ? "%s != NULL" : "%s.has", c); }
static const char *inside(const char *c, const Type *t) { return is_counted(t) ? c : text_format("%s.v", c); }

// Turns a C value of type `from` into type `to`.
static const char *convert(const char *c, const Type *from, const Type *to) {
  if (from->kind == TY_NULL) return null_of(to);
  if (to->kind == TY_OPTIONAL && from->kind != TY_OPTIONAL && !is_counted(to)) return text_format("((%s){true, %s})", c_type(to), c);
  return c;
}

static Value to_text(Value v, Type *t) {
  if (t->kind == TY_STRING || t->kind == TY_HTML) return v;
  const char *name = new_name();
  if (t->kind == TY_BOOL || t->kind == TY_INT || t->kind == TY_FLOAT || t->kind == TY_DECIMAL || t->kind == TY_TIME) EMIT("an_str *%s = an_text_%s(%s);\n", name, short_type(t), v.c);
  else if (t->kind == TY_BYTES) EMIT("an_str *%s = an_bytes_shown(%s);\n", name, v.c); // only for a failed `expect`
  else EMIT("an_str *%s = an_text_of(%s, (%s[]){%s});\n", name, type_ref(t), c_type(t), v.c);
  done_with(v, t);
  return hold(name, &type_string);
}

static bool only_looked_at; // the text that comes next is not kept by anyone
static Value text(Node *n) {
  bool looks = only_looked_at && n->item_count > 1;
  only_looked_at = false;
  if (n->item_count == 1 && n->items[0]->kind == N_TEXT) return constant_text(n->items[0]->name);
  Value *parts = mem(sizeof *parts * (size_t)n->item_count);
  for (int i = 0; i < n->item_count; i++)
    if (n->items[i]->kind == N_TEXT) parts[i] = constant_text(n->items[i]->name);
    else if (n->item_count > 1 && n->items[i]->type->kind == TY_INT) { // needs no memory of its own
      const char *place = new_name();
      Value v = value(n->items[i]);
      EMIT("an_short_text %s;\n", place);
      parts[i] = (Value){text_format("an_short_int(&%s, %s)", place, v.c), PLAIN};
      const char *kept = new_name();
      EMIT("an_str *%s = %s;\n", kept, parts[i].c);
      parts[i].c = kept;
    } else parts[i] = to_text(value(n->items[i]), n->items[i]->type);
  if (n->item_count == 1) return parts[0];
  const char *name = new_name();
  if (looks) {
    const char *room = new_name();
    EMIT("an_short_join %s;\nan_str *%s = an_look_join(&%s, %d, (an_str *[]){", room, name, room, n->item_count);
  } else if (n->item_count == 2 || n->item_count == 3) EMIT("an_str *%s = an_join%d(", name, n->item_count);
  else EMIT("an_str *%s = an_join(%d, (an_str *[]){", name, n->item_count);
  for (int i = 0; i < n->item_count; i++) EMIT("%s%s", i ? ", " : "", parts[i].c);
  EMIT(!looks && (n->item_count == 2 || n->item_count == 3) ? ");\n" : "});\n");
  for (int i = n->item_count - 1; i >= 0; i--) done_with(parts[i], &type_string);
  return hold(name, &type_string);
}

// The value of something that is forgotten right after it was looked at
static Value glance(Node *n) {
  only_looked_at = n->kind == N_STRING;
  Value v = value(n);
  only_looked_at = false;
  return v;
}

// ---------- Calculating and comparing ----------

static const char *c_operator(int op) {
  switch (op) {
    case T_EQ: return "==";
    case T_NE: return "!=";
    case T_LE: return "<=";
    case T_GE: return ">=";
    case '<': return "<";
    default: return ">";
  }
}

static bool is_comparison(const Node *n) { return n->kind == N_BINARY && (strchr("<>", n->op < 128 ? n->op : '=') || (n->op >= T_EQ && n->op <= T_GE)); }

static bool is_null(const Node *n) { return n->kind == N_NULL || (n->kind == N_CONVERT && n->a->kind == N_NULL); }

static void comparison(const Node *n, const char *name, Value a, Value b) {
  Type *t = n->a->type;
  const char *no = n->op == T_NE ? "!" : "";
  if (is_null(n->a) || is_null(n->b)) EMIT("bool %s = %s(%s);\n", name, n->op == T_EQ ? "!" : "", has_value(is_null(n->a) ? b.c : a.c, t));
  else if (t->kind == TY_STRING || t->kind == TY_HTML || t->kind == TY_BYTES) EMIT("bool %s = %san_same(%s, %s);\n", name, no, a.c, b.c);
  else if (t->kind == TY_LIST || t->kind == TY_MAP || t->kind == TY_SET || t->kind == TY_ENUM || t->kind == TY_OPTIONAL)
    EMIT("bool %s = %san_equal(%s, (%s[]){%s}, (%s[]){%s});\n", name, no, type_ref(t), c_type(t), a.c, c_type(t), b.c);
  else if (has_own_equal(program, t)) EMIT("bool %s = %san_same_object(%s, %s);\n", name, no, a.c, b.c);
  else EMIT("bool %s = %s %s %s;\n", name, a.c, c_operator(n->op), b.c);
}

// Reading it does nothing else and cannot stop the program.
static bool is_quiet(const Node *n) {
  if (n->kind == N_BINARY) return n->type->kind == TY_FLOAT && strchr("+-*", n->op < 128 ? n->op : '?') && is_quiet(n->a) && is_quiet(n->b);
  return n->kind == N_FLOAT || n->kind == N_NAME || (n->kind == N_FIELD && !n->method && !n->flag && n->a->kind == N_NAME);
}

// A part of a longer calculation with `float`. A result that is too big stays so until the end, where the program looks.
static bool is_float_part(const Node *n, const Node *whole) {
  return n->kind == N_BINARY && n->type->kind == TY_FLOAT && n->a->type->kind == TY_FLOAT && strchr("+-*/", n->op < 128 ? n->op : '?') &&
         place_of(n->loc.pos) == place_of(whole->loc.pos);
}
static bool float_part; // the next binary() makes such a part
static const char *float_zero = ""; // C that says if one of the parts was divided by zero

static bool looks_later(void); // see generate_fast.h
static void look_later(const char *c, int line, const char *zero);
static void shows_parts(const Node *n);
static bool in_trial(void);
static const char *waiting(const Node *n);
static Value quick_call(const Node *n);

static Value binary(Node *n) {
  bool is_part = float_part, is_long = n->type->kind == TY_FLOAT && n->a->type->kind == TY_FLOAT && strchr("+-*/", n->op < 128 ? n->op : '?');
  float_part = false;
  const char *zero_before = float_zero;
  if (!is_part) float_zero = "";
  if (n->op == T_AND || n->op == T_OR) {
    const char *name = new_name();
    Value a = value(n->a);
    EMIT("bool %s = %s;\nif (%s%s) {\n", name, a.c, n->op == T_OR ? "!" : "", name);
    Value b = value(n->b);
    EMIT("%s = %s;\n}\n", name, b.c);
    return (Value){name, PLAIN};
  }
  float_part = is_long && is_float_part(n->a, n) && is_quiet(n->b);
  bool looks = is_comparison(n);
  bool with_null = looks && (is_null(n->a) || is_null(n->b)); // only looks if something is there, so nothing needs to be counted
  Value a = with_null ? look(n->a) : looks ? glance(n->a) : value(n->a);
  float_part = is_long && n->op != '/' && is_float_part(n->b, n); // 1 / too big would be 0
  Value b = with_null ? look(n->b) : looks ? glance(n->b) : value(n->b);
  const char *zero = float_zero;
  if (!is_part) float_zero = zero_before;
  const char *name = new_name();
  if (is_comparison(n)) {
    comparison(n, name, a, b);
    done_with(b, n->b->type);
    done_with(a, n->a->type);
    return (Value){name, PLAIN};
  }
  const Type *t = n->a->type;
  if (n->op == '&' || n->op == '|' || n->op == '^') {
    EMIT("int64_t %s = %s %c %s;\n", name, a.c, n->op, b.c);
    return (Value){name, PLAIN};
  }
  const char *op = n->op == T_SHL ? "left" : n->op == T_SHR ? "right" : n->op == '+' ? "add" : n->op == '-' ? "sub" : n->op == '*' ? "mul" : n->op == '%' ? "rest" : "divide";
  if (n->op == '/' && t->kind == TY_INT) t = &type_float;
  bool later = is_long && looks_later();
  if (is_part || *zero || later) {
    EMIT("double %s = %s %c %s;\n", name, a.c, n->op, b.c);
    if (n->op == '/' && (n->b->kind != N_FLOAT || !n->b->name[strspn(n->b->name, "0.")])) float_zero = zero = text_format("%s || %s == 0", *zero ? zero : "0", b.c);
    if (is_part) return (Value){name, PLAIN};
    float_zero = zero_before;
    if (later) return look_later(name, place_of(n->loc.pos), *zero ? zero : "0"), shows_parts(n), (Value){name, PLAIN};
    EMIT("if (AN_NOT_REAL(%s)) an_stop(%d, %s ? AN_ZERO : AN_FLOAT_TOO_BIG);\n", name, place_of(n->loc.pos), zero);
    return (Value){name, PLAIN};
  }
  EMIT("%s %s = an_%s_%s(%s, %s, %d);\n", c_type(n->type), name, op, short_type(t), a.c, b.c, place_of(n->loc.pos));
  return (Value){name, PLAIN};
}

// ---------- Values that depend on something ----------

// Runs a block and puts the value of its last line into `target`.
static void value_block(Node *n, const char *target) {
  int start = held_count;
  EMIT("{\n");
  for (int i = 0; i < n->item_count; i++) {
    Node *line = n->items[i];
    if (i == n->item_count - 1 && line->kind == N_EXPR && n->type->kind != TY_NEVER) {
      Value v = value(line->a);
      EMIT("%s = %s;\n", target, take(v, line->a->type));
    } else {
      statement(line);
    }
  }
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
}

static Value if_value(Node *n) {
  Value condition = value(n->a);
  const char *name = new_name();
  EMIT("%s %s;\nif (%s) ", c_type(n->type), name, condition.c);
  value_block(n->b, name);
  EMIT("else ");
  value_block(n->c, name);
  return hold(name, n->type);
}

static const char *choice_type(const Enum *e, int choice) {
  if (e->is_union) type_ref(e->type); // gives it a number
  return e->is_union ? text_format("e%d_%d", e->type->id, choice) : text_format("e%d_%s", e->type->id, e->choices[choice].name);
}

#include "generate_union.h"

static void match_values(Node *n, const char *target) {
  Value v = value(n->a);
  n->c->name = v.c;
  int open = 0;
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    if (arm->test) {
      int start = held_count;
      const char *fits = new_name();
      Value test = value(arm->test);
      EMIT("bool %s = %s;\n", fits, test.c);
      release_down_to(start);
      held_count = start;
      EMIT("if (%s) ", fits);
    }
    EMIT("{\n");
    if (target) value_block(arm->body, target); else block(arm->body);
    EMIT("}\n");
    if (!arm->test) break;
    EMIT("else {\n");
    open++;
  }
  while (open--) EMIT("}\n");
  done_with(v, n->a->type);
}

// `target` is NULL when no value is needed.
static bool has_guards(const Node *n) {
  for (int i = 0; i < n->arm_count; i++) if (n->arms[i].guard) return true;
  return false;
}

static void match(Node *n, const char *target) {
  if (n->c) {
    match_values(n, target);
    return;
  }
  const char *done = has_guards(n) ? new_name() : NULL; // has a line been used?
  if (done) EMIT("bool %s = false;\n", done);
  Value v = value(n->a);
  const Enum *e = plain(n->a->type)->choices;
  const char *here = n->a->type->kind == TY_OPTIONAL ? text_format("%s && ", v.c) : ""; // only for int | string | null
  type_ref(e->type);
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    // The checker made sure that every choice is here, so the last one needs no test.
    if (arm->choice == ARM_NULL && (done || i < n->arm_count - 1)) EMIT("if (%s%s%s%s) {\n", done ? "!" : "", done ? done : "", done ? " && !" : "!", v.c);
    else if (done) EMIT("if (!%s && %s((an_enum *)%s)->choice == %d) {\n", done, here, v.c, arm->choice);
    else if (i < n->arm_count - 1) EMIT("if (%s((an_enum *)%s)->choice == %d) {\n", here, v.c, arm->choice);
    else EMIT("{\n");
    for (int k = 0; k < arm->name_count; k++) {
      Var *var = arm->vars[k];
      if (var) EMIT("%s %s = ((%s *)%s)->f_%s;\n", c_type(var->type), var_name(var), choice_type(e, arm->choice), v.c, e->choices[arm->choice].make.inputs[k].name), debug_name(var);
    }
    if (arm->guard) {
      int start = held_count;
      const char *fits = new_name();
      Value test = value(arm->guard);
      EMIT("bool %s = %s;\n", fits, test.c);
      release_down_to(start);
      held_count = start;
      EMIT("if (%s) {\n", fits);
    }
    if (done) EMIT("%s = true;\n", done);
    if (target) value_block(arm->body, target); else block(arm->body);
    if (arm->guard) EMIT("}\n");
    EMIT("}%s\n", i < n->arm_count - 1 && !done ? " else" : "");
  }
  done_with(v, n->a->type);
}

// a ?? b
static Value default_value(Node *n) {
  Type *t = n->a->type;
  const char *a = take(value(n->a), t), *first = new_name(), *name = new_name();
  EMIT("%s %s = %s;\n%s %s;\n", c_type(t), first, a, c_type(n->type), name);
  EMIT("if (%s) %s = %s;\nelse {\n", has_value(first, t), name, n->type->kind == TY_OPTIONAL ? first : inside(first, t));
  int start = held_count;
  const char *b = take(value(n->b), n->b->type);
  EMIT("%s = %s;\n", name, b);
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
  return hold(name, n->type);
}

// a?.name
static Value safe_value(Node *n) {
  Type *t = n->a->type;
  Value base = value(n->a);
  const char *name = new_name();
  bool gives = n->type->kind != TY_NOTHING;
  if (gives) EMIT("%s %s = %s;\n", c_type(n->type), name, null_of(n->type));
  EMIT("if (%s) {\n", has_value(base.c, t));
  int start = held_count;
  n->c->name = inside(base.c, t);
  Value v = value(n->b);
  if (gives) {
    const char *c = take(v, n->b->type);
    EMIT("%s = %s;\n", name, convert(c, n->b->type, n->type));
  } else {
    done_with(v, n->b->type);
  }
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
  done_with(base, t);
  return gives ? hold(name, n->type) : (Value){"", PLAIN};
}

// The error as an object with the name after `catch`.
static void declare_error(const Var *var) {
  const char *object = new_name(), *type = text_format("c%d", error_class.id);
  EMIT("an_head *%s = an_take_error(); // from `fail` with an own error\nif (!%s) {\n%s = an_new(%s, sizeof(%s));\n", object, object, object, type_ref(error_class.type), type);
  EMIT("((%s *)%s)->f_kind = an_failure_kind();\n((%s *)%s)->f_message = an_take_failure();\n}\n", type, object, type, object);
  declare(var, object);
}

// try { b } catch name { c }
static void try_block(Node *n) {
  Catcher here = {next_id++, held_count}, *outer = catcher, *outer_block = transaction;
  catcher = transaction = &here;
  block(n->b);
  catcher = outer;
  transaction = outer_block;
  EMIT("goto done%d;\ncatch%d: __attribute__((unused));\n{\n", here.id, here.id);
  declare_error(n->var);
  block(n->c);
  release_down_to(here.held_start);
  held_count = here.held_start;
  EMIT("}\ndone%d:;\n", here.id);
}

static Value catch_value(Node *n) {
  Catcher here = {next_id++, held_count}, *outer = catcher;
  bool gives = n->type->kind != TY_NOTHING;
  const char *name = new_name();
  if (gives) EMIT("%s %s;\n", c_type(n->type), name);
  EMIT("{\n");
  catcher = &here;
  Value v = value(n->a);
  catcher = outer;
  if (gives) EMIT("%s = %s;\n", name, take(v, n->a->type));
  else done_with(v, n->a->type);
  if (n->op) { // int(text): a wrong text stops the program
    EMIT("}\ngoto done%d;\ncatch%d: an_stop_failed(%d);\ndone%d:;\n", here.id, here.id, place_of(n->loc.pos), here.id);
    return gives ? hold(name, n->type) : (Value){"", PLAIN};
  }
  EMIT("}\ngoto done%d;\ncatch%d:;\n{\n", here.id, here.id);
  int start = held_count;
  if (n->flag) {
    declare_error(n->var);
    block(n->b);
  } else {
    EMIT("an_release(an_take_failure());\n");
    const char *other = take(value(n->b), n->b->type);
    EMIT("%s = %s;\n", name, other);
  }
  release_down_to(start);
  held_count = start;
  EMIT("}\ndone%d:;\n", here.id);
  return gives ? hold(name, n->type) : (Value){"", PLAIN};
}

// ---------- Places: what `=` and list.add(...) can change ----------
// First everything needed to find the place is worked out, then the new value, and only then
// the place itself. The new value may change the same list, so the place cannot be kept.

typedef struct Place Place;
struct Place {
  Node *n;
  Value v; // the object, the position or the key
  Place *base;
};

static Place *find_place(Node *n) {
  Place *p = mem(sizeof *p);
  p->n = n;
  if (n->kind == N_FIELD) p->v = value(n->a);
  if (n->kind == N_INDEX) {
    p->base = find_place(n->a);
    p->v = value(n->b);
  }
  return p;
}

static const char *field_place(const char *object, const Class *c, const char *name) {
  const Field *f = NULL;
  for (int i = 0; !f; i++)
    if (!strcmp(c->fields[i]->name, name)) f = c->fields[i];
  return text_format("((c%d *)%s)->f_%s", f->class->id, object, name);
}

static bool is_sure(const Node *list, const Node *i);

static const char *use_place(Place *p) {
  if (p->n->kind == N_NAME) return var_name(p->n->var);
  if (p->n->kind == N_FIELD) return field_place(p->v.c, p->n->a->type->class, p->n->name);
  const char *list = use_place(p->base);
  if (p->n->a->type->kind == TY_BYTES) {
    EMIT("an_own_bytes(&%s);\n", list);
    if (!is_sure(p->n->a, p->n->b)) EMIT("an_check_byte(%s, %s, %d);\n", list, p->v.c, place_of(p->n->loc.pos));
    return text_format("((unsigned char *)%s->data)[%s]", list, p->v.c);
  }
  EMIT("an_own_list(&%s);\n", list);
  if (!is_sure(p->n->a, p->n->b)) EMIT("an_check_position(%s, %s, %d);\n", list, p->v.c, place_of(p->n->loc.pos));
  return text_format("((%s *)%s->data)[%s]", item_type(p->n->a->type), list, p->v.c);
}

static void end_place(Place *p) {
  if (p->n->kind == N_INDEX) {
    done_with(p->v, p->n->b->type);
    end_place(p->base);
  } else if (p->n->kind == N_FIELD) {
    done_with(p->v, p->n->a->type);
  }
}

static const char *key_of(const char *c, const Type *t) { return text_format("(an_key){.%s = %s}", t->kind == TY_STRING ? "s" : t->kind == TY_ENUM ? "h" : "i", c); }

// How the items stand in the memory of a list
static const char *item_type(const Type *list) { return list->small ? c_kinds[list->small].c : c_type(list->item); }

// A number that goes into a [uint16] must fit there.
static const char *to_size(const Type *list, const char *c, int pos) {
  if (!list->small) return c;
  if (list->small == C_FLOAT32) return text_format("an_fit_float(%s, %d)", c, place_of(pos));
  return text_format("(%s)an_fit(%s, %s, %s, \"%s\", \"%s\", %d)", c_kinds[list->small].c, c, c_kinds[list->small].least, c_kinds[list->small].most, list->name, c_kinds[list->small].range, place_of(pos));
}

static void add_item(const char *place, const Type *list, const char *c, int pos) {
  if (list->small) EMIT("an_list_add_small(&%s, (%s[]){%s}, sizeof(%s));\n", place, item_type(list), to_size(list, c, pos), item_type(list));
  else EMIT("an_list_add(&%s, (%s[]){%s});\n", place, c_type(list->item), c);
}

static void set(Node *n) {
  Node *target = n->b;
  Place *p = find_place(target);
  Value before = {"", PLAIN};
  if (n->c) { // x += 1
    const char *old = new_name(), *place = use_place(p);
    bool narrow = target->kind == N_NAME && target->var->type->kind == TY_OPTIONAL && !is_counted(target->var->type);
    const char *now = target->kind == N_NAME ? out_of_union(place, target->var->type, n->c->type) : place;
    EMIT("%s %s = %s%s;\n", c_type(n->c->type), old, is_counted(n->c->type) ? share(now, n->c->type) : now, narrow ? ".v" : "");
    n->c->name = old;
    before = hold(old, n->c->type); // an object with its own `+`
  }
  Type *t = n->a->type;
  const char *c = take(value(n->a), t);
  if (n->c) done_with(before, n->c->type);
  if (target->kind == N_INDEX && target->a->type->kind == TY_MAP) {
    const char *key = take(p->v, target->b->type), *place = use_place(p->base);
    EMIT("an_map_set(&%s, %s, (%s[]){%s});\n", place, key_of(key, target->b->type), c_type(t), c);
    end_place(p->base);
    return;
  }
  const char *place = use_place(p);
  if (target->kind == N_INDEX && target->a->type->kind == TY_BYTES) c = text_format("(unsigned char)an_byte(%s, %d)", c, place_of(target->loc.pos));
  if (target->kind == N_INDEX) c = to_size(target->a->type, c, target->loc.pos);
  if (is_counted(t)) {
    const char *old = new_name();
    EMIT("%s %s = %s;\n%s = %s;\n", c_type(t), old, place, place, c);
    release((Held){old, is_text(t)});
  } else {
    EMIT("%s = %s;\n", place, c);
  }
  end_place(p);
}

// ---------- Reading ----------

// Can this be worked out without running other code of the program?
static bool is_simple(const Node *n) {
  switch (n->kind) {
    case N_INT: case N_FLOAT: case N_BOOL: case N_TEXT: case N_NAME: case N_TEMP: case N_DATABASE: return true;
    case N_NEGATE: case N_NOT: case N_FIELD: case N_CONVERT: return is_simple(n->a);
    case N_BINARY: return is_simple(n->a) && is_simple(n->b);
    case N_METHOD: return n->arg_count == 0 && !n->fn && n->a && is_simple(n->a);
    default: return false;
  }
}

// Reads a part of something that `from` keeps alive.
static Value read_part(const char *place, const Type *t, Value from, const Type *from_type, bool never_changes, bool loose) {
  const char *name = new_name();
  if (!is_counted(t)) {
    EMIT("%s %s = %s;\n", c_type(t), name, place);
    done_with(from, from_type);
    return (Value){name, PLAIN};
  }
  bool borrow = (from.owner == STABLE && never_changes) || (loose && from.owner != HELD);
  EMIT("%s %s = %s;\n", c_type(t), name, borrow ? place : share(place, t));
  if (borrow) return (Value){name, from.owner == STABLE && never_changes ? STABLE : LOOSE};
  done_with(from, from_type);
  return hold(name, t);
}

static Value read_field(Node *n, bool loose) {
  Value object = look(n->a);
  const Class *c = n->a->type->class;
  bool is_var = false;
  for (int i = 0; i < c->field_count; i++)
    if (!strcmp(c->fields[i]->name, n->name)) is_var = c->fields[i]->is_var;
  return read_part(field_place(object.c, c, n->name), n->type, object, n->a->type, !is_var, loose);
}

static Value map_get(Value map, Type *map_type, Node *key_node, const Type *result) {
  Value key = glance(key_node);
  const char *place = new_name(), *name = new_name();
  Type *item = map_type->item;
  EMIT("%s *%s = an_map_get(%s, %s);\n", c_type(item), place, map.c, key_of(key.c, key_node->type));
  const char *found = is_counted(item) ? share(text_format("*%s", place), item) : convert(text_format("*%s", place), item, result);
  EMIT("%s %s = %s ? %s : %s;\n", c_type(result), name, place, found, null_of(result));
  done_with(key, key_node->type);
  done_with(map, map_type);
  return hold(name, result);
}

static Value read_index(Node *n, bool loose) {
  bool simple = is_simple(n->b), known = is_sure(n->a, n->b);
  Value from = simple ? look(n->a) : value(n->a);
  if (n->a->type->kind == TY_MAP) return map_get(from, n->a->type, n->b, n->type);
  Value i = value(n->b);
  if (n->a->type->kind == TY_BYTES) {
    if (!known) EMIT("an_check_byte(%s, %s, %d);\n", from.c, i.c, place_of(n->loc.pos));
    return read_part(text_format("((unsigned char *)%s->data)[%s]", from.c, i.c), n->type, from, n->a->type, true, loose);
  }
  if (!known) EMIT("an_check_position(%s, %s, %d);\n", from.c, i.c, place_of(n->loc.pos));
  return read_part(text_format("((%s *)%s->data)[%s]", n->a->type->small ? item_type(n->a->type) : c_type(n->type), from.c, i.c), n->type, from, n->a->type, true, loose);
}

static void window_computed(const Var *var);

static Value read_name(Node *n, bool loose) {
  const Var *var = n->var;
  if (var->window && var->kind == VAR_COMPUTED) window_computed(var);
  const char *c = var_name(var);
  if (var->window && is_counted(var->type) && var->type->kind == TY_OPTIONAL && n->type->kind != TY_OPTIONAL) // another function can have changed it since the check
    EMIT("if (!%s) an_stop(%d, \"`%s` is null here. Other code changed it after the `if`\");\n", c, place_of(n->loc.pos), var->name);
  bool changes = var->window || (var->kind == VAR_VAR && var->owner == current);
  if (var->type->kind == TY_OPTIONAL && n->type->kind != TY_OPTIONAL) c = inside(c, var->type);
  c = out_of_union(c, var->type, n->type);
  if (!is_counted(n->type)) {
    if (!changes) return (Value){c, PLAIN};
    // Copied, because the variable could change before the copy is used.
    const char *name = new_name();
    EMIT("%s %s = %s;\n", c_type(n->type), name, c);
    return (Value){name, PLAIN};
  }
  if (!changes) return (Value){c, STABLE};
  if (loose && !var->window) return (Value){c, LOOSE};
  const char *name = new_name();
  EMIT("%s %s = %s;\n", c_type(n->type), name, share(c, n->type));
  return hold(name, n->type);
}

// Like `value`, but the result may be LOOSE. Only for use right away.
static Value look(Node *n) {
  if (n->kind == N_NAME) return read_name(n, true);
  if (n->kind == N_FIELD) return read_field(n, true);
  if (n->kind == N_INDEX) return read_index(n, true);
  return value(n);
}

// ---------- Calls ----------

static void expect(Node *arg, int line) {
  if (!is_comparison(arg)) {
    Value v = value(arg);
    EMIT("an_expect(%s, %d);\n", v.c, line);
    return;
  }
  Value a = value(arg->a), b = value(arg->b);
  const char *name = new_name();
  comparison(arg, name, a, b);
  EMIT("if (!%s) {\n", name);
  int start = held_count;
  // The texts own nothing of a and b, which are released after this block.
  Value left = to_text((Value){a.c, STABLE}, arg->a->type), right = to_text((Value){b.c, STABLE}, arg->b->type);
  EMIT("an_expect_failed(%d, \"%s\", %s, %s);\n", line, c_operator(arg->op), left.c, right.c);
  release_down_to(start);
  held_count = start;
  EMIT("}\n");
  done_with(b, arg->b->type);
  done_with(a, arg->a->type);
}

static Value default_of(const Default *d) {
  const char *name = new_name();
  EMIT("%s %s = d%d();\n", c_type(d->type), name, d->id);
  return hold(name, d->type);
}

// A function that is given to a view is for the browser.
static bool is_view_event(const Fn *fn, int input) { return !program->window_count && fn->is_view && fn->inputs[input].type->kind == TY_FN && !fn->inputs[input].type->is_parts; }

// Works out the inputs, in the order they are written.
static const char *language_now;
static bool keeps_languages(void) { return program->user_languages && program->language_count && uses_login && program->uses_db; }

static Value *inputs_of(Node *n, const Fn *fn) {
  int most = fn->input_count > n->arg_count ? fn->input_count : n->arg_count; // (1, "a") has values, but its class names no inputs
  Value *inputs = mem(sizeof *inputs * (size_t)(most + 1));
  for (int i = 0; i < fn->input_count; i++) if (is_view_event(fn, i)) inputs[i] = (Value){"", PLAIN};
  const char *outer = language_now;
  bool has_first = n->for_user && keeps_languages();
  if (has_first) { // who gets the message comes first, because the texts are in that language
    for (int i = 0; i < n->arg_count; i++) if (!n->args[i].input) inputs[0] = value(n->args[i].value);
    language_now = new_name();
    EMIT("int %s = an_user_language(%s);\n", language_now, inputs[0].c);
  }
  for (int i = 0; i < n->arg_count; i++)
    if (!is_view_event(fn, n->args[i].input) && (n->args[i].input || !has_first)) inputs[n->args[i].input] = value(n->args[i].value);
  language_now = outer;
  for (int i = 0; i < fn->input_count; i++)
    if (!inputs[i].c) inputs[i] = default_of(fn->inputs[i].fallback);
  return inputs;
}

// Releases what a call used, checks for failure, and gives its result.
static Value after_call(Node *n, const char *name, const Type *result, Value *inputs, const Fn *fn, Value self, const Type *self_type) {
  for (int i = fn ? fn->input_count - 1 : -1; i >= 0; i--) done_with(inputs[i], fn->inputs[i].type);
  done_with(self, self_type);
  if (n->fails) check_failure();
  return result->kind == TY_NOTHING || result->kind == TY_EACH ? (Value){"", PLAIN} : hold(name, result);
}

// var width: int32, of a C function: the call gives the place of the variable.
static bool is_c_place(const Fn *fn, int input) {
  for (int i = 0; i < fn->shape_count; i++) if (fn->shapes[i].way == C_VAR && fn->shapes[i].place == input) return fn->shapes[i].kind != C_STRUCT;
  return false;
}

static Value call_c(Node *n, const char *function, const Fn *fn) {
  Value *inputs = mem(sizeof *inputs * (size_t)(fn->input_count + 1));
  Place **places = mem(sizeof *places * (size_t)(fn->input_count + 1));
  for (int i = 0; i < n->arg_count; i++) {
    int at = n->args[i].input;
    if (is_c_place(fn, at)) places[at] = find_place(n->args[i].value);
    else inputs[at] = value(n->args[i].value);
  }
  // The places come last, because working out another input can change them.
  for (int i = 0; i < fn->input_count; i++) if (places[i]) inputs[i] = (Value){text_format("&%s", use_place(places[i])), PLAIN};
  const char *name = new_name();
  if (!gives_nothing(fn)) EMIT("%s %s = ", c_type(fn->result), name);
  EMIT("%s(", function);
  for (int i = 0; i < fn->input_count; i++) EMIT("%s, ", inputs[i].c);
  EMIT("%d);\n", place_of(n->loc.pos));
  for (int i = fn->input_count - 1; i >= 0; i--) if (places[i]) end_place(places[i]); else done_with(inputs[i], fn->inputs[i].type);
  return gives_nothing(fn) ? (Value){"", PLAIN} : hold(name, fn->result);
}

static Value call_fn(Node *n, const char *function, const Fn *fn, Value self, const Type *self_type) {
  if (fn->library) return call_c(n, function, fn);
  Value *inputs = inputs_of(n, fn);
  const char *name = new_name();
  if (!gives_nothing(fn)) EMIT("%s %s = ", c_type(fn->result), name);
  EMIT("%s(%s", function, self.c ? self.c : "");
  const char *comma = self.c ? ", " : "";
  for (int i = 0; i < fn->input_count; i++) if (!is_view_event(fn, i)) EMIT("%s%s", comma, inputs[i].c), comma = ", ";
  for (int i = 0; fn->is_local && i < fn->capture_count; i++) EMIT("%s%s", comma, var_name(fn->captures[i])), comma = ", ";
  if (fn->result->kind == TY_EACH) EMIT("%seach%d, &at%d", comma, each_call, each_call);
  EMIT(");\n");
  return after_call(n, name, fn->result, inputs, fn, self, self_type);
}

// The C name of a function of a class. When a child replaces it, or it belongs to an
// interface, the class of the object decides which one runs.
static const char *method_name(Class *c, Fn *fn) {
  bool replaced = c->is_interface;
  for (int i = 0; !replaced && i < program->class_count; i++) {
    const Class *child = program->classes[i];
    replaced = child->parent && is_same_class(child, c) && find_method(child, fn->name) != fn;
  }
  if (!replaced) return fn_name(fn);
  int i = 0;
  while (i < dispatch_count && (dispatches[i].class != c || dispatches[i].fn != fn)) i++;
  if (i == dispatch_count) LIST_ADD(dispatches, dispatch_count, dispatch_cap, ((Dispatch){c, fn}));
  return text_format("p%d", i);
}

static const char *function_cast(const Type *t) {
  Buf b = {0};
  buf_format(&b, "(%s (*)(an_head *", c_type(t->result));
  for (int i = 0; i < t->input_count; i++) buf_format(&b, ", %s", c_type(t->inputs[i]));
  buf_text(&b, "))");
  return b.data;
}

static Value call_value(Node *n) {
  const Type *t = n->a->type;
  Value f = value(n->a), *inputs = mem(sizeof *inputs * (size_t)(n->arg_count + 1));
  for (int i = 0; i < n->arg_count; i++) inputs[i] = value(n->args[i].value);
  const char *name = new_name();
  if (t->result->kind != TY_NOTHING) EMIT("%s %s = ", c_type(t->result), name);
  EMIT("(%s((an_fn *)%s)->code)(%s", function_cast(t), f.c, f.c);
  for (int i = 0; i < n->arg_count; i++) EMIT(", %s", inputs[i].c);
  EMIT(");\n");
  for (int i = n->arg_count - 1; i >= 0; i--) done_with(inputs[i], t->inputs[i]);
  return after_call(n, name, t->result, NULL, NULL, f, t);
}

static const char *quoted_c(const char *text) {
  Buf b = {0};
  c_string(&b, text);
  return b.data;
}

// stylesheet(...), script(...) and others that need more than text.
static Value new_part(Node *n) {
  Node *first = n->arg_count ? n->args[0].value : NULL;
  int line = place_of(n->loc.pos);
  bool css = n->builtin == B_STYLESHEET;
  if (n->builtin == B_NO_INDEX) EMIT("an_web_no_index();\n");
  else if (n->builtin == B_GO_TO) {
    Value to = value(first), forever = {"false", PLAIN}, flash = {0}, *values = mem(sizeof *values * (size_t)n->arg_count);
    Type *flash_type = NULL;
    int count = 0;
    for (int i = 1; i < n->arg_count; i++) {
      const Arg *a = &n->args[i];
      values[i] = value(a->value);
      if (!strcmp(a->name, "permanent")) forever = values[i];
      else if (!strcmp(a->name, "flash")) flash = values[i], flash_type = a->value->type;
      else count++;
    }
    int id = next_id++;
    if (count) {
      Buf names = {0}, types = {0}, places = {0};
      for (int i = 1; i < n->arg_count; i++) {
        const Arg *a = &n->args[i];
        if (!strcmp(a->name, "permanent") || !strcmp(a->name, "flash")) continue;
        buf_format(&names, "%s, ", quoted_c(a->name));
        buf_format(&types, "%s, ", type_ref(a->value->type));
        buf_format(&places, "(%s[]){%s}, ", c_type(a->value->type), values[i].c);
      }
      EMIT("an_str *to%d = an_web_address(%s, %d, (const char *[]){%s}, (const an_type *[]){%s}, (const void *[]){%s}, %d);\n", id, to.c, count, names.data, types.data, places.data, line);
      EMIT("an_web_go_to(to%d, %s, %d);\nan_release(to%d);\n", id, forever.c, line, id);
    } else EMIT("an_web_go_to(%s, %s, %d);\n", to.c, forever.c, line);
    if (flash_type) EMIT("an_web_go_flash(%s, (%s[]){%s}, %d);\n", type_ref(flash_type), c_type(flash_type), flash.c, line);
    for (int i = n->arg_count - 1; i > 0; i--) done_with(values[i], n->args[i].value->type);
    done_with(to, &type_string);
  } else if (n->builtin == B_JSON_LD) {
    Value v = value(first);
    EMIT("an_web_json_ld(%s, (%s[]){%s}, %d);\n", type_ref(first->type), c_type(first->type), v.c, line);
    done_with(v, first->type);
  } else if (n->builtin == B_META) {
    Value v = value(n->items[1]);
    EMIT("an_web_meta(%s, %s);\n", quoted_c(n->items[0]->items[0]->name), v.c);
    done_with(v, &type_string);
  } else if (n->builtin == B_HEAD_LINK) {
    Value all[HEAD_LINK_INPUTS] = {0};
    for (int i = 1; i < HEAD_LINK_INPUTS; i++) if (n->items[i]) all[i] = value(n->items[i]);
    EMIT("an_web_head_link(%s", quoted_c(n->items[0]->items[0]->name));
    for (int i = 1; i < HEAD_LINK_INPUTS; i++) EMIT(", %s", n->items[i] ? all[i].c : "NULL");
    EMIT(");\n");
    for (int i = HEAD_LINK_INPUTS - 1; i > 0; i--) if (n->items[i]) done_with(all[i], &type_string);
  } else if (first->kind == N_STRING) {
    EMIT("an_web_%s(%s);\n", css ? "stylesheet" : "script_file", constant_text(first->items[0]->name).c);
  } else {
    int count = count_values(first), k = 0;
    Value *values = mem(sizeof *values * (size_t)(count + 1));
    Node **nodes = mem(sizeof *nodes * (size_t)(count + 1));
    for (int i = 0; i < first->item_count; i++) {
      Node *item = first->items[i];
      if (item->kind == N_TEXT) continue;
      nodes[k] = item;
      values[k] = value(item);
      if (css) values[k] = to_text(values[k], item->type);
      k++;
    }
    const char *file = constant_text(text_format("/_an/%s", first->name)).c;
    if (css) {
      EMIT("an_web_stylesheet(%s);\n", file);
      for (k = 0; k < count; k++) EMIT("an_web_css_value(%d, %s);\n", first->op + k, values[k].c);
    } else {
      EMIT("an_web_script(%s, %d, (const an_type *[]){", file, count);
      for (k = 0; k < count; k++) EMIT("%s, ", type_ref(nodes[k]->type));
      EMIT("NULL}, (const void *[]){");
      for (k = 0; k < count; k++) EMIT("(%s[]){%s}, ", c_type(nodes[k]->type), values[k].c);
      EMIT("NULL}, %d);\n", line);
    }
    for (k = count - 1; k >= 0; k--) done_with(values[k], css ? &type_string : nodes[k]->type);
  }
  return (Value){"", PLAIN};
}

static Value page_part(Node *n) {
  if (n->builtin == B_GO_TO || n->builtin == B_NO_INDEX || n->builtin >= B_JSON_LD) return new_part(n);
  static const char *const names[] = {"title", "raw", "go_to", "description", "canonical", "share_image"};
  Value a = value(n->args[0].value);
  EMIT("an_web_%s(%s", names[n->builtin - B_TITLE], a.c);
  EMIT(");\n");
  done_with(a, &type_string);
  return (Value){"", PLAIN};
}

// The classes of a part. `all`: its values, for a look that is only known when the program runs.
static const char *later_look(Node *n, const Value *all) {
  for (int i = 0; i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    if (a->input != LOOK_LATER) continue;
    const char *word = !strcmp(a->name, "color") && !strcmp(n->name, "button") ? "fill" : a->name;
    EMIT("an_ui_%s(an_ui, \"%s\", %s);\n", a->value->type->kind == TY_STRING ? "word" : a->value->type->kind == TY_BOOL ? "flag" : "number", word, all[i].c);
  }
  const char *look = n->look ? text_format("\"%s\"", n->look) : "NULL";
  for (int i = 0; i < n->arg_count; i++) {
    if (n->args[i].input == LOOK_ATTRIBUTES) EMIT("an_ui_attributes(an_ui, %s);\n", all[i].c);
    if (n->args[i].input != LOOK_CLASS) continue;
    const char *classes = new_name();
    EMIT("const char *%s = an_ui_look(an_ui, %s, %s);\n", classes, look, all[i].c);
    look = classes;
  }
  return look;
}

static Value data_table(Node *n); // see table_generate.h

// row(gap: 2) { ... } and others: a function of parts.h for the start, and one for the end.
static Value screen_part(Node *n) {
  const ScreenPart *part = &screen_parts[n->op];
  const char *inputs[32] = {0}, *bound = NULL;
  Value *all = mem(sizeof *all * (size_t)(n->arg_count + 1));
  for (int i = 0; i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    if (a->input == LOOK_FIXED || a->input == LOOK_EVENT) continue;
    PartKind kind = a->input >= 0 ? part->inputs[a->input].kind : PART_TEXT;
    if (kind == PART_EVENT || kind >= PART_KEY) {
      inputs[a->input] = "";
      continue;
    }
    all[i] = value(a->value);
    if (kind == PART_BIND) bound = all[i].c;
    else if (a->input >= 0) inputs[a->input] = all[i].c;
  }
  const char *look = later_look(n, all);
  bool own_size = false; // with only a height, a width from the file would press the picture together
  for (int i = 0; !strcmp(part->name, "image") && i < n->arg_count; i++)
    own_size |= n->args[i].input == LOOK_CLASS || (n->args[i].name && strstr(n->args[i].name, "eight"));
  if (own_size) EMIT("an_ui->own_size = true;\n");
  for (int i = 0; part->inputs[i].name; i++)
    if (part->inputs[i].more && part->inputs[i].kind != PART_EVENT && inputs[i]) EMIT("an_ui->%s%s = %s;\n", part->inputs[i].more == 2 ? "" : "field.", part->inputs[i].name, inputs[i]);
  bool rows = !strcmp(part->name, "rows");
  EMIT("an_part_%s(an_ui, %s", part->name, look);
  for (int i = 0; part->inputs[i].name; i++) {
    const PartInput *in = &part->inputs[i];
    if (in->more) continue;
    if (bound && (!strcmp(in->name, "value") || !strcmp(in->name, "values") || !strcmp(in->name, "checked"))) inputs[i] = bound;
    if (in->kind == PART_EVENT || in->kind >= PART_KEY) EMIT(", %s", inputs[i] ? "true" : "false"); // does it have one?
    else if (in->kind != PART_BIND) EMIT(", %s", inputs[i] ? inputs[i] : in->normal ? in->normal : "NULL");
  }
  EMIT(");\n");
  for (int i = n->arg_count - 1; i >= 0; i--)
    if (all[i].c) done_with(all[i], n->args[i].value->type);
  int row = rows ? next_id++ : 0;
  if (rows) EMIT("for (int64_t row%d = 0; an_rows_next(an_ui, row%d); row%d++) {\n", row, row, row);
  if (n->b) block(n->b);
  if (rows) EMIT("an_rows_next_end(an_ui);\n}\n");
  if (part->block) EMIT("an_part_%s_end(an_ui);\n", part->name);
  return (Value){"", PLAIN};
}

// The files for the browser. Their address changes when they change, so browsers can keep them.
// Without the spaces and comments at the start of lines. The file has no text over many lines.
static void short_js(Buf *b, const char *s) {
  while (*s) {
    size_t n = strcspn(s, "\n");
    while (n && (*s == ' ' || *s == '\r')) s++, n--;
    if (n && s[n - 1] == '\r') buf_format(b, "%.*s\n", (int)n - 1, s);
    else if (n && strncmp(s, "//", 2)) buf_format(b, "%.*s\n", (int)n, s);
    s += n;
    if (*s) s++;
  }
}

static void form_js(Buf *b) { // the second part is only for rows, steps, drafts and others
  const char *more = strstr(form_js_text, "//= more");
  if (!more) return; // a test of the compiler, without these files
  short_js(b, text_copy(form_js_text, (size_t)(more - form_js_text)));
  if (uses_form_more) short_js(b, form_more_js_text);
  short_js(b, more);
}

// Can the visitor go from one page to another without loading everything again?
static bool can_travel(const char *app) {
  int count = 0;
  bool more = program->single_page || strstr(app, "an.goTo(") || strstr(app, "an.goBack(") || strstr(app, "an.shared(") || strstr(app, "an.hotShared(");
  for (int i = 0; i < program->route_count; i++) {
    const Fn *fn = program->routes[i]->fn;
    if (!fn->is_page || program->routes[i]->special) continue;
    count++;
    more |= fn->input_count > 0; // the same page at another address
  }
  return more || count > 1;
}

static void screen_files(void) {
  int most = 10 + program->route_count + program->js_library_count;
  Buf *all = mem((size_t)most * sizeof *all);
  const char **names = mem((size_t)most * sizeof *names);
  const char *apart = "0";
  names[0] = "style.css", names[1] = "app.css";
  int count = 2;
  bool can_switch = screen_uses("darkMode");
  uint64_t hash = 14695981039346656037u;
  screen_css(&all[0], &all[1]);
  if (program->offline_count) names[count] = "offline.js", buf_text(&all[count++], "navigator.serviceWorker?.register(\"/-asaan-offline.js\").catch(() => { })\n");
  if (can_switch) names[count] = "look.js", buf_text(&all[count++], look_js_text);
  if (uses_table) names[count] = "table.js", short_js(&all[count++], table_js_text);
  if (uses_form) names[count] = "form.js", form_js(&all[count++]);
  if (uses_chat || uses_work) {
    names[count] = "chat.js";
    if (uses_chat && uses_voice) short_js(&all[count], voice_js_text); // before chat.js, which looks for it
    if (uses_chat) short_js(&all[count], chat_js_text);
    if (uses_work) short_js(&all[count], work_js_text);
    count++;
  }
  if (uses_browser) {
    const char *app = app_js();
    Buf text = {0}, needs = {0};
    buf_text(&text, browser_js_text), buf_text(&text, "\n");
    if (screen_uses_word("animate")) buf_text(&text, move_js_text), buf_text(&text, "\n");
    buf_text(&text, hot_js_text);
    if (uses_library_js) names[count] = "library.js", small_js(&all[count++], library_js_text, app, "lib", "", "", &needs);
    int main_file = count++;
    names[main_file] = "app.js";
    JsPage *pages = NULL;
    int page_count = split_js(&all[main_file], app, &pages);
    if (page_count) buf_text(&needs, " apart"), apart = "";
    for (int i = 0; i < page_count; i++) {
      names[count] = text_format("page-%d.js", pages[i].number), all[count++] = pages[i].text;
      apart = text_format("%s%d, ", apart, pages[i].number);
    }
    if (page_count) apart = text_format("%s0", apart);
    for (int i = 0; i < program->js_library_count; i++)
      if (program->js_libraries[i]->used) names[count] = text_format("js%d.js", i + 1), buf_text(&all[count++], program->js_libraries[i]->text);
    names[count] = "browser.js", small_js(&all[count++], text.data, app, "an", needs.data ? needs.data : "", text_format("%s%s", can_travel(app) ? "$pages " : "", page_count ? "apart" : ""), &needs);
  }
  for (int i = 0; i < count; i++)
    for (size_t k = 0; k < all[i].len; k++) hash = (hash ^ (unsigned char)all[i].data[k]) * 1099511628211u;
  for (int i = 0; i < count; i++)
    LIST_ADD(program->codes, program->code_count, program->code_cap, ((__typeof__(*program->codes)){text_format("%016llx/%s", (unsigned long long)hash, names[i]), all[i].len ? all[i].data : ""}));
  bool styled = all[1].len; // else the browser would ask for an empty file
  EMIT("\nstatic const an_web_look look = {\"/_an/%016llx/\", %s, %s, %s, %s, %s, %s, (const int[]){%s}, %s};\n", (unsigned long long)hash, can_switch ? "true" : "false", program->single_page ? "true" : "false", styled ? "true" : "false", uses_table ? "true" : "false", uses_chat || uses_work ? "true" : "false", uses_form ? "true" : "false", apart, program->offline_fn_count ? "true" : "false");
}

#include "generate_window.h"

static Value call_builtin(Node *n) {
  int line = place_of(n->loc.pos);
  Node *first = n->arg_count ? n->args[0].value : NULL; // noIndex() has none
  if (n->data) return data_table(n);
  if (n->builtin == B_PART) return program->window_count ? window_part(n) : screen_part(n);
  if (n->builtin == B_CONTENT) {
    const char *f = var_name(n->var);
    EMIT("if (%s) ((void (*)(an_head *))((an_fn *)%s)->code)(%s);\n", f, f, f);
    return (Value){"", PLAIN};
  }
  if (n->builtin >= B_WIN_TITLE && n->builtin < B_WIN_OPEN) return window_word(n);
  if (n->builtin >= B_TITLE) return page_part(n);
  const char *name = new_name();
  switch (n->builtin) {
    case B_PRINT: {
      Value v = to_text(glance(first), first->type);
      EMIT("an_print(%s);\n", v.c);
      done_with(v, &type_string);
      return (Value){"", PLAIN};
    }
    case B_ENV: {
      Value v = value(first);
      const char *setting = new_name();
      EMIT("an_str *%s = an_env(%s);\n", setting, v.c);
      done_with(v, &type_string);
      return hold(setting, n->type);
    }
    case B_ASK: {
      Value v = value(first);
      const char *answer = new_name();
      EMIT("an_str *%s = an_ask_person(%s, %d);\n", answer, v.c, line);
      done_with(v, &type_string);
      return hold(answer, n->type);
    }
    case B_EXPECT: expect(first, line); return (Value){"", PLAIN};
    // The browser asks, so on the server there is no answer yet.
    case B_IS_LOADING: return (Value){"true", PLAIN};
    case B_ERROR_OF: return constant_text("");
    case B_RELOAD: return (Value){"", PLAIN};
    case B_DIV: {
      Value a = value(first), b = value(n->args[1].value);
      EMIT("int64_t %s = an_div(%s, %s, %d);\n", name, a.c, b.c, line);
      return (Value){name, PLAIN};
    }
    default: {
      Value v = value(first);
      if (first->type == n->type) return v;
      EMIT("%s %s = an_%s_to_%s(%s, %d);\n", c_type(n->type), name, short_type(first->type), short_type(n->type), v.c, line);
      return (Value){name, PLAIN};
    }
  }
}

// t"Hello {name}", in the language of the visitor
static const char *language_now; // of the person who gets the text, see for_user in translate.h

static Value translated(Node *n) {
  Value *values = mem(sizeof *values * (size_t)(n->item_count + 1));
  int count = 0;
  for (int i = 0; i < n->item_count; i++) if (n->items[i]->kind != N_TEXT) values[count++] = to_text(value(n->items[i]), n->items[i]->type);
  const char *name = new_name();
  if (n->for_user && language_now) EMIT("an_str *%s = an_translated_in(%s, ", name, language_now);
  else EMIT("an_str *%s = an_translated(", name);
  c_string(out, translated_text(n->name, -1));
  EMIT(", ");
  if (program->language_count) EMIT("(const char *const[]){");
  for (int i = 0; i < program->language_count; i++) {
    const char *s = translated_text(n->name, i);
    if (i) EMIT(", ");
    if (s) c_string(out, s); else EMIT("NULL");
  }
  EMIT(program->language_count ? "}, " : "NULL, ");
  if (count) EMIT("(an_str *[]){");
  for (int i = 0; i < count; i++) EMIT("%s%s", i ? ", " : "", values[i].c);
  EMIT(count ? "});\n" : "NULL);\n");
  for (int i = count - 1; i >= 0; i--) done_with(values[i], &type_string);
  return hold(name, &type_string);
}

// The plain pieces of text around `count` values, as a C array. There is one more piece.
static const char *pieces_of(const Node *n, int count) {
  const char **pieces = mem(sizeof *pieces * (size_t)(count + 1));
  for (int i = 0, k = 0; i < n->item_count; i++)
    if (n->items[i]->kind == N_TEXT) pieces[k] = n->items[i]->name; else k++;
  Buf b = {0};
  buf_text(&b, "(an_str *[]){");
  for (int i = 0; i <= count; i++) buf_format(&b, "%s%s", i ? ", " : "", constant_text(pieces[i] ? pieces[i] : "").c);
  buf_text(&b, "}");
  return b.data;
}

static int count_values(const Node *n) {
  int count = 0;
  for (int i = 0; i < n->item_count; i++) count += n->items[i]->kind != N_TEXT;
  return count;
}

// The value of <button disabled={busy}>, or NULL when the attribute is left out.
static Value attribute(Value v, Type *t) {
  Type *in = t->kind == TY_OPTIONAL ? t->item : t;
  if (is_counted(in)) return v; // null is NULL already
  const char *name = new_name();
  EMIT("an_str *%s = NULL;\n", name);
  if (in->kind == TY_BOOL) EMIT("if (%s) %s = %s;\n", t == in ? v.c : text_format("%s.has && %s.v", v.c, v.c), name, constant_text("").c);
  else EMIT("if (%s.has) %s = an_text_%s(%s.v);\n", v.c, name, short_type(in), v.c);
  return hold(name, &type_html);
}

static Value html(Node *n) {
  int count = count_values(n);
  if (!count) return constant_text(n->items[0]->name);
  Value *values = mem(sizeof *values * (size_t)count);
  for (int i = 0, k = 0; i < n->item_count; i++) {
    Node *item = n->items[i];
    if (item->kind == N_TEXT) continue;
    Value v = value(item);
    if (item->type->kind == TY_LIST) { // a list of html is put together
      const char *all = new_name();
      EMIT("an_str *%s = an_list_join(%s, %s);\n", all, v.c, constant_text("").c);
      done_with(v, item->type);
      v = hold(all, &type_html);
    } else if (strchr("AU", n->name[k]) && (item->type->kind == TY_OPTIONAL || item->type->kind == TY_BOOL)) {
      v = attribute(v, item->type);
    } else if (n->name[k] == 'W' && item->type->kind == TY_OPTIONAL) {
      v = attribute(v, item->type);
    } else {
      v = to_text(v, item->type);
    }
    values[k++] = v;
  }
  const char *name = new_name(), *pieces = pieces_of(n, count);
  EMIT("an_str *%s = an_html(%d, %s, \"%s\", (an_str *[]){", name, count, pieces, n->name);
  for (int i = 0; i < count; i++) EMIT("%s%s", i ? ", " : "", values[i].c);
  EMIT("});\n");
  for (int i = count - 1; i >= 0; i--) done_with(values[i], &type_html);
  return hold(name, &type_html);
}

// ---------- Files and JSON ----------

static Value call_file(Node *n) {
  static const char *const names[] = {NULL, "read", "write", "append", "exists", "list", "remove", "make_folder", "read_bytes", "write"};
  Value path = value(n->args[0].value), text = {"", PLAIN};
  if (n->arg_count == 2) text = value(n->args[1].value);
  const char *name = new_name();
  if (n->type->kind != TY_NOTHING) EMIT("%s %s = ", c_type(n->type), name);
  EMIT("an_std_%s(", names[n->op]);
  if (n->op == FILE_LIST) EMIT("%s, ", type_ref(n->type));
  EMIT("%s", path.c);
  if (n->arg_count == 2) EMIT(", %s", text.c);
  if (n->op != FILE_EXISTS) EMIT(", %d", place_of(n->loc.pos));
  EMIT(");\n");
  if (n->arg_count == 2) done_with(text, &type_string);
  done_with(path, &type_string);
  if (n->op == FILE_EXISTS) return (Value){name, PLAIN};
  check_failure();
  return n->type->kind == TY_NOTHING ? (Value){"", PLAIN} : hold(name, n->type);
}

// ---------- Waiting for more than one thing ----------

static Buf jobs; // the functions that run the calls of `all`, as tasks

static void job(const Fn *fn) {
  buf_format(&jobs, "\nstatic bool job%d(void *data) {\nan_call *call = data;\n", fn->id);
  if (fn->result->kind != TY_NOTHING) buf_format(&jobs, "*(%s *)call->result = ", c_type(fn->result));
  buf_format(&jobs, "%s(call->fn);\nreturn an_call_ended(call);\n}\n", fn_name(fn));
}

// first(f(), g()) and within("2 seconds", f()): one result
static Value call_one_of(Node *n) {
  int id = next_id++, count = n->item_count;
  const Type *t = n->type;
  bool gives = t->kind != TY_NOTHING;
  Value *fns = mem(sizeof *fns * (size_t)count);
  for (int i = 0; i < count; i++) {
    job(n->items[i]->fn);
    fns[i] = value(n->items[i]);
    if (gives) EMIT("%s r%d_%d = {0};\n", c_type(t), id, i);
  }
  if (n->op == GROUP_FIRST) EMIT("int w%d = an_call_first(%d, ", id, count); else EMIT("an_call_within(");
  EMIT("(an_call[]){");
  for (int i = 0; i < count; i++) {
    EMIT("{.fn = %s", fns[i].c);
    if (gives) EMIT(", .result = &r%d_%d", id, i);
    EMIT("}, ");
  }
  EMIT("}, (bool (*const[])(void *)){");
  for (int i = 0; i < count; i++) EMIT("job%d, ", n->items[i]->fn->id);
  EMIT("}");
  if (n->op == GROUP_WITHIN) EMIT(", %d, \"This took longer than %s\", %d", n->ms, n->name2, place_of(n->loc.pos));
  EMIT(");\n");
  for (int i = count - 1; i >= 0; i--) done_with(fns[i], n->items[i]->type);
  // Two can be ready at the same moment. Only one counts.
  for (int i = 0; n->op == GROUP_FIRST && gives && is_counted(t) && i < count; i++) {
    EMIT("if (w%d != %d) {\n", id, i);
    release((Held){text_format("r%d_%d", id, i), is_text(t)});
    EMIT("}\n");
  }
  if (n->fails) check_failure();
  if (!gives) {
    if (n->op == GROUP_FIRST) EMIT("(void)w%d;\n", id);
    return (Value){"", PLAIN};
  }
  const char *name = new_name();
  EMIT("%s %s = ", c_type(t), name);
  for (int i = 0; i < count - 1; i++) EMIT("w%d == %d ? r%d_%d : ", id, i, id, i);
  EMIT("r%d_%d;\n", id, count - 1);
  return is_counted(t) ? hold(name, t) : (Value){name, PLAIN};
}

static Value call_all(Node *n) {
  if (n->op != GROUP_ALL) return call_one_of(n);
  int id = next_id++, count = n->item_count;
  Value *fns = mem(sizeof *fns * (size_t)count);
  for (int i = 0; i < count; i++) {
    const Fn *fn = n->items[i]->fn;
    job(fn);
    fns[i] = value(n->items[i]);
    if (fn->result->kind != TY_NOTHING) EMIT("%s r%d_%d = {0};\n", c_type(fn->result), id, i);
  }
  EMIT("an_call_all(%d, (an_call[]){", count);
  for (int i = 0; i < count; i++) {
    EMIT("{.fn = %s", fns[i].c);
    if (n->items[i]->fn->result->kind != TY_NOTHING) EMIT(", .result = &r%d_%d", id, i);
    EMIT("}, ");
  }
  EMIT("}, (bool (*const[])(void *)){");
  for (int i = 0; i < count; i++) EMIT("job%d, ", n->items[i]->fn->id);
  EMIT("});\n");
  for (int i = count - 1; i >= 0; i--) done_with(fns[i], n->items[i]->type);
  // After a failure, the calls that did work have results that nobody will see.
  if (n->fails || n->flag) {
    if (!n->flag) EMIT("if (an_failure) {\n");
    for (int i = 0; i < count; i++) {
      const Type *t = n->items[i]->fn->result;
      if (is_counted(t)) release((Held){text_format("r%d_%d", id, i), is_text(t)});
    }
    if (!n->flag) EMIT("}\n");
  }
  if (n->fails) check_failure();
  if (n->type->kind == TY_NOTHING) return (Value){"", PLAIN};
  buf_format(&definitions, "typedef struct {");
  const char *name = new_name();
  EMIT("%s %s = {", c_type(n->type), name);
  for (int i = 0; i < count; i++) {
    const Type *t = n->items[i]->fn->result;
    if (t->kind == TY_NOTHING) continue;
    buf_format(&definitions, " %s f%d;", c_type(t), i);
    EMIT(".f%d = r%d_%d, ", i, id, i);
  }
  buf_format(&definitions, " } %s;\n", c_type(n->type));
  EMIT("};\n");
  return (Value){name, PLAIN};
}

static void send(Var *var);

static void let_group(Node *n) {
  if (is_many(n->a->type)) { // let (low, high) = minMax(list)
    Value v = value(n->a);
    const Class *c = n->a->type->class;
    for (int i = 0; i < n->item_count; i++) {
      if (!n->items[i]->var) continue;
      const Type *type = c->fields[i]->type;
      const char *part = text_format("((c%d *)%s)->f_%s", c->id, v.c, c->fields[i]->name);
      declare(n->items[i]->var, is_counted(type) ? share(part, type) : part);
      send(n->items[i]->var);
    }
    done_with(v, n->a->type);
    return;
  }
  const char *group = take(value(n->a), n->a->type);
  const Type *t = n->a->type;
  for (int i = 0; i < n->item_count; i++) {
    const char *part = text_format("%s.f%d", group, i);
    if (n->items[i]->var) declare(n->items[i]->var, part), send(n->items[i]->var);
    else if (is_counted(t->inputs[i])) release((Held){part, is_text(t->inputs[i])});
  }
}

static Value call_http(Node *n) {
  static const char *const fields[] = {"url", "body", "query", "headers", "timeout_ms"};
  Value v[HTTP_INPUTS] = {0};
  static const char *const methods[][2] = {{"get", "GET"}, {"post", "POST"}, {"put", "PUT"}, {"patch", "PATCH"}, {"delete", "DELETE"}};
  const char *ask = new_name(), *made = NULL, *method = NULL;
  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) if (!strcmp(methods[i][0], n->name)) method = methods[i][1];
  int line = place_of(n->loc.pos);
  Node *body = n->args[HTTP_BODY].value;
  for (int i = 0; i < HTTP_INPUTS; i++)
    if (n->args[i].value) v[i] = value(n->args[i].value);
  bool is_bytes = body && body->type->kind == TY_BYTES;
  if (body && !is_bytes && !is_text(body->type)) {
    made = new_name();
    EMIT("an_str *%s = an_value_to_json(%s, (%s[]){%s}, %d);\n", made, type_ref(body->type), c_type(body->type), v[HTTP_BODY].c, line);
  }
  EMIT("an_ask %s = {.method = \"%s\", .is_json = %s, .is_bytes = %s, .any_answer = %s, .known_host = %s, .timeout_ms = 30000};\n", ask, method, made ? "true" : "false", is_bytes ? "true" : "false", uses_reply_bytes ? "true" : "false", n->flag ? "true" : "false");
  for (int i = 0; i < HTTP_INPUTS; i++)
    if (n->args[i].value) EMIT("%s.%s = %s;\n", ask, fields[i], made && i == HTTP_BODY ? made : v[i].c);
  Type *map = reply_class.fields[2]->type;
  const char *status = new_name(), *text = new_name(), *bytes = new_name(), *headers = new_name(), *object = new_name(), *type = text_format("c%d", reply_class.id);
  EMIT("int64_t %s = 0;\nan_str *%s = NULL, *%s = NULL;\nan_map *%s = NULL;\nan_ask_server(&%s, &%s, &%s, &%s, &%s, %s, %d);\n", status, text, bytes, headers, ask, status, text, bytes, headers, type_ref(map), line);
  if (made) EMIT("an_release(%s);\n", made);
  for (int i = HTTP_INPUTS - 1; i >= 0; i--)
    if (n->args[i].value) done_with(v[i], n->args[i].value->type);
  check_failure();
  EMIT("an_head *%s = an_new(%s, sizeof(%s));\n", object, type_ref(reply_class.type), type);
  EMIT("((%s *)%s)->f_status = %s;\n((%s *)%s)->f_text = %s;\n((%s *)%s)->f_headers = %s;\n((%s *)%s)->f_bytes = %s;\n", type, object, status, type, object, text, type, object, headers, type, object, bytes);
  return hold(object, n->type);
}

static Value call_json(Node *n) {
  if (n->op == 1) {
    const char *shape = new_name();
    EMIT("an_str *%s = an_json_shape(%s);\n", shape, type_ref(n->declared));
    return hold(shape, n->type);
  }
  Node *input = n->args[0].value;
  Value v = value(input);
  const char *name = new_name();
  int line = place_of(n->loc.pos);
  if (n->flag) {
    EMIT("%s %s;\nmemset(&%s, 0, sizeof %s);\nan_value_from_json(%s, %s, &%s, %d);\n", c_type(n->type), name, name, name, type_ref(n->type), v.c, name, line);
    done_with(v, &type_string);
    check_failure();
  } else {
    EMIT("an_str *%s = an_value_to_json(%s, (%s[]){%s}, %d);\n", name, type_ref(input->type), c_type(input->type), v.c, line);
    done_with(v, input->type);
  }
  return hold(name, n->type);
}

#include "store_where_generate.h"
#include "store-generate.h"
#include "table_generate.h"

#include "server_generate.h"
#include "generate_login.h"

// user with { age: 31 }: a copy, which can be of a child of the class.
static Value changed_copy(Node *n) {
  const Class *c = n->class;
  Value from = value(n->a);
  Value *inputs = mem(sizeof *inputs * (size_t)(n->arg_count + 1));
  for (int i = 0; i < n->arg_count; i++) inputs[i] = value(n->args[i].value);
  const char *name = new_name();
  Buf size = {0};
  for (int i = 0; i < program->class_count; i++) {
    const Class *child = program->classes[i];
    if (child != c && !child->is_interface && is_same_class(child, c)) buf_format(&size, "((an_head *)%s)->type->id == %d ? sizeof(c%d) : ", from.c, child->id, child->id);
  }
  buf_format(&size, "sizeof(c%d)", c->id);
  EMIT("an_head *%s = an_copy_object(%s, %s);\n", name, from.c, size.data);
  for (int i = n->arg_count - 1; i >= 0; i--) {
    const Field *f = c->fields[n->args[i].input];
    const char *v = take(inputs[i], f->type), *place = text_format("((c%d *)%s)->f_%s", f->class->id, name, f->name);
    if (is_counted(f->type)) {
      const char *old = new_name();
      EMIT("%s %s = %s;\n%s = %s;\n", c_type(f->type), old, place, place, v);
      release((Held){old, is_text(f->type)});
    } else EMIT("%s = %s;\n", place, v);
  }
  done_with(from, n->a->type);
  return hold(name, c->type);
}
#include "pdf_generate.h"
#include "excel_generate.h"
#include "generate_more.h"

static Value new_object(Node *n) {
  const Class *c = n->class;
  const char *name = new_name();
  Value *inputs = inputs_of(n, &c->make);
  // Fields that are private and have a value are not inputs.
  Value *fields = mem(sizeof *fields * (size_t)(c->field_count + 1));
  for (int i = 0, input = 0; i < c->field_count; i++)
    fields[i] = c->fields[i]->is_private && c->fields[i]->fallback ? default_of(c->fields[i]->fallback) : c->is_error && i == 1 ? constant_text(c->name) : inputs[input++]; // 1: `kind`
  EMIT("an_head *%s = an_new(%s, sizeof(c%d));\n", name, type_ref(c->type), c->id);
  for (int i = c->field_count - 1; i >= 0; i--) {
    const char *v = take(fields[i], c->fields[i]->type);
    EMIT("((c%d *)%s)->f_%s = %s;\n", c->fields[i]->class->id, name, c->fields[i]->name, v);
  }
  return hold(name, c->type);
}

// shape is Circle: is the class of the object one of the classes that are a Circle?
static Value is_value(Node *n) {
  if (n->flag) return is_member(n);
  Value v = value(n->a);
  const char *name = new_name();
  bool always = is_same_class(plain(n->a->type)->class, n->class), any = false;
  EMIT("bool %s = %s", name, always ? "" : text_format("%s != NULL && (", v.c));
  if (always) EMIT("%s != NULL", v.c);
  for (int i = 0; !always && i < program->class_count; i++) {
    const Class *c = program->classes[i];
    if (c->is_interface || !is_same_class(c, n->class)) continue;
    EMIT("%s%s->type->id == %d", any ? " || " : "", v.c, c->id);
    any = true;
  }
  EMIT("%s;\n", always ? "" : any ? ")" : "false)");
  done_with(v, n->a->type);
  return (Value){name, PLAIN};
}

static Value new_choice(Node *n) {
  const Enum *e = n->type->choices;
  type_ref(n->type);
  const char *type = choice_type(e, n->op), *name = new_name();
  if (!n->fn->input_count) return (Value){text_format("((an_head *)&%s_only)", type), PLAIN};
  Value *inputs = inputs_of(n, n->fn);
  EMIT("an_head *%s = an_new(%s, sizeof(%s));\n((an_enum *)%s)->choice = %d;\n", name, type_ref(n->type), type, name, n->op);
  for (int i = n->fn->input_count - 1; i >= 0; i--) {
    const char *v = take(inputs[i], n->fn->inputs[i].type);
    EMIT("((%s *)%s)->f_%s = %s;\n", type, name, n->fn->inputs[i].name, v);
  }
  return hold(name, n->type);
}

static Value new_function(Node *n) {
  const Fn *fn = n->fn;
  const char *name = new_name();
  EMIT("an_head *%s = an_new(&k%d, sizeof(l%d_data));\n((an_fn *)%s)->code = l%d;\n", name, fn->id, fn->id, name, fn->id);
  for (int i = 0; i < fn->capture_count; i++) {
    const char *v = var_name(fn->captures[i]);
    EMIT("((l%d_data *)%s)->%s = %s;\n", fn->id, name, own_var_name(fn->captures[i]), is_counted(fn->captures[i]->type) ? share(v, fn->captures[i]->type) : v);
  }
  return hold(name, n->type);
}

// A list with `...items` in it.
static Value joined_list(Node *n) {
  const char *name = new_name();
  Type *item = n->type->item;
  EMIT("an_list *%s = an_new_list(%s, 0);\n", name, type_ref(n->type));
  Value list = hold(name, n->type);
  for (int i = 0; i < n->item_count; i++) {
    Node *one = n->items[i];
    if (one->kind == N_SPREAD) {
      Value v = value(one->a);
      if (one->a->type->small != n->type->small) EMIT("an_add_sizes(&%s, %s, \"%s\", \"%s\", %d);\n", name, v.c, n->type->name, n->type->small ? c_kinds[n->type->small].range : "", place_of(one->loc.pos));
      else EMIT("an_add_all(&%s, %s);\n", name, v.c);
      done_with(v, one->a->type);
    } else {
      const char *taken = take(value(one), item);
      add_item(name, n->type, taken, one->loc.pos);
    }
  }
  return list;
}

static Value new_list(Node *n) {
  for (int i = 0; i < n->item_count; i++) if (n->items[i]->kind == N_SPREAD) return joined_list(n);
  Value *items = mem(sizeof *items * (size_t)(n->item_count + 1));
  const char **taken = mem(sizeof *taken * (size_t)(n->item_count + 1)), *name = new_name();
  Type *item = n->type->item;
  for (int i = 0; i < n->item_count; i++) items[i] = value(n->items[i]);
  for (int i = n->item_count - 1; i >= 0; i--) taken[i] = take(items[i], item);
  if (n->item_count) {
    EMIT("an_list *%s = an_list_of(%s, %d, (%s[]){", name, type_ref(n->type), n->item_count, item_type(n->type));
    for (int i = 0; i < n->item_count; i++) EMIT("%s%s", i ? ", " : "", to_size(n->type, taken[i], n->items[i]->loc.pos));
    EMIT("});\n");
  } else {
    EMIT("an_list *%s = an_new_list(%s, 0);\n", name, type_ref(n->type));
  }
  return hold(name, n->type);
}

static Value new_map(Node *n) {
  const char *name = new_name();
  Type *item = n->type->item;
  EMIT("an_map *%s = an_new_map(%s);\n", name, type_ref(n->type));
  Value map = hold(name, n->type);
  for (int i = 0; i < n->item_count; i += 2) {
    if (n->items[i]->kind == N_SPREAD) {
      Value other = value(n->items[i]->a);
      EMIT("an_put_all(&%s, %s);\n", name, other.c);
      done_with(other, n->items[i]->a->type);
      continue;
    }
    Value key = value(n->items[i]), v = value(n->items[i + 1]);
    const char *taken = take(v, item), *k = take(key, n->type->key);
    EMIT("an_map_set(&%s, %s, (%s[]){%s});\n", name, key_of(k, n->type->key), c_type(item), taken);
  }
  return map;
}

static Value new_set(Node *n) {
  const char *name = new_name();
  if (!n->a) {
    EMIT("an_map *%s = an_new_map(%s);\n", name, type_ref(n->type));
    return hold(name, n->type);
  }
  Value list = value(n->a);
  EMIT("an_map *%s = an_set_of(%s, %s);\n", name, type_ref(n->type), list.c);
  done_with(list, n->a->type);
  return hold(name, n->type);
}

// ---------- Functions of text, lists and maps ----------

// map and filter: a loop that calls it for each item.
static Value each_item(Node *n) {
  Node *arg = n->args[0].value;
  Type *list_type = n->a->type, *item = list_type->item;
  const Type *f = arg->type;
  Value list = value(n->a), function = value(arg);
  Type *new_type = n->method == M_FILTER ? list_type : list_of(f->result);
  const char *name = new_name(), *x = new_name(), *y = new_name();
  int i = next_id++;
  EMIT("an_list *%s = an_new_list(%s, %s->len);\n", name, type_ref(new_type), list.c);
  Value made = hold(name, new_type);
  EMIT("for (int64_t i%d = 0; i%d < %s->len; i%d++) {\n%s %s = ((%s *)%s->data)[i%d];\n", i, i, list.c, i, c_type(item), x, item_type(list_type), list.c, i);
  EMIT("%s %s = (%s((an_fn *)%s)->code)(%s, %s);\n", c_type(f->result), y, function_cast(f), function.c, function.c, x);
  if (n->method == M_FILTER) EMIT("if (%s) ((%s *)%s->data)[%s->len++] = %s;\n}\n", y, item_type(list_type), name, name, is_counted(item) ? share(x, item) : x);
  else EMIT("((%s *)%s->data)[%s->len++] = %s;\n}\n", c_type(f->result), name, name, y);
  done_with(function, f);
  done_with(list, list_type);
  return made;
}

// list.add(...) and others that change what they are called on.
static Value change(Node *n) {
  Type *t = n->a->type;
  Place *p = find_place(n->a);
  Node *first = n->args[0].value;
  Value a = value(first);
  if (n->method == M_ADD) {
    const char *item = take(a, first->type), *place = use_place(p);
    add_item(place, t, item, first->loc.pos);
  } else if (n->method == M_LIST_REMOVE) {
    const char *place = use_place(p);
    EMIT("an_list_remove(&%s, %s, %d);\n", place, a.c, place_of(n->loc.pos));
  } else if (n->method == M_SET_ADD) {
    const char *key = take(a, first->type), *place = use_place(p);
    EMIT("an_map_set(&%s, %s, (bool[]){true});\n", place, key_of(key, t->item));
  } else if (n->method == M_MAP_REMOVE || n->method == M_SET_REMOVE) {
    const char *place = use_place(p);
    EMIT("an_map_remove(&%s, %s);\n", place, key_of(a.c, first->type));
    done_with(a, first->type);
  } else {
    Value b = value(n->args[1].value);
    const char *item = take(b, t->item), *key = take(a, t->key), *place = use_place(p);
    EMIT("an_map_set(&%s, %s, (%s[]){%s});\n", place, key_of(key, t->key), c_type(t->item), item);
  }
  end_place(p);
  return (Value){"", PLAIN};
}

// Can `==` between two values of this type run code of the program?
static bool in_equal(const Type *t, int deep) {
  t = plain(t);
  if (has_own_equal(program, t) || deep > 8) return true;
  for (int i = 0; t->kind == TY_ENUM && i < t->choices->choice_count; i++)
    for (int k = 0; k < t->choices->choices[i].make.input_count; k++) if (in_equal(t->choices->choices[i].make.inputs[k].type, deep + 1)) return true;
  return (t->kind == TY_LIST || t->kind == TY_MAP || t->kind == TY_SET) && in_equal(t->item, deep + 1);
}
static bool runs_equal(const Type *t) { return in_equal(t, 0); }

static Value builtin_method(Node *n) {
  int line = place_of(n->loc.pos);
  if (n->method == M_ADD || n->method == M_LIST_REMOVE || n->method == M_SET || n->method == M_MAP_REMOVE || n->method == M_SET_ADD || n->method == M_SET_REMOVE) return change(n);
  if (n->method == M_EACH || n->method == M_FILTER) return each_item(n);
  if (n->method == M_PARSE) {
    Value v = value(n->args[0].value);
    const char *name = new_name();
    EMIT("%s %s = an_parse_%s(%s, %d);\n", c_type(n->type), name, short_type(n->type), v.c, line);
    done_with(v, &type_string);
    check_failure();
    return (Value){name, PLAIN};
  }
  if (n->method == M_ONE_OF) { // Color(text)
    Value v = value(n->args[0].value);
    const char *name = new_name();
    EMIT("%s %s = 0;\n", c_type(n->type), name);
    for (int i = 0; i < n->item_count; i++) {
      EMIT("if (an_is_written(%s, \"%s\")) {\n", v.c, n->items[i]->name2);
      int start = held_count;
      const char *c = take(value(n->items[i]), n->type);
      EMIT("%s = %s;\n", name, c);
      release_down_to(start);
      held_count = start;
      EMIT("} else ");
    }
    EMIT("an_not_one_of(%s, \"%s\", %d);\n", v.c, n->name2, line);
    done_with(v, &type_string);
    check_failure();
    return hold(name, n->type);
  }
  bool simple = true;
  for (int i = 0; i < n->arg_count; i++) simple = simple && is_simple(n->args[i].value);
  Type *t = n->a->type;
  Value self = simple && !(n->method == M_LIST_CONTAINS && runs_equal(t)) ? look(n->a) : value(n->a);
  if (n->method == M_MAP_GET) return map_get(self, t, n->args[0].value, n->type);
  Value args[2] = {{"", PLAIN}, {"", PLAIN}};
  for (int i = 0; i < n->arg_count; i++) args[i] = value(n->args[i].value);
  const char *a = args[0].c, *s = self.c, *c;
  switch (n->method) {
    case M_TEXT_LENGTH: c = text_format("an_text_length(%s)", s); break;
    case M_TRIM: c = text_format("an_trim(%s)", s); break;
    case M_TEXT_CONTAINS: c = text_format("an_contains(%s, %s)", s, a); break;
    case M_SPLIT: c = text_format("an_split(%s, %s, %s)", type_ref(n->type), s, a); break;
    case M_REPLACE: c = text_format("an_replace(%s, %s, %s)", s, a, args[1].c); break;
    case M_UPPER: case M_LOWER: c = text_format("an_change_case(%s, %s)", s, n->method == M_UPPER ? "true" : "false"); break;
    case M_STARTS_WITH: c = text_format("an_starts_with(%s, %s)", s, a); break;
    case M_ENDS_WITH: c = text_format("an_ends_with(%s, %s)", s, a); break;
    case M_BYTES_LENGTH: case M_LIST_LENGTH: case M_MAP_LENGTH: c = text_format("%s->len", s); break;
    case M_LIST_GET: {
      const char *place = text_format("((%s *)%s->data)[%s]", item_type(t), s, a);
      c = text_format("%s >= 0 && %s < %s->len ? %s : %s", a, a, s, is_counted(t->item) ? share(place, t->item) : convert(place, t->item, n->type), null_of(n->type));
      break;
    }
    case M_LIST_CONTAINS:
      if (t->small) c = text_format("%s == (%s)%s && an_list_contains(%s, (%s[]){(%s)%s})", a, item_type(t), a, s, item_type(t), item_type(t), a);
      else c = text_format("an_list_contains(%s, (%s[]){%s})", s, c_type(t->item), a);
      break;
    case M_JOIN: c = text_format("an_list_join(%s, %s)", s, a); break;
    case M_HAS: c = text_format("an_find_key(%s, %s) >= 0", s, key_of(a, t->kind == TY_SET ? t->item : t->key)); break;
    default: c = text_format("an_map_keys(%s, %s)", type_ref(n->type), s); break;
  }
  const char *name = new_name();
  EMIT("%s %s = %s;\n", c_type(n->type), name, c);
  for (int i = n->arg_count - 1; i >= 0; i--) done_with(args[i], n->args[i].value->type);
  done_with(self, t);
  return hold(name, n->type);
}

// ---------- Ready functions, see library.h ----------

// Calls the function `f` for each item of a list. Gives a list of what it gave, or the position of the
// first item where it gave true (or false, with L_NOT).
static Value each_key(const LibFn *f, Value list, const Type *list_type, Type *item, Value function, const Type *type) {
  const char *name = new_name(), *x = new_name(), *y = new_name();
  int i = next_id++;
  Type *keys = list_of(type->result);
  bool first = f->flags & L_FIRST;
  if (first) EMIT("int64_t %s = -1;\n", name);
  else EMIT("an_list *%s = an_new_list(%s, %s->len);\n", name, type_ref(keys), list.c);
  Value made = first ? (Value){name, PLAIN} : hold(name, keys);
  EMIT("for (int64_t i%d = 0; i%d < %s->len; i%d++) {\n%s %s = ((%s *)%s->data)[i%d];\n", i, i, list.c, i, c_type(item), x, item_type(list_type), list.c, i);
  EMIT("%s %s = (%s((an_fn *)%s)->code)(%s, %s);\n", c_type(type->result), y, function_cast(type), function.c, function.c, x);
  if (first) EMIT("if (%s%s) { %s = i%d; break; }\n}\n", f->flags & L_NOT ? "!" : "", y, name, i);
  else EMIT("((%s *)%s->data)[%s->len++] = %s;\n}\n", c_type(type->result), name, name, y);
  return made;
}

static Value call_library(Node *n) {
  const LibFn *f = n->lib;
  int count, line = place_of(n->loc.pos);
  LibInput *inputs = library_inputs(f, &count);
  Type *self_type = n->a ? n->a->type : NULL, *item = self_type ? self_type->item : NULL, *keys_type = self_type;
  const Type *place_type = self_type;
  Place *place = f->flags & L_CHANGES ? find_place(n->a) : NULL;
  bool simple = self_type && self_type->kind == TY_BYTES; // then nothing can change the bytes before they are read
  for (int i = 0; i < n->arg_count; i++) simple = simple && is_simple(n->args[i].value);
  Value self = n->a && !place ? simple ? look(n->a) : value(n->a) : (Value){"", PLAIN}, keys = {self.c, PLAIN};
  Value *values = mem(sizeof *values * (size_t)(count + 1));
  Node **nodes = mem(sizeof *nodes * (size_t)(count + 1));
  for (int i = 0; i < n->arg_count; i++) {
    int k = n->args[i].input;
    nodes[k] = n->args[i].value;
    values[k] = value(nodes[k]);
  }
  bool by_function = f->flags & (L_KEYS | L_FIRST);
  if (by_function && nodes[0]) {
    keys = each_key(f, self, self_type, item, values[0], nodes[0]->type);
    keys_type = list_of(nodes[0]->type->result);
  }
  if (!item && f->flags & L_PLACE) item = nodes[0]->type->item, place_type = nodes[0]->type;
  bool wide = by_function && !nodes[0] && self_type->small; // its own numbers are the keys: they get their usual size
  if (wide) {
    const char *all = new_name();
    keys_type = list_of(item);
    EMIT("an_list *%s = an_new_list(%s, 0);\nan_add_sizes(&%s, %s, \"\", \"\", %d);\n", all, type_ref(keys_type), all, self.c, line);
    keys = hold(all, keys_type);
  }
  const char *fits = NULL; // indexOf(300) in a [uint8] finds nothing

  Buf call = {0};
  buf_format(&call, f->c, short_type(plain(!strcmp(f->name, "average") ? keys_type->item : n->type))); // the average of `int` is a `float`
  buf_text(&call, "(");
#define PASS(...) (buf_text(&call, call.data[call.len - 1] == '(' ? "" : ", "), buf_format(&call, __VA_ARGS__))
  if (f->flags & L_TYPE) PASS("%s", type_ref(n->type));
  if (place) {
    for (int i = 0; i < count; i++)
      if (!strcmp(inputs[i].type, "T")) values[i] = (Value){take(values[i], item), PLAIN};
    PASS("&%s", use_place(place));
  } else if (n->a) PASS("%s", self.c);
  if (by_function) PASS("%s", keys.c);
  for (int i = by_function; i < count; i++) {
    if (!strcmp(inputs[i].type, "T") && self_type && self_type->small) {
      if (!place) fits = text_format("%s == (%s)%s", values[i].c, item_type(self_type), values[i].c);
      PASS("(%s[]){%s}", item_type(self_type), place ? to_size(self_type, values[i].c, n->loc.pos) : text_format("(%s)%s", item_type(self_type), values[i].c));
    } else if (!strcmp(inputs[i].type, "T")) PASS("(%s[]){%s}", c_type(item), values[i].c);
    else PASS("%s", values[i].c);
  }
  if (f->flags & L_LINE) PASS("%d", line);
  buf_text(&call, ")");
#undef PASS

  const char *name = new_name();
  if (!f->result) EMIT("%s;\n", call.data);
  else if (f->flags & L_PLACE) {
    const char *at = new_name(), *inner = text_format("*%s", at);
    EMIT("%s *%s = (%s *)%s;\n", item_type(place_type), at, item_type(place_type), call.data);
    EMIT("%s %s = %s ? %s : %s;\n", c_type(n->type), name, at, is_counted(item) ? share(inner, item) : convert(inner, item, n->type), null_of(n->type));
  } else if (fits) EMIT("%s %s = %s ? %s : %s;\n", c_type(n->type), name, fits, call.data, null_of(n->type));
  else EMIT("%s %s = %s;\n", c_type(n->type), name, call.data);
  if (by_function && (nodes[0] || wide)) done_with(keys, keys_type);
  for (int i = count - 1; i >= 0; i--) if (nodes[i]) done_with(values[i], nodes[i]->type);
  if (place) end_place(place); else if (n->a) done_with(self, self_type);
  if (f->flags & L_FAILS) check_failure();
  return f->result ? hold(name, n->type) : (Value){"", PLAIN};
}

// Fields with such a name never show their value in the log.
static bool is_private_name(const char *name) {
  static const char *const words[] = {"password", "passwd", "passcode", "secret", "token", "apikey", "authorization", "cookie", "credential", "cardnumber", "cvv", "cvc", "privatekey"};
  char low[64];
  size_t n = 0;
  for (; *name && n < sizeof low - 1; name++)
    if (*name != '_') low[n++] = *name >= 'A' && *name <= 'Z' ? (char)(*name + 32) : *name;
  low[n] = 0;
  for (size_t i = 0; i < sizeof words / sizeof *words; i++)
    if (strstr(low, words[i])) return true;
  return !strcmp(low, "pin") || !strcmp(low, "otp");
}

static Value call_log(Node *n) {
  Value *values = mem(sizeof *values * (size_t)n->arg_count);
  Buf names = {0}, list = {0};
  for (int i = 0; i < n->arg_count; i++) {
    Node *arg = n->args[i].value;
    Value v = value(arg);
    if (i && is_private_name(n->args[i].name)) {
      done_with(v, arg->type);
      v = constant_text("[hidden]");
    } else if (arg->type->kind == TY_OPTIONAL && arg->type->item->kind == TY_STRING) {
      const char *shown = new_name();
      EMIT("an_str *%s = an_keep(%s ? %s : %s);\n", shown, v.c, v.c, constant_text("null").c);
      done_with(v, arg->type);
      v = hold(shown, &type_string);
    } else v = to_text(v, arg->type);
    values[i] = v;
    if (i) buf_format(&names, "%s\"%s\"", i > 1 ? ", " : "", n->args[i].name), buf_format(&list, "%s%s", i > 1 ? ", " : "", v.c);
  }
  EMIT("an_log_write(%d, %s, %d, ", n->op, values[0].c, n->arg_count - 1);
  if (n->arg_count > 1) EMIT("(const char *[]){%s}, (an_str *[]){%s});\n", names.data, list.data); else EMIT("NULL, NULL);\n");
  for (int i = n->arg_count - 1; i >= 0; i--) done_with(values[i], &type_string);
  return (Value){"", PLAIN};
}

static Value value(Node *n) {
  const char *name;
  switch (n->kind) {
    case N_INT: case N_FLOAT: return (Value){number(n), PLAIN};
    case N_BOOL: return (Value){n->flag ? "true" : "false", PLAIN};
    case N_NULL: return (Value){"NULL", PLAIN};
    case N_TEXT: return constant_text(n->name);
    case N_STRING: return text(n);
    case N_TRANSLATE: return translated(n);
    case N_TEMP:
      if (n->a && n->name2) return value(n->a); // window.language
      return (Value){n->c ? inside(n->c->name, n->c->type) : n->name, is_counted(n->type) ? STABLE : PLAIN};
    case N_NAME: return read_name(n, false);
    case N_FIELD: return in_trial() && waiting(n) ? (Value){waiting(n), PLAIN} : n->method ? builtin_method(n) : read_field(n, false);
    case N_INDEX: return read_index(n, false);
    case N_HTML: return html(n);
    case N_DB: return call_db(n);
    case N_DATABASE: return (Value){n->op ? text_format("(an_head *)&an_base%d", n->op) : "(an_head *)&an_db_main", STABLE};
    case N_AUTH: return call_auth(n);
    case N_FILE: return call_file(n);
    case N_ALL: return call_all(n);
    case N_HTTP: return call_http(n);
    case N_SLEEP: {
      Value ms = value(n->args[0].value);
      EMIT("fflush(stdout);\n"); // so that a log file has it before the wait
      EMIT("an_sleep(%s);\n", ms.c);
      return (Value){"", PLAIN};
    }
    case N_JSON: return call_json(n);
    case N_MORE: return call_more(n);
    case N_SERVER: return call_server(n);
    case N_ANSWER: return json_answer(n);
    case N_LIBRARY: return call_library(n);
    case N_LOG: return call_log(n);
    case N_QUEUE: return n->fn->on_event && in_tests ? call_on(n) : add_job(n);
    case N_LIST: return new_list(n);
    case N_MAP: return new_map(n);
    case N_NEW_SET: return new_set(n);
    case N_CALL: if (n->fn && n->fn->on_event) return call_on(n); return in_trial() && !n->builtin ? quick_call(n) : n->builtin ? call_builtin(n) : call_fn(n, fn_name(n->fn), n->fn, n->a ? value(n->a) : (Value){NULL, PLAIN}, n->a ? n->a->type : &type_nothing);
    case N_CALL_VALUE: return call_value(n);
    case N_NEW: return new_object(n);
    case N_WITH: return changed_copy(n);
    case N_CHOICE: return new_choice(n);
    case N_LAMBDA: return new_function(n);
    case N_RULED: {
      const char *type = type_ref(n->declared), *checked = new_name();
      Value v = value(n->a);
      EMIT("%s %s = %s;\nan_rules_need(%s, &%s, %d);\n", c_type(n->type), checked, take(v, n->a->type), type, checked, place_of(n->loc.pos));
      Value made = hold(checked, n->type);
      check_failure();
      return made;
    }
    case N_FN_VALUE: return (Value){text_format("((an_head *)&g%s)", own_name(n->fn)), PLAIN};
    case N_SUPER: return call_fn(n, fn_name(n->fn), n->fn, (Value){var_name(n->var), STABLE}, n->var->type);
    case N_METHOD: {
      if (n->builtin == B_WIN_OPEN) return open_window(n);
      if (!n->fn) return builtin_method(n);
      if (n->op == SIGN_SWAPPED) { // a > b runs b < a, but `a` is still worked out first
        Node *first = n->args[0].value, *temp = mem(sizeof *temp);
        Value a = value(first);
        *temp = (Node){.kind = N_TEMP, .loc = first->loc, .type = first->type, .name = a.c};
        n->args[0].value = temp;
        Value b = value(n->a), made = call_fn(n, method_name(n->class, n->fn), n->fn, b, n->a->type);
        n->args[0].value = first;
        done_with(a, first->type);
        return made;
      }
      Value self = value(n->a);
      return call_fn(n, method_name(n->class, n->fn), n->fn, self, n->a->type);
    }
    case N_CONVERT: {
      if (is_null(n)) return (Value){null_of(n->type), PLAIN};
      if (is_union(plain(n->type)) && plain(n->type) != plain(n->a->type)) return into_union(value(n->a), n->a->type, n->type);
      Value v = value(n->a);
      return (Value){convert(v.c, n->a->type, n->type), v.owner};
    }
    case N_DEFAULT: return default_value(n);
    case N_SAFE: return safe_value(n);
    case N_TRY: return value(n->a);
    case N_CATCH: return catch_value(n);
    case N_MATCH:
      name = new_name();
      EMIT("%s %s;\n", c_type(n->type), name);
      match(n, name);
      return hold(name, n->type);
    case N_IS: return is_value(n);
    case N_NOT: {
      Value v = value(n->a);
      name = new_name();
      EMIT("bool %s = !%s;\n", name, v.c);
      return (Value){name, PLAIN};
    }
    case N_NEGATE: {
      if (n->type->kind == TY_INT && n->a->kind == N_INT && !strcmp(n->a->name, "9223372036854775808")) return (Value){"INT64_MIN", PLAIN};
      Value v = value(n->a);
      name = new_name();
      if (n->type->kind == TY_FLOAT) EMIT("double %s = -%s;\n", name, v.c);
      else EMIT("%s %s = an_sub_%s(0, %s, %d);\n", c_type(n->type), name, short_type(n->type), v.c, place_of(n->loc.pos));
      return (Value){name, PLAIN};
    }
    case N_BINARY: return binary(n);
    default: return if_value(n);
  }
}

// ---------- Statements ----------

// The browser finds the parts that come and go with a comment before and after them.
static void mark(const char *place) { if (on_screen) EMIT("an_live_%s();\n", place); }

#include "generate_fast.h"

// for word in text.split(" ") { }: without a list of all words
static void for_each_part(Node *n) {
  Loop outer = loop;
  int id = next_id++;
  EMIT("{\n");
  const char *text = take(value(n->a->a), &type_string);
  hold(text, &type_string);
  const char *by = take(value(n->a->args[0].value), &type_string);
  hold(by, &type_string);
  const char *part = new_name();
  EMIT("an_str *%s = NULL;\nan_split_walk walk%d = {%s, %s};\n", part, id, text, by);
  hold(part, &type_string);
  loop = (Loop){true, id, held_count, false};
  Var *item = n->var2 ? n->var2 : n->var;
  mark("open");
  EMIT("for (int64_t i%d = 0; an_split_next(&walk%d, &%s); i%d++) {\nan_str *%s = %s;\n", id, id, part, id, var_name(item), part);
  if (n->var2) EMIT("int64_t %s = i%d;\n", var_name(n->var), id);
  EMIT("an_tick(%d);\n", place_of(n->loc.pos));
  mark("open");
  block(n->c);
  mark("close");
  EMIT("next%d:;\n}\n", id);
  mark("close");
  done_with((Value){part, HELD}, &type_string);
  done_with((Value){by, HELD}, &type_string);
  done_with((Value){text, HELD}, &type_string);
  EMIT("}\n");
  loop = outer;
}

static void for_each(Node *n) {
  if ((!debug.on || is_profile) && !each_body && !on_screen && n->a->kind == N_METHOD && n->a->method == M_SPLIT) return for_each_part(n);
  Loop outer = loop;
  int id = next_id++;
  Type *t = n->a->type;
  EMIT("{\n");
  // The loop has its own count of the list, so it does not see later changes to it.
  Value v = value(n->a);
  loop = (Loop){true, id, held_count, false};
  mark("open");
  const Var *vars[FLOAT_VARS];
  int float_vars = t->kind == TY_LIST && !n->var2 && may_group() ? float_loop_vars(n->c, vars) : 0;
  if (float_vars) {
    EMIT("int64_t i%d = 0, end%d = %s->len - 1;\nif (i%d <= end%d) ", id, id, v.c, id, id);
    float_loop(n->c, id, text_format("%s %s = ((%s *)%s->data)[i%d];\n", c_type(n->var->type), var_name(n->var), item_type(t), v.c, id), vars, float_vars, place_of(n->loc.pos));
    done_with(v, t);
    EMIT("}\n");
    loop = outer;
    return;
  }
  if (t->kind == TY_LIST || t->kind == TY_BYTES) {
    Var *item = n->var2 ? n->var2 : n->var;
    EMIT("for (int64_t i%d = 0; i%d < %s->len; i%d++) {\n", id, id, v.c, id);
    EMIT("%s %s = ((%s *)%s->data)[i%d];\n", c_type(item->type), var_name(item), t->kind == TY_BYTES ? "unsigned char" : item_type(t), v.c, id), debug_name(item);
    if (n->var2) EMIT("int64_t %s = i%d;\n", var_name(n->var), id), debug_name(n->var);
  } else {
    EMIT("for (int64_t i%d = 0; i%d < %s->used; i%d++) {\nif (!%s->hashes[i%d]) continue;\n", id, id, v.c, id, v.c, id);
    const Type *key = t->kind == TY_SET ? t->item : t->key;
    EMIT("%s %s = %s->keys[i%d].%s;\n", c_type(key), var_name(n->var), v.c, id, key->kind == TY_STRING ? "s" : key->kind == TY_ENUM ? "h" : "i"), debug_name(n->var);
    if (t->kind == TY_MAP) EMIT("%s %s = ((%s *)%s->values)[i%d];\n", c_type(t->item), var_name(n->var2), c_type(t->item), v.c, id), debug_name(n->var2);
  }
  EMIT("an_tick(%d);\n", place_of(n->loc.pos));
  mark("open");
  block(n->c);
  mark("close");
  EMIT("next%d:;\n}\n", id);
  mark("close");
  done_with(v, t);
  EMIT("}\n");
  loop = outer;
}

#include "generate_yield.h"

// Gives a value to the JavaScript of this page.
static void send(Var *var) {
  if (var->live) EMIT("an_live_follow(\"%s\", %s, &%s, %d);\n", var->name, type_ref(var->type), var_name(var), place_of(var->loc.pos));
  else if (var->sent) EMIT("an_live_send(\"%s\", %s, &%s, %d);\n", var->name, type_ref(var->type), var_name(var), place_of(var->loc.pos));
}

// The browser says what a `state` is now, when it asks for the `live` values that use it.
static void follow_state(const Var *var) {
  const char *now = new_name(), *name = var_name(var);
  EMIT("%s %s = {0};\nif (an_live_state(\"%s\", %s, &%s)) {\n", c_type(var->type), now, var->name, type_ref(var->type), now);
  if (is_counted(var->type)) release((Held){name, is_text(var->type)});
  EMIT("%s = %s;\n}\n", name, now);
}

// return c
static void give_back(const char *c) {
  if (each_body) {
    EMIT("at->given = %s;\n", c);
    leave_from_body();
    leave_with_nothing();
  } else if (leaving) {
    EMIT("given%d = %s;\n", leaving_result, c);
    leave_with_nothing();
  } else {
    release_down_to(0);
    EMIT("return %s;\n", c);
  }
}

static void task_step(Node *n);
static void statement(Node *n) {
  debug_line(n);
  switch (n->kind) {
    case N_LET: {
      if (n->var->window) break; // see window_code
      if (n->is_live) EMIT("an_live_reads(true);\n");
      const char *c = take(value(n->a), n->a->type);
      declare(n->var, c);
      if (n->var->followed) follow_state(n->var);
      send(n->var);
      break;
    }
    case N_LET_GROUP: let_group(n); break;
    case N_WATCH: if (program->window_count) window_timer(n); break;
    case N_SET: set(n); break;
    case N_EXPR:
      if (n->a->kind == N_IF) {
        mark("open");
        Value condition = value(n->a->a);
        EMIT("if (%s) ", condition.c);
        block(n->a->b);
        if (n->a->c) {
          EMIT("else ");
          block(n->a->c);
        }
        mark("close");
      } else if (n->a->kind == N_MATCH) {
        mark("open");
        match(n->a, NULL);
        mark("close");
      } else {
        done_with(value(n->a), n->a->type);
      }
      break;
    case N_TRY_BLOCK: try_block(n); break;
    case N_BLOCK: block(n); break;
    case N_STEP: task_step(n); break;
    case N_YIELD: yield(n); break;
    case N_WHILE: {
      Loop outer = loop;
      loop = (Loop){false, 0, held_count, false};
      int id = next_id++;
      if (n->op) EMIT("bool first%d = true;\n", id); // do { } while: the first turn does not look at the condition
      EMIT("for (;;) {\nan_tick(%d);\n", place_of(n->loc.pos));
      if (n->op) EMIT("if (!first%d) {\n", id);
      Value condition = value(n->a);
      EMIT("if (!%s) break;\n", condition.c);
      if (n->op) EMIT("}\nfirst%d = false;\n", id);
      block(n->b);
      EMIT("}\n");
      loop = outer;
      break;
    }
    case N_FOR: {
      if (n->op == FOR_EACH) {
        each_loop(n);
        break;
      }
      if (n->op != FOR_RANGE) {
        for_each(n);
        break;
      }
      Loop outer = loop;
      int id = next_id++;
      loop = (Loop){true, id, held_count, false};
      EMIT("{\n");
      mark("open");
      Value from = value(n->a), to = value(n->b), step = n->by ? value(n->by) : (Value){"", PLAIN};
      EMIT("int64_t end%d = %s;\n", id, to.c);
      EMIT("int64_t i%d = %s;\n", id, from.c);
      wide_loop(n, id);
      int sure_before = sure_count;
      sure_loop(n);
      const Var *vars[FLOAT_VARS];
      int float_vars = !n->by && may_group() ? float_loop_vars(n->c, vars) : 0;
      if (float_vars) {
        EMIT("if (i%d <= end%d) ", id, id);
        float_loop(n->c, id, text_format("int64_t %s = i%d;\n(void)%s;\n", var_name(n->var), id, var_name(n->var)), vars, float_vars, place_of(n->loc.pos));
        sure_count = sure_before;
        EMIT("}\n");
        loop = outer;
        break;
      }
      if (n->by) {
        EMIT("int64_t step%d = %s;\n", id, step.c);
        if (n->by->kind != N_INT) EMIT("if (!step%d) an_stop(%d, \"The `step` of a loop cannot be 0\");\n", id, place_of(n->by->loc.pos));
        EMIT("if (step%d > 0 ? i%d <= end%d : i%d >= end%d) for (;; i%d += step%d) {\n", id, id, id, id, id, id, id);
      } else EMIT("if (i%d <= end%d) for (;; i%d++) {\n", id, id, id);
      EMIT("an_tick(%d);\nint64_t %s = i%d;\n(void)%s;\n", place_of(n->loc.pos), var_name(n->var), id, var_name(n->var)), debug_name(n->var);
      mark("open");
      block(n->c);
      sure_count = sure_before;
      mark("close");
      // Stops before going past the end, so the count can never overflow.
      EMIT("next%d:;\n", id);
      if (n->by) EMIT("if (step%d > 0 ? (uint64_t)end%d - (uint64_t)i%d < (uint64_t)step%d : (uint64_t)i%d - (uint64_t)end%d < -(uint64_t)step%d) break;\n}\n", id, id, id, id, id, id, id);
      else EMIT("if (i%d == end%d) break;\n}\n", id, id);
      mark("close");
      EMIT("}\n");
      loop = outer;
      break;
    }
    case N_BREAK:
      release_down_to(loop.held_start);
      EMIT(loop.is_each ? "return 1;\n" : "break;\n");
      break;
    case N_CONTINUE:
      release_down_to(loop.held_start);
      if (loop.has_label) EMIT("goto next%d;\n", loop.id);
      else EMIT("continue;\n");
      break;
    case N_FAIL: {
      if (uses_web) note_fail(n);
      if (n->a->type->kind == TY_CLASS) {
        const char *error = take(value(n->a), n->a->type);
        EMIT("an_fail_with(%s, an_keep(((c%d *)%s)->f_message), ((c%d *)%s)->f_kind, %d);\n", error, error_class.id, error, error_class.id, error, place_of(n->loc.pos));
        if (transaction) release_down_to(transaction->held_start), EMIT("goto catch%d;\n", transaction->id);
        else leave_with_nothing();
        break;
      }
      const char *message = take(value(n->a), &type_string);
      if (n->name) EMIT("an_web_fail_at(%s, %s, %d);\n", message, constant_text(n->name).c, place_of(n->loc.pos));
      else EMIT("an_fail(%s, %s, %d);\n", message, n->flag ? "true" : "false", place_of(n->loc.pos));
      if (transaction) release_down_to(transaction->held_start), EMIT("goto catch%d;\n", transaction->id);
      else leave_with_nothing();
      break;
    }
    case N_RETURN:
      if (n->a) {
        give_back(take(value(n->a), n->a->type));
      } else {
        leave_from_body();
        leave_with_nothing();
      }
      break;
    default: break;
  }
}

#include "generate_defer.h"

static void lines_of(Node *n, int from) {
  bool page = current && current->is_live && n == current->body;
  bool live = false;
  for (int i = 0; page && i < n->item_count; i++) live |= n->items[i]->is_live;
  for (int i = from; i < n->item_count; i++) {
    if (live && i == first_part(current)) { // the parts are not needed to follow a change
      EMIT("if (an_live_only()) {\n");
      leave_from_body();
      leave_with_nothing();
      EMIT("}\n");
    }
    if (n->items[i]->kind == N_DEFER) {
      defer(n, i); // with the lines after it
      return;
    }
    if (n->items[i]->island) {
      EMIT("an_around_open(%d);\n", n->items[i]->island);
      on_screen = true;
      statement(n->items[i]);
      on_screen = false;
      EMIT("an_around_close();\n");
      continue;
    }
    if (page && !current->is_layout) on_screen = i >= first_part(current);
    int written = float_lines(n, i);
    if (written) i += written - 1;
    else if (!borrowed_line(n, i)) statement(n->items[i]);
  }
}

static void block(Node *n) {
  int start = held_count, names = debug.count;
  bool page = current && current->is_live && n == current->body;
  EMIT("{\n");
  lines_of(n, 0);
  if (page) on_screen = false;
  release_down_to(start);
  held_count = start;
  debug.count = names;
  EMIT("}\n");
}

// ---------- Functions ----------

static void fn_start(const Fn *fn) {
  EMIT("static %s %s(", c_type(fn->result), fn_name(fn));
  bool first = !fn->class && !fn->is_short && !fn->user_var;
  if (!first) EMIT("an_head *%s", fn->is_short ? "self" : var_name(fn->user_var ? fn->user_var : fn->this_var));
  for (int i = 0; i < fn->input_count; i++) {
    if (is_view_event(fn, i)) continue;
    EMIT("%s%s %s%s", first ? "" : ", ", c_type(fn->inputs[i].type), is_c_place(fn, i) ? "*" : "", var_name(fn->inputs[i].var));
    first = false;
  }
  for (int i = 0; fn->is_local && i < fn->capture_count; i++) {
    EMIT("%s%s %s", first ? "" : ", ", c_type(fn->captures[i]->type), var_name(fn->captures[i]));
    first = false;
  }
  if (fn->result->kind == TY_EACH) EMIT("%s%s", first ? "" : ", ", give_inputs(fn)), first = false;
  if (fn->library) EMIT("%sint line", first ? "" : ", "), first = false;
  EMIT("%s)", first ? "void" : "");
}

#include "unsafe_generate.h"

static void start_code(const Fn *fn, const Type *result) {
  current = fn;
  result_type = result;
  held_count = 0;
  catcher = transaction = NULL;
  each_body = NULL;
  leaving = 0;
  quiet = false;
  debug.count = debug.base = 0;
  debug.on = false;
}

#include "server_call.h"

static void function(const Fn *fn) {
  if (fn->js_library) return;
  if (fn->is_remote) return server_call(fn);
  start_code(fn, gives_nothing(fn) ? &type_nothing : fn->result);
  EMIT("\n");
  fn_start(fn);
  EMIT(" {\nan_enter(%d);\n", place_of(fn->loc.pos));
  debug.on = is_debug && !is_own_file(file_of(fn->loc.pos));
  quiet = is_quiet_fn(fn);
  debug_enter(fn->is_short || !fn->name ? "short function" : fn->class ? text_format("%s.%s", fn->class->name, fn->name) : fn->name, place_of(fn->loc.pos));
  if (fn->class) debug_name(fn->this_var);
  for (int i = 0; i < fn->input_count; i++) if (!is_view_event(fn, i)) debug_name(fn->inputs[i].var);
  for (int i = 0; fn->is_local && i < fn->capture_count; i++) debug_name(fn->captures[i]);
  if (fn->page_number) EMIT("an_%s_start(%d);\n", fn->is_layout ? "around" : "live", fn->page_number);
  if (fn->is_shared) EMIT("an_live_same();\n");
  if (fn->is_page && fn->user_var) send(fn->user_var);
  for (int i = 0; fn->is_page && i < fn->input_count; i++) send(fn->inputs[i].var);
  for (int i = 0; !fn->is_local && i < fn->capture_count; i++) {
    const Var *var = fn->captures[i];
    EMIT("%s %s = ((l%d_data *)self)->%s;\n", c_type(var->type), var_name(var), fn->id, var_name(var));
    debug_name(var);
  }
  block(fn->body);
  if (!gives_nothing(fn)) EMIT("__builtin_unreachable();\n");
  EMIT("}\n");
}

static void visit_call(const Fn *fn) {
  EMIT("%s(%s", fn_name(fn), fn->user_var ? var_name(fn->user_var) : "");
  for (int i = 0; i < fn->input_count; i++) EMIT("%s%s", i || fn->user_var ? ", " : "", var_name(fn->inputs[i].var));
  EMIT(");\n");
}

// The rest of the visit of an `offline fn`, see runtime/offline_fn.h.
static void offline_visit(const Route *r) {
  const Fn *fn = r->fn, *now = r->row_now;
  int line = place_of(r->loc.pos);
  if (now) { // it has inputs of its own, with the same values
    for (int i = 0; i < fn->input_count; i++) EMIT("%s %s = %s;\n", c_type(now->inputs[i].type), var_name(now->inputs[i].var), var_name(fn->inputs[i].var));
    if (now->user_var && now->user_var != fn->user_var) EMIT("an_head *%s = %s;\n", var_name(now->user_var), var_name(fn->user_var));
  }
  EMIT("if (!an_offline_open(call, %s, %d)) return;\n", fn->user_var || fn->needs_user ? "true" : "false", line);
  if (now) {
    EMIT("%s row = ", c_type(now->result)), visit_call(now);
    EMIT("bool same = !an_failure && an_offline_same(call, %s, &row);\nan_drop(row);\nif (same) ", type_ref(now->result));
  }
  visit_call(fn);
  if (now) {
    EMIT("if (same && !an_failure) {\nrow = "), visit_call(now);
    EMIT("if (!an_failure) an_offline_row(call, %s, &row);\nan_drop(row);\n}\n", type_ref(now->result));
  }
  if (program->company_bases) EMIT("if (!an_failure && !call->status && !call->offline_conflict) an_company_commit(%d);\nif (an_failure || call->status || call->offline_conflict) an_company_undo();\n", line);
  EMIT("an_offline_close(call, %d);\nif (!an_failure) an_web_answer(call, NULL, NULL);\n}\n", line);
}

// Reads the inputs of one visit, runs the code of the api or page, and sends the answer.
static void visit(const Route *r, int id) {
  Fn *fn = r->fn;
  if (fn->input_count) {
    EMIT("\nstatic const an_web_input visit%d_inputs[] = {", id);
    for (int i = 0; i < fn->input_count; i++) EMIT("\n  {\"%s\", %s%s},", fn->inputs[i].is_flash ? "" : fn->inputs[i].name, type_ref(fn->inputs[i].type), input_rules(fn->inputs[i].rules));
    EMIT("\n};\n");
  }
  start_code(NULL, &type_nothing);
  EMIT("\nstatic void visit%d(an_web_call *call) {\n", id);
  if (fn->user_var) need_user(fn);
  if (r->is_call) EMIT("an_browser_line = %d;\n", place_of(r->loc.pos));
  EMIT("bool ok = an_web_start(call);\n");
  for (int i = 0; i < fn->input_count; i++) {
    const Input *input = &fn->inputs[i];
    const char *name = var_name(input->var), *end = !is_counted(input->type) ? "" : is_text(input->type) ? " AN_TEXT_NAME" : " AN_NAME";
    EMIT("%s %s%s = {0};\n", c_type(input->type), name, end);
    if (input->is_flash) { EMIT("an_web_flash(call, %s, &%s);\n", type_ref(input->type), name); continue; }
    bool may_miss = input->fallback || input->type->kind == TY_OPTIONAL;
    if (may_miss) EMIT("if (an_web_has(call, %d)) {\n", i);
    EMIT("ok = an_web_read(call, %d, &%s) && ok;\n", i, name);
    if (may_miss && input->fallback) EMIT("} else {\n%s = d%d();\n}\n", name, input->fallback->id);
    else if (may_miss) EMIT("}\n");
  }
  if (r->is_call) EMIT("an_browser_line = 0;\n");
  EMIT("if (!ok) return;\n");
  if (fn->is_offline) return offline_visit(r);
  bool gives = fn->result->kind != TY_NOTHING;
  if (gives) EMIT("%s answer%s = ", c_type(fn->result), !is_counted(fn->result) ? "" : is_text(fn->result) ? " AN_TEXT_NAME" : " AN_NAME");
  EMIT("%s(%s", fn_name(fn), fn->user_var ? var_name(fn->user_var) : "");
  for (int i = 0; i < fn->input_count; i++) EMIT("%s%s", i || fn->user_var ? ", " : "", var_name(fn->inputs[i].var));
  EMIT(");\n");
  if (!fn->is_page) {
    EMIT("if (an_failure) return;\n");
    if (r->is_call) EMIT("an_browser_line = %d;\n", place_of(r->loc.pos));
    if (r->is_second) gives = false;
    if (fn->gives_json && gives) EMIT("call->answer = an_keep(answer);\n");
    else if (gives) EMIT("an_web_answer(call, %s, &answer);\n", type_ref(fn->result));
    else EMIT("an_web_answer(call, NULL, NULL);\n");
    if (r->show_fn) {
      const Type *t = fn->result->kind == TY_OPTIONAL ? fn->result->item : fn->result;
      const bool list = t->kind == TY_LIST;
      EMIT(fn->result->kind == TY_OPTIONAL ? "if (call->request->shown && answer) {\n" : "if (call->request->shown) {\n");
      if (list) EMIT("for (int64_t i = 0; i < answer->len && i < 50; i++) {\n");
      EMIT("an_talk_card(call, true);\n%s(", fn_name(r->show_fn));
      if (list) EMIT("((%s*)answer->data)[i]", c_type(t->item)); else EMIT("answer");
      EMIT(");\nan_talk_card(call, false);\n%san_talk_cards(call);\n}\n", list ? "}\n" : "");
    }
  }
  EMIT("}\n");
}

#include "generate_socket.h"

static void route_list(void) {
  EMIT("\nstatic const an_web_route routes[] = {");
  for (int i = 0; i < program->route_count; i++) {
    const Route *r = program->routes[i];
    EMIT("\n  {\"%s\", ", r->method);
    c_string(out, r->is_call ? text_format("/_an/call/%s", call_name(r->fn)) : r->path);
    EMIT(", %s, %d, ", r->fn->is_page ? "true" : "false", r->fn->input_count);
    if (r->fn->input_count) EMIT("visit%d_inputs", i); else EMIT("NULL");
    EMIT(", visit%d", i);
    EMIT(", %d, %s", r->special, r->no_index ? "true" : "false");
    if (r->is_socket) EMIT(", .socket = &visit%d_socket", i);
    if (r->is_call) EMIT(", .is_call = true%s", r->is_form ? ", .is_form = true" : "");
    route_options(r);
    EMIT("},");
  }
  EMIT("\n};\n");
}

static void step_list(void) {
  if (!program->step_count) return;
  EMIT("\nstatic const an_web_step steps[] = {");
  for (int i = 0; i < program->step_count; i++) {
    const Step *s = program->steps[i];
    EMIT("\n  {");
    if (s->path) c_string(out, s->path); else EMIT("NULL");
    EMIT(", step%d, %s},", i, s->fn->step == STEP_AFTER ? "true" : "false");
  }
  EMIT("\n};\n");
}

static void connect_values(Default *const *connect) {
  for (int i = 0; i < 7; i++) {
    const Default *d = connect[i];
    if (!d) EMIT(", NULL"); else EMIT(d->type->kind == TY_INT ? ", an_db_int_text(d%d())" : ", d%d()", d->id);
  }
  EMIT(");\n");
}

// How many tables a database has. In tests, the tables of `db` are in every database, because a function can use them there.
static int tables_in(int base, bool is_test) {
  int count = 0;
  for (int i = 0; i < program->table_count; i++) count += program->tables[i]->base == base || (is_test && !program->tables[i]->base);
  return count;
}

bool is_db_page, db_page_edits; // set by main.c
const char *db_copy_from;       // asaan db site.an --copy-from old.db
bool fills_tables, fills_at_once; // asaan testdata site.an, and --yes
int fill_number;                 // asaan testdata site.an 7

// The tables of `db`, with those of Asaan itself.
static int own_tables(void) { return tables_in(0, false) + (program->job_count > 0) + (program->hook_count > 0 || program->offline_fn_count > 0) + program->uses_trash + program->uses_history + keeps_languages(); }

// asaan testdata site.an
static void fill_code(void) {
  const Node *body = program->test_data->body;
  EMIT("\nstatic void fill_tables(void) {\nstatic const an_samples_line lines[] = {");
  for (int i = 0; i < body->item_count; i++) {
    const Node *add = body->items[i]->a;
    while (add->kind != N_DB) add = add->a;
    EMIT("{&table%d, %s}, ", add->table->id, add->by->name);
  }
  EMIT("};\nan_samples_ask(lines, %d, %s);\nan_data_begin(&an_db_main, 0);\n", body->item_count, fills_at_once ? "true" : "false");
  EMIT("if (!an_failure) %s(%d);\nif (!an_failure) an_data_commit(&an_db_main, 0);\nan_end_main();\nan_samples_done(lines, %d, %d, ", fn_name(program->test_data), fill_number, body->item_count, fill_number);
  c_string(out, source.path);
  EMIT(");\n}\n");
  if (uses_task) EMIT("static bool fill_task(void *data) {\n(void)data;\nfill_tables();\nan_check_owner(0);\nreturn true;\n}\n");
}

static void start_program(bool is_test) {
  if (file_count > 1) {
    EMIT("\nstatic const char *const files[] = {");
    for (int i = 0; i < file_count; i++) c_string(out, files[i].path), EMIT(", ");
    EMIT("};\n");
  }
  if (program->route_count && fail_texts.len) EMIT("\nstatic const an_web_fail_text fails[] = {%s\n  {0}};\n", fail_texts.data);
  if (uses_parallel) parallel_functions();
  EMIT("\nint main(void) {\nan_start(");
  c_string(out, source.path);
  EMIT(");\n");
  if (file_count > 1) EMIT("an_files = files;\n");
  if (program->uses_env || uses_web) EMIT("an_env_start();\n");
  if (uses_parallel) {
    EMIT("if (an_parallel_serve(parallel_fns, %d)) {\n", parallel_count);
    if (program->uses_env || uses_web) EMIT("an_env_end();\n");
    EMIT("return an_finish();\n}\n");
  }
  if (program->app_memory && !is_test)
    EMIT("an_memory_check(%lluu, %lluu, %s);\n", (unsigned long long)program->memory_needs, (unsigned long long)program->memory_most, program->window_count ? "true" : "false");
  if (is_profile) {
    EMIT("static const an_profile_place places[] = {");
    for (int i = 0; i < debug.line_count; i++) EMIT("{%d, \"%s\"}, ", debug.lines[i], debug.line_names[i]);
    EMIT("{0, NULL}};\nan_profile_start(places, %d);\n", file_count);
  } else if (is_debug) {
    EMIT("static const int places[] = {");
    for (int i = 0; i < debug.line_count; i++) EMIT("%d, ", debug.lines[i]);
    EMIT("-1};\nstatic const char *const debug_files[] = {");
    for (int i = 0; i < file_count; i++) c_string(out, files[i].path), EMIT(", ");
    EMIT("};\nan_debug_start(places, debug_files, %d);\n", file_count);
  }
  if (shrinks_uploads) EMIT("an_web_shrink = an_image_shrink;\nan_web_can_shrink = an_image_can;\n");
  if (program->traces && program->route_count && !is_test) EMIT("an_trace.start = an_trace_start;\n");
  if (uses_web) EMIT("an_lang_version = \"" LANG_VERSION "\";\n");
  if (program->route_count && fail_texts.len) EMIT("an_web_fail_texts = fails;\n");
  if (uses_flash) EMIT("an_flash_used = true;\n");
  if (program->step_count) EMIT("an_web_steps = steps;\nan_web_step_count = %d;\n", program->step_count);
  for (int i = 0; i < program->app_count && !is_test && !program->window_count; i++) { // app.port(3000)
    const Default *d = program->app[i].value;
    EMIT("an_app_set(\"%s\", ", program->app[i].name);
    if (d->type == &type_bool) EMIT("an_from_c(d%d() ? \"on\" : \"off\"));\n", d->id);
    else EMIT(d->type->kind == TY_INT ? "an_db_int_text(d%d()));\n" : "d%d());\n", d->id);
  }
  if (program->app_install) {
    EMIT("an_install_icon = ");
    c_string(out, program->app_install);
    if (program->app_install_size[0]) EMIT(", an_install_size = \"%dx%d\"", program->app_install_size[0], program->app_install_size[1]);
    EMIT(";\n");
  }
  if (!is_test && has_docs()) {
    Buf js = {0};
    short_js(&js, docs_js_text);
    EMIT("an_docs_start(");
    c_string(out, js.data);
    EMIT(", ");
    c_string(out, docs_css_text);
    EMIT(");\n");
  }
  if (program->connect[0] && !is_test) { // tests have their own empty database
    EMIT("an_data_from_code(%d", place_of(program->connect_loc.pos));
    connect_values(program->connect);
  }
  for (int i = 0; i < program->database_count; i++) {
    if (is_test) EMIT("an_database_test(&an_base%d, tables%d, %d);\n", i + 1, i + 1, tables_in(i + 1, true));
    else {
      EMIT("an_database_start(&an_base%d, %d", i + 1, place_of(program->databases[i].loc.pos));
      connect_values(program->databases[i].connect);
    }
  }
  if (keeps_languages()) EMIT("an_user_language_keep = true;\n");
  if (program->uses_trash) EMIT("an_trash_used = true;\n");
  if (program->uses_history) EMIT("an_history_used = true;\n");
  if (program->uses_history && program->route_count) EMIT("an_past_who = an_web_who_changes;\n");
  if (is_db_page && !db_copy_from) {
    EMIT("an_desk_main();\nan_desk_run(");
    c_string(out, source.path);
    EMIT(", desk, %d, %s);\n", program->database_count + 1, db_page_edits ? "true" : "false");
    return;
  }
  if (program->is_phone && program->uses_db) EMIT("an_data_code_url = an_from_c(\"sqlite:phone.db\");\n"); // not the file of the server, and no settings
  if (program->company_bases) EMIT("an_company_start(company_tables, %d, %s);\n", tables_in(COMPANY_BASE, false) + program->uses_trash + program->uses_history, is_test ? "true" : "false");
  if (program->uses_db) EMIT("an_data_start(%s, %d, %s, %d, %s);\n", own_tables() ? "tables" : "NULL", own_tables(), program->change_count ? "changes" : "NULL", program->change_count, is_test ? "true" : "false");
  if (db_copy_from) {
    int count = own_tables();
    EMIT("an_copy_run(");
    c_string(out, db_copy_from);
    EMIT(", %s, %d);\n", count ? "tables" : "NULL", count);
    return;
  }
  if (uses_ask && is_test) EMIT("an_no_person = true;\n");
  if (uses_ai && is_test) EMIT("an_ai_testing = true;\n");
  if (uses_ai && uses_web) EMIT("an_action_start();\n");
  if (uses_ai_stop) EMIT("an_ai_stop_table = true;\n");
  if (uses_ai && !is_test && program->ai_rules.len) EMIT("an_ai_rules("), c_string(out, program->ai_rules.data), EMIT(");\n");
  if (uses_talk && program->talk_days) EMIT("an_talk_days = %d;\n", program->talk_days);
  if (uses_talk) EMIT("an_talk_start();\n");
  if (uses_work) {
    EMIT("an_work_start();\n");
    for (int i = 0; i < program->route_count; i++)
      for (int k = 0; program->routes[i]->when_row && k < program->table_count; k++)
        if (!strcmp(program->tables[k]->class_name.name, program->routes[i]->when_row)) EMIT("an_work_watch(&table%d, \"%s\");\n", program->tables[k]->id, program->routes[i]->task);
  }
  if (uses_login) start_login();
  if (fills_tables) EMIT(uses_task ? "an_run_main(fill_task, NULL);\n" : "fill_tables();\n"); // nothing else of the program runs
}



// The databases and their tables, for `asaan db`.
static void desk_list(void) {
  int own = own_tables();
  EMIT("static const an_desk_base desk[] = {{&an_db_main, \"db\", %s, %d}, ", own ? "tables" : "NULL", own);
  for (int i = 0; i < program->database_count; i++) EMIT("{&an_base%d, \"%s\", tables%d, %d}, ", i + 1, program->databases[i].name, i + 1, tables_in(i + 1, false));
  EMIT("};\n");
}

static void end_program(void) {
  if (uses_parallel) EMIT("an_parallel_end();\n");
  if (uses_login) EMIT("an_login_end();\n");
  if (program->uses_db) EMIT("an_data_end();\n");
  if (program->app_count && !program->window_count) EMIT("an_app_end();\n");
  if (program->uses_env || uses_web) EMIT("an_env_end();\n");
}

// Gives a field that is not in the JSON its default value.
static void missing_fields(const Class *c) {
  EMIT("\nstatic bool missing%d(void *object, int field) {\n(void)object;\nswitch (field) {\n", c->id);
  for (int i = 0; i < c->field_count; i++) {
    const Field *f = c->fields[i];
    if (f->fallback) EMIT("case %d: ((c%d *)object)->f_%s = d%d(); return true;\n", i, f->class->id, f->name, f->fallback->id);
  }
  EMIT("}\nreturn false;\n}\n");
}

// The function that an object of this class runs.
static void dispatch(int i) {
  Class *c = dispatches[i].class;
  const Fn *fn = dispatches[i].fn;
  EMIT("\nstatic %s p%d(an_head *self", c_type(fn->result), i);
  for (int k = 0; k < fn->input_count; k++) EMIT(", %s a%d", c_type(fn->inputs[k].type), k);
  if (fn->result->kind == TY_EACH) EMIT(", %s", give_inputs(fn));
  EMIT(") {\nswitch (self->type->id) {\n");
  for (int k = 0; k < program->class_count; k++) {
    const Class *child = program->classes[k];
    if (child->is_interface || !is_same_class(child, c)) continue;
    EMIT("case %d: %s%s(self", child->id, gives_nothing(fn) ? "" : "return ", fn_name(find_method(child, fn->name)));
    for (int j = 0; j < fn->input_count; j++) EMIT(", a%d", j);
    if (fn->result->kind == TY_EACH) EMIT(", give, to");
    EMIT(");%s\n", gives_nothing(fn) ? " return;" : "");
  }
  EMIT("}\n__builtin_unreachable();\n}\n");
}

// The own `==` of a class, for an_same_object. `b` can be an object of another class.
static void own_equal(const Class *c) {
  const Fn *fn = find_method(c, "==");
  EMIT("\nstatic bool eq%d(an_head *a, an_head *b) {\nswitch (b->type->id) {\n", c->id);
  for (int i = 0; i < program->class_count; i++)
    if (!program->classes[i]->is_interface && is_same_class(program->classes[i], fn->inputs[0].type->class)) EMIT("case %d:\n", program->classes[i]->id);
  EMIT("return %s(a, b);\n}\nreturn false;\n}\n", fn_name(fn));
}

// ---------- Types ----------

// Classes that are connected by `extends` or `implements` belong to one family. A name of one
// class may hold an object of another in the same family.
static Class *family(Class *c) {
  while (c->family) c = c->family;
  return c;
}

static void join_families(Class *a, Class *b) {
  a = family(a);
  b = family(b);
  if (a != b) a->family = b;
}

static bool is_same_kind_of(const Type *a, const Type *b) {
  a = plain(a);
  b = plain(b);
  if (a == b) return true;
  if (a->kind != b->kind) return false;
  if (a->kind == TY_CLASS) return family(a->class) == family(b->class);
  if (a->kind == TY_LIST || a->kind == TY_MAP) return is_same_kind_of(a->item, b->item);
  return a->kind == TY_FN;
}

static int walk_number;

// Can something inside a value of type `t` be a value of type `target`?
static bool leads_to(const Type *t, const Type *target) {
  static int functions_walk;
  t = plain(t);
#define LOOK(part) do { if (is_counted(part) && (is_same_kind_of(part, target) || leads_to(part, target))) return true; } while (0)
  switch (t->kind) {
    case TY_LIST: case TY_MAP: LOOK(t->item); return false;
    case TY_CLASS: {
      Class *all = family(t->class);
      if (all->walk == walk_number) return false;
      all->walk = walk_number;
      for (Class *c = all->members; c; c = c->next_member)
        for (int i = 0; i < c->field_count; i++) LOOK(c->fields[i]->type);
      return false;
    }
    case TY_ENUM:
      if (t->choices->walk == walk_number) return false;
      t->choices->walk = walk_number;
      for (int i = 0; i < t->choices->choice_count; i++)
        for (int k = 0; k < t->choices->choices[i].make.input_count; k++) LOOK(t->choices->choices[i].make.inputs[k].type);
      return false;
    case TY_FN: // it can remember anything that any short function remembers
      if (functions_walk == walk_number) return false;
      functions_walk = walk_number;
      for (int i = 0; i < program->lambda_count; i++)
        for (int k = 0; k < program->lambdas[i]->capture_count; k++) LOOK(program->lambdas[i]->captures[k]->type);
      return false;
    default: return false;
  }
}

static bool loops(const Type *t) {
  walk_number++;
  return leads_to(t, t);
}

static void field_list(const char *name, const char *owner, const Class *c, const Input *inputs, int count) {
  if (!count) return;
  Buf b = {0};
  buf_format(&b, "static const an_field %s[] = {", name);
  for (int i = 0; i < count; i++) {
    const char *field = c ? c->fields[i]->name : inputs[i].name;
    const char *in = c ? text_format("c%d", c->fields[i]->class->id) : owner;
    buf_format(&b, "\n  {\"%s\", %s, offsetof(%s, f_%s)%s},", field, type_ref(c ? c->fields[i]->type : inputs[i].type), in, field, c && (c->fields[i]->is_private || c->fields[i]->is_secret) ? ", true" : "");
  }
  buf_text(&b, "\n};\n");
  buf_add(&definitions, b.data, b.len);
}

// Writes what the runtime needs to know about a type.
static const char *rules_text(const Rules *r);
static void describe_type(Type *t, Buf *structs) {
  static const char *const kinds[] = {[TY_BOOL] = "AN_BOOL", [TY_INT] = "AN_INT", [TY_FLOAT] = "AN_FLOAT", [TY_DECIMAL] = "AN_DECIMAL", [TY_TIME] = "AN_TIME", [TY_STRING] = "AN_TEXT", [TY_HTML] = "AN_TEXT", [TY_BYTES] = "AN_TEXT", [TY_LIST] = "AN_LIST", [TY_MAP] = "AN_MAP", [TY_SET] = "AN_MAP", [TY_CLASS] = "AN_OBJECT", [TY_ENUM] = "AN_ENUM", [TY_FN] = "AN_FN"};
  int id = t->id;
  Type *in = t->kind == TY_OPTIONAL ? t->item : t;
  Buf b = {0};
  buf_format(&b, "static const an_type ty%d = {.name = ", id);
  c_string(&b, in->name);
  buf_format(&b, ", .kind = %s, .maybe = %s, .size = sizeof(%s)", kinds[in->kind], t == in ? "false" : "true", c_type(t));
  if (is_counted(in) && loops(in)) buf_text(&b, ", .loops = true");
  if (in->rules) buf_format(&b, ", .rules = %s", rules_text(in->rules));
  if (in->key) buf_format(&b, ", .key = %s", type_ref(in->key));
  if (in->kind == TY_SET) buf_format(&b, ", .is_set = true, .key = %s, .item = %s", type_ref(in->item), type_ref(&type_bool));
  else if (in->small) buf_format(&b, ", .item = &an_small[%d]", in->small);
  else if (in->item) buf_format(&b, ", .item = %s", type_ref(in->item));
  if (in->kind == TY_CLASS) {
    const Class *c = in->class;
    field_list(text_format("ty%d_fields", id), NULL, c, NULL, c->field_count);
    buf_format(&b, ", .id = %d", c->id);
    if (c->field_count) buf_format(&b, ", .field_count = %d, .fields = ty%d_fields", c->field_count, id);
    if (c->close) {
      buf_format(&b, ", .end = end%d", c->id);
      if (t == in) buf_format(structs, "static void end%d(an_head *h);\n", c->id);
      else type_ref(in);
    }
    if (c->core) buf_format(&b, ", .end = %s", c->core == CORE_SHARED ? "an_shared_end" : "an_background_end");
    if (c->is_many) buf_text(&b, ", .equal = an_same_parts");
    else if (!c->is_interface && has_own_equal(program, c->type) && find_method(c, "==")) {
      buf_format(&b, ", .equal = eq%d", c->id);
      if (t == in) buf_format(structs, "static bool eq%d(an_head *a, an_head *b);\n", c->id), own_equal(c);
      else type_ref(in);
    }
    if (c == &json_class) buf_text(&b, ", .missing = an_json_mark");
    else if (c->from_json) buf_format(&b, ", .missing = missing%d", c->id);
  }
  if (in->kind == TY_ENUM) {
    const Enum *e = in->choices;
    type_ref(in); // the names of the structs use its number
    Buf list = {0};
    buf_format(&list, "static const an_choice ty%d_choices[] = {", id);
    for (int i = 0; i < e->choice_count; i++) {
      const Fn *make = &e->choices[i].make;
      const char *type = choice_type(e, i);
      if (t == in) {
        buf_text(structs, "typedef struct {\n  an_enum head;\n");
        for (int k = 0; k < make->input_count; k++) buf_format(structs, "  %s f_%s;\n", c_type(make->inputs[k].type), make->inputs[k].name);
        buf_format(structs, "} %s;\n", type);
        if (!make->input_count) buf_format(structs, "static %s %s_only = {{{.count = -1, .type = &ty%d}, %d}};\n", type, type, id, i);
      }
      const char *fields = text_format("ty%d_fields%d", id, i);
      field_list(fields, type, NULL, make->inputs, make->input_count);
      buf_format(&list, "\n  {\"%s\", %d, %s, sizeof(%s), %s},", e->choices[i].name, make->input_count, make->input_count ? fields : "NULL", type, make->input_count ? "NULL" : text_format("&%s_only", type));
    }
    buf_text(&list, "\n};\n");
    buf_add(&definitions, list.data, list.len);
    buf_format(&b, ", .field_count = %d, .choices = ty%d_choices%s", e->choice_count, id, e->is_union ? ", .is_union = true" : "");
  }
  buf_text(&b, "};\n");
  buf_add(&definitions, b.data, b.len);
}

static void class_struct(Buf *b, Class *c) {
  if (c->is_interface || c->written) return;
  c->written = true;
  if (c->parent) class_struct(b, c->parent);
  if (c->parent) buf_format(b, "typedef struct {\n  c%d parent;\n", c->parent->id);
  else buf_text(b, "typedef struct {\n  an_head head;\n");
  for (int i = 0; i < c->field_count; i++)
    if (c->fields[i]->class == c) buf_format(b, "  %s f_%s;\n", c_type(c->fields[i]->type), c->fields[i]->name);
  buf_format(b, "} c%d;\n", c->id);
}

// What a short function remembers.
static void capture_struct(Buf *b, const Fn *fn) {
  static Type functions = {.kind = TY_FN};
  buf_text(b, "typedef struct {\n  an_fn head;\n");
  for (int i = 0; i < fn->capture_count; i++) buf_format(b, "  %s %s;\n", c_type(fn->captures[i]->type), var_name(fn->captures[i]));
  buf_format(b, "} l%d_data;\n", fn->id);
  if (fn->capture_count) {
    buf_format(b, "static const an_field k%d_fields[] = {", fn->id);
    for (int i = 0; i < fn->capture_count; i++) {
      const char *name = var_name(fn->captures[i]);
      buf_format(b, "\n  {\"%s\", %s, offsetof(l%d_data, %s)},", fn->captures[i]->name, type_ref(fn->captures[i]->type), fn->id, name);
    }
    buf_text(b, "\n};\n");
  }
  buf_format(b, "static const an_type k%d = {.name = \"fn\", .kind = AN_FN, .size = sizeof(void *), .loops = %s", fn->id, loops(&functions) ? "true" : "false");
  if (fn->capture_count) buf_format(b, ", .field_count = %d, .fields = k%d_fields", fn->capture_count, fn->id);
  buf_text(b, "};\n");
}

// Lets a normal function be used as a value.
static void function_value(const Fn *fn) {
  EMIT("\nstatic %s w%s(an_head *self", c_type(fn->result), own_name(fn));
  for (int i = 0; i < fn->input_count; i++) EMIT(", %s a%d", c_type(fn->inputs[i].type), i);
  EMIT(") {\n(void)self;\n%sf%s(", fn->result->kind == TY_NOTHING ? "" : "return ", own_name(fn));
  for (int i = 0; i < fn->input_count; i++) EMIT("%sa%d", i ? ", " : "", i);
  EMIT(");\n}\nstatic an_fn g%s = {{.count = -1, .type = &an_plain_fn}, w%s};\n", own_name(fn), own_name(fn));
}

static void number_classes(void) {
  Program *p = program;
  error_class.id = 1;
  error_class.family = NULL;
  error_class.members = &error_class;
  error_class.next_member = NULL;
  upload_class.id = p->class_count + 100;
  upload_class.family = upload_class.next_member = NULL;
  upload_class.members = &upload_class;
  reply_class.id = 2;
  reply_class.family = reply_class.next_member = NULL;
  reply_class.members = &reply_class;
  run_class.id = p->class_count + 104;
  run_class.family = run_class.next_member = NULL;
  run_class.members = &run_class;
  visit_class.id = p->class_count + 107;
  visit_class.family = visit_class.next_member = NULL;
  visit_class.members = &visit_class;
  place_class.id = p->class_count + 108;
  place_class.family = place_class.next_member = NULL;
  place_class.members = &place_class;
  Class *const ready[] = {&database_class, &status_class, &change_class};
  for (int i = 0; i < 3; i++) ready[i]->id = p->class_count + (i < 2 ? 105 : 107) + i, ready[i]->family = ready[i]->next_member = NULL, ready[i]->members = ready[i];
  for (int i = 0; i < core_class_count; i++) {
    Class *c = core_classes[i];
    c->id = p->class_count + 120 + i, c->family = c->next_member = NULL, c->members = c;
  }
  json_class.id = p->class_count + 101;
  json_class.family = json_class.next_member = NULL;
  json_class.members = &json_class;
  picture_class.id = p->class_count + 102;
  picture_class.family = picture_class.next_member = NULL;
  picture_class.members = &picture_class;
  pdf_class.id = p->class_count + 103;
  pdf_class.family = pdf_class.next_member = NULL;
  pdf_class.members = &pdf_class;
  for (int i = 0; i < p->class_count; i++) {
    Class *c = p->classes[i];
    c->id = i + 3;
    if (c->parent) join_families(c, c->parent);
    for (int k = 0; k < c->interface_count; k++) join_families(c, c->interfaces[k]);
  }
  for (int i = 0; i < p->class_count; i++) {
    Class *c = p->classes[i], *head = family(c);
    c->next_member = head->members;
    head->members = c;
  }
}

// Leaves out what only the browser runs.
static int for_server(Fn **fns, int count) {
  int kept = 0;
  for (int i = 0; i < count; i++) if (!only_in_browser(fns[i])) fns[kept++] = fns[i];
  return kept;
}

void generate(Program *p, Mode mode, Buf *result) {
  in_tests = mode == MODE_TEST;
  if (in_tests) leave_out_tests(p);
  uses_fakes &= in_tests; // never in a finished program
  uses_samples = p->test_data && (in_tests || fills_tables);
  for (int i = 0; i < p->fn_count && p->test_data && !uses_samples; i++) if (p->fns[i] == p->test_data) {
    memmove(&p->fns[i], &p->fns[i + 1], sizeof *p->fns * (size_t)(p->fn_count - i - 1));
    p->fn_count--;
    break;
  }
  Buf body = {0}, starts = {0}, structs = {0}, choices = {0}, tables = {0}, values = {0};
  Type *const basic[] = {&type_bool, &type_int, &type_float, &type_decimal, &type_time, &type_string, &type_html, &type_bytes};
  program = p;
  constants = definitions = jobs = bodies = fail_texts = (Buf){0};
  each_body = NULL;
  each_call = 0;
  memset(&debug, 0, sizeof debug);
  sure = NULL, sure_count = sure_cap = 0;
  calm_fns = NULL, calm_count = calm_cap = 0;
  parallel_calls = NULL, parallel_count = parallel_cap = 0;
  next_id = held_count = held_cap = used_count = used_cap = dispatch_count = dispatch_cap = 0;
  held = NULL;
  used_types = NULL;
  dispatches = NULL;
  for (size_t i = 0; i < sizeof basic / sizeof *basic; i++) basic[i]->id = 0;
  number_classes();
  on_screen = false;
  p->lambda_count = for_server(p->lambdas, p->lambda_count);
  p->local_count = for_server(p->locals, p->local_count);
  for (int i = 0; i < p->lambda_count; i++) p->lambdas[i]->id = i;
  for (int i = 0; i < p->local_count; i++) p->locals[i]->id = i;

  out = &starts;
  if (uses_parallel) EMIT("static const an_parallel_fn *parallel_list(void);\n");
  for (int i = 0; i < p->fn_count; i++) fn_start(p->fns[i]), EMIT(";\n");
  for (int i = 0; i < p->view_count; i++) if (p->views[i]->is_window) window_names(p->views[i]); else fn_start(p->views[i]), EMIT(";\n");
  for (int i = 0; i < p->local_count; i++) fn_start(p->locals[i]), EMIT(";\n");
  for (int i = 0; i < p->class_count; i++)
    for (int k = 0; k < p->classes[i]->method_count; k++)
      if (p->classes[i]->methods[k]->body) fn_start(p->classes[i]->methods[k]), EMIT(";\n");
  for (int i = 0; i < p->lambda_count; i++) fn_start(p->lambdas[i]), EMIT(";\n");
  for (int i = 0; i < p->route_count; i++) {
    if (!p->routes[i]->is_call) fn_start(p->routes[i]->fn), EMIT(";\n");
    if (p->routes[i]->open) fn_start(p->routes[i]->open), EMIT(";\n");
    if (p->routes[i]->close) fn_start(p->routes[i]->close), EMIT(";\n");
  }
  for (int i = 0; i < p->step_count; i++) fn_start(p->steps[i]->fn), EMIT(";\n");
  for (int i = 0; i < p->default_count; i++) EMIT("static %s d%d(void);\n", c_type(p->defaults[i]->type), p->defaults[i]->id);
  if (p->job_count) EMIT("static const an_queue_job queue[%d];\n", p->job_count);
  c_library_names(&values);
  out = &values;
  for (int i = 0; i < p->fn_count; i++)
    if (p->fns[i]->used_as_value) function_value(p->fns[i]);

  out = &body;
  quick_functions(p);
  c_structs();
  for (int i = 0; i < p->fn_count; i++) if (p->fns[i]->library) c_function(p->fns[i], i); else function(p->fns[i]);
  for (int i = 0; i < p->view_count; i++) if (p->views[i]->is_window) window_code(p->views[i]); else function(p->views[i]);
  for (int i = 0; i < p->local_count; i++) function(p->locals[i]);
  for (int i = 0; i < p->class_count; i++)
    for (int k = 0; k < p->classes[i]->method_count; k++)
      if (p->classes[i]->methods[k]->body) function(p->classes[i]->methods[k]);
  for (int i = 0; i < p->lambda_count; i++) function(p->lambdas[i]);
  for (int i = 0; i < p->route_count; i++) {
    if (!p->routes[i]->is_call) function(p->routes[i]->fn);
    if (p->routes[i]->open) function(p->routes[i]->open);
    if (p->routes[i]->close) function(p->routes[i]->close);
    if (p->routes[i]->is_socket) visit_socket(p->routes[i], i); else visit(p->routes[i], i);
  }
  for (int i = 0; i < p->step_count; i++) function(p->steps[i]->fn);
  if (p->route_count) route_list(), step_list(), screen_files();
  for (int i = 0; i < p->class_count; i++) if (p->classes[i]->from_json) missing_fields(p->classes[i]);
  for (int i = 0; i < p->default_count; i++) {
    Default *d = p->defaults[i];
    start_code(NULL, d->type);
    EMIT("\nstatic %s d%d(void) {\n", c_type(d->type), d->id);
    const char *c = take(value(d->value), d->type);
    release_down_to(0);
    EMIT("return %s;\n}\n", c);
  }
  change_list();
  queue_list();
  if (mode == MODE_TEST) {
    for (int i = 0; i < p->test_count; i++) {
      start_code(p->tests[i], &type_nothing);
      EMIT("\nstatic void test%d(void) ", i); // not for the debugger: `asaan debug` runs the program itself
      block(p->tests[i]->body);
    }
    start_program(true);
    if (p->language_count) EMIT("an_languages = languages;\nan_language_count = %d;\n", p->language_count);
    if (uses_visit) {
      EMIT("an_web_site_look = &look;\nan_web_all = (an_web_site){routes, %d};\n", p->route_count);
      if (p->code_count) EMIT("an_site_codes = code_files;\nan_site_code_count = %d;\n", p->code_count);
      if (p->style_file) EMIT("an_site_styles = \"%s\";\n", p->style_file);
      if (p->job_count) EMIT("an_queue_jobs = queue;\nan_queue_job_count = %d;\n", p->job_count);
      if (uses_login) EMIT("an_visit_sign_in = an_login_sign_in;\n");
    }
    for (int i = 0; i < p->test_count; i++) {
      if (p->tests[i]->is_random) {
        EMIT("an_run_tries("), c_string(out, p->tests[i]->name);
        EMIT(", test%d, %s, %s);\n", i, uses_visit ? "an_visit_new" : "NULL", uses_task ? "an_task_test_once" : "an_test_once");
        continue;
      }
      if (uses_visit) EMIT("an_visit_new();\n");
      EMIT(uses_task ? "an_run_task_test(" : "an_run_test(");
      c_string(out, p->tests[i]->name);
      EMIT(", test%d);\n", i);
    }
    if (uses_visit) EMIT("an_visit_end();\n");
    end_program();
    EMIT("return an_finish_tests();\n}\n");
  } else if (fills_tables && p->test_data) { // without it, main.c says so
    fill_code();
    start_program(false);
    end_program();
    EMIT("return an_finish();\n}\n");
  } else {
    bool has_main = false;
    for (int i = 0; i < p->fn_count; i++) has_main |= !strcmp(p->fns[i]->name, "main") && !file_of(p->fns[i]->loc.pos);
    if (uses_task && has_main) EMIT("\nstatic bool main_task(void *data) {\n(void)data;\nf_main();\nan_end_main();\nan_check_owner(0);\nreturn true;\n}\n");
    timed_jobs();
    if (talk_with()) EMIT("\nstatic bool talk_task(void *data) {\n(void)data;\nan_talk_run("), c_string(out, talk_with()->name), EMIT(", \"/ai/%s\");\nan_check_owner(0);\nreturn true;\n}\n", talk_with()->slug);
    for (int i = 0; i < p->window_count; i++) {
      const Fn *w = p->windows[i];
      if (!strcmp(w->name, "Main")) EMIT("\nstatic void open_main(void) { an_win_open(an_new(%s, sizeof(c%d)), win_make%d, win_show%d); }\n", type_ref(w->hidden->type), w->hidden->id, w->hidden->id, w->hidden->id);
      if (is_login(w)) login_code(w);
    }
    notice_screens(p);
    phone_work(p);
    start_program(parts_from != 0); // the page of the parts has an empty database, as a test
    if (uses_cache && p->route_count) {
      unsigned long long version = 0; // values that another version of the compiler wrote are not read
      for (const char *v = LANG_VERSION; *v; v++) version = version * 256 + (unsigned char)*v;
      EMIT("an_cache_types = cache_types;\nan_cache_type_count = sizeof cache_types / sizeof *cache_types - 1;\nan_cache_program = %lluu;\n", text_mark(0, source.len, version));
    }
    if (p->job_count) EMIT("an_queue_jobs = queue;\nan_queue_job_count = %d;\n", p->job_count);
    if (p->timed_count || ((p->uses_trash || p->uses_history) && p->route_count)) EMIT("an_web_jobs = jobs;\nan_web_job_count = %d;\n", p->timed_count + ((p->uses_trash || p->uses_history) && p->route_count));
    if (p->code_count) EMIT("an_site_codes = code_files;\nan_site_code_count = %d;\n", p->code_count);
    if (p->language_count) EMIT("an_languages = languages;\nan_language_count = %d;\n", p->language_count);
    if (p->offline_count) EMIT("an_offline_pages = offline_pages;\nan_offline_count = %d;\n", p->offline_count);
    if (p->style_file) EMIT("an_site_styles = \"%s\";\n", p->style_file);
    if (has_main) EMIT(uses_task ? "an_run_main(main_task, NULL);\n" : "f_main();\nan_end_main();\n");
    for (int i = 0; i < p->window_count; i++) if (!strcmp(p->windows[i]->name, "Main")) window_pictures(p), app_color(p), notice_ready(p), app_server(p), EMIT("an_run_windows(open_main, %s);\n", p->is_phone ? "true" : "false");
    const struct AiApp *talks = talk_with();
    if (talks) {
      EMIT("an_web_site_look = &look;\nan_web_all = (an_web_site){routes, %d};\nan_talk_as = %d;\n", p->route_count, talk_as);
      if (uses_login) EMIT("an_visit_sign_in = an_login_sign_in;\nan_talk_user = an_login_number;\n");
      EMIT("an_run_main(talk_task, NULL);\n");
    } else if (p->route_count) EMIT("an_web_site_look = &look;\nan_web_serve(routes, %d);\n", p->route_count);
    end_program();
    EMIT("return an_finish();\n}\n");
  }
  for (int i = 0; i < dispatch_count; i++) {
    const Fn *fn = dispatches[i].fn;
    buf_format(&starts, "static %s p%d(an_head *", c_type(fn->result), i);
    for (int k = 0; k < fn->input_count; k++) buf_format(&starts, ", %s", c_type(fn->inputs[k].type));
    if (fn->result->kind == TY_EACH) buf_format(&starts, ", %s", give_inputs(fn));
    buf_text(&starts, ");\n");
    dispatch(i);
  }

  out = &tables;
  if (p->language_count) EMIT("static const char *const languages[] = {");
  for (int i = 0; i < p->language_count; i++) EMIT("%s\"%s\"", i ? ", " : "", p->languages[i].code);
  if (p->language_count) EMIT("};\n");
  if (p->offline_count) EMIT("static const char *const offline_pages[] = {");
  for (int i = 0; i < p->offline_count; i++) {
    if (i) EMIT(", ");
    c_string(out, p->offline[i].path);
  }
  if (p->offline_count) EMIT("};\n");
  if (p->code_count) EMIT("static const an_site_code code_files[] = {");
  for (int i = 0; i < p->code_count; i++) {
    EMIT("\n  {\"%s\", %zu, ", p->codes[i].name, strlen(p->codes[i].text));
    c_string(out, p->codes[i].text);
    EMIT("},");
  }
  if (p->code_count) EMIT("\n};\n");
  for (int i = 0; i < p->table_count; i++) EMIT("static const an_db_table table%d;\n", i);
  for (int i = 0; i < p->table_count; i++) describe_table(p->tables[i]);
  for (int i = 0; i < p->class_count; i++) describe_view(p->classes[i]);
  if (own_tables()) {
    EMIT("static const an_db_table *const tables[] = {");
    for (int i = 0; i < p->table_count; i++) if (!p->tables[i]->base) EMIT("&table%d, ", i);
    if (p->job_count) EMIT("&an_queue_table, ");
    if (p->hook_count || p->offline_fn_count) EMIT("&an_webhook_table, ");
    if (p->uses_trash) EMIT("&an_trash_table, ");
    if (p->uses_history) EMIT("&an_history_table, ");
    if (keeps_languages()) EMIT("&an_user_language_table, ");
    EMIT("};\n");
  }
  if (p->company_bases) {
    EMIT("__attribute__((unused)) static const an_db_table *const company_tables[] = {");
    for (int i = 0; i < p->table_count; i++) if (p->tables[i]->base == COMPANY_BASE) EMIT("&table%d, ", i);
    if (p->uses_trash) EMIT("&an_trash_table, ");
    if (p->uses_history) EMIT("&an_history_table, ");
    EMIT("};\n");
  }
  for (int i = 0; i < p->database_count; i++) {
    EMIT("static an_database an_base%d = {.head = {.count = -1}, .name = \"%s\", .most = 1};\n", i + 1, p->databases[i].name);
    if (mode != MODE_TEST && !is_db_page && !parts_from) continue;
    EMIT("static const an_db_table *const tables%d[] = {", i + 1);
    for (int k = 0; k < p->table_count; k++) if ((!p->tables[k]->base && !is_db_page) || p->tables[k]->base == i + 1) EMIT("&table%d, ", p->tables[k]->id);
    EMIT("NULL};\n");
  }
  if (is_db_page) desk_list();
  out = &body;

  for (int i = 0; i < p->class_count; i++) if (p->classes[i]->from_json) buf_format(&structs, "static bool missing%d(void *object, int field);\n", p->classes[i]->id);
  class_struct(&structs, &error_class);
  if (uses_web || uses_http) class_struct(&structs, &upload_class); // asaan/storage can take one, also in a program without pages
  if (uses_http) class_struct(&structs, &reply_class);
  for (int i = 0; i < p->class_count; i++) class_struct(&structs, p->classes[i]);
  Buf captures = {0};
  for (int i = 0; i < p->lambda_count; i++) capture_struct(&captures, p->lambdas[i]);
  // Describing one type can lead to others, so the count grows on the way.
  for (int i = 0; i < used_count; i++) describe_type(used_types[i], &choices);
  if (uses_cache && p->route_count) {
    buf_text(&tables, "__attribute__((unused)) static const an_type *const cache_types[] = {");
    for (int i = 0; i < used_count; i++) buf_format(&tables, "&ty%d, ", i + 1);
    buf_text(&tables, "NULL};\n");
  }
  if (json_class.type->id) class_struct(&structs, &json_class), uses_json = true;
  for (int i = 0; i < core_class_count; i++) if (core_classes[i]->type->id) class_struct(&structs, core_classes[i]);
  if (picture_class.type->id) class_struct(&structs, &picture_class);
  if (run_class.type->id) class_struct(&structs, &run_class);
  if (visit_class.type->id) class_struct(&structs, &visit_class);
  if (place_class.type->id) class_struct(&structs, &place_class);
  if (database_class.type->id) class_struct(&structs, &database_class);
  if (status_class.type->id) class_struct(&structs, &status_class);
  if (change_class.type->id) class_struct(&structs, &change_class);
  if (pdf_class.type->id) class_struct(&structs, &pdf_class);

  for (int i = 0; i < used_count; i++) buf_format(result, "static const an_type ty%d;\n", i + 1);
  const Buf *const parts[] = {&constants, &structs, &choices, &captures, &definitions, &tables, &starts, &jobs, &bodies, &values, &body};
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++)
    if (parts[i]->len) buf_add(result, parts[i]->data, parts[i]->len);
  out = NULL;
}
