// asaan c-header shapes.h: reads a header file of C, and shows the `unsafe library` part for it. Part of main.c.
// The C compiler first works out all `#include` and `#if` lines. What cannot be used becomes a comment that says why.

typedef enum { CT_UNKNOWN, CT_VOID, CT_CHAR, CT_WIDE, CT_NUMBER, CT_STRUCT, CT_POINTER, CT_FUNCTION, CT_ARRAY } CKind;
typedef struct CT CT;
typedef struct { const char *name; CT *type; } CPart;
typedef struct {
  const char *name; // as Asaan sees it
  CPart *parts;
  int count, cap;
  bool is_known, is_odd; // is_odd: with bit fields or a union, so it cannot be written as a struct
  bool is_handle, is_shown, is_busy;
  const char *closer;
} CRecord;
struct CT {
  CKind kind;
  const char *name; // CT_NUMBER: int32
  int size;         // CT_NUMBER, in bytes
  bool is_const, more; // more: f(int a, ...)
  CT *of;           // the type behind a pointer, of an item, or of a result
  long long count;  // of items
  CPart *inputs;
  int input_count;
  CRecord *record;
};
typedef struct { const char *name; CT *type; } CName; // of a typedef
typedef struct { const char *text; int kind; bool ours; } CToken; // kind: 'a' a name, '1' a number, '"' text, or the sign itself
typedef struct { const char *name; long long value; bool ours; } CNumber;

static CToken *c_tokens;
static int c_token_count, c_token_cap, c_at;
static CName *c_names;
static int c_name_count, c_name_cap;
static struct { const char *tag; CRecord *record; } *c_tags;
static int c_tag_count, c_tag_cap;
static CNumber *c_numbers;
static int c_number_count, c_number_cap;
static CPart *c_functions; // of the header itself
static int c_function_count, c_function_cap;
static Buf c_constants;

static bool c_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static bool c_digit(char c) { return c >= '0' && c <= '9'; }

// 16, 0x10, 010, 1u or (16). Gives false for anything else.
static bool c_plain_number(const char *s, long long *value) {
  while (*s == ' ' || *s == '(') s++;
  bool minus = *s == '-';
  if (minus) s++;
  if (!c_digit(*s)) return false;
  char *end;
  errno = 0;
  unsigned long long n = strtoull(s, &end, 0);
  if (errno || n > 9223372036854775807u) return false;
  while (*end && strchr("uUlL) \r", *end)) end++;
  *value = minus ? -(long long)n : (long long)n;
  return !*end;
}

// #define MAX_ITEMS 64
static void c_define(const char *line, const char *end, bool ours) {
  const char *name = line;
  while (line < end && (c_letter(*line) || c_digit(*line))) line++;
  if (line == name || *name == '_' || (line < end && *line == '(')) return;
  long long value;
  const char *word = text_copy(name, (size_t)(line - name)), *text = text_copy(line, (size_t)(end - line));
  if (!c_plain_number(text, &value)) return;
  LIST_ADD(c_numbers, c_number_count, c_number_cap, ((CNumber){word, value, ours}));
  if (ours) buf_format(&c_constants, "const %s = %lld\n", word, value);
}

static void c_read_tokens(const char *s) {
  bool ours = false, line_start = true;
  const char *own = NULL; // the last file that is not of the system, in quotes
  size_t own_len = 0;
  while (*s) {
    const char *start = s;
    if (*s == '\n') line_start = true, s++;
    else if (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\f') s++;
    else if (*s == '#' && line_start) {
      const char *end = strchr(s, '\n');
      if (!end) end = s + strlen(s);
      s++;
      while (*s == ' ') s++;
      if (c_digit(*s)) { // # 12 "shapes.h" 1 3: the lines after it come from this file. 3: it is a file of the system
        const char *name = strchr(s, '"'), *close = NULL;
        for (const char *c = name && name < end ? name + 1 : end; c < end; c++) if (*c == '"' && c[-1] != '\\') close = c;
        ours = close && name[1] != '<';
        for (const char *c = close; c && c < end; c++) if (*c == '3' && c[-1] == ' ') ours = false;
        // A macro of the system, such as bool, is marked with a 3 in the middle of our own file too.
        if (ours) own = name, own_len = (size_t)(close - name) + 1;
        else if (close && own && own_len == (size_t)(close - name) + 1 && !memcmp(own, name, own_len)) ours = true;
      } else if (!strncmp(s, "define ", 7)) c_define(s + 7, end, ours);
      s = end;
    } else {
      CToken t = {.ours = ours, .kind = *s};
      line_start = false;
      if (c_letter(*s)) {
        t.kind = 'a';
        while (c_letter(*s) || c_digit(*s) || *s == '$') s++;
      } else if (c_digit(*s)) {
        t.kind = '1';
        while (c_letter(*s) || c_digit(*s) || *s == '.') s++;
      } else if (*s == '"' || *s == '\'') {
        char quote = *s++;
        while (*s && *s != quote) s += *s == '\\' && s[1] ? 2 : 1;
        if (*s) s++;
        t.kind = '"';
      } else if (!strncmp(s, "...", 3)) t.kind = '.', s += 3;
      else if (!strncmp(s, "<<", 2)) s += 2;
      else s++;
      t.text = text_copy(start, (size_t)(s - start));
      LIST_ADD(c_tokens, c_token_count, c_token_cap, t);
    }
  }
  LIST_ADD(c_tokens, c_token_count, c_token_cap, ((CToken){.text = "", .kind = 0}));
}

static CToken *c_peek(void) { return &c_tokens[c_at]; }
static CToken *c_next(void) { return c_at < c_token_count - 1 ? &c_tokens[c_at++] : &c_tokens[c_at]; }
static bool c_take(int kind) { return c_peek()->kind == kind ? c_next(), true : false; }
static bool c_is(const char *word) { return c_peek()->kind == 'a' && !strcmp(c_peek()->text, word); }
static bool c_take_word(const char *word) { return c_is(word) ? c_next(), true : false; }

// From ( to its ), or { to its }.
static void c_skip_group(void) {
  int deep = 0;
  do {
    int k = c_next()->kind;
    deep += k == '(' || k == '{' || k == '[' ? 1 : k == ')' || k == '}' || k == ']' ? -1 : 0;
  } while (deep > 0 && c_peek()->kind);
}

static CT *new_ct(CKind kind) {
  CT *t = mem(sizeof *t);
  t->kind = kind;
  return t;
}
static CT *c_int(const char *name, int size) {
  CT *t = new_ct(CT_NUMBER);
  t->name = name;
  t->size = size;
  return t;
}
static CT *c_sized(int size, bool is_unsigned) { return c_int(text_format("%sint%d", is_unsigned ? "u" : "", size * 8), size); }

static CT *c_named(const char *name) {
  for (int i = c_name_count - 1; i >= 0; i--) if (!strcmp(c_names[i].name, name)) return c_names[i].type;
  return NULL;
}

// Words that say nothing about the type. Also __attribute__((...)) and others with ( ).
static bool c_skip_word(void) {
  static const char *const words[] = {"extern", "inline", "__inline", "__inline__", "__extension__", "_Noreturn", "register", "volatile", "__volatile__", "restrict", "__restrict", "__restrict__",
                                      "__cdecl", "__stdcall", "__fastcall", "__ptr64", "__ptr32", "__unaligned", "_Nonnull", "_Nullable", NULL};
  static const char *const groups[] = {"__attribute__", "__attribute", "__declspec", "_Alignas", "__asm__", "__asm", "asm", NULL};
  for (int i = 0; words[i]; i++) if (c_take_word(words[i])) return true;
  for (int i = 0; groups[i]; i++)
    if (c_take_word(groups[i])) {
      if (c_peek()->kind == '(') c_skip_group();
      return true;
    }
  return false;
}

// The value of a number in an enum or in [ ]. `ok` becomes false when it is more than numbers, names and + - * / << |.
static long long c_value(bool *ok);
static long long c_one_value(bool *ok) {
  if (c_take('-')) return -c_one_value(ok);
  if (c_take('+')) return c_one_value(ok);
  if (c_take('~')) return ~c_one_value(ok);
  if (c_take('(')) {
    long long v = c_value(ok);
    if (!c_take(')')) *ok = false;
    return v;
  }
  long long v = 0;
  CToken *t = c_peek();
  if (t->kind == '1' && c_plain_number(t->text, &v)) return c_next(), v;
  if (t->kind == 'a')
    for (int i = c_number_count - 1; i >= 0; i--) if (!strcmp(c_numbers[i].name, t->text)) return c_next(), c_numbers[i].value;
  return *ok = false, 0;
}
static int c_strength(const CToken *t) { return t->kind == '*' || t->kind == '/' ? 4 : t->kind == '+' || t->kind == '-' ? 3 : t->kind == '<' && !strcmp(t->text, "<<") ? 2 : t->kind == '|' ? 1 : 0; }
static long long c_values(bool *ok, int least) {
  long long v = c_one_value(ok);
  for (int s; *ok && (s = c_strength(c_peek())) >= least && s;) {
    int sign = c_next()->kind;
    long long w = c_values(ok, s + 1);
    if ((sign == '/' && !w) || (sign == '<' && (w < 0 || w > 62))) return *ok = false, 0;
    unsigned long long a = (unsigned long long)v, b = (unsigned long long)w;
    v = sign == '/' ? v / w : (long long)(sign == '*' ? a * b : sign == '+' ? a + b : sign == '-' ? a - b : sign == '<' ? a << b : a | b);
  }
  return v;
}
static long long c_value(bool *ok) { return c_values(ok, 1); }

static CT *c_declarator(CT *base, const char **name);
static CT *c_specifiers(bool *is_typedef, bool *is_static);

static void c_enum_body(bool ours) {
  long long value = 0;
  bool ok = true;
  while (c_peek()->kind && !c_take('}')) {
    CToken *t = c_next();
    while (c_skip_word()) {}
    if (c_take('=')) ok = true, value = c_value(&ok);
    if (ok && t->kind == 'a') {
      LIST_ADD(c_numbers, c_number_count, c_number_cap, ((CNumber){t->text, value, ours}));
      if (ours) buf_format(&c_constants, "const %s = %lld\n", t->text, value);
    }
    value++;
    while (c_peek()->kind && c_peek()->kind != ',' && c_peek()->kind != '}') if (c_peek()->kind == '(') c_skip_group(); else c_next();
    c_take(',');
  }
}

static void c_struct_body(CRecord *r) {
  r->is_known = true;
  while (c_peek()->kind && !c_take('}')) {
    if (c_take(';')) continue;
    bool is_typedef = false, is_static = false;
    CT *base = c_specifiers(&is_typedef, &is_static);
    if (!base) {
      r->is_odd = true;
      while (c_peek()->kind && c_peek()->kind != ';' && c_peek()->kind != '}') if (c_peek()->kind == '(' || c_peek()->kind == '{') c_skip_group(); else c_next();
      continue;
    }
    if (c_peek()->kind == ';') r->is_odd = true; // a struct or union without a name inside
    while (c_peek()->kind && c_peek()->kind != ';') {
      const char *name = NULL;
      CT *t = c_declarator(base, &name);
      if (c_take(':')) {
        bool ok = true;
        c_value(&ok);
        r->is_odd = true;
      }
      if (!name) r->is_odd = true;
      else LIST_ADD(r->parts, r->count, r->cap, ((CPart){name, t}));
      while (c_skip_word()) {}
      if (!c_take(',')) break;
    }
    if (!c_take(';')) {
      r->is_odd = true;
      while (c_peek()->kind && c_peek()->kind != ';' && c_peek()->kind != '}') if (c_peek()->kind == '(' || c_peek()->kind == '{') c_skip_group(); else c_next();
    }
  }
}

static CRecord *c_record(const char *tag) {
  for (int i = 0; tag && i < c_tag_count; i++) if (!strcmp(c_tags[i].tag, tag)) return c_tags[i].record;
  CRecord *r = mem(sizeof *r);
  r->name = tag;
  if (tag) {
    if (c_tag_count == c_tag_cap) {
      int cap = c_tag_cap ? c_tag_cap * 2 : 64;
      void *more = mem(sizeof *c_tags * (size_t)cap);
      if (c_tag_count) memcpy(more, c_tags, sizeof *c_tags * (size_t)c_tag_count);
      c_tags = more;
      c_tag_cap = cap;
    }
    c_tags[c_tag_count].tag = tag;
    c_tags[c_tag_count++].record = r;
  }
  return r;
}

// const unsigned int, struct Shape { ... }, or a name of a typedef. NULL: this is not a type.
static CT *c_specifiers(bool *is_typedef, bool *is_static) {
  CT *found = NULL;
  bool is_const = false, is_unsigned = false, is_signed = false, is_int = false, is_short = false, is_char = false, is_double = false, odd = false;
  int longs = 0;
  for (;;) {
    CToken *t = c_peek();
    if (t->kind != 'a') break;
    bool any = is_unsigned || is_signed || is_int || is_short || is_char || is_double || longs;
    if (c_take_word("const") || c_take_word("__const")) is_const = true;
    else if (c_take_word("typedef")) *is_typedef = true;
    else if (c_take_word("static")) *is_static = true;
    else if (c_skip_word()) continue;
    else if (c_take_word("unsigned")) is_unsigned = true;
    else if (c_take_word("signed") || c_take_word("__signed__")) is_signed = true;
    else if (c_take_word("int")) is_int = true;
    else if (c_take_word("short")) is_short = true;
    else if (c_take_word("long")) longs++;
    else if (c_take_word("char")) is_char = true;
    else if (c_take_word("__int64")) longs = 2;
    else if (c_take_word("double")) is_double = true;
    else if (c_take_word("float")) found = c_int("float32", 4);
    else if (c_take_word("_Bool") || c_take_word("bool")) found = c_int("bool", 1);
    else if (c_take_word("void")) found = new_ct(CT_VOID);
    else if (c_take_word("__int128") || c_take_word("_Complex") || c_take_word("_Float128") || c_take_word("__float128")) odd = true;
    else if (c_is("struct") || c_is("union") || c_is("enum")) {
      const char *kind = c_next()->text;
      while (c_skip_word()) {}
      const char *tag = c_peek()->kind == 'a' ? c_next()->text : NULL;
      if (*kind == 'e') {
        bool ours = c_peek()->ours;
        if (c_take('{')) c_enum_body(ours);
        found = c_int("int32", 4);
        continue;
      }
      found = new_ct(CT_STRUCT);
      found->record = c_record(tag);
      if (c_take('{')) c_struct_body(found->record);
      if (*kind == 'u') found->record->is_odd = true;
    } else if (!found && !any && c_named(t->text)) c_next(), found = c_named(t->text);
    else break;
  }
  if (odd) return new_ct(CT_UNKNOWN);
  if (is_char) found = is_unsigned || is_signed ? c_sized(1, is_unsigned) : new_ct(CT_CHAR);
  else if (is_double) found = longs ? new_ct(CT_UNKNOWN) : c_int("float64", 8);
  else if (is_short) found = c_sized(2, is_unsigned);
#ifdef _WIN32
  else if (longs) found = c_sized(longs > 1 ? 8 : 4, is_unsigned);
#else
  else if (longs) found = c_sized(8, is_unsigned);
#endif
  else if (is_int || is_unsigned || is_signed) found = c_sized(4, is_unsigned);
  if (!found || !is_const) return found;
  CT *t = mem(sizeof *t);
  *t = *found;
  t->is_const = true;
  return t;
}

static CT *c_suffixes(CT *base) {
  if (c_take('[')) {
    CT *t = new_ct(CT_ARRAY);
    bool ok = true;
    t->count = c_peek()->kind == ']' ? 0 : c_value(&ok);
    if (!ok) t->count = 0;
    while (c_peek()->kind && !c_take(']')) c_next();
    t->of = c_suffixes(base);
    return t;
  }
  if (!c_take('(')) return base;
  CT *t = new_ct(CT_FUNCTION);
  int cap = 0;
  t->of = base;
  while (c_peek()->kind && !c_take(')')) {
    if (c_take('.')) t->more = true;
    else {
      bool is_typedef = false, is_static = false;
      const char *name = NULL;
      CT *in = c_specifiers(&is_typedef, &is_static);
      if (in) in = c_declarator(in, &name);
      while (c_skip_word()) {}
      if (in && in->kind == CT_VOID && !name && !t->input_count && c_peek()->kind == ')') continue; // f(void)
      if (!in || (c_peek()->kind != ',' && c_peek()->kind != ')')) {
        in = new_ct(CT_UNKNOWN);
        while (c_peek()->kind && c_peek()->kind != ',' && c_peek()->kind != ')') if (c_peek()->kind == '(' || c_peek()->kind == '[') c_skip_group(); else c_next();
      }
      LIST_ADD(t->inputs, t->input_count, cap, ((CPart){name, in}));
    }
    c_take(',');
  }
  return t;
}

// *name, name[4], (*name)(int): the part of a line that belongs to one name
static CT *c_declarator(CT *base, const char **name) {
  for (;;) {
    if (c_take('*')) {
      CT *t = new_ct(CT_POINTER);
      t->of = base;
      base = t;
    } else if (!c_take_word("const") && !c_take_word("__const") && !c_skip_word()) break;
  }
  if (c_peek()->kind == '(' && c_at + 1 < c_token_count) {
    const CToken *after = &c_tokens[c_at + 1];
    bool grouped = after->kind == '*' || after->kind == '(' || (after->kind == 'a' && (!strncmp(after->text, "__", 2) || (!c_named(after->text) && strcmp(after->text, "void") && strcmp(after->text, "const") && strcmp(after->text, "struct") && strcmp(after->text, "int") && strcmp(after->text, "char") && strcmp(after->text, "unsigned"))));
    if (grouped) {
      int inside = c_at + 1;
      c_skip_group();
      base = c_suffixes(base);
      int end = c_at;
      c_at = inside;
      CT *t = c_declarator(base, name);
      c_at = end;
      return t;
    }
  }
  if (c_peek()->kind == 'a') *name = c_next()->text;
  return c_suffixes(base);
}

static void c_read_line(void) {
  int start = c_at;
  bool ours = c_peek()->ours, is_typedef = false, is_static = false;
  CT *base = c_specifiers(&is_typedef, &is_static);
  while (base && c_peek()->kind && c_peek()->kind != ';') {
    const char *name = NULL;
    CT *t = c_declarator(base, &name);
    while (c_skip_word()) {}
    if (name && is_typedef) {
      if (!strcmp(name, "wchar_t") || !strcmp(name, "char16_t")) t = new_ct(t->size == 2 ? CT_WIDE : CT_UNKNOWN);
      if (t->kind == CT_STRUCT && (!t->record->name || t->record->name[0] == '_' || t->record->is_known)) t->record->name = name;
      LIST_ADD(c_names, c_name_count, c_name_cap, ((CName){name, t}));
    } else if (name && t->kind == CT_FUNCTION && ours && !is_static && c_peek()->kind != '{') {
      bool known = false;
      for (int i = 0; i < c_function_count; i++) known |= !strcmp(c_functions[i].name, name);
      if (!known) LIST_ADD(c_functions, c_function_count, c_function_cap, ((CPart){name, t}));
    }
    if (c_peek()->kind == '{') return c_skip_group(); // the code of a function
    if (!c_take(',')) break;
  }
  while (c_peek()->kind && c_peek()->kind != ';') if (c_peek()->kind == '{' || c_peek()->kind == '(') c_skip_group(); else c_next();
  c_take(';');
  if (c_at == start) c_next();
}

// ---------- What it is in Asaan ----------

static const char *c_type_name(const CRecord *r) {
  const char *name = r->name ? r->name : "Thing";
  while (*name == '_') name++;
  if (c_digit(*name) || !*name) name = text_format("T%s", name);
  return text_format("%c%s", *name >= 'a' && *name <= 'z' ? *name - 32 : *name, name + 1);
}

static const char *c_input_name(const char *name, int number) {
  static const char *const taken[] = {"let", "var", "fn", "in", "match", "true", "false", "null", "class", "interface", "try", "catch", "fail", "async", "await", "import", "export", "this", "super", NULL};
  if (!name) return text_format("%s%d", "input", number + 1);
  for (int i = 0; taken[i]; i++) if (!strcmp(name, taken[i])) return text_format("%s_", name);
  return name;
}

static bool c_is_function(const CT *t) { return t->kind == CT_FUNCTION || (t->kind == CT_POINTER && t->of->kind == CT_FUNCTION); }

// Can this struct be written with all its fields?
static bool c_can_show(CRecord *r);
static const char *c_field_type(const CT *t) {
  long long count = 1;
  const CT *item = t;
  while (item->kind == CT_ARRAY) count *= item->count, item = item->of;
  if (item != t) {
    if (count < 1) return NULL;
    int size = item->kind == CT_CHAR ? 1 : item->kind == CT_WIDE ? 2 : item->kind == CT_NUMBER ? item->size : 0;
    if (!size || count > 65536 / size) return NULL;
    if (item->kind == CT_NUMBER && !strcmp(item->name, "bool")) return NULL;
    if (item->kind == CT_NUMBER && size > 1) return text_format("[%s](%lld)", item->name, count);
    if (item->kind == CT_WIDE && t->of->kind == CT_ARRAY) return text_format("[uint16](%lld)", count);
    return t->of->kind == CT_ARRAY || item->kind == CT_NUMBER ? text_format("bytes(%lld)", count) : text_format("%s(%lld)", item->kind == CT_CHAR ? "string" : "string16", count);
  }
  if (t->kind == CT_CHAR) return "int8";
  if (t->kind == CT_WIDE) return "uint16";
  if (t->kind == CT_NUMBER) return t->name;
  if (t->kind == CT_STRUCT) return c_can_show(t->record) ? c_type_name(t->record) : NULL;
  if (t->kind != CT_POINTER) return NULL;
  if (t->of->kind == CT_CHAR && t->of->is_const) return "string?";
  if (t->of->kind == CT_WIDE && t->of->is_const) return "string16?";
  if (t->of->kind == CT_STRUCT && t->of->record->is_handle) return text_format("%s?", c_type_name(t->of->record));
  return "int64"; // an address that only C understands. 0 is NULL
}

static bool c_can_show(CRecord *r) {
  if (!r->is_known || r->is_odd || r->is_handle || r->is_busy || !r->count) return false;
  r->is_busy = true;
  bool can = true;
  for (int i = 0; can && i < r->count; i++) can = c_field_type(r->parts[i].type) != NULL;
  r->is_busy = false;
  return can;
}

static const char *c_call_type(const CT *t, const char **why) {
  const CT *f = t->kind == CT_POINTER ? t->of : t;
  Buf b = {0};
  if (f->more) return *why = "a function that C calls takes any number of inputs", NULL;
  buf_text(&b, "fn(");
  for (int i = 0; i < f->input_count; i++) {
    const CT *in = f->inputs[i].type;
    const char *type = NULL, *way = "";
    if (in->kind == CT_POINTER && in->of->kind == CT_CHAR) type = "string?";
    else if (in->kind == CT_POINTER && in->of->kind == CT_WIDE) type = "string16?";
    else if (in->kind == CT_POINTER && in->of->kind == CT_STRUCT) {
      if (c_can_show(in->of->record)) way = "in ", type = text_format("%s?", c_type_name(in->of->record));
      else type = in->of->record->is_handle ? text_format("%s?", c_type_name(in->of->record)) : "int64";
    } else if (in->kind == CT_POINTER || in->kind == CT_ARRAY) type = "int64";
    else if (in->kind != CT_FUNCTION) type = c_field_type(in);
    if (!type) return *why = "a function that C calls has an input that Asaan does not have", NULL;
    buf_format(&b, "%s%s%s: %s", i ? ", " : "", way, c_input_name(f->inputs[i].name, i), type);
  }
  buf_text(&b, ")");
  if (f->of->kind == CT_VOID) return b.data;
  const char *result = f->of->kind == CT_POINTER || f->of->kind == CT_STRUCT ? NULL : c_field_type(f->of);
  if (!result) return *why = "a function that C calls must give a pointer or a struct back", NULL;
  buf_format(&b, ": %s", result);
  return b.data;
}

// One input: `width: int32` or `out width: int32`.
static const char *c_input(const CPart *p, int number, bool calls_back, const char **why) {
  const char *name = c_input_name(p->name, number);
  const CT *t = p->type;
  if (c_is_function(t)) {
    const char *type = c_call_type(t, why);
    return type ? text_format("%s: %s", name, type) : NULL;
  }
  if (t->kind != CT_POINTER && t->kind != CT_ARRAY) {
    const char *type = c_field_type(t);
    if (!type) *why = "it takes something that Asaan does not have";
    return type ? text_format("%s: %s", name, type) : NULL;
  }
  const CT *of = t->of;
  bool is_byte = of->kind == CT_NUMBER && of->size == 1 && strcmp(of->name, "bool");
  if (of->kind == CT_VOID && !of->is_const && calls_back) return text_format("%s: int64", name); // what C gives back to the function that it calls
  if (of->kind == CT_CHAR && of->is_const) return text_format("%s: string", name);
  if (of->kind == CT_WIDE && of->is_const) return text_format("%s: string16", name);
  if (of->kind == CT_VOID || of->kind == CT_CHAR || of->kind == CT_WIDE || is_byte) return text_format("%s%s: bytes", of->is_const ? "" : "var ", name);
  if (of->kind == CT_NUMBER && (of->is_const || t->kind == CT_ARRAY) && strcmp(of->name, "bool")) return text_format("%s%s: [%s]", of->is_const ? "" : "var ", name, of->name);
  if (of->kind == CT_NUMBER) return text_format("%s %s: %s", of->is_const ? "in" : "out", name, of->name);
  if (of->kind == CT_STRUCT) {
    if (of->record->is_handle) return text_format("%s: %s", name, c_type_name(of->record));
    if (t->kind == CT_ARRAY) return *why = "it takes several structs in one place", NULL;
    if (c_can_show(of->record)) return text_format("%s %s: %s", of->is_const ? "in" : "var", name, c_type_name(of->record));
  }
  if (of->kind == CT_POINTER && of->of->kind == CT_STRUCT && of->of->record->is_handle) return text_format("out %s: %s?", name, c_type_name(of->of->record));
  if (of->kind == CT_POINTER && of->of->kind == CT_CHAR) return text_format("out %s: string?", name);
  return *why = "it takes a pointer to something that Asaan does not have", NULL;
}

static const char *c_answer(const CT *t, const char **why) {
  if (t->kind == CT_VOID) return "";
  const char *type = NULL;
  if (t->kind == CT_POINTER) {
    const CT *of = t->of;
    if (of->kind == CT_CHAR) type = "string?";
    else if (of->kind == CT_WIDE) type = "string16?";
    else if (of->kind == CT_STRUCT && of->record->is_handle) type = text_format("%s?", c_type_name(of->record));
    else return *why = "it gives an address back. When you know how long the data is, write bytes(size) as the result", NULL;
  } else if (t->kind != CT_FUNCTION) type = c_field_type(t);
  if (!type) return *why = "it gives something back that Asaan does not have", NULL;
  return text_format(": %s", type);
}

static bool c_has_word(const char *name, const char *word) {
  size_t n = strlen(word);
  for (; *name; name++) if (!strncasecmp(name, word, n)) return true;
  return false;
}

// A struct is a handle when its fields are not known, or when C makes it: then C also keeps it.
static void c_find_handles(void) {
  for (int i = 0; i < c_function_count; i++) {
    const CT *f = c_functions[i].type;
    if (f->of->kind == CT_POINTER && f->of->of->kind == CT_STRUCT) f->of->of->record->is_handle = true;
    for (int k = 0; k < f->input_count; k++) {
      const CT *t = f->inputs[k].type;
      if (t->kind != CT_POINTER) continue;
      if (t->of->kind == CT_STRUCT && (!t->of->record->is_known || t->of->record->is_odd)) t->of->record->is_handle = true;
      if (t->of->kind == CT_POINTER && t->of->of->kind == CT_STRUCT) t->of->of->record->is_handle = true;
    }
  }
  for (int i = 0; i < c_function_count; i++) { // a struct with something that cannot be written is one too
    const CT *f = c_functions[i].type;
    for (int k = 0; k < f->input_count; k++) {
      const CT *t = f->inputs[k].type;
      if (t->kind == CT_POINTER && t->of->kind == CT_STRUCT && !c_can_show(t->of->record)) t->of->record->is_handle = true;
    }
  }
  // shape_close(Shape *): only when there is exactly one such function
  static const char *const words[] = {"close", "free", "destroy", "delete", "release", "unload", "finalize", NULL};
  for (int i = 0; i < c_function_count; i++) {
    const CT *f = c_functions[i].type;
    if (f->input_count != 1 || f->more || f->inputs[0].type->kind != CT_POINTER || f->inputs[0].type->of->kind != CT_STRUCT) continue;
    CRecord *r = f->inputs[0].type->of->record;
    bool closes = false;
    for (int k = 0; words[k]; k++) closes |= c_has_word(c_functions[i].name, words[k]);
    if (closes && r->is_handle) r->closer = r->closer ? "" : c_functions[i].name;
  }
}

// The lines for the handles and structs that a type needs, before the functions.
static void c_show_records(const CT *t, Buf *handles, Buf *structs) {
  while (t->kind == CT_POINTER || t->kind == CT_ARRAY) t = t->of;
  if (t->kind == CT_FUNCTION) {
    c_show_records(t->of, handles, structs);
    for (int i = 0; i < t->input_count; i++) c_show_records(t->inputs[i].type, handles, structs);
    return;
  }
  if (t->kind != CT_STRUCT || t->record->is_shown) return;
  CRecord *r = t->record;
  if (!r->is_handle && !c_can_show(r)) return;
  r->is_shown = true;
  if (r->is_handle) {
    const char *why = NULL;
    bool closes = r->closer && *r->closer;
    for (int i = 0; closes && i < c_function_count; i++) if (!strcmp(c_functions[i].name, r->closer)) closes = c_answer(c_functions[i].type->of, &why) != NULL;
    buf_format(handles, "  handle %s%s%s\n", c_type_name(r), closes ? " closed by " : "", closes ? r->closer : "");
    return;
  }
  for (int i = 0; i < r->count; i++) c_show_records(r->parts[i].type, handles, structs);
  buf_format(structs, "  struct %s {\n", c_type_name(r));
  for (int i = 0; i < r->count; i++) buf_format(structs, "    %s: %s\n", c_input_name(r->parts[i].name, i), c_field_type(r->parts[i].type));
  buf_text(structs, "  }\n");
}

static int c_header(const char *path) {
  const char *full = is_full_path(path) ? path : text_format("%s/%s", current_folder(), path);
  if (!file_exists(full)) stop("There is no file ", path);
  const char *folder = new_temp_folder(), *made = text_format("%s/header.i", folder), *compiler = plain_name(find_c_compiler());
  const char *args[] = {compiler, "-std=gnu11", "-E", "-dD", "-o", "header.i", "-x", "c", plain_name(full), NULL};
  bool started = false;
  int result = run_gcc(args, folder, &started);
  int len = 0;
  const char *text = started && !result ? read_file(made, &len) : NULL;
  remove_file(made);
  remove_folder(folder);
  if (!started) stop("The C compiler could not start: ", compiler);
  if (!text) stop("The C compiler cannot read this file. Its message is above: ", path);
  c_read_tokens(text);
  while (c_peek()->kind) c_read_line();
  if (!c_function_count) stop("This file has no C functions: ", path);
  c_find_handles();

  Buf handles = {0}, structs = {0}, fns = {0}, left_out = {0};
  int used = 0;
  for (int i = 0; i < c_function_count; i++) {
    const CT *f = c_functions[i].type;
    const char *why = f->more ? "it takes any number of inputs" : NULL, *answer = why ? NULL : c_answer(f->of, &why);
    bool calls_back = false;
    for (int k = 0; k < f->input_count; k++) calls_back |= c_is_function(f->inputs[k].type);
    Buf line = {0};
    for (int k = 0; answer && k < f->input_count; k++) {
      const char *in = c_input(&f->inputs[k], k, calls_back, &why);
      if (!in) answer = NULL;
      else buf_format(&line, "%s%s", k ? ", " : "", in);
    }
    if (!answer) {
      buf_format(&left_out, "  // %s: %s\n", c_functions[i].name, why);
      continue;
    }
    c_show_records(f, &handles, &structs);
    buf_format(&fns, "  fn %s(%s)%s\n", c_functions[i].name, line.data ? line.data : "", answer);
    used++;
  }
  const char *name = path;
  for (const char *c = path; *c; c++) if (*c == '/' || *c == '\\' || *c == ':') name = c + 1;
  int stem = (int)strlen(name);
  for (int i = 0; name[i]; i++) if (name[i] == '.') stem = i;
  printf("// From %s, for %d of its %d functions. Look at each line before you use it, because a header does not say all:\n"
         "// - `out` gives a value back, and `var` also gives C the old one. The header has the same sign for both.\n"
         "// - `closed by` is only right when C makes a new one each time. When C keeps it, remove `closed by`.\n", name, used, c_function_count);
  if (c_constants.len) printf("%s\n", c_constants.data);
  printf("unsafe library \"./lib/%.*s.dll\" {\n%s%s%s%s}\n", stem, name, handles.data ? handles.data : "", structs.data ? structs.data : "", fns.data ? fns.data : "", left_out.data ? left_out.data : "");
  return 0;
}
