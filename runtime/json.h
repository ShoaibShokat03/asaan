// JSON: reads text into a tree, and writes text that is also safe inside an HTML <script>.
#ifndef AN_JSON_H
#define AN_JSON_H
#ifndef AN_ONE // runtime.h has no guard of its own
#include "runtime.h"
#endif
#include <limits.h>
#include <math.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Shared with http.h ----------

// Bytes that grow. After a failed add, `failed` stays true, so one check at the end is enough.
typedef struct { char *data; int64_t len, room; bool failed; } an_bytes;

// Room for `len` more bytes.
static bool an_grow_room(an_bytes *g, int64_t len) {
  if (g->failed) return false;
  if (len > g->room - g->len) {
    int64_t need, room = g->room ? g->room : 256;
    if (__builtin_add_overflow(g->len, len, &need) || need > INT64_MAX / 4) return !(g->failed = true);
    while (room < need) room *= 2;
    char *p = realloc(g->data, (size_t)room);
    if (!p) return !(g->failed = true);
    g->data = p;
    g->room = room;
  }
  return true;
}

static bool an_grow_add(an_bytes *g, const void *data, int64_t len) {
  if ((g->failed || len > g->room - g->len) && !an_grow_room(g, len)) return false;
  if (len) an_copy(g->data + g->len, data, (size_t)len);
  g->len += len;
  return true;
}

static void an_grow_free(an_bytes *g) {
  free(g->data);
  *g = (an_bytes){0};
}

// The size of the UTF-8 character at `text`, or 0 if it is not valid.
static int an_utf8_size(const char *text, int64_t left) {
  const unsigned char *s = (const unsigned char *)text;
  if (left < 1) return 0;
  if (s[0] < 0x80) return 1;
  int size = s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : s[0] >= 0xE0 && s[0] < 0xF0 ? 3 : s[0] >= 0xF0 && s[0] < 0xF5 ? 4 : 0;
  if (!size || left < size) return 0;
  for (int i = 1; i < size; i++)
    if ((s[i] & 0xC0) != 0x80) return 0;
  // Too long a form, half of a pair, or past the last character.
  if ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] > 0x9F) || (s[0] == 0xF0 && s[1] < 0x90) || (s[0] == 0xF4 && s[1] > 0x8F)) return 0;
  return size;
}

static bool an_utf8_ok(const char *s, int64_t len) {
  for (int64_t i = 0; i < len;) {
    if (len - i >= 8 && !(an_word(s + i) & 0x8080808080808080u)) { // eight plain letters
      i += 8;
      continue;
    }
    int size = an_utf8_size(s + i, len - i);
    if (!size) return false;
    i += size;
  }
  return true;
}

static int an_hex_digit(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// ---------- The tree ----------

typedef enum { AN_JSON_NULL, AN_JSON_BOOL, AN_JSON_INT, AN_JSON_FLOAT, AN_JSON_TEXT, AN_JSON_LIST, AN_JSON_OBJECT } an_json_kind;

typedef struct an_json an_json;
typedef struct an_json_field an_json_field;
struct an_json {
  an_json_kind kind;
  int count; // of items or fields
  union {
    an_json *items; // must be first: `{0}` only promises to clear the first one
    an_json_field *fields; // in the order they were written
    an_str *text; // for AN_JSON_FLOAT, the number as it was written, so that nothing is lost
    int64_t whole;
    bool yes;
  };
};
struct an_json_field {
  an_str *name;
  an_json value;
  int sorted; // fields[i].sorted is the field in place i when sorted by name
  int at;     // where the name was in the text
};

typedef struct { int64_t max_bytes; int max_depth, max_values; } an_json_limits;
static const an_json_limits an_json_normal = {16 << 20, 100, 1000000}; // for what others send
static const an_json_limits an_json_own = {INT_MAX, 100, 500000000}; // for a text that the program has already: `json.parse`, and what it saved itself

typedef struct { const char *reason; int line, column; } an_json_error;

static void an_json_free(an_json *v) {
  if (v->kind == AN_JSON_TEXT || v->kind == AN_JSON_FLOAT) an_release(v->text);
  if (v->kind == AN_JSON_LIST) {
    for (int i = 0; i < v->count; i++) an_json_free(&v->items[i]);
    free(v->items);
  }
  if (v->kind == AN_JSON_OBJECT) {
    for (int i = 0; i < v->count; i++) {
      an_release(v->fields[i].name);
      an_json_free(&v->fields[i].value);
    }
    free(v->fields);
  }
  *v = (an_json){0};
}

// ---------- Reading ----------

#define AN_JSON_MEMORY "There is not enough memory for this JSON"
#define AN_JSON_DEEPEST 1000 // reading, writing and freeing call themselves this many times

typedef struct {
  const char *start, *at, *end;
  const char *reason;
  int max_depth, values_left;
} an_json_reader;

static bool an_json_bad(an_json_reader *r, const char *at, const char *reason) {
  r->at = at;
  r->reason = reason;
  return false;
}

static void an_json_skip(an_json_reader *r) {
  while (r->at < r->end && (*r->at == ' ' || *r->at == '\t' || *r->at == '\n' || *r->at == '\r')) r->at++;
}

static bool an_json_next_is(an_json_reader *r, char c) {
  an_json_skip(r);
  if (r->at == r->end || *r->at != c) return false;
  r->at++;
  return true;
}

static bool an_json_expected(an_json_reader *r, const char *reason) {
  return an_json_bad(r, r->at, r->at == r->end ? "The JSON text ends too early" : reason);
}

static int an_json_hex4(const char *s, const char *end) {
  int n = 0;
  if (end - s < 4) return -1;
  for (int i = 0; i < 4; i++) {
    int d = an_hex_digit(s[i]);
    if (d < 0) return -1;
    n = n * 16 + d;
  }
  return n;
}

static int an_json_put_char(char *to, int c) {
  if (c < 0x80) return to[0] = (char)c, 1;
  if (c < 0x800) return to[0] = (char)(0xC0 | c >> 6), to[1] = (char)(0x80 | (c & 63)), 2;
  if (c < 0x10000) return to[0] = (char)(0xE0 | c >> 12), to[1] = (char)(0x80 | (c >> 6 & 63)), to[2] = (char)(0x80 | (c & 63)), 3;
  return to[0] = (char)(0xF0 | c >> 18), to[1] = (char)(0x80 | (c >> 12 & 63)), to[2] = (char)(0x80 | (c >> 6 & 63)), to[3] = (char)(0x80 | (c & 63)), 4;
}

// Reads the part after `\`. Gives the character, or -1 after an error.
static int an_json_escape(an_json_reader *r, const char **at) {
  static const char from[] = "\"\\/bfnrt", to[] = "\"\\/\b\f\n\r\t";
  const char *s = *at, *found;
  if (s + 1 >= r->end) return an_json_bad(r, r->end, "This text has no closing quote"), -1;
  if (s[1] != 'u') {
    if (!s[1] || !(found = strchr(from, s[1]))) return an_json_bad(r, s, "JSON does not have this \\ code"), -1;
    *at = s + 2;
    return to[found - from];
  }
  int c = an_json_hex4(s + 2, r->end);
  if (c < 0) return an_json_bad(r, s, "\\u needs 4 digits, from 0-9 and a-f"), -1;
  *at = s + 6;
  if (c < 0xD800 || c > 0xDFFF) return c;
  int low = c < 0xDC00 && r->end - s >= 12 && s[6] == '\\' && s[7] == 'u' ? an_json_hex4(s + 8, r->end) : -1;
  if (low < 0xDC00 || low > 0xDFFF) return an_json_bad(r, s, "This \\u code is only half of a character"), -1;
  *at = s + 12;
  return 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
}

// `at` is on the opening quote. The first pass checks and measures, the second one copies.
static bool an_json_read_text(an_json_reader *r, an_str **out) {
  const char *first = r->at + 1, *s = first;
  int64_t len = 0;
  char unused[4];
  for (;;) {
    if (s == r->end) return an_json_bad(r, s, "This text has no closing quote");
    if (*s == '"') break;
    if ((unsigned char)*s < 0x20) return an_json_bad(r, s, "Line breaks, tabs and control characters inside text must be written with \\");
    if ((unsigned char)*s < 0x80 && *s != '\\') {
      s++;
      len++;
    } else if (*s == '\\') {
      int c = an_json_escape(r, &s);
      if (c < 0) return false;
      len += an_json_put_char(unused, c);
    } else {
      int size = an_utf8_size(s, r->end - s);
      if (!size) return an_json_bad(r, s, "This is not valid UTF-8 text");
      s += size;
      len += size;
    }
  }
  an_str *text = an_new_text(len);
  char *to = text->data;
  if (s - first == len) memcpy(to, first, (size_t)len); // no escapes
  else for (s = first; *s != '"';) {
    if (*s == '\\') to += an_json_put_char(to, an_json_escape(r, &s));
    else *to++ = *s++;
  }
  r->at = s + 1;
  *out = text;
  return true;
}

static bool an_json_digits(const char **s, const char *end) {
  const char *first = *s;
  while (*s < end && **s >= '0' && **s <= '9') ++*s;
  return *s > first;
}

static bool an_json_read_number(an_json_reader *r, an_json *out) {
  const char *first = r->at, *s = first;
  bool minus = *s == '-', whole = true, fits = true;
  s += minus;
  const char *digits = s;
  if (!an_json_digits(&s, r->end)) return an_json_bad(r, s, "A number needs a digit here");
  if (*digits == '0' && s - digits > 1) return an_json_bad(r, digits, "A number cannot start with an extra 0");
  int64_t n = 0;
  for (const char *d = digits; d < s && fits; d++)
    fits = !__builtin_mul_overflow(n, 10, &n) && !(minus ? __builtin_sub_overflow(n, *d - '0', &n) : __builtin_add_overflow(n, *d - '0', &n));
  if (s < r->end && *s == '.') {
    whole = false;
    s++;
    if (!an_json_digits(&s, r->end)) return an_json_bad(r, s, "A number needs a digit after the point");
  }
  if (s < r->end && (*s == 'e' || *s == 'E')) {
    whole = false;
    s++;
    if (s < r->end && (*s == '+' || *s == '-')) s++;
    if (!an_json_digits(&s, r->end)) return an_json_bad(r, s, "A number needs a digit after `e`");
  }
  r->at = s;
  if (whole && fits) {
    out->kind = AN_JSON_INT;
    out->whole = n;
    return true;
  }
  char copy[1024];
  if (s - first >= (int64_t)sizeof copy) return an_json_bad(r, first, "This number has too many digits");
  memcpy(copy, first, (size_t)(s - first));
  copy[s - first] = 0;
  if (!isfinite(an_read_float(copy))) return an_json_bad(r, first, "This number is too big");
  out->text = an_from_c(copy);
  out->kind = AN_JSON_FLOAT;
  return true;
}

static int an_json_compare(const an_str *a, const char *b, int64_t len) {
  int c = memcmp(a->data, b, (size_t)(a->len < len ? a->len : len));
  return c ? c : (a->len > len) - (a->len < len);
}

// Sorting makes finding a name fast, and stays fast when someone picks the names to be slow.
static bool an_json_sort(an_json_reader *r, an_json *o) {
  int n = o->count, small[64], *all = small;
  an_json_field *f = o->fields;
  if (n > 32 && !(all = malloc((size_t)n * 2 * sizeof *all))) return an_json_bad(r, r->at, AN_JSON_MEMORY);
  int *from = all, *to = all + n;
  for (int i = 0; i < n; i++) from[i] = i;
  for (int64_t half = 1; half < n; half *= 2) {
    for (int64_t start = 0; start < n; start += 2 * half) {
      int64_t mid = start + half < n ? start + half : n, end = mid + half < n ? mid + half : n;
      for (int64_t a = start, b = mid, k = start; k < end; k++)
        to[k] = b == end || (a < mid && an_json_compare(f[from[a]].name, f[from[b]].name->data, f[from[b]].name->len) <= 0) ? from[a++] : from[b++];
    }
    int *t = from;
    from = to;
    to = t;
  }
  int again = -1;
  for (int i = 0; i < n; i++) {
    f[i].sorted = from[i];
    if (i && again < 0 && an_same(f[from[i - 1]].name, f[from[i]].name)) again = from[i];
  }
  if (all != small) free(all);
  return again < 0 || an_json_bad(r, r->start + f[again].at, "This name is already used in the same object");
}

// Makes room for one more. The room is always a power of two, so it does not need to be stored.
static bool an_json_room(an_json_reader *r, void **items, int count, size_t size) {
  if (count & (count - 1)) return true;
  void *p = realloc(*items, (count ? (size_t)count * 2 : 1) * size);
  if (!p) return an_json_bad(r, r->at, AN_JSON_MEMORY);
  *items = p;
  return true;
}

static bool an_json_read(an_json_reader *r, an_json *out, int depth);

static bool an_json_read_list(an_json_reader *r, an_json *out, int depth) {
  out->kind = AN_JSON_LIST;
  if (an_json_next_is(r, ']')) return true;
  for (;;) {
    void *items = out->items;
    if (!an_json_room(r, &items, out->count, sizeof *out->items)) return false;
    out->items = items;
    an_json *item = &out->items[out->count++];
    *item = (an_json){0};
    if (!an_json_read(r, item, depth + 1)) return false;
    if (an_json_next_is(r, ']')) return true;
    if (!an_json_next_is(r, ',')) return an_json_expected(r, "Expected `,` or `]` here");
  }
}

static bool an_json_read_object(an_json_reader *r, an_json *out, int depth) {
  out->kind = AN_JSON_OBJECT;
  if (an_json_next_is(r, '}')) return true;
  for (;;) {
    an_json_skip(r);
    if (r->at == r->end || *r->at != '"') return an_json_expected(r, "Expected a name in double quotes here");
    void *fields = out->fields;
    if (!an_json_room(r, &fields, out->count, sizeof *out->fields)) return false;
    out->fields = fields;
    an_json_field *f = &out->fields[out->count];
    *f = (an_json_field){.at = (int)(r->at - r->start)};
    if (!an_json_read_text(r, &f->name)) return false;
    out->count++;
    if (!an_json_next_is(r, ':')) return an_json_expected(r, "Expected `:` after the name");
    if (!an_json_read(r, &f->value, depth + 1)) return false;
    if (an_json_next_is(r, '}')) return an_json_sort(r, out);
    if (!an_json_next_is(r, ',')) return an_json_expected(r, "Expected `,` or `}` here");
  }
}

static bool an_json_word(an_json_reader *r, const char *word) {
  size_t len = strlen(word);
  if ((size_t)(r->end - r->at) < len || memcmp(r->at, word, len)) return false;
  r->at += len;
  return true;
}

static bool an_json_read(an_json_reader *r, an_json *out, int depth) {
  an_json_skip(r);
  if (r->at == r->end) return an_json_expected(r, "");
  if (--r->values_left < 0) return an_json_bad(r, r->at, "This JSON has too many values");
  char c = *r->at;
  if (c == '{' || c == '[') {
    if (depth > r->max_depth) return an_json_bad(r, r->at, "This JSON has too many levels inside each other");
    r->at++;
    return c == '{' ? an_json_read_object(r, out, depth) : an_json_read_list(r, out, depth);
  }
  if (c == '"') {
    if (!an_json_read_text(r, &out->text)) return false;
    out->kind = AN_JSON_TEXT;
    return true;
  }
  if (c == '-' || (c >= '0' && c <= '9')) return an_json_read_number(r, out);
  if (an_json_word(r, "null")) return true;
  if (an_json_word(r, "true") || an_json_word(r, "false")) {
    out->kind = AN_JSON_BOOL;
    out->yes = c == 't';
    return true;
  }
  return an_json_bad(r, r->at, "Expected a value here: text in double quotes, a number, true, false, null, [ or {");
}

// On success the caller must call an_json_free(out). On failure nothing is left to free.
// `limits` can be NULL for the normal ones.
static bool an_json_parse_bytes(const char *text, int64_t len, const an_json_limits *limits, an_json *out, an_json_error *error) {
  if (!limits) limits = &an_json_normal;
  *out = (an_json){0};
  *error = (an_json_error){0};
  if (len > limits->max_bytes || len > INT_MAX) {
    *error = (an_json_error){"This JSON text is too long", 1, 1};
    return false;
  }
  an_json_reader r = {.start = text, .at = text, .end = text + len, .values_left = limits->max_values};
  r.max_depth = limits->max_depth < AN_JSON_DEEPEST ? limits->max_depth : AN_JSON_DEEPEST;
  bool ok;
  if (len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) ok = an_json_bad(&r, text, "Remove the hidden mark (BOM) at the start of the text");
  else if ((ok = an_json_read(&r, out, 1))) {
    an_json_skip(&r);
    if (r.at < r.end) ok = an_json_bad(&r, r.at, "There is extra text after the end of the JSON");
  }
  if (ok) return true;
  an_json_free(out);
  *error = (an_json_error){r.reason, 1, 1};
  for (const char *s = text; s < r.at; s++) {
    if (*s == '\n') error->line++, error->column = 1;
    else if ((*s & 0xC0) != 0x80) error->column++; // counts characters, not bytes
  }
  return false;
}

static bool an_json_parse(const an_str *text, const an_json_limits *limits, an_json *out, an_json_error *error) {
  return an_json_parse_bytes(text->data, text->len, limits ? limits : &an_json_own, out, error);
}

static an_str *an_json_error_text(const an_json_error *e) {
  char b[256];
  snprintf(b, sizeof b, "Line %d, column %d: %s", e->line, e->column, e->reason);
  return an_from_c(b);
}

// ---------- Using the tree ----------

// What a value is, for messages like "`age` should be a whole number, but it is text".
static const char *an_json_kind_name(const an_json *v) {
  static const char *const names[] = {"null", "true or false", "a whole number", "a number", "text", "a list", "an object"};
  return names[v->kind];
}

// The field's value, or NULL. The value still belongs to the tree.
static const an_json *an_json_find(const an_json *o, const char *name, int64_t len) {
  if (o->kind != AN_JSON_OBJECT) return NULL;
  int low = 0, high = o->count - 1;
  while (low <= high) {
    int mid = low + (high - low) / 2;
    const an_json_field *f = &o->fields[o->fields[mid].sorted];
    int c = an_json_compare(f->name, name, len);
    if (!c) return &f->value;
    if (c < 0) low = mid + 1;
    else high = mid - 1;
  }
  return NULL;
}

// These give false when the value has another kind. Nothing is changed in secret.
static bool an_json_to_bool(const an_json *v, bool *out) { return v->kind == AN_JSON_BOOL && (*out = v->yes, true); }
static bool an_json_to_int(const an_json *v, int64_t *out) { return v->kind == AN_JSON_INT && (*out = v->whole, true); }
static bool an_json_to_text(const an_json *v, an_str **out) { return v->kind == AN_JSON_TEXT && (*out = an_keep(v->text), true); }

static bool an_json_to_float(const an_json *v, double *out) {
  if (v->kind == AN_JSON_INT) return *out = (double)v->whole, true;
  if (v->kind != AN_JSON_FLOAT) return false;
  char b[1024]; // the reader made sure that it fits
  memcpy(b, v->text->data, (size_t)v->text->len);
  b[v->text->len] = 0;
  *out = an_read_float(b);
  return true;
}

// Only -12.50 and the like: no spaces, no plus, no exponent and no extra zero at the start.
static bool an_json_plain_number(const an_str *s) {
  int64_t i = s->len && s->data[0] == '-', start = i;
  while (i < s->len && s->data[i] >= '0' && s->data[i] <= '9') i++;
  if (i == start || (s->data[start] == '0' && i > start + 1)) return false;
  if (i == s->len) return true;
  if (s->data[i++] != '.') return false;
  start = i;
  while (i < s->len && s->data[i] >= '0' && s->data[i] <= '9') i++;
  return i > start && i == s->len;
}

// Exact, or false: also when the number is too big or has more than 12 digits after the point.
// Asaan writes a decimal as text, because browsers make big JSON numbers inexact. Other programs
// may send a number, so both can be read.
static bool an_json_to_dec(const an_json *v, an_dec *out) {
  if (v->kind == AN_JSON_INT) return *out = (an_dec)v->whole * AN_ONE, true;
  if (v->kind != AN_JSON_FLOAT && !(v->kind == AN_JSON_TEXT && an_json_plain_number(v->text))) return false;
  const char *s = v->text->data, *end = s + v->text->len;
  bool minus = *s == '-', after = false;
  an_big n = 0;
  int64_t power = 12, zeros = 0;
  for (s += minus; s < end && *s != 'e' && *s != 'E'; s++) {
    if (*s == '.') { after = true; continue; }
    power -= after;
    if (*s == '0') { zeros++; continue; } // counted, so that zeros at the end do no harm
    for (zeros = n ? zeros + 1 : 1; zeros; zeros--)
      if (__builtin_mul_overflow(n, (an_big)10, &n)) return false;
    if (__builtin_add_overflow(n, (an_big)(*s - '0'), &n)) return false;
  }
  if (!n) return *out = 0, true;
  power += zeros;
  if (s < end) {
    bool down = *++s == '-';
    int64_t e = 0;
    for (s += *s == '-' || *s == '+'; s < end; s++)
      if (e < 100000) e = e * 10 + (*s - '0');
    power += down ? -e : e;
  }
  if (power < 0) return false;
  for (; power; power--)
    if (__builtin_mul_overflow(n, (an_big)10, &n)) return false;
  if (n >> 127) return false;
  *out = minus ? -(an_dec)n : (an_dec)n;
  return true;
}

// ---------- Writing ----------

// Start with `an_json_out o = {0}`, add values in order, and end with an_json_done.
typedef struct { an_bytes bytes; bool comma; const char *problem; } an_json_out;

static inline void an_json_put(an_json_out *o, const char *s) { an_grow_add(&o->bytes, s, (int64_t)strlen(s)); }

static void an_json_before(an_json_out *o) {
  if (o->comma) an_json_put(o, ",");
  o->comma = true;
}

static void an_json_quoted(an_json_out *o, const char *s, int64_t len) {
  int64_t from = 0;
  an_json_put(o, "\"");
  for (int64_t i = 0; i < len;) {
    unsigned char c = (unsigned char)s[i];
    if (c >= 0x20 && c < 0x7F && c != '"' && c != '\\' && c != '<' && c != '>' && c != '&') { i++; continue; }
    int size = an_utf8_size(s + i, len - i);
    if (!size) {
      if (!o->problem) o->problem = "This text is not valid UTF-8, so it cannot be written as JSON";
      return;
    }
    // Browsers look for tags inside scripts, and older ones treat U+2028 and U+2029 as line breaks.
    bool line = size == 3 && c == 0xE2 && (unsigned char)s[i + 1] == 0x80 && ((unsigned char)s[i + 2] & 0xFE) == 0xA8;
    if (line || c < 0x20 || c == 0x7F || strchr("\"\\<>&", c)) {
      char b[8] = {'\\', (char)c, 0};
      if (c == '\n') b[1] = 'n';
      else if (c == '\t') b[1] = 't';
      else if (c == '\r') b[1] = 'r';
      else if (c != '"' && c != '\\') snprintf(b, sizeof b, "\\u%04x", line ? 0x2028u + (s[i + 2] & 1) : c);
      an_grow_add(&o->bytes, s + from, i - from);
      an_json_put(o, b);
      from = i + size;
    }
    i += size;
  }
  an_grow_add(&o->bytes, s + from, len - from);
  an_json_put(o, "\"");
}

static void an_json_put_name(an_json_out *o, const char *name, int64_t len) {
  an_json_before(o);
  an_json_quoted(o, name, len);
  an_json_put(o, ":");
  o->comma = false;
}

static void an_json_open(an_json_out *o, char bracket) {
  an_json_before(o);
  an_grow_add(&o->bytes, &bracket, 1);
  o->comma = false;
}

static void an_json_close(an_json_out *o, char bracket) {
  an_grow_add(&o->bytes, &bracket, 1);
  o->comma = true;
}

static void an_json_put_text(an_json_out *o, const an_str *s) {
  an_json_before(o);
  an_json_quoted(o, s->data, s->len);
}

static void an_json_put_own(an_json_out *o, an_str *s) {
  an_json_before(o);
  an_grow_add(&o->bytes, s->data, s->len);
  an_release(s);
}

static void an_json_put_null(an_json_out *o) { an_json_before(o); an_json_put(o, "null"); }
static void an_json_put_bool(an_json_out *o, bool b) { an_json_before(o); an_json_put(o, b ? "true" : "false"); }
static void an_json_put_int(an_json_out *o, int64_t n) {
  char b[24];
  an_json_before(o);
  an_json_put(o, an_write_int(n, b));
}

static void an_json_put_dec(an_json_out *o, an_dec d) {
  an_str *s = an_text_dec(d);
  an_json_put_text(o, s);
  an_release(s);
}

static void an_json_put_float(an_json_out *o, double x) {
  char b[48];
  if (isfinite(x)) an_write_float(x, b), an_json_before(o), an_json_put(o, b);
  else if (!o->problem) o->problem = "JSON cannot hold a number that is infinite or not a number";
}

static void an_json_put_tree(an_json_out *o, const an_json *v) {
  switch (v->kind) {
    case AN_JSON_NULL: an_json_put_null(o); break;
    case AN_JSON_BOOL: an_json_put_bool(o, v->yes); break;
    case AN_JSON_INT: an_json_put_int(o, v->whole); break;
    case AN_JSON_FLOAT: an_json_put_own(o, an_keep(v->text)); break;
    case AN_JSON_TEXT: an_json_put_text(o, v->text); break;
    case AN_JSON_LIST:
      an_json_open(o, '[');
      for (int i = 0; i < v->count; i++) an_json_put_tree(o, &v->items[i]);
      an_json_close(o, ']');
      break;
    case AN_JSON_OBJECT:
      an_json_open(o, '{');
      for (int i = 0; i < v->count; i++) {
        an_json_put_name(o, v->fields[i].name->data, v->fields[i].name->len);
        an_json_put_tree(o, &v->fields[i].value);
      }
      an_json_close(o, '}');
  }
}

// Gives the text, or NULL and a reason. Frees everything else.
static an_str *an_json_done(an_json_out *o, const char **reason) {
  an_str *text = NULL;
  *reason = o->problem ? o->problem : o->bytes.failed ? AN_JSON_MEMORY : NULL;
  if (!*reason) {
    text = an_new_text(o->bytes.len);
    if (o->bytes.len) memcpy(text->data, o->bytes.data, (size_t)o->bytes.len);
  }
  an_grow_free(&o->bytes);
  *o = (an_json_out){0};
  return text;
}

static an_str *an_json_text(const an_json *v, const char **reason) {
  an_json_out o = {0};
  an_json_put_tree(&o, v);
  return an_json_done(&o, reason);
}

// json.shape<Bill>(): a JSON Schema as the AI services want it. Every field is needed, and one that may be missing can be null.
// The compiler refuses types that do not fit, see not_for_shape in check.c.
static void an_json_shape_word(an_json_out *o, const char *name, const char *value) {
  an_json_put_name(o, name, (int64_t)strlen(name));
  an_str *s = an_from_c(value);
  an_json_put_text(o, s);
  an_release(s);
}

static void an_json_shape_of(an_json_out *o, const an_type *t, bool maybe) {
  static const char *const names[] = {[AN_BOOL] = "boolean", [AN_INT] = "integer", [AN_FLOAT] = "number", [AN_DECIMAL] = "number", [AN_TIME] = "string", [AN_TEXT] = "string"};
  an_json_open(o, '{');
  if (maybe) {
    an_json_put_name(o, "anyOf", 5);
    an_json_open(o, '[');
    an_json_shape_of(o, t, false);
    an_json_open(o, '{');
    an_json_shape_word(o, "type", "null");
    an_json_close(o, '}');
    an_json_close(o, ']');
  } else if (t->kind <= AN_TEXT) {
    an_json_shape_word(o, "type", names[t->kind]);
    if (t->kind == AN_TIME) an_json_shape_word(o, "format", "date-time");
    if (t->rules) { // as words, because not every AI service knows `minimum` and `maxLength`
      an_str *low = t->rules->has_min ? an_text_dec(t->rules->min) : NULL, *high = t->rules->has_max ? an_text_dec(t->rules->max) : NULL;
      char b[200];
      snprintf(b, sizeof b, "%s%s%.*s%s%s%.*s%s", t->rules->email ? "an email address" : "", low ? t->rules->email ? ", at least " : "at least " : "", low ? (int)low->len : 0, low ? low->data : "",
        high ? low || t->rules->email ? ", " : "" : "", high ? "at most " : "", high ? (int)high->len : 0, high ? high->data : "", t->kind == AN_TEXT && (low || high) ? " letters" : "");
      an_json_shape_word(o, "description", b);
      if (low) an_release(low);
      if (high) an_release(high);
    }
  } else if (t->kind == AN_LIST) {
    an_json_shape_word(o, "type", "array");
    an_json_put_name(o, "items", 5);
    an_json_shape_of(o, t->item, t->item->maybe);
  } else if (t->kind == AN_ENUM) {
    an_json_shape_word(o, "type", "string");
    an_json_put_name(o, "enum", 4);
    an_json_open(o, '[');
    for (int i = 0; i < t->field_count; i++) {
      an_str *s = an_from_c(t->choices[i].name);
      an_json_put_text(o, s);
      an_release(s);
    }
    an_json_close(o, ']');
  } else {
    an_json_shape_word(o, "type", "object");
    an_json_put_name(o, "properties", 10);
    an_json_open(o, '{');
    for (int i = 0; i < t->field_count; i++) if (!t->fields[i].is_private) {
      an_json_put_name(o, t->fields[i].name, (int64_t)strlen(t->fields[i].name));
      an_json_shape_of(o, t->fields[i].type, t->fields[i].type->maybe);
    }
    an_json_close(o, '}');
    an_json_put_name(o, "required", 8);
    an_json_open(o, '[');
    for (int i = 0; i < t->field_count; i++) if (!t->fields[i].is_private) {
      an_str *s = an_from_c(t->fields[i].name);
      an_json_put_text(o, s);
      an_release(s);
    }
    an_json_close(o, ']');
    an_json_put_name(o, "additionalProperties", 20);
    an_json_put_bool(o, false);
  }
  an_json_close(o, '}');
}

static an_str *an_json_shape(const an_type *t) {
  an_json_out o = {0};
  const char *reason;
  an_json_shape_of(&o, t, t->maybe);
  an_str *text = an_json_done(&o, &reason);
  return text ? text : an_from_c("{}");
}

#pragma GCC diagnostic pop
#endif
