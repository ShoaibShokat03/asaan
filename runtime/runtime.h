// The runtime: code that is placed inside every finished program.
#ifndef AN_RUNTIME_H
#define AN_RUNTIME_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *an_file; // the name of the program's source file
static bool an_check_memory; // set by the compiler's own tests, to find memory that was never freed
static size_t an_root_limit = 10000; // how many objects wait before an_collect looks at them

// ---------- Stopping with an error ----------

static void *an_test_end[5]; // where to go on when a test stops
static bool an_in_test, an_test_stopped;
static void (*an_on_stop)(int line, const char *message); // the web server uses it to stop only one visit

static _Noreturn __attribute__((cold, noinline)) void an_stop(int line, const char *message) {
  if (an_in_test && line) {
    printf("  line %d: stopped with an error: %s\n", line, message);
    __builtin_longjmp(an_test_end, 1);
  }
  if (an_on_stop) an_on_stop(line, message);
  fflush(stdout);
  if (line) fprintf(stderr, "Error: %s\n  in %s, line %d\n", message, an_file, line);
  else fprintf(stderr, "Error: %s\n  in %s\n", message, an_file);
  exit(1);
}

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
__declspec(dllimport) int __stdcall SetConsoleOutputCP(unsigned);
__declspec(dllimport) unsigned __stdcall GetConsoleOutputCP(void);
__declspec(dllimport) int __stdcall SetThreadStackGuarantee(unsigned long *);
__declspec(dllimport) void *__stdcall SetUnhandledExceptionFilter(void *);
__declspec(dllimport) unsigned char __stdcall SystemFunction036(void *, unsigned long); // random bytes
static unsigned an_old_code_page;
static void an_restore_console(void) { if (an_old_code_page) SetConsoleOutputCP(an_old_code_page); }

static long __stdcall an_on_crash(void **info) {
  if (*(unsigned *)info[0] == 0xC00000FDu) an_stop(0, "A function called itself too many times");
  return 0;
}
#endif

static void an_start(const char *file) {
  an_file = file;
  an_check_memory = getenv("ASAAN_CHECK_MEMORY") != NULL;
  if (an_check_memory) an_root_limit = 20; // clean up often, to find mistakes sooner
#ifdef _WIN32
  unsigned long spare = 65536;
  SetThreadStackGuarantee(&spare);
  SetUnhandledExceptionFilter((void *)an_on_crash);
  _setmode(_fileno(stdout), _O_BINARY);
  _setmode(_fileno(stderr), _O_BINARY);
  an_old_code_page = GetConsoleOutputCP();
  SetConsoleOutputCP(65001);
  atexit(an_restore_console);
#endif
}

// ---------- Text ----------

typedef struct {
  int64_t count; // how many places use it; -1 for text written in the code
  int64_t len;
  char data[];
} an_str;

static int64_t an_live_texts;

static an_str *an_new_text(int64_t len) {
  an_str *s = malloc(sizeof(an_str) + (size_t)len);
  if (!s) an_stop(0, "The computer is out of memory");
  s->count = 1;
  s->len = len;
  an_live_texts++;
  return s;
}

static inline an_str *an_keep(an_str *s) {
  if (s && s->count > 0) s->count++;
  return s;
}

static inline void an_release(an_str *s) {
  if (s && s->count > 0 && --s->count == 0) {
    free(s);
    an_live_texts--;
  }
}

static bool an_same(const an_str *a, const an_str *b) { return a == b || (a && b && a->len == b->len && !memcmp(a->data, b->data, (size_t)a->len)); }

static an_str *an_from_c(const char *s) {
  size_t len = strlen(s);
  an_str *t = an_new_text((int64_t)len);
  memcpy(t->data, s, len);
  return t;
}

static an_str *an_join(int n, an_str **parts) {
  int64_t len = 0;
  for (int i = 0; i < n; i++)
    if (__builtin_add_overflow(len, parts[i]->len, &len) || len > INT64_MAX / 2) an_stop(0, "This text is too long");
  an_str *s = an_new_text(len);
  char *p = s->data;
  for (int i = 0; i < n; i++) {
    memcpy(p, parts[i]->data, (size_t)parts[i]->len);
    p += parts[i]->len;
  }
  return s;
}

static void an_print(const an_str *s) {
  fwrite(s->data, 1, (size_t)s->len, stdout);
  putchar('\n');
}

// ---------- Numbers ----------

typedef __int128 an_dec; // a decimal is stored as a whole number, times 10^12
typedef unsigned __int128 an_big;
#define AN_ONE 1000000000000
#define AN_DEC(high, low) ((an_dec)(((an_big)(uint64_t)(high) << 64) | (uint64_t)(low)))
#define AN_TOO_BIG "The result is too big for `int`"
#define AN_DEC_TOO_BIG "The result is too big for `decimal`"
#define AN_ZERO "Cannot divide by zero"

#define AN_CHECKED(name, type, builtin, message)                      \
  static inline type name(type a, type b, int line) {                 \
    type r;                                                           \
    if (__builtin_expect(builtin(a, b, &r), 0)) an_stop(line, message); \
    return r;                                                         \
  }
AN_CHECKED(an_add_int, int64_t, __builtin_add_overflow, AN_TOO_BIG)
AN_CHECKED(an_sub_int, int64_t, __builtin_sub_overflow, AN_TOO_BIG)
AN_CHECKED(an_mul_int, int64_t, __builtin_mul_overflow, AN_TOO_BIG)
AN_CHECKED(an_add_dec, an_dec, __builtin_add_overflow, AN_DEC_TOO_BIG)
AN_CHECKED(an_sub_dec, an_dec, __builtin_sub_overflow, AN_DEC_TOO_BIG)

static inline int64_t an_div(int64_t a, int64_t b, int line) {
  if (!b) an_stop(line, AN_ZERO);
  if (b == -1) return an_sub_int(0, a, line);
  return a / b;
}

static inline int64_t an_rest_int(int64_t a, int64_t b, int line) {
  if (!b) an_stop(line, AN_ZERO);
  return b == -1 ? 0 : a % b;
}

// Too big, or not a number at all.
static inline double an_real(double x, int line) {
  if (__builtin_expect(!(x - x == 0), 0)) an_stop(line, "The result is too big for `float`");
  return x;
}
static inline double an_add_float(double a, double b, int line) { return an_real(a + b, line); }
static inline double an_sub_float(double a, double b, int line) { return an_real(a - b, line); }
static inline double an_mul_float(double a, double b, int line) { return an_real(a * b, line); }

static inline double an_divide_float(double a, double b, int line) {
  if (b == 0) an_stop(line, AN_ZERO);
  return an_real(a / b, line);
}

static an_big an_size(an_dec a) { return a < 0 ? -(an_big)a : (an_big)a; }

static an_dec an_with_sign(an_big size, bool minus, int line) {
  if (size >> 127) an_stop(line, AN_DEC_TOO_BIG);
  return minus ? -(an_dec)size : (an_dec)size;
}

// Rounds to the nearest. An exact half goes to the even digit, as banks do.
static an_big an_round(an_big whole, an_big rest, an_big by) {
  an_big left = by - rest;
  return whole + (rest > left || (rest == left && (whole & 1)));
}

// Multiplies into four 64-bit pieces, lowest first.
static void an_wide_mul(an_big a, an_big b, uint64_t r[4]) {
  uint64_t x[2] = {(uint64_t)a, (uint64_t)(a >> 64)}, y[2] = {(uint64_t)b, (uint64_t)(b >> 64)};
  memset(r, 0, 32);
  for (int i = 0; i < 2; i++) {
    uint64_t carry = 0;
    for (int k = 0; k < 2; k++) {
      an_big t = (an_big)x[i] * y[k] + r[i + k] + carry;
      r[i + k] = (uint64_t)t;
      carry = (uint64_t)(t >> 64);
    }
    r[i + 2] = carry;
  }
}

static an_dec an_mul_dec(an_dec a, an_dec b, int line) {
  bool minus = (a < 0) != (b < 0);
  an_big x = an_size(a), y = an_size(b), small;
  if (!__builtin_mul_overflow(x, y, &small)) return an_with_sign(an_round(small / AN_ONE, small % AN_ONE, AN_ONE), minus, line);
  uint64_t r[4], rest = 0;
  an_wide_mul(x, y, r);
  for (int i = 3; i >= 0; i--) {
    an_big t = ((an_big)rest << 64) | r[i];
    r[i] = (uint64_t)(t / AN_ONE);
    rest = (uint64_t)(t % AN_ONE);
  }
  if (r[3] || r[2] || r[1] >> 63) an_stop(line, AN_DEC_TOO_BIG);
  return an_with_sign(an_round(((an_big)r[1] << 64) | r[0], rest, AN_ONE), minus, line);
}

static an_dec an_divide_dec(an_dec a, an_dec b, int line) {
  if (!b) an_stop(line, AN_ZERO);
  bool minus = (a < 0) != (b < 0);
  an_big x = an_size(a), y = an_size(b), small;
  if (!__builtin_mul_overflow(x, (an_big)AN_ONE, &small)) return an_with_sign(an_round(small / y, small % y, y), minus, line);
  uint64_t r[4];
  an_wide_mul(x, AN_ONE, r);
  an_big whole = 0, rest = 0;
  for (int bit = 255; bit >= 0; bit--) {
    if (whole >> 126) an_stop(line, AN_DEC_TOO_BIG);
    rest = rest << 1 | (r[bit / 64] >> (bit % 64) & 1);
    whole <<= 1;
    if (rest >= y) rest -= y, whole |= 1;
  }
  return an_with_sign(an_round(whole, rest, y), minus, line);
}

// ---------- What a value looks like ----------
// The compiler writes one an_type for each type that a program uses.

typedef enum { AN_BOOL, AN_INT, AN_FLOAT, AN_DECIMAL, AN_TEXT, AN_LIST, AN_MAP, AN_OBJECT, AN_ENUM, AN_FN, AN_KINDS } an_kind;

typedef struct an_type an_type;

typedef struct {
  const char *name;
  const an_type *type;
  size_t offset;
  bool is_private; // never sent to a visitor
} an_field;

typedef struct {
  const char *name;
  int field_count;
  const an_field *fields;
} an_choice;

struct an_type {
  const char *name;
  an_kind kind;
  bool maybe; // can be null. Counted values use NULL. Others are {bool has; value v;}
  bool loops; // a value of this type can lead back to itself
  int id;     // of a class
  size_t size;
  const an_type *key, *item;
  int field_count; // of a class, or what a short function remembers
  const an_field *fields;
  const an_choice *choices;
};

typedef struct { bool has; bool v; } an_maybe_bool;
typedef struct { bool has; int64_t v; } an_maybe_int;
typedef struct { bool has; double v; } an_maybe_float;
typedef struct { bool has; an_dec v; } an_maybe_dec;

// Everything that is counted, except text, starts with this.
typedef struct an_head {
  int64_t count; // how many places use it; -1 for values that always exist
  const an_type *type;
  struct an_head *next; // while waiting to be freed
  int color;            // for an_collect
  bool listed;          // is in an_roots
} an_head;

typedef struct {
  an_head head;
  int64_t len, cap;
  char *data;
} an_list;

typedef union { int64_t i; an_str *s; an_head *h; } an_key; // `h` for a choice without data

// Keeps the order in which keys were added. `places` finds a key fast.
typedef struct {
  an_head head;
  int64_t len, used, cap; // `used` also counts removed items
  uint64_t *hashes;       // 0 for a removed item
  an_key *keys;
  char *values;
  uint32_t *places;       // twice as many as `cap`. Item number + 1, or 0
} an_map;

typedef struct {
  an_head head;
  int64_t choice;
} an_enum;

typedef struct {
  an_head head;
  void *code;
} an_fn;

static const an_type an_plain_fn = {.name = "fn", .kind = AN_FN, .size = sizeof(void *)};
static int64_t an_live[AN_KINDS];

static void *an_get(size_t size) {
  void *p = calloc(1, size ? size : 1);
  if (!p) an_stop(0, "The computer is out of memory");
  return p;
}

static void *an_grow(void *old, size_t count, size_t size) {
  size_t bytes;
  void *p = __builtin_mul_overflow(count, size, &bytes) ? NULL : realloc(old, bytes ? bytes : 1);
  if (!p) an_stop(0, "The computer is out of memory");
  return p;
}

static void *an_new(const an_type *type, size_t size) {
  an_head *h = an_get(size);
  h->count = 1;
  h->type = type;
  an_live[type->kind]++;
  return h;
}

static inline void *an_share(void *p) {
  an_head *h = p;
  if (h && h->count > 0) h->count++;
  return p;
}

// Calls `each` for every place inside `h` that holds a counted value.
static void an_visit(an_head *h, void (*each)(const an_type *, void *)) {
  const an_type *t = h->type;
  const an_field *fields = t->fields;
  int count = t->field_count;
  if (t->kind == AN_LIST) {
    an_list *l = (an_list *)h;
    if (t->item->kind >= AN_TEXT)
      for (int64_t i = 0; i < l->len; i++) each(t->item, l->data + (size_t)i * sizeof(void *));
    return;
  }
  if (t->kind == AN_MAP) {
    an_map *m = (an_map *)h;
    for (int64_t i = 0; i < m->used; i++) {
      if (!m->hashes[i]) continue;
      if (t->key->kind == AN_TEXT) each(t->key, &m->keys[i].s);
      if (t->item->kind >= AN_TEXT) each(t->item, m->values + (size_t)i * sizeof(void *));
    }
    return;
  }
  if (t->kind == AN_ENUM) {
    const an_choice *c = &t->choices[((an_enum *)h)->choice];
    fields = c->fields;
    count = c->field_count;
  }
  for (int i = 0; i < count; i++)
    if (fields[i].type->kind >= AN_TEXT) each(fields[i].type, (char *)h + fields[i].offset);
}

static void an_free_parts(an_head *h) {
  an_live[h->type->kind]--;
  if (h->type->kind == AN_LIST) free(((an_list *)h)->data);
  if (h->type->kind == AN_MAP) {
    an_map *m = (an_map *)h;
    free(m->hashes);
    free(m->keys);
    free(m->values);
    free(m->places);
  }
}

// ---------- Freeing ----------
// Objects that lose their last user wait in an_pending, so that a very long chain of objects
// does not need a very deep stack.
//
// Objects that point to each other never lose their last user. An object that lost a user but
// still has others may be part of such a group, so it goes in an_roots. When that is full,
// an_collect takes away the counts that come from inside each group. If nothing is left, nobody
// outside uses the group. (This is "trial deletion", by Bacon and Rajan. PHP does the same.)

enum { AN_NORMAL, AN_GRAY, AN_WHITE, AN_GARBAGE };

typedef struct {
  an_head **items;
  size_t count, cap;
} an_stack;

static an_stack an_roots, an_work, an_garbage;
static an_head *an_pending;
static bool an_freeing;
static size_t an_seen; // how many objects the last an_collect looked at

static void an_push(an_stack *s, an_head *h) {
  if (s->count == s->cap) {
    s->cap = s->cap ? s->cap * 2 : 256;
    s->items = an_grow(s->items, s->cap, sizeof *s->items);
  }
  s->items[s->count++] = h;
}

static void an_lose(an_head *h) {
  if (!h || h->count < 0) return;
  if (--h->count == 0) {
    h->next = an_pending;
    an_pending = h;
  } else if (h->type->loops && !h->listed) {
    h->listed = true;
    an_push(&an_roots, h);
  }
}

static void an_lose_part(const an_type *t, void *place) {
  if (t->kind == AN_TEXT) an_release(*(void **)place);
  else an_lose(*(void **)place);
}

static void an_keep_part(const an_type *t, void *place) {
  if (t->kind == AN_TEXT) an_keep(*(void **)place);
  else an_share(*(void **)place);
}

static void an_free_pending(void) {
  while (an_pending) {
    an_head *h = an_pending;
    an_pending = h->next;
    an_visit(h, an_lose_part);
    an_free_parts(h);
    if (!h->listed) free(h); // an_collect frees the others
  }
}

static an_head *an_loop_part(const an_type *t, void *place) {
  an_head *h = t->kind == AN_TEXT ? NULL : *(void **)place;
  return h && h->count >= 0 && h->type->loops ? h : NULL;
}

static void an_make_gray(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (!h) return;
  h->count--;
  if (h->color != AN_GRAY) h->color = AN_GRAY, an_seen++, an_push(&an_work, h);
}

static void an_make_normal(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (!h) return;
  h->count++;
  if (h->color != AN_NORMAL) h->color = AN_NORMAL, an_push(&an_work, h);
}

static void an_look_later(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (h && h->color == AN_GRAY) an_push(&an_work, h);
}

static void an_find_garbage(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (h && h->color == AN_WHITE) h->color = AN_GARBAGE, an_push(&an_garbage, h);
}

// The parts that can lead back were already counted down.
static void an_lose_outside_part(const an_type *t, void *place) {
  if (!an_loop_part(t, place)) an_lose_part(t, place);
}

static __attribute__((noinline)) void an_collect(void) {
  an_freeing = true;
  an_seen = 0;
  size_t n = 0;
  for (size_t i = 0; i < an_roots.count; i++) {
    an_head *h = an_roots.items[i];
    if (h->count) an_roots.items[n++] = h;
    else free(h);
  }
  an_roots.count = n;
  for (size_t i = 0; i < n; i++) {
    if (an_roots.items[i]->color == AN_GRAY) continue;
    an_roots.items[i]->color = AN_GRAY;
    an_seen++;
    an_push(&an_work, an_roots.items[i]);
    while (an_work.count) an_visit(an_work.items[--an_work.count], an_make_gray);
  }
  for (size_t i = 0; i < n; i++) {
    an_push(&an_work, an_roots.items[i]);
    while (an_work.count) {
      an_head *h = an_work.items[--an_work.count];
      if (h->color != AN_GRAY) continue;
      if (!h->count) {
        h->color = AN_WHITE;
        an_visit(h, an_look_later);
        continue;
      }
      // Something outside uses it, so everything it leads to stays.
      size_t start = an_work.count;
      h->color = AN_NORMAL;
      an_push(&an_work, h);
      while (an_work.count > start) an_visit(an_work.items[--an_work.count], an_make_normal);
    }
  }
  for (size_t i = 0; i < n; i++) {
    an_head *h = an_roots.items[i];
    h->listed = false;
    if (h->color == AN_WHITE) h->color = AN_GARBAGE, an_push(&an_garbage, h);
  }
  an_roots.count = 0;
  for (size_t i = 0; i < an_garbage.count; i++) an_visit(an_garbage.items[i], an_find_garbage);
  size_t found = an_garbage.count;
  for (size_t i = 0; i < found; i++) an_visit(an_garbage.items[i], an_lose_outside_part);
  for (size_t i = 0; i < found; i++) {
    an_free_parts(an_garbage.items[i]);
    free(an_garbage.items[i]);
  }
  an_garbage.count = 0;
  an_free_pending();
  an_freeing = false;
  // Waits longer when many objects stay, so the work never grows faster than the program's own.
  size_t stay = (an_seen - found) / (an_check_memory ? 10 : 1), least = an_check_memory ? 20 : 10000;
  an_root_limit = stay > least ? stay : least;
}

static __attribute__((noinline)) void an_drop_more(an_head *h) {
  h->count++;
  an_lose(h);
  if (an_freeing) return;
  an_freeing = true;
  an_free_pending();
  an_freeing = false;
  if (an_roots.count >= an_root_limit) an_collect();
}

static inline void an_drop(void *p) {
  an_head *h = p;
  if (!h || h->count < 0) return;
  if (--h->count && !h->type->loops) return;
  an_drop_more(h);
}

// Used for every counted variable: C calls these when the variable goes away.
static inline void an_end_text(void *variable) { an_release(*(void **)variable); }
static inline void an_end(void *variable) { an_drop(*(void **)variable); }
#define AN_TEXT_NAME __attribute__((cleanup(an_end_text)))
#define AN_NAME __attribute__((cleanup(an_end)))

// ---------- Errors that a program handles ----------

static an_str *an_failure; // the message, until something handles it
static bool an_failure_public;
static int an_failure_line;

static void an_fail(an_str *message, bool is_public, int line) {
  an_failure = message;
  an_failure_public = is_public;
  an_failure_line = line;
}

static an_str *an_take_failure(void) {
  an_str *s = an_failure;
  an_failure = NULL;
  return s;
}

static an_str *an_failure_kind(void) { return an_from_c(an_failure_public ? "PublicError" : "Error"); }

static void an_end_main(void) {
  if (!an_failure) return;
  fflush(stdout);
  fprintf(stderr, "Error: %.*s\n  in %s, line %d\n", (int)an_failure->len, an_failure->data, an_file, an_failure_line);
  exit(1);
}

// ---------- Numbers to text ----------

static an_str *an_text_bool(bool b) { return an_from_c(b ? "true" : "false"); }

static an_str *an_text_int(int64_t n) {
  char b[24], *p = b + sizeof b - 1;
  uint64_t u = n < 0 ? -(uint64_t)n : (uint64_t)n;
  *p = 0;
  do *--p = (char)('0' + u % 10); while (u /= 10);
  if (n < 0) *--p = '-';
  return an_from_c(p);
}

// The shortest text that reads back as the same number, written as JavaScript does.
// The shortest digits that read back as the same float, without its sign. Gives how many.
static int an_digits(double x, char digits[20], int *before) {
  char b[40];
  // Very small numbers have fewer digits, so all lengths are tried.
  for (int count = x > -1e-300 && x < 1e-300 ? 1 : 15; count <= 17; count++) {
    snprintf(b, sizeof b, "%.*e", count - 1, x < 0 ? -x : x);
    if (strtod(b, NULL) == (x < 0 ? -x : x)) break;
  }
  int n = 0;
  *before = atoi(strchr(b, 'e') + 1) + 1;
  for (char *c = b; *c != 'e'; c++)
    if (*c != '.') digits[n++] = *c;
  while (n > 1 && digits[n - 1] == '0') n--;
  return n;
}

static an_str *an_text_float(double x) {
  char digits[20], out[48], *p = out;
  if (x == 0) return an_from_c("0"); // no "-0"
  int before, n = an_digits(x, digits, &before); // digits before the point
  if (x < 0) *p++ = '-';
  if (before > 21 || before < -5) {
    *p++ = digits[0];
    if (n > 1) *p++ = '.';
    for (int i = 1; i < n; i++) *p++ = digits[i];
    snprintf(p, 8, "e%+d", before - 1);
    return an_from_c(out);
  }
  if (before <= 0) *p++ = '0', *p++ = '.';
  for (int i = before; i < 0; i++) *p++ = '0';
  for (int i = 0; i < n || i < before; i++) {
    if (i && i == before) *p++ = '.';
    *p++ = i < n ? digits[i] : '0';
  }
  *p = 0;
  return an_from_c(out);
}

static an_str *an_text_dec(an_dec d) {
  char b[48], *p = b + sizeof b - 1;
  an_big size = an_size(d);
  uint64_t after = (uint64_t)(size % AN_ONE);
  size /= AN_ONE;
  *p = 0;
  if (after) {
    int digits = 12;
    while (after % 10 == 0) after /= 10, digits--;
    for (; digits; digits--, after /= 10) *--p = (char)('0' + after % 10);
    *--p = '.';
  }
  do *--p = (char)('0' + (int)(size % 10)); while (size /= 10);
  if (d < 0) *--p = '-';
  return an_from_c(p);
}

// ---------- Changing number types ----------

static inline double an_int_to_float(int64_t n, int line) { (void)line; return (double)n; }
static inline an_dec an_int_to_dec(int64_t n, int line) { (void)line; return (an_dec)n * AN_ONE; }

static int64_t an_float_to_int(double x, int line) {
  if (!(x >= -9223372036854775808.0 && x < 9223372036854775808.0)) an_stop(line, AN_TOO_BIG);
  return (int64_t)x;
}

static int64_t an_dec_to_int(an_dec d, int line) {
  d /= AN_ONE;
  if (d < INT64_MIN || d > INT64_MAX) an_stop(line, AN_TOO_BIG);
  return (int64_t)d;
}

static double an_dec_to_float(an_dec d, int line) {
  (void)line;
  an_str *s = an_text_dec(d);
  char b[48];
  memcpy(b, s->data, (size_t)s->len);
  b[s->len] = 0;
  an_release(s);
  return strtod(b, NULL);
}

static an_dec an_float_to_dec(double x, int line) {
  if (!(x > -3e26 && x < 3e26)) an_stop(line, AN_DEC_TOO_BIG); // an_with_sign checks the exact limit
  if (x == 0) return 0;
  // From the shortest digits, so that 0.1 stays exactly 0.1.
  char digits[20];
  int before, count = an_digits(x, digits, &before), keep = before + 12;
  an_big n = 0;
  for (int i = 0; i < keep; i++) n = n * 10 + (unsigned)(i < count ? digits[i] - '0' : 0);
  if (keep >= 0 && keep < count && digits[keep] >= '5') n++;
  return an_with_sign(n, x < 0, line);
}

// ---------- Text from any value ----------

typedef struct {
  char *data;
  int64_t len, cap;
} an_buf;

static void an_put(an_buf *b, const char *s, int64_t len) {
  if (b->cap - b->len < len || !b->data) {
    if (len > INT64_MAX / 4 - b->len) an_stop(0, "This text is too long");
    b->cap = (b->len + len) * 2 + 16;
    b->data = an_grow(b->data, (size_t)b->cap, 1);
  }
  memcpy(b->data + b->len, s, (size_t)len);
  b->len += len;
}

static void an_put_c(an_buf *b, const char *s) { an_put(b, s, (int64_t)strlen(s)); }

static an_str *an_buf_text(an_buf *b) {
  an_str *s = an_new_text(b->len);
  if (b->len) memcpy(s->data, b->data, (size_t)b->len);
  free(b->data);
  return s;
}

static void an_put_quoted(an_buf *b, const an_str *s) {
  an_put(b, "\"", 1);
  for (int64_t i = 0; i < s->len; i++) {
    char c = s->data[i];
    if (c == '"') an_put(b, "\\\"", 2);
    else if (c == '\\') an_put(b, "\\\\", 2);
    else if (c == '\n') an_put(b, "\\n", 2);
    else if (c == '\r') an_put(b, "\\r", 2);
    else if (c == '\t') an_put(b, "\\t", 2);
    else an_put(b, &c, 1);
  }
  an_put(b, "\"", 1);
}

static bool an_is_null(const an_type *t, const void *place) {
  return t->kind >= AN_TEXT ? !*(void *const *)place : t->maybe && !*(const bool *)place;
}

// Where the value itself is, for a value that may be null.
static const void *an_inside(const an_type *t, const void *place) {
  if (!t->maybe || t->kind >= AN_TEXT) return place;
  size_t offset = t->kind == AN_BOOL ? offsetof(an_maybe_bool, v) : t->kind == AN_DECIMAL ? offsetof(an_maybe_dec, v) : offsetof(an_maybe_int, v);
  return (const char *)place + offset;
}

static void an_put_value(an_buf *b, const an_type *t, const void *place) {
  an_str *text = NULL;
  if (an_is_null(t, place)) {
    an_put_c(b, "null");
    return;
  }
  place = an_inside(t, place);
  const void *p = t->kind >= AN_TEXT ? *(void *const *)place : NULL;
  switch (t->kind) {
    case AN_BOOL: text = an_text_bool(*(const bool *)place); break;
    case AN_INT: text = an_text_int(*(const int64_t *)place); break;
    case AN_FLOAT: text = an_text_float(*(const double *)place); break;
    case AN_DECIMAL: text = an_text_dec(*(const an_dec *)place); break;
    case AN_TEXT: an_put_quoted(b, p); return;
    case AN_LIST: {
      const an_list *l = p;
      an_put_c(b, "[");
      for (int64_t i = 0; i < l->len; i++) {
        if (i) an_put_c(b, ", ");
        an_put_value(b, t->item, l->data + (size_t)i * t->item->size);
      }
      an_put_c(b, "]");
      return;
    }
    case AN_MAP: {
      const an_map *m = p;
      an_put_c(b, "{");
      for (int64_t i = 0, shown = 0; i < m->used; i++) {
        if (!m->hashes[i]) continue;
        if (shown++) an_put_c(b, ", ");
        an_put_value(b, t->key, &m->keys[i]);
        an_put_c(b, ": ");
        an_put_value(b, t->item, m->values + (size_t)i * t->item->size);
      }
      an_put_c(b, "}");
      return;
    }
    case AN_ENUM: {
      const an_enum *e = p;
      const an_choice *c = &t->choices[e->choice];
      an_put_c(b, c->name);
      for (int i = 0; i < c->field_count; i++) {
        an_put_c(b, i ? ", " : "(");
        an_put_value(b, c->fields[i].type, (const char *)e + c->fields[i].offset);
      }
      if (c->field_count) an_put_c(b, ")");
      return;
    }
    case AN_OBJECT: an_put_c(b, ((const an_head *)p)->type->name); return;
    default: an_put_c(b, "function"); return;
  }
  an_put(b, text->data, text->len);
  an_release(text);
}

static an_str *an_text_of(const an_type *t, const void *place) {
  an_buf b = {0};
  an_put_value(&b, t, place);
  return an_buf_text(&b);
}

// ---------- Comparing any two values ----------

static int64_t an_find_key(const an_map *m, an_key key);

static bool an_equal(const an_type *t, const void *a, const void *b) {
  bool no_a = an_is_null(t, a), no_b = an_is_null(t, b);
  if (no_a || no_b) return no_a && no_b;
  a = an_inside(t, a);
  b = an_inside(t, b);
  if (t->kind >= AN_TEXT) {
    a = *(void *const *)a;
    b = *(void *const *)b;
  }
  switch (t->kind) {
    case AN_BOOL: return *(const bool *)a == *(const bool *)b;
    case AN_INT: return *(const int64_t *)a == *(const int64_t *)b;
    case AN_FLOAT: return *(const double *)a == *(const double *)b;
    case AN_DECIMAL: return *(const an_dec *)a == *(const an_dec *)b;
    case AN_TEXT: return an_same(a, b);
    case AN_LIST: {
      const an_list *x = a, *y = b;
      if (x == y) return true;
      if (x->len != y->len) return false;
      for (size_t i = 0, size = t->item->size; i < (size_t)x->len; i++)
        if (!an_equal(t->item, x->data + i * size, y->data + i * size)) return false;
      return true;
    }
    case AN_MAP: {
      const an_map *x = a, *y = b;
      if (x == y) return true;
      if (x->len != y->len) return false;
      for (size_t i = 0, size = t->item->size; i < (size_t)x->used; i++) {
        if (!x->hashes[i]) continue;
        int64_t k = an_find_key(y, x->keys[i]);
        if (k < 0 || !an_equal(t->item, x->values + i * size, y->values + (size_t)k * size)) return false;
      }
      return true;
    }
    case AN_ENUM: {
      const an_enum *x = a, *y = b;
      if (x == y) return true;
      if (x->choice != y->choice) return false;
      const an_choice *c = &t->choices[x->choice];
      for (int i = 0; i < c->field_count; i++)
        if (!an_equal(c->fields[i].type, (const char *)x + c->fields[i].offset, (const char *)y + c->fields[i].offset)) return false;
      return true;
    }
    default: return a == b;
  }
}

// ---------- Lists ----------

static an_list *an_new_list(const an_type *type, int64_t cap) {
  an_list *l = an_new(type, sizeof *l);
  if (cap) l->data = an_grow(NULL, (size_t)cap, type->item->size);
  l->cap = cap;
  return l;
}

// The new list takes over the items.
static an_list *an_list_of(const an_type *type, int64_t len, const void *items) {
  an_list *l = an_new_list(type, len);
  if (len) memcpy(l->data, items, (size_t)len * type->item->size);
  l->len = len;
  return l;
}

// Makes a real copy when someone else uses the same list.
static __attribute__((noinline)) void an_copy_list(an_list **place) {
  an_list *old = *place, *l = an_list_of(old->head.type, old->len, old->data);
  an_visit(&l->head, an_keep_part);
  *place = l;
  an_drop(old);
}

static inline void an_own_list(an_list **place) {
  if ((*place)->head.count != 1) an_copy_list(place);
}

static _Noreturn __attribute__((cold, noinline)) void an_bad_position(const an_list *l, int64_t i, int line) {
  char b[120];
  if (l->len) snprintf(b, sizeof b, "Position %lld is not in this list. Its positions are 0 to %lld", (long long)i, (long long)l->len - 1);
  else snprintf(b, sizeof b, "Position %lld is not in this list, because it is empty", (long long)i);
  an_stop(line, b);
}

static inline void an_check_position(const an_list *l, int64_t i, int line) {
  if (__builtin_expect(i < 0 || i >= l->len, 0)) an_bad_position(l, i, line);
}

static void an_list_add(an_list **place, const void *item) {
  an_own_list(place);
  an_list *l = *place;
  size_t size = l->head.type->item->size;
  if (l->len == l->cap) {
    l->cap = l->cap < 4 ? 8 : l->cap * 2;
    l->data = an_grow(l->data, (size_t)l->cap, size);
  }
  memcpy(l->data + (size_t)l->len++ * size, item, size);
}

static void an_list_remove(an_list **place, int64_t i, int line) {
  an_check_position(*place, i, line);
  an_own_list(place);
  an_list *l = *place;
  const an_type *item = l->head.type->item;
  char *at = l->data + (size_t)i * item->size;
  void *old = NULL;
  if (item->kind >= AN_TEXT) memcpy(&old, at, sizeof old);
  l->len--;
  memmove(at, at + item->size, (size_t)(l->len - i) * item->size);
  if (item->kind == AN_TEXT) an_release(old);
  else an_drop(old);
}

static bool an_list_contains(const an_list *l, const void *item) {
  const an_type *t = l->head.type->item;
  for (int64_t i = 0; i < l->len; i++)
    if (an_equal(t, l->data + (size_t)i * t->size, item)) return true;
  return false;
}

static int an_compare(const an_type *t, const char *a, const char *b) {
#define AN_COMPARE(type) return (*(const type *)a > *(const type *)b) - (*(const type *)a < *(const type *)b)
  switch (t->kind) {
    case AN_INT: AN_COMPARE(int64_t);
    case AN_FLOAT: AN_COMPARE(double);
    case AN_DECIMAL: AN_COMPARE(an_dec);
    default: {
      const an_str *x = *(void *const *)a, *y = *(void *const *)b;
      int c = memcmp(x->data, y->data, (size_t)(x->len < y->len ? x->len : y->len));
      return c ? c : (x->len > y->len) - (x->len < y->len);
    }
  }
}

// Gives a new list in the order of `keys`. Items with equal keys keep their order.
static an_list *an_list_sort(const an_list *l, const an_list *keys) {
  const an_type *t = l->head.type->item, *k = keys->head.type->item;
  int64_t n = l->len, *from = an_grow(NULL, (size_t)n, sizeof *from), *to = an_grow(NULL, (size_t)n, sizeof *to);
  for (int64_t i = 0; i < n; i++) from[i] = i;
  for (int64_t width = 1; width < n; width *= 2) {
    for (int64_t start = 0; start < n; start += width * 2) {
      int64_t middle = start + width < n ? start + width : n, end = middle + width < n ? middle + width : n;
      for (int64_t a = start, b = middle, i = start; i < end; i++) {
        bool first = b == end || (a < middle && an_compare(k, keys->data + (size_t)from[a] * k->size, keys->data + (size_t)from[b] * k->size) <= 0);
        to[i] = from[first ? a++ : b++];
      }
    }
    int64_t *swap = from;
    from = to;
    to = swap;
  }
  an_list *result = an_new_list(l->head.type, n);
  for (int64_t i = 0; i < n; i++) memcpy(result->data + (size_t)i * t->size, l->data + (size_t)from[i] * t->size, t->size);
  result->len = n;
  an_visit(&result->head, an_keep_part);
  free(from);
  free(to);
  return result;
}

static an_str *an_list_join(const an_list *l, const an_str *between) {
  an_buf b = {0};
  for (int64_t i = 0; i < l->len; i++) {
    const an_str *s = ((an_str **)l->data)[i];
    if (i) an_put(&b, between->data, between->len);
    an_put(&b, s->data, s->len);
  }
  return an_buf_text(&b);
}

// ---------- Maps ----------

static uint64_t an_seed[2];

// Keys may come from outside, so the hash uses a secret that is new in every run. Otherwise
// someone could send many keys that land in the same place and make the program very slow.
static void an_start_hash(void) {
#ifdef _WIN32
  bool ok = SystemFunction036(an_seed, sizeof an_seed);
#else
  FILE *f = fopen("/dev/urandom", "rb");
  bool ok = f && fread(an_seed, 1, sizeof an_seed, f) == sizeof an_seed;
  if (f) fclose(f);
#endif
  if (!ok) an_stop(0, "The computer gave no random numbers");
  an_seed[0] |= 1;
}

#define AN_TURN(x, n) ((x) << (n) | (x) >> (64 - (n)))
static inline void an_mix(uint64_t v[4]) {
  v[0] += v[1], v[1] = AN_TURN(v[1], 13) ^ v[0], v[0] = AN_TURN(v[0], 32);
  v[2] += v[3], v[3] = AN_TURN(v[3], 16) ^ v[2];
  v[0] += v[3], v[3] = AN_TURN(v[3], 21) ^ v[0];
  v[2] += v[1], v[1] = AN_TURN(v[1], 17) ^ v[2], v[2] = AN_TURN(v[2], 32);
}

// SipHash-1-3
static uint64_t an_hash(const char *data, size_t len) {
  if (!an_seed[0]) an_start_hash();
  uint64_t v[4] = {an_seed[0] ^ 0x736f6d6570736575u, an_seed[1] ^ 0x646f72616e646f6du, an_seed[0] ^ 0x6c7967656e657261u, an_seed[1] ^ 0x7465646279746573u};
  uint64_t last = (uint64_t)len << 56, word;
  for (; len >= 8; len -= 8, data += 8) {
    memcpy(&word, data, 8);
    v[3] ^= word;
    an_mix(v);
    v[0] ^= word;
  }
  for (size_t i = 0; i < len; i++) last |= (uint64_t)(unsigned char)data[i] << (8 * i);
  v[3] ^= last;
  an_mix(v);
  v[0] ^= last;
  v[2] ^= 0xff;
  for (int i = 0; i < 3; i++) an_mix(v);
  return v[0] ^ v[1] ^ v[2] ^ v[3];
}

static bool an_text_keys(const an_map *m) { return m->head.type->key->kind == AN_TEXT; }

static uint64_t an_hash_key(const an_map *m, an_key key) {
  uint64_t h = an_text_keys(m) ? an_hash(key.s->data, (size_t)key.s->len) : an_hash((const char *)&key, sizeof key);
  return h ? h : 1;
}

static int64_t an_find_hash(const an_map *m, an_key key, uint64_t hash) {
  if (!m->len) return -1;
  uint64_t mask = (uint64_t)m->cap * 2 - 1;
  bool text = an_text_keys(m);
  for (uint64_t at = hash & mask; m->places[at]; at = (at + 1) & mask) {
    int64_t i = m->places[at] - 1;
    if (m->hashes[i] == hash && (text ? an_same(m->keys[i].s, key.s) : m->keys[i].i == key.i)) return i;
  }
  return -1;
}

static int64_t an_find_key(const an_map *m, an_key key) { return m->len ? an_find_hash(m, key, an_hash_key(m, key)) : -1; }

static void an_place(an_map *m, int64_t i) {
  uint64_t mask = (uint64_t)m->cap * 2 - 1, at = m->hashes[i] & mask;
  while (m->places[at]) at = (at + 1) & mask;
  m->places[at] = (uint32_t)i + 1;
}

// Moves the items of `from` into `m`, with room for `cap`, and leaves out removed ones.
static void an_map_resize(an_map *m, const an_map *from, int64_t cap) {
  size_t size = m->head.type->item->size;
  if (cap > INT32_MAX) an_stop(0, "This map is too big");
  uint64_t *hashes = an_grow(NULL, (size_t)cap, sizeof *hashes);
  an_key *keys = an_grow(NULL, (size_t)cap, sizeof *keys);
  char *values = an_grow(NULL, (size_t)cap, size);
  uint32_t *places = an_get((size_t)cap * 2 * sizeof *places);
  int64_t n = 0;
  for (int64_t i = 0; i < from->used; i++) {
    if (!from->hashes[i]) continue;
    hashes[n] = from->hashes[i];
    keys[n] = from->keys[i];
    memcpy(values + (size_t)n++ * size, from->values + (size_t)i * size, size);
  }
  if (m == from) {
    free(m->hashes);
    free(m->keys);
    free(m->values);
    free(m->places);
  }
  m->hashes = hashes, m->keys = keys, m->values = values, m->places = places;
  m->len = m->used = n;
  m->cap = cap;
  for (int64_t i = 0; i < n; i++) an_place(m, i);
}

static an_map *an_new_map(const an_type *type) { return an_new(type, sizeof(an_map)); }

static void an_own_map(an_map **place) {
  an_map *old = *place;
  if (old->head.count == 1) return;
  an_map *m = an_new_map(old->head.type);
  if (old->len) {
    an_map_resize(m, old, old->cap);
    an_visit(&m->head, an_keep_part);
  }
  *place = m;
  an_drop(old);
}

// Where the value is, or NULL.
static void *an_map_get(const an_map *m, an_key key) {
  int64_t i = an_find_key(m, key);
  return i < 0 ? NULL : m->values + (size_t)i * m->head.type->item->size;
}

// The map takes over the key and the value.
static void an_map_set(an_map **place, an_key key, const void *value) {
  an_own_map(place);
  an_map *m = *place;
  const an_type *item = m->head.type->item;
  uint64_t hash = an_hash_key(m, key);
  int64_t i = an_find_hash(m, key, hash);
  if (i >= 0) {
    char *at = m->values + (size_t)i * item->size;
    void *old = NULL;
    if (item->kind >= AN_TEXT) memcpy(&old, at, sizeof old);
    memcpy(at, value, item->size);
    if (an_text_keys(m)) an_release(key.s);
    if (item->kind == AN_TEXT) an_release(old);
    else an_drop(old);
    return;
  }
  if (m->used == m->cap) an_map_resize(m, m, !m->cap ? 8 : m->len * 2 <= m->cap ? m->cap : m->cap * 2);
  i = m->used++;
  m->len++;
  m->hashes[i] = hash;
  m->keys[i] = key;
  memcpy(m->values + (size_t)i * item->size, value, item->size);
  an_place(m, i);
}

static void an_map_remove(an_map **place, an_key key) {
  if (an_find_key(*place, key) < 0) return;
  an_own_map(place);
  an_map *m = *place;
  const an_type *item = m->head.type->item;
  int64_t i = an_find_key(m, key);
  an_key old_key = m->keys[i];
  void *old = NULL;
  if (item->kind >= AN_TEXT) memcpy(&old, m->values + (size_t)i * item->size, sizeof old);
  m->hashes[i] = 0;
  if (!--m->len) {
    m->used = 0;
    memset(m->places, 0, (size_t)m->cap * 2 * sizeof *m->places);
  }
  if (an_text_keys(m)) an_release(old_key.s);
  if (item->kind == AN_TEXT) an_release(old);
  else an_drop(old);
}

static an_list *an_map_keys(const an_type *type, const an_map *m) {
  an_list *l = an_new_list(type, m->len);
  size_t size = type->item->size;
  for (int64_t i = 0; i < m->used; i++)
    if (m->hashes[i]) memcpy(l->data + (size_t)l->len++ * size, &m->keys[i], size);
  an_visit(&l->head, an_keep_part);
  return l;
}

// ---------- Working with text ----------

static int64_t an_text_length(const an_str *s) {
  int64_t n = 0;
  for (int64_t i = 0; i < s->len; i++) n += ((unsigned char)s->data[i] & 0xC0) != 0x80;
  return n;
}

static an_str *an_part(const an_str *s, int64_t start, int64_t end) {
  an_str *t = an_new_text(end - start);
  memcpy(t->data, s->data + start, (size_t)(end - start));
  return t;
}

static bool an_is_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

static an_str *an_trim(const an_str *s) {
  int64_t start = 0, end = s->len;
  while (start < end && an_is_space(s->data[start])) start++;
  while (end > start && an_is_space(s->data[end - 1])) end--;
  return an_part(s, start, end);
}

// Where `part` starts in `s`, at or after `from`. -1 when it is not there.
static int64_t an_find(const an_str *s, const an_str *part, int64_t from) {
  if (!part->len) return from;
  while (from <= s->len - part->len) {
    const char *p = memchr(s->data + from, part->data[0], (size_t)(s->len - part->len - from + 1));
    if (!p) return -1;
    if (!memcmp(p, part->data, (size_t)part->len)) return p - s->data;
    from = p - s->data + 1;
  }
  return -1;
}

static bool an_contains(const an_str *s, const an_str *part) { return an_find(s, part, 0) >= 0; }
static bool an_starts_with(const an_str *s, const an_str *part) { return part->len <= s->len && !memcmp(s->data, part->data, (size_t)part->len); }
static bool an_ends_with(const an_str *s, const an_str *part) { return part->len <= s->len && !memcmp(s->data + s->len - part->len, part->data, (size_t)part->len); }

// Splitting by "" gives every character.
static an_list *an_split(const an_type *type, const an_str *s, const an_str *by) {
  an_list *l = an_new_list(type, 0);
  for (int64_t start = 0, end;; start = end + by->len) {
    if (by->len) {
      end = an_find(s, by, start);
    } else {
      if (start == s->len) return l;
      for (end = start + 1; end < s->len && ((unsigned char)s->data[end] & 0xC0) == 0x80; end++) {}
    }
    an_str *part = an_part(s, start, end < 0 ? s->len : end);
    an_list_add(&l, &part);
    if (end < 0) return l;
  }
}

static an_str *an_replace(const an_str *s, const an_str *old, const an_str *new) {
  an_buf b = {0};
  int64_t start = 0, at;
  while (old->len && (at = an_find(s, old, start)) >= 0) {
    an_put(&b, s->data + start, at - start);
    an_put(&b, new->data, new->len);
    start = at + old->len;
  }
  an_put(&b, s->data + start, s->len - start);
  return an_buf_text(&b);
}

// Letters that come in pairs, a capital and then its small letter.
static bool an_capital_is_even(unsigned c) {
  return (c >= 0x100 && c <= 0x137 && c != 0x130 && c != 0x131) || (c >= 0x14A && c <= 0x177) || (c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F);
}
static bool an_capital_is_odd(unsigned c) { return (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E) || (c >= 0x4C1 && c <= 0x4CE); }

// Latin, Greek and Cyrillic letters below U+0800.
static unsigned an_change_letter(unsigned c, bool upper) {
  static const unsigned short odd[][2] = {{0x3AC, 0x386}, {0x3AD, 0x388}, {0x3AE, 0x389}, {0x3AF, 0x38A}, {0x3CC, 0x38C}, {0x3CD, 0x38E}, {0x3CE, 0x38F}, {0xFF, 0x178}, {0x4CF, 0x4C0}};
  if (an_capital_is_even(c)) return upper ? c & ~1u : c | 1;
  if (an_capital_is_odd(c)) return upper ? c - !(c & 1) : c + (c & 1);
  for (size_t i = 0; i < sizeof odd / sizeof *odd; i++)
    if (c == odd[i][!upper]) return odd[i][upper];
  if (upper) {
    if ((c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3CB && c != 0x3C2) || (c >= 0x430 && c <= 0x44F)) return c - 32;
    if (c == 0x3C2) return 0x3A3;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
  } else {
    if ((c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3AB && c != 0x3A2) || (c >= 0x410 && c <= 0x42F)) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
  }
  return c;
}

static an_str *an_change_case(const an_str *s, bool upper) {
  an_str *t = an_part(s, 0, s->len);
  for (int64_t i = 0; i < t->len; i++) {
    unsigned char c = (unsigned char)t->data[i];
    if (c < 0x80) {
      if (upper ? c >= 'a' && c <= 'z' : c >= 'A' && c <= 'Z') t->data[i] = (char)(c ^ 32);
    } else if (c >= 0xC2 && c < 0xE0 && i + 1 < t->len) {
      unsigned letter = an_change_letter((c & 31u) << 6 | ((unsigned char)t->data[i + 1] & 63u), upper);
      t->data[i++] = (char)(0xC0 | letter >> 6);
      t->data[i] = (char)(0x80 | (letter & 63));
    }
  }
  return t;
}

// ---------- Reading numbers from text ----------

static void an_not_a_number(const an_str *s, const char *problem, int line) {
  int64_t len = s->len < 40 ? s->len : 40;
  while (len < s->len && ((unsigned char)s->data[len] & 0xC0) == 0x80) len--;
  an_buf b = {0};
  an_put_c(&b, "\"");
  an_put(&b, s->data, len);
  an_put_c(&b, len < s->len ? "...\" " : "\" ");
  an_put_c(&b, problem);
  an_fail(an_buf_text(&b), false, line);
}

static const char *an_skip_digits(const char *p, const char *end) {
  while (p < end && *p >= '0' && *p <= '9') p++;
  return p;
}

// Does the text look like -12.5 ? `exponent` also allows 1e9.
static bool an_looks_like_number(const an_str *s, bool point, bool exponent) {
  const char *p = s->data, *end = p + s->len, *start;
  if (p < end && *p == '-') p++;
  start = p;
  if ((p = an_skip_digits(p, end)) == start) return false;
  if (point && p < end && *p == '.') {
    start = ++p;
    if ((p = an_skip_digits(p, end)) == start) return false;
  }
  if (exponent && p < end && (*p == 'e' || *p == 'E')) {
    p++;
    if (p < end && (*p == '-' || *p == '+')) p++;
    start = p;
    if ((p = an_skip_digits(p, end)) == start) return false;
  }
  return p == end;
}

static int64_t an_parse_int(const an_str *s, int line) {
  if (!an_looks_like_number(s, false, false)) return an_not_a_number(s, "is not a whole number", line), 0;
  bool minus = s->data[0] == '-';
  int64_t n = 0; // counted down, because the lowest number has no positive twin
  for (int64_t i = minus; i < s->len; i++)
    if (__builtin_mul_overflow(n, 10, &n) || __builtin_sub_overflow(n, s->data[i] - '0', &n)) return an_not_a_number(s, "is too big for `int`", line), 0;
  if (!minus && n == INT64_MIN) return an_not_a_number(s, "is too big for `int`", line), 0;
  return minus ? n : -n;
}

static double an_parse_float(const an_str *s, int line) {
  if (!an_looks_like_number(s, true, true)) return an_not_a_number(s, "is not a number", line), 0;
  char *copy = an_get((size_t)s->len + 1);
  memcpy(copy, s->data, (size_t)s->len);
  double x = strtod(copy, NULL);
  free(copy);
  if (x - x != 0) return an_not_a_number(s, "is too big for `float`", line), 0;
  return x;
}

static an_dec an_parse_dec(const an_str *s, int line) {
  if (!an_looks_like_number(s, true, false)) return an_not_a_number(s, "is not a number", line), 0;
  bool minus = s->data[0] == '-';
  int after = -1;
  an_dec n = 0;
  for (int64_t i = minus; i < s->len; i++) {
    int digit = s->data[i] - '0';
    if (s->data[i] == '.') {
      after = 0;
    } else if (after == 12) {
      if (digit) return an_not_a_number(s, "has more than 12 digits after the point", line), 0;
    } else {
      if (__builtin_mul_overflow(n, 10, &n) || __builtin_add_overflow(n, digit, &n)) return an_not_a_number(s, "is too big for `decimal`", line), 0;
      if (after >= 0) after++;
    }
  }
  for (int i = after < 0 ? 0 : after; i < 12; i++)
    if (__builtin_mul_overflow(n, 10, &n)) return an_not_a_number(s, "is too big for `decimal`", line), 0;
  return minus ? -n : n;
}

// ---------- Tests and the end of the program ----------

static int an_failed_checks, an_failed_tests, an_tests;

static void an_expect_failed(int line, const char *op, const an_str *left, const an_str *right) {
  an_failed_checks++;
  printf("  line %d: expected %.*s %s %.*s\n", line, (int)left->len, left->data, op, (int)right->len, right->data);
}

static void an_expect(bool ok, int line) {
  if (ok) return;
  an_failed_checks++;
  printf("  line %d: expected true, but it was false\n", line);
}

static void an_run_test(const char *name, void (*test)(void)) {
  an_failed_checks = 0;
  if (!__builtin_setjmp(an_test_end)) {
    an_in_test = true;
    test();
  } else {
    an_failed_checks++;
    an_test_stopped = true; // what it was using is not freed
  }
  an_in_test = false;
  if (an_failure) {
    an_failed_checks++;
    printf("  line %d: stopped with an error: %.*s\n", an_failure_line, (int)an_failure->len, an_failure->data);
    an_release(an_take_failure());
  }
  an_tests++;
  an_failed_tests += an_failed_checks > 0;
  printf("%s  %s\n", an_failed_checks ? "FAIL" : "ok  ", name);
}

static int an_finish(void) {
  if (fflush(stdout) || ferror(stdout)) return 1;
  if (!an_check_memory) return 0;
  static const char *const kinds[] = {[AN_TEXT] = "texts", [AN_LIST] = "lists", [AN_MAP] = "maps", [AN_OBJECT] = "objects", [AN_ENUM] = "choices", [AN_FN] = "functions"};
  int result = 0;
  an_collect();
  an_live[AN_TEXT] = an_live_texts;
  for (int i = AN_TEXT; i < AN_KINDS; i++)
    if (an_live[i]) fprintf(stderr, "Memory: %lld %s were not freed\n", (long long)an_live[i], kinds[i]), result = 3;
  return result;
}

static int an_finish_tests(void) {
  printf("\n%d passed, %d failed\n", an_tests - an_failed_tests, an_failed_tests);
  if (an_test_stopped) an_check_memory = false;
  int result = an_finish();
  return an_failed_tests ? 1 : result;
}

#endif

// ---------- The program ----------
