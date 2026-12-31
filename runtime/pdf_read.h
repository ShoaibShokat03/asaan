// The text of a PDF file: pdf.read("bill.pdf") and pdf.from(bytes). A page is a list of signs with a place, and nothing in the file
// says what a line or a word is. So the lines are found from the places.
// The file can come from a visitor. Every place in it is checked, everything has a depth, and `work` ends what goes on for too long.
// All of it runs on another thread, with bytes only: it never stops the program, but keeps the first problem in `result`.
#ifndef AN_PDF_READ_H
#define AN_PDF_READ_H
#include "std.h"
#include "expand.h"
#include "pdf.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_PR_OBJECTS (1 << 21)      // the highest number of an object
#define AN_PR_MEMORY ((int64_t)256 << 20) // for what was read, without the unpacked bytes
#define AN_PR_DEEP 40                // lists in each other
#define AN_PR_FORMS 12               // drawings in each other
#define AN_PR_PAGES 10000
#ifndef AN_PR_BLOCK
#define AN_PR_BLOCK 60000           // memory comes in pieces of this size. The test takes small ones
#endif
#define AN_PR_GLYPHS 500000          // on one page

typedef enum { AN_PR_GOOD, AN_PR_OTHER, AN_PR_BROKEN, AN_PR_LOCKED, AN_PR_TOO_BIG, AN_PR_TOO_MANY, AN_PR_NO_MEMORY } an_pr_result;
typedef enum { AN_PR_NULL, AN_PR_BOOL, AN_PR_NUMBER, AN_PR_NAME, AN_PR_TEXT, AN_PR_LIST, AN_PR_DICT, AN_PR_REF, AN_PR_WORD, AN_PR_CLOSE, AN_PR_END } an_pr_kind;

typedef struct an_pr_stream { int64_t at, len; const char *data; int64_t data_len; bool done, busy; } an_pr_stream; // in the file, and unpacked
typedef struct an_pr_obj {
  uint8_t kind;
  int count;                  // letters, items, or pairs of a dict
  union { double number; const char *s; struct an_pr_obj *items; } v; // a ref: `count` is the number of the object
  an_pr_stream *stream;       // of a dict
  struct an_pr_font *font;    // when this dict was used as a font
} an_pr_obj;

typedef struct an_pr_block { struct an_pr_block *next; int64_t used, room; } an_pr_block;
typedef struct { an_pr_block *first; } an_pr_memory;
typedef struct { int64_t at; an_pr_obj *obj; int index; uint8_t kind; bool busy, seen; } an_pr_entry; // kind 0: not known, 1: in the file, 2: in the stream `at`, 3: removed

typedef struct { uint32_t from, to, number; int order, count; const uint32_t *letters; } an_pr_range; // to letters, or to one number
typedef struct { an_pr_range *items; int count; uint8_t sizes[256]; } an_pr_map; // sizes: how many bytes a code has, by its first byte. 0: not said
typedef struct { uint32_t from, to; double wide; const an_pr_obj *list; } an_pr_wide;

typedef struct an_pr_font {
  bool two, down, coded, unicode; // two: codes of more bytes. down: from top to bottom. coded: of one or two bytes. unicode: the codes are letters
  double scale, normal;           // of the widths
  an_pr_map text, code;           // the letters of a code, and the number of its sign
  bool has_code;
  an_pr_wide *wides;
  int wide_count;
  uint32_t letters[256];          // for one byte. 0: nobody knows
  float widths[256];
} an_pr_font;

typedef struct { double a, b, c, d, e, f; } an_pr_matrix;
typedef struct { float x, y, wide, size; int text; short count, angle; } an_pr_sign; // x: along the line, y: across it

typedef struct {
  an_pr_matrix at;
  an_pr_font *font;
  double size, space, word, stretch, lead, rise;
} an_pr_state;

typedef struct {
  const char *data; // the file, from %PDF on
  int64_t len, work, unpacked, most, memory;
  an_pr_result result;
  an_pr_memory keep, brief; // brief: only for one command of a page
  an_pr_entry *entries;
  int entry_count, entry_room, deep;
  bool rebuilt, locked;
  an_pr_obj *root, info; // info: the title, who made it
  an_pr_obj *stack; // items of lists that are being read
  int64_t stacked, stack_room;
  char **opened; // unpacked streams
  int opened_count, opened_room;
  // the page
  an_pr_sign *signs;
  int sign_count, sign_room;
  uint32_t *letters;
  int letter_count, letter_room;
  int marks, hidden;    // inside this many marks. hidden: the one that has its own text
  const an_pr_obj *own; // that text
  double box[4];        // where the signs under it are: from, to, across, size
  short box_angle;
  bool has_box;
  // what comes out
  char *out;
  int64_t out_len, out_room;
  int64_t *ends;
  int pages, page_room;
} an_pr;

typedef struct { const char *data; int64_t len, at; } an_pr_in;

static const an_pr_obj an_pr_nothing = {0};

static bool an_pr_stop(an_pr *p, an_pr_result why) {
  if (p->result == AN_PR_GOOD) p->result = why;
  return false;
}
static inline bool an_pr_work(an_pr *p, int64_t n) { return (p->work -= n) > 0 ? p->result == AN_PR_GOOD : an_pr_stop(p, AN_PR_TOO_BIG); }

// ---------- Memory ----------

static void *an_pr_get(an_pr *p, an_pr_memory *m, int64_t size) { // zeros, or NULL
  size = (size + 15) & ~(int64_t)15;
  an_pr_block *b = m->first;
  if (!b || b->room - b->used < size) {
    int64_t room = size > AN_PR_BLOCK ? size : AN_PR_BLOCK;
    if (size < 0 || (p->memory += room) > AN_PR_MEMORY) return an_pr_stop(p, AN_PR_TOO_BIG), NULL;
    b = calloc(1, sizeof *b + 16 + (size_t)room);
    if (!b) return an_pr_stop(p, AN_PR_NO_MEMORY), NULL;
    *b = (an_pr_block){.next = m->first, .room = room};
    m->first = b;
  }
  char *start = (char *)b + ((sizeof *b + 15) & ~(size_t)15) + b->used;
  b->used += size;
  return start;
}

static void an_pr_empty(an_pr *p, an_pr_memory *m, bool all) { // else one block stays, to be used again
  while (m->first && (all || m->first->next)) {
    an_pr_block *b = m->first;
    m->first = b->next;
    p->memory -= b->room;
    free(b);
  }
  if (m->first) memset((char *)m->first + ((sizeof(an_pr_block) + 15) & ~(size_t)15), 0, (size_t)m->first->used), m->first->used = 0;
}

static bool an_pr_grow(an_pr *p, void **place, int64_t *room, int64_t need, size_t size, int64_t most) {
  if (need <= *room) return true;
  if (need > most) return an_pr_stop(p, AN_PR_TOO_BIG);
  int64_t more = *room * 2 > need ? *room * 2 : need + 64;
  if (more > most) more = most;
  void *bigger = realloc(*place, (size_t)more * size);
  if (!bigger) return an_pr_stop(p, AN_PR_NO_MEMORY);
  *place = bigger, *room = more;
  return true;
}
static bool an_pr_grow_int(an_pr *p, void **place, int *room, int64_t need, size_t size, int64_t most) {
  int64_t wide = *room;
  bool ok = an_pr_grow(p, place, &wide, need, size, most);
  *room = (int)wide;
  return ok;
}

// ---------- The words of a PDF file ----------

static inline bool an_pr_blank(unsigned char c) { return c == 32 || c == 10 || c == 13 || c == 9 || !c || c == 12; }
static inline bool an_pr_mark(unsigned char c) { return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%'; }
static int an_pr_hex(unsigned char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

static void an_pr_skip(an_pr_in *in) {
  while (in->at < in->len) {
    if (an_pr_blank((unsigned char)in->data[in->at])) in->at++;
    else if (in->data[in->at] == '%') while (in->at < in->len && in->data[in->at] != '\n' && in->data[in->at] != '\r') in->at++;
    else break;
  }
}

static bool an_pr_starts(const an_pr_in *in, const char *word) {
  size_t n = strlen(word);
  return in->len - in->at >= (int64_t)n && !memcmp(in->data + in->at, word, n);
}

static bool an_pr_is(const an_pr_obj *o, uint8_t kind, const char *word) { return o->kind == kind && o->count == (int)strlen(word) && !memcmp(o->v.s, word, (size_t)o->count); }

// A number that is written strangely, such as --5 or 5.3.1, is read as far as it makes sense.
static double an_pr_number(const char *s, int64_t len) {
  double n = 0, part = 1;
  bool minus = false, point = false;
  for (int64_t i = 0; i < len; i++) {
    if (s[i] == '-' && !i) minus = true;
    else if (s[i] == '.') { if (point) break; point = true; }
    else if (s[i] >= '0' && s[i] <= '9') {
      if (point) { if (part > 1e-12) n += (s[i] - '0') * (part /= 10); }
      else if (n < 1e14) n = n * 10 + (s[i] - '0');
    } else if (i && s[i] == '-') { if (n) break; }
  }
  return minus ? -n : n;
}

static bool an_pr_string(an_pr *p, an_pr_in *in, an_pr_memory *m, an_pr_obj *o) { // after the (
  int64_t end = in->at, deep = 1;
  for (; end < in->len; end++) {
    char c = in->data[end];
    if (c == '\\') end++;
    else if (c == '(') deep++;
    else if (c == ')' && !--deep) break;
  }
  if (end > in->len) end = in->len;
  if (!an_pr_work(p, end - in->at) || end - in->at > INT32_MAX - 64) return false;
  char *out = an_pr_get(p, m, end - in->at + 1);
  if (!out) return false;
  int n = 0;
  for (int64_t i = in->at; i < end; i++) {
    char c = in->data[i];
    if (c == '\r') { // every end of a line is \n
      out[n++] = '\n';
      if (i + 1 < end && in->data[i + 1] == '\n') i++;
    } else if (c != '\\' || i + 1 >= end) out[n++] = c;
    else {
      c = in->data[++i];
      const char *at = c ? strchr("nrtbf", c) : NULL;
      if (at) out[n++] = "\n\r\t\b\f"[at - "nrtbf"];
      if (at) continue;
      if (c >= '0' && c <= '7') {
        int v = c - '0';
        for (int k = 0; k < 2 && i + 1 < end && in->data[i + 1] >= '0' && in->data[i + 1] <= '7'; k++) v = v * 8 + (in->data[++i] - '0');
        out[n++] = (char)v;
      } else if (c == '\r') { if (i + 1 < end && in->data[i + 1] == '\n') i++; }
      else if (c != '\n') out[n++] = c;
    }
  }
  in->at = end < in->len ? end + 1 : in->len;
  *o = (an_pr_obj){.kind = AN_PR_TEXT, .count = n, .v.s = out};
  return true;
}

static bool an_pr_hexes(an_pr *p, an_pr_in *in, an_pr_memory *m, an_pr_obj *o) { // after the <
  const char *stop = in->at < in->len ? memchr(in->data + in->at, '>', (size_t)(in->len - in->at)) : NULL;
  int64_t end = stop ? stop - in->data : in->len;
  if (!an_pr_work(p, end - in->at) || end - in->at > INT32_MAX - 64) return false;
  char *out = an_pr_get(p, m, (end - in->at) / 2 + 2);
  if (!out) return false;
  int n = 0;
  for (int64_t i = in->at; i < end; i++) {
    int v = an_pr_hex((unsigned char)in->data[i]);
    if (v < 0) continue;
    if (n & 1) out[n / 2] = (char)(out[n / 2] | v);
    else out[n / 2] = (char)(v << 4);
    n++;
  }
  in->at = stop ? end + 1 : end;
  *o = (an_pr_obj){.kind = AN_PR_TEXT, .count = (n + 1) / 2, .v.s = out};
  return true;
}

static bool an_pr_push(an_pr *p, const an_pr_obj *o) {
  if (!an_pr_grow(p, (void **)&p->stack, &p->stack_room, p->stacked + 1, sizeof *p->stack, 1 << 20)) return false;
  p->stack[p->stacked++] = *o;
  return true;
}

// The next thing. False: the work must stop. `refs`: 12 0 R is one thing, but not in the commands of a page.
static bool an_pr_next(an_pr *p, an_pr_in *in, an_pr_memory *m, bool refs, int deep, an_pr_obj *o) {
  int64_t before = in->at;
  an_pr_skip(in);
  *o = (an_pr_obj){.kind = AN_PR_END};
  if (!an_pr_work(p, 1 + (in->at - before) / 8)) return false;
  if (in->at >= in->len) return true;
  const char *s = in->data + in->at;
  int64_t left = in->len - in->at, n = 1;
  char c = *s;
  if (c == '(') return in->at++, an_pr_string(p, in, m, o);
  if (c == '<' && (left < 2 || s[1] != '<')) return in->at++, an_pr_hexes(p, in, m, o);
  if (c == '[' || c == '<') {
    bool dict = c == '<';
    int64_t from = p->stacked;
    in->at += dict ? 2 : 1;
    if (deep > AN_PR_DEEP) return an_pr_stop(p, AN_PR_BROKEN);
    for (;;) {
      an_pr_obj item;
      if (!an_pr_next(p, in, m, refs, deep + 1, &item)) return false;
      if (item.kind == AN_PR_END || item.kind == AN_PR_CLOSE) break;
      if (item.kind == AN_PR_WORD && refs && (an_pr_is(&item, AN_PR_WORD, "endobj") || an_pr_is(&item, AN_PR_WORD, "stream"))) { in->at -= item.count; break; } // it was not closed
      if (dict && (p->stacked - from) % 2 == 0 && item.kind != AN_PR_NAME) continue;
      if (item.kind == AN_PR_WORD) item = an_pr_nothing;
      if (!an_pr_push(p, &item)) return false;
    }
    int64_t count = p->stacked - from;
    if (dict) count &= ~(int64_t)1;
    an_pr_obj *items = count ? an_pr_get(p, m, count * (int64_t)sizeof *items) : NULL;
    if (count && !items) return false;
    if (count) memcpy(items, p->stack + from, (size_t)count * sizeof *items);
    p->stacked = from;
    *o = (an_pr_obj){.kind = dict ? AN_PR_DICT : AN_PR_LIST, .count = (int)(dict ? count / 2 : count), .v.items = items};
    return true;
  }
  if (c == ']' || c == '>' || c == '}' || c == ')' || c == '{') {
    in->at += c == '>' && left > 1 && s[1] == '>' ? 2 : 1;
    if (c == ']' || c == '>') o->kind = AN_PR_CLOSE;
    else *o = an_pr_nothing;
    return true;
  }
  while (n < left && !an_pr_blank((unsigned char)s[n]) && !an_pr_mark((unsigned char)s[n])) n++;
  in->at += n;
  if (!an_pr_work(p, n / 8) || n > INT32_MAX) return false;
  if (c == '/') {
    *o = (an_pr_obj){.kind = AN_PR_NAME, .count = (int)n - 1, .v.s = s + 1};
    if (n < 2 || !memchr(s + 1, '#', (size_t)n - 1)) return true;
    char *name = an_pr_get(p, m, n);
    int k = 0;
    if (!name) return false;
    for (int64_t i = 1; i < n; i++) {
      bool code = s[i] == '#' && i + 2 < n && an_pr_hex((unsigned char)s[i + 1]) >= 0 && an_pr_hex((unsigned char)s[i + 2]) >= 0;
      name[k++] = code ? (char)(an_pr_hex((unsigned char)s[i + 1]) << 4 | an_pr_hex((unsigned char)s[i + 2])) : s[i];
      if (code) i += 2;
    }
    o->v.s = name, o->count = k;
    return true;
  }
  if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.') {
    *o = (an_pr_obj){.kind = AN_PR_NUMBER, .v.number = an_pr_number(s, n)};
    if (!refs || c < '0' || c > '9' || n > 7) return true;
    int64_t i = in->at, digits = 0;
    while (i < in->len && an_pr_blank((unsigned char)in->data[i])) i++;
    while (i < in->len && digits < 6 && in->data[i] >= '0' && in->data[i] <= '9') i++, digits++;
    int64_t gap = i;
    while (i < in->len && an_pr_blank((unsigned char)in->data[i])) i++;
    if (!digits || i == gap || i >= in->len || in->data[i] != 'R' || (i + 1 < in->len && !an_pr_blank((unsigned char)in->data[i + 1]) && !an_pr_mark((unsigned char)in->data[i + 1]))) return true;
    *o = (an_pr_obj){.kind = AN_PR_REF, .count = (int)o->v.number};
    in->at = i + 1;
    return true;
  }
  *o = (an_pr_obj){.kind = AN_PR_WORD, .count = (int)n, .v.s = s};
  if (an_pr_is(o, AN_PR_WORD, "true") || an_pr_is(o, AN_PR_WORD, "false")) *o = (an_pr_obj){.kind = AN_PR_BOOL, .count = c == 't'};
  else if (an_pr_is(o, AN_PR_WORD, "null")) *o = an_pr_nothing;
  return true;
}

// ---------- Objects ----------

static const an_pr_obj *an_pr_load(an_pr *p, int number);

static const an_pr_obj *an_pr_real(an_pr *p, const an_pr_obj *o) { // follows references
  for (int i = 0; o && o->kind == AN_PR_REF && i < 16; i++) o = an_pr_load(p, o->count);
  return o && o->kind != AN_PR_REF ? o : &an_pr_nothing;
}
static const an_pr_obj *an_pr_raw(an_pr *p, const an_pr_obj *dict, const char *name) {
  if (dict->kind != AN_PR_DICT || !an_pr_work(p, 1 + dict->count / 4)) return &an_pr_nothing;
  for (int i = 0; i < dict->count; i++) if (an_pr_is(&dict->v.items[2 * i], AN_PR_NAME, name)) return &dict->v.items[2 * i + 1];
  return &an_pr_nothing;
}
static const an_pr_obj *an_pr_find(an_pr *p, const an_pr_obj *dict, const char *name) { return an_pr_real(p, an_pr_raw(p, dict, name)); }
static double an_pr_find_number(an_pr *p, const an_pr_obj *dict, const char *name, double other) {
  const an_pr_obj *o = an_pr_find(p, dict, name);
  return o->kind == AN_PR_NUMBER ? o->v.number : other;
}
static double an_pr_item(an_pr *p, const an_pr_obj *list, int i, double other) {
  const an_pr_obj *o = list->kind == AN_PR_LIST && i < list->count ? an_pr_real(p, &list->v.items[i]) : &an_pr_nothing;
  return o->kind == AN_PR_NUMBER ? o->v.number : other;
}
static int64_t an_pr_whole(double n, int64_t most) { return n >= 0 && n <= (double)most ? (int64_t)n : -1; } // -1: not possible

static an_pr_entry *an_pr_entry_of(an_pr *p, int64_t number) { // makes room for it
  if (number < 0 || number >= AN_PR_OBJECTS) return NULL;
  if (!an_pr_grow_int(p, (void **)&p->entries, &p->entry_room, number + 1, sizeof *p->entries, AN_PR_OBJECTS)) return NULL;
  if (number >= p->entry_count) memset(p->entries + p->entry_count, 0, (size_t)(number + 1 - p->entry_count) * sizeof *p->entries), p->entry_count = (int)number + 1;
  return &p->entries[number];
}

// ---------- Unpacking ----------

typedef struct { char *data; int64_t len, room; } an_pr_bytes;

static bool an_pr_add(an_pr *p, an_pr_bytes *b, const void *data, int64_t len) {
  if (!an_pr_grow(p, (void **)&b->data, &b->room, b->len + len + 1, 1, p->most - p->unpacked + 1)) return false;
  if (len) memcpy(b->data + b->len, data, (size_t)len);
  b->len += len;
  return true;
}
static inline bool an_pr_add1(an_pr *p, an_pr_bytes *b, int c) {
  char one = (char)c;
  if (b->len + 1 < b->room) return b->data[b->len++] = one, true;
  return an_pr_add(p, b, &one, 1);
}

static bool an_pr_flate(an_pr *p, const char *in, int64_t len, an_pr_bytes *out) {
  an_expand *z = calloc(1, sizeof *z);
  if (!z) return an_pr_stop(p, AN_PR_NO_MEMORY);
  const unsigned char *u = (const unsigned char *)in;
  bool head = len > 1 && (u[0] & 15) == 8 && (u[0] << 8 | u[1]) % 31 == 0; // some files forget it
  z->in = u, z->len = len, z->at = head ? 2 : 0, z->most = p->most - p->unpacked;
  bool ok = an_expand_run(z) || z->result == AN_EXPAND_BROKEN; // what came before the broken place is still good
  if (!ok) an_pr_stop(p, z->result == AN_EXPAND_MEMORY ? AN_PR_NO_MEMORY : AN_PR_TOO_BIG);
  *out = (an_pr_bytes){(char *)z->out, z->made, z->room};
  free(z);
  return ok;
}

static bool an_pr_lzw(an_pr *p, const char *in, int64_t len, bool early, an_pr_bytes *out) {
  typedef struct { uint16_t before; uint8_t last, first; uint16_t size; } sign;
  sign *t = malloc(4096 * sizeof *t);
  if (!t) return an_pr_stop(p, AN_PR_NO_MEMORY);
  for (int i = 0; i < 256; i++) t[i] = (sign){0, (uint8_t)i, (uint8_t)i, 1};
  int next = 258, bits = 9, count = 0, before = -1;
  uint32_t have = 0;
  bool ok = true;
  for (int64_t i = 0; ok && i < len;) {
    while (count < bits && i < len) have = have << 8 | (unsigned char)in[i++], count += 8;
    if (count < bits) break;
    int code = (int)(have >> (count - bits) & ((1u << bits) - 1));
    count -= bits;
    if (code == 257) break;
    if (code == 256) { next = 258, bits = 9, before = -1; continue; }
    if (code > next || (code == next && before < 0) || (code < next && code >= 256 && before < 0)) break;
    int show = code < next ? code : before, size = t[show].size + (code == next);
    ok = an_pr_grow(p, (void **)&out->data, &out->room, out->len + size + 1, 1, p->most - p->unpacked + 1);
    if (!ok) break;
    char *end = out->data + out->len + size;
    if (code == next) *--end = (char)t[before].first;
    for (int c = show, k = t[show].size; k; k--, c = t[c].before) *--end = (char)t[c].last;
    out->len += size;
    if (before >= 0 && next < 4096) t[next++] = (sign){(uint16_t)before, t[show].first, t[before].first, (uint16_t)(t[before].size + 1)};
    int full = next + early;
    bits = full >= 2048 ? 12 : full >= 1024 ? 11 : full >= 512 ? 10 : 9;
    before = code;
  }
  free(t);
  return ok;
}

// The bytes of a row are often kept as the difference with the row above.
static bool an_pr_rows(an_pr *p, const an_pr_obj *how, an_pr_bytes *b) {
  int64_t kind = an_pr_whole(an_pr_find_number(p, how, "Predictor", 1), 20), colors = an_pr_whole(an_pr_find_number(p, how, "Colors", 1), 32);
  int64_t bits = an_pr_whole(an_pr_find_number(p, how, "BitsPerComponent", 8), 16), columns = an_pr_whole(an_pr_find_number(p, how, "Columns", 1), 1 << 24);
  if (kind < 2) return true;
  if (colors < 1 || bits < 1 || columns < 1) return false;
  int64_t step = (colors * bits + 7) / 8, row = (colors * bits * columns + 7) / 8, made = 0;
  unsigned char *d = (unsigned char *)b->data;
  if (kind == 2) {
    for (int64_t at = 0; bits == 8 && at < b->len; at += row) for (int64_t i = step; i < row && at + i < b->len; i++) d[at + i] = (unsigned char)(d[at + i] + d[at + i - step]);
    return true;
  }
  for (int64_t at = 0; at < b->len; at += row + 1) { // the result is shorter, so it fits in the same place
    int how_row = d[at];
    int64_t n = b->len - at - 1 < row ? b->len - at - 1 : row;
    unsigned char *to = d + made, *up = made ? to - row : NULL;
    for (int64_t i = 0; i < n; i++) {
      int left = i >= step ? to[i - step] : 0, above = up ? up[i] : 0, corner = up && i >= step ? up[i - step] : 0, add = 0;
      if (how_row == 1) add = left;
      else if (how_row == 2) add = above;
      else if (how_row == 3) add = (left + above) / 2;
      else if (how_row == 4) {
        int guess = left + above - corner, a = abs(guess - left), u = abs(guess - above), c = abs(guess - corner);
        add = a <= u && a <= c ? left : u <= c ? above : corner;
      }
      to[i] = (unsigned char)(d[at + 1 + i] + add);
    }
    made += n;
    if (n < row) break;
  }
  b->len = made;
  return true;
}

static bool an_pr_85(an_pr *p, const char *in, int64_t len, an_pr_bytes *out) {
  uint32_t v = 0;
  int n = 0;
  for (int64_t i = 0; i < len && in[i] != '~'; i++) {
    unsigned char c = (unsigned char)in[i];
    if (c == 'z' && !n) { if (!an_pr_add(p, out, "\0\0\0\0", 4)) return false; continue; }
    if (c < '!' || c > 'u') continue;
    v = v * 85 + (c - '!');
    if (++n < 5) continue;
    for (int k = 24; k >= 0; k -= 8) if (!an_pr_add1(p, out, (int)(v >> k & 255))) return false;
    v = 0, n = 0;
  }
  if (n > 1) {
    for (int k = n; k < 5; k++) v = v * 85 + 84;
    for (int k = 24; n-- > 1; k -= 8) if (!an_pr_add1(p, out, (int)(v >> k & 255))) return false;
  }
  return true;
}

// The unpacked bytes of a stream. Empty for pictures, and for what is not known.
static an_pr_stream *an_pr_open(an_pr *p, const an_pr_obj *o) {
  static an_pr_stream none = {.data = ""};
  an_pr_stream *s = o->stream;
  if (o->kind != AN_PR_DICT || !s) return &none;
  if (s->done) return s;
  s->done = true, s->data = "", s->data_len = 0;
  const an_pr_obj *filter = an_pr_find(p, o, "Filter"), *how = an_pr_find(p, o, "DecodeParms");
  int count = filter->kind == AN_PR_LIST ? filter->count : filter->kind == AN_PR_NAME;
  const char *in = p->data + s->at;
  int64_t len = s->len;
  char *mine = NULL;
  if (count > 6) return s;
  for (int i = 0; i < count && p->result == AN_PR_GOOD; i++) {
    const an_pr_obj *f = filter->kind == AN_PR_LIST ? an_pr_real(p, &filter->v.items[i]) : filter;
    const an_pr_obj *h = how->kind == AN_PR_LIST ? (i < how->count ? an_pr_real(p, &how->v.items[i]) : &an_pr_nothing) : how;
    an_pr_bytes out = {0};
    bool ok = an_pr_work(p, len / 4);
    if (!ok) break;
    if (an_pr_is(f, AN_PR_NAME, "FlateDecode") || an_pr_is(f, AN_PR_NAME, "Fl")) ok = an_pr_flate(p, in, len, &out) && an_pr_rows(p, h, &out);
    else if (an_pr_is(f, AN_PR_NAME, "LZWDecode") || an_pr_is(f, AN_PR_NAME, "LZW")) ok = an_pr_lzw(p, in, len, an_pr_find_number(p, h, "EarlyChange", 1) != 0, &out) && an_pr_rows(p, h, &out);
    else if (an_pr_is(f, AN_PR_NAME, "ASCII85Decode") || an_pr_is(f, AN_PR_NAME, "A85")) ok = an_pr_85(p, in, len, &out);
    else if (an_pr_is(f, AN_PR_NAME, "ASCIIHexDecode") || an_pr_is(f, AN_PR_NAME, "AHx")) {
      int high = -1;
      for (int64_t k = 0; ok && k < len && in[k] != '>'; k++) {
        int v = an_pr_hex((unsigned char)in[k]);
        if (v < 0) continue;
        if (high < 0) high = v;
        else ok = an_pr_add1(p, &out, high << 4 | v), high = -1;
      }
      if (ok && high >= 0) ok = an_pr_add1(p, &out, high << 4);
    } else if (an_pr_is(f, AN_PR_NAME, "RunLengthDecode") || an_pr_is(f, AN_PR_NAME, "RL")) {
      for (int64_t k = 0; ok && k < len;) {
        int n = (unsigned char)in[k++];
        if (n == 128) break;
        if (n < 128) {
          int64_t some = len - k < n + 1 ? len - k : n + 1;
          ok = an_pr_add(p, &out, in + k, some), k += some;
        } else if (k < len) for (int j = 0; ok && j < 257 - n; j++) ok = an_pr_add1(p, &out, in[k]);
        if (n > 128) k++;
      }
    } else if (!an_pr_is(f, AN_PR_NAME, "Crypt")) ok = false; // a picture
    else ok = an_pr_add(p, &out, in, len);
    free(mine);
    mine = out.data, in = mine, len = out.len;
    if (!ok) { free(mine); return s; }
    p->unpacked += len;
  }
  if (p->result != AN_PR_GOOD) return free(mine), s;
  s->data = in, s->data_len = len;
  if (count && !an_pr_grow_int(p, (void **)&p->opened, &p->opened_room, p->opened_count + 1, sizeof *p->opened, AN_PR_OBJECTS)) return free(mine), s->data = "", s->data_len = 0, s;
  if (count) p->opened[p->opened_count++] = mine;
  return s;
}

// ---------- Where the objects are ----------

static void an_pr_rebuild(an_pr *p);

// Reads `12 0 obj ...` at this place. NULL: something else is there.
static an_pr_obj *an_pr_object_at(an_pr *p, int64_t at, int number) {
  an_pr_in in = {p->data, p->len, at};
  an_pr_obj a, b, c, *o;
  if (at < 0 || at >= p->len || !an_pr_next(p, &in, &p->keep, false, 0, &a) || !an_pr_next(p, &in, &p->keep, false, 0, &b) || !an_pr_next(p, &in, &p->keep, false, 0, &c)) return NULL;
  if (a.kind != AN_PR_NUMBER || a.v.number != number || b.kind != AN_PR_NUMBER || !(an_pr_is(&c, AN_PR_WORD, "obj"))) return NULL;
  if (!(o = an_pr_get(p, &p->keep, sizeof *o)) || !an_pr_next(p, &in, &p->keep, true, 0, o)) return NULL;
  if (o->kind == AN_PR_WORD || o->kind == AN_PR_CLOSE || o->kind == AN_PR_END) *o = an_pr_nothing;
  if (o->kind != AN_PR_DICT) return o;
  an_pr_skip(&in);
  if (!an_pr_starts(&in, "stream")) return o;
  in.at += 6;
  if (in.at < in.len && in.data[in.at] == '\r') in.at++;
  if (in.at < in.len && in.data[in.at] == '\n') in.at++;
  an_pr_stream *s = an_pr_get(p, &p->keep, sizeof *s);
  if (!s) return NULL;
  int64_t len = an_pr_whole(an_pr_find_number(p, o, "Length", -1), p->len - in.at), start = in.at;
  if (len >= 0) { // believed only when the end is really there
    in.at += len;
    an_pr_skip(&in);
    if (!an_pr_starts(&in, "endstream")) len = -1;
  }
  if (len < 0) {
    const char *from = p->data + start, *end = p->data + p->len, *e = from;
    while ((e = memchr(e, 'e', (size_t)(end - e))) && !(end - e >= 9 && !memcmp(e, "endstream", 9))) e++;
    len = (e ? e : end) - from;
    if (!an_pr_work(p, len / 4)) return NULL;
    if (e && len && from[len - 1] == '\n') len--;
    if (e && len && from[len - 1] == '\r') len--;
  }
  *s = (an_pr_stream){.at = start, .len = len};
  o->stream = s;
  return o;
}

// An object that is packed together with others in a stream
static an_pr_obj *an_pr_packed(an_pr *p, int64_t holder, int number, int index) {
  if (holder < 0 || holder >= p->entry_count || p->entries[holder].kind != 1) return NULL;
  const an_pr_obj *h = an_pr_load(p, (int)holder);
  const an_pr_stream *s = an_pr_open(p, h);
  int64_t first = an_pr_whole(an_pr_find_number(p, h, "First", -1), s->data_len), count = an_pr_whole(an_pr_find_number(p, h, "N", -1), AN_PR_OBJECTS);
  if (first < 0 || count < 1) return NULL;
  an_pr_in in = {s->data, first, 0};
  for (int64_t i = 0; i < count; i++) {
    an_pr_obj a, b, *o;
    if (!an_pr_next(p, &in, &p->keep, false, 0, &a) || !an_pr_next(p, &in, &p->keep, false, 0, &b) || a.kind != AN_PR_NUMBER || b.kind != AN_PR_NUMBER) return NULL;
    if (a.v.number != number || (index >= 0 && i != index)) continue;
    int64_t at = an_pr_whole(b.v.number, s->data_len - first);
    if (at < 0 || !(o = an_pr_get(p, &p->keep, sizeof *o))) return NULL;
    an_pr_in body = {s->data, s->data_len, first + at};
    if (!an_pr_next(p, &body, &p->keep, true, 0, o)) return NULL;
    if (o->kind == AN_PR_WORD || o->kind == AN_PR_CLOSE || o->kind == AN_PR_END) *o = an_pr_nothing;
    return o;
  }
  return NULL;
}

static const an_pr_obj *an_pr_load(an_pr *p, int number) {
  if (number <= 0 || number >= p->entry_count || p->deep > 24) return &an_pr_nothing;
  an_pr_entry *e = &p->entries[number];
  if (e->obj) return e->obj;
  if (e->busy || e->kind == 0 || e->kind == 3 || !an_pr_work(p, 8)) return &an_pr_nothing;
  p->deep++;
  e->busy = true;
  an_pr_obj *o = e->kind == 1 ? an_pr_object_at(p, e->at, number) : an_pr_packed(p, e->at, number, e->index);
  if (!o && e->kind == 2) o = an_pr_packed(p, p->entries[number].at, number, -1);
  if (!o && !p->rebuilt && p->result == AN_PR_GOOD) { // the list of places is wrong
    an_pr_rebuild(p);
    e = &p->entries[number];
    o = e->kind == 1 ? an_pr_object_at(p, e->at, number) : e->kind == 2 ? an_pr_packed(p, e->at, number, -1) : NULL;
  }
  p->deep--;
  e = &p->entries[number]; // it can have moved
  e->busy = false;
  if (!o && !(o = an_pr_get(p, &p->keep, sizeof *o))) return &an_pr_nothing;
  return e->obj = o;
}

static void an_pr_trailer(an_pr *p, const an_pr_obj *t, bool newer) { // the first one that is read is the newest, but not after a rebuild
  const an_pr_obj *root = an_pr_raw(p, t, "Root"), *lock = an_pr_raw(p, t, "Encrypt");
  if (lock->kind == AN_PR_DICT || lock->kind == AN_PR_REF) p->locked = true;
  if (p->info.kind != AN_PR_REF || newer) p->info = *an_pr_raw(p, t, "Info");
  if (root->kind != AN_PR_REF || (p->root && !newer)) return;
  if (!p->root && !(p->root = an_pr_get(p, &p->keep, sizeof *p->root))) return;
  *p->root = *root;
}

static void an_pr_found(an_pr *p, int64_t number, uint8_t kind, int64_t at, int index) {
  an_pr_entry *e = an_pr_entry_of(p, number);
  if (e && !e->kind) *e = (an_pr_entry){.kind = kind, .at = at, .index = index, .busy = e->busy, .obj = e->obj};
}

static int64_t an_pr_big(const char *s, int64_t n) {
  uint64_t v = 0;
  for (int64_t i = 0; i < n; i++) v = v << 8 | (unsigned char)s[i];
  return v > INT64_MAX ? INT64_MAX : (int64_t)v;
}

// The list of places as a stream. Gives its dict, or NULL.
static const an_pr_obj *an_pr_places_packed(an_pr *p, int64_t at) {
  an_pr_in in = {p->data, p->len, at};
  an_pr_obj n;
  if (!an_pr_next(p, &in, &p->keep, false, 0, &n) || n.kind != AN_PR_NUMBER || an_pr_whole(n.v.number, AN_PR_OBJECTS) < 0) return NULL;
  const an_pr_obj *o = an_pr_object_at(p, at, (int)n.v.number);
  if (!o || !o->stream || !an_pr_is(an_pr_raw(p, o, "Type"), AN_PR_NAME, "XRef")) return NULL;
  const an_pr_obj *sizes = an_pr_raw(p, o, "W"), *index = an_pr_raw(p, o, "Index");
  int64_t w[3], row = 0;
  for (int i = 0; i < 3; i++) if ((w[i] = an_pr_whole(an_pr_item(p, sizes, i, 0), 8)) < 0) return NULL; else row += w[i];
  const an_pr_stream *s = an_pr_open(p, o);
  const char *d = s->data, *end = d + s->data_len;
  if (!row) return NULL;
  for (int i = 0; i == 0 || (index->kind == AN_PR_LIST && 2 * i + 1 < index->count); i++) {
    int64_t from = an_pr_whole(an_pr_item(p, index, 2 * i, 0), AN_PR_OBJECTS), many = an_pr_whole(an_pr_item(p, index, 2 * i + 1, an_pr_find_number(p, o, "Size", 0)), AN_PR_OBJECTS);
    if (from < 0 || many < 0) return NULL;
    for (int64_t k = 0; k < many && end - d >= row; k++, d += row) {
      int64_t kind = w[0] ? an_pr_big(d, w[0]) : 1, a = an_pr_big(d + w[0], w[1]), b = an_pr_big(d + w[0] + w[1], w[2]);
      if (!an_pr_work(p, 1)) return NULL;
      an_pr_found(p, from + k, kind == 1 ? 1 : kind == 2 ? 2 : 3, a, kind == 2 && b < AN_PR_OBJECTS ? (int)b : -1);
    }
  }
  return o;
}

static const an_pr_obj *an_pr_places(an_pr *p, int64_t at) { // after `xref`, or as a stream. Gives the trailer
  an_pr_in in = {p->data, p->len, at};
  if (at < 0 || at >= p->len) return NULL;
  an_pr_skip(&in);
  if (!an_pr_starts(&in, "xref")) return an_pr_places_packed(p, in.at);
  in.at += 4;
  for (;;) {
    an_pr_obj from, many, a, b, c, *t;
    if (!an_pr_next(p, &in, &p->keep, false, 0, &from)) return NULL;
    if (an_pr_is(&from, AN_PR_WORD, "trailer")) return (t = an_pr_get(p, &p->keep, sizeof *t)) && an_pr_next(p, &in, &p->keep, true, 0, t) && t->kind == AN_PR_DICT ? t : NULL;
    if (from.kind != AN_PR_NUMBER || !an_pr_next(p, &in, &p->keep, false, 0, &many) || many.kind != AN_PR_NUMBER) return NULL;
    int64_t first = an_pr_whole(from.v.number, AN_PR_OBJECTS), count = an_pr_whole(many.v.number, AN_PR_OBJECTS);
    if (first < 0 || count < 0) return NULL;
    for (int64_t i = 0; i < count; i++) {
      if (!an_pr_next(p, &in, &p->keep, false, 0, &a) || !an_pr_next(p, &in, &p->keep, false, 0, &b) || !an_pr_next(p, &in, &p->keep, false, 0, &c)) return NULL;
      if (a.kind != AN_PR_NUMBER || b.kind != AN_PR_NUMBER || c.kind != AN_PR_WORD) return NULL;
      an_pr_found(p, first + i, *c.v.s == 'n' ? 1 : 3, an_pr_whole(a.v.number, p->len), 0);
    }
  }
}

static bool an_pr_has(const char *s, int64_t len, const char *word) {
  int64_t n = (int64_t)strlen(word);
  for (const char *e; len >= n && (e = memchr(s, *word, (size_t)(len - n + 1))); len -= e + 1 - s, s = e + 1) if (!memcmp(e, word, (size_t)n)) return true;
  return false;
}

// Looks for all objects in the whole file, when its own list is missing or wrong. A later object replaces an older one.
static void an_pr_rebuild(an_pr *p) {
  int *packed = NULL, packed_count = 0, packed_room = 0, catalog = 0;
  p->rebuilt = true;
  for (int i = 0; i < p->entry_count; i++) if (!p->entries[i].obj) p->entries[i].kind = 0;
  if (!an_pr_work(p, p->len)) return;
  for (const char *s = p->data, *end = s + p->len, *o = s; o < end && (o = memchr(o, 'o', (size_t)(end - o))); o++) {
    if (end - o < 3 || memcmp(o, "obj", 3) || o - s < 4 || !an_pr_blank((unsigned char)o[-1])) continue;
    const char *q = o - 1;
    while (q > s && an_pr_blank((unsigned char)*q)) q--;
    const char *last = q;
    while (q > s && *q >= '0' && *q <= '9') q--;
    if (q == last || !an_pr_blank((unsigned char)*q)) continue;
    while (q > s && an_pr_blank((unsigned char)*q)) q--;
    int64_t number = 0, ten = 1;
    const char *digits = q;
    while (q >= s && *q >= '0' && *q <= '9' && digits - q < 7) number += (*q-- - '0') * ten, ten *= 10;
    if (q == digits || number < 1) continue;
    an_pr_entry *e = an_pr_entry_of(p, number);
    if (!e) { if (p->result != AN_PR_GOOD) break; continue; }
    *e = (an_pr_entry){.kind = 1, .at = q + 1 - s, .busy = e->busy, .obj = e->busy ? NULL : e->obj && e->at == q + 1 - s ? e->obj : NULL};
    int64_t look = end - o < 400 ? end - o : 400;
    if (!an_pr_work(p, look / 4)) break;
    if (an_pr_has(o, look, "/ObjStm") || an_pr_has(o, look, "/XRef")) {
      if (!an_pr_grow_int(p, (void **)&packed, &packed_room, packed_count + 1, sizeof *packed, AN_PR_OBJECTS)) break;
      packed[packed_count++] = (int)number;
    }
    if (an_pr_has(o, look, "/Catalog")) catalog = (int)number;
  }
  for (const char *s = p->data, *end = s + p->len, *t = s; p->result == AN_PR_GOOD && t < end && (t = memchr(t, 't', (size_t)(end - t))); t++) {
    if (end - t < 9 || memcmp(t, "trailer", 7)) continue;
    an_pr_in in = {p->data, p->len, t - s + 7};
    an_pr_obj o;
    if (an_pr_next(p, &in, &p->keep, true, 0, &o) && o.kind == AN_PR_DICT) an_pr_trailer(p, &o, true);
  }
  for (int i = packed_count; i-- && p->result == AN_PR_GOOD;) { // the newest first
    const an_pr_obj *h = an_pr_load(p, packed[i]);
    if (an_pr_is(an_pr_find(p, h, "Type"), AN_PR_NAME, "XRef")) an_pr_trailer(p, h, false);
    if (!an_pr_is(an_pr_find(p, h, "Type"), AN_PR_NAME, "ObjStm") || p->locked) continue;
    const an_pr_stream *s = an_pr_open(p, h);
    int64_t first = an_pr_whole(an_pr_find_number(p, h, "First", -1), s->data_len), many = an_pr_whole(an_pr_find_number(p, h, "N", -1), AN_PR_OBJECTS);
    an_pr_in in = {s->data, first, 0};
    for (int64_t k = 0; k < many; k++) {
      an_pr_obj a, b;
      if (!an_pr_next(p, &in, &p->keep, false, 0, &a) || !an_pr_next(p, &in, &p->keep, false, 0, &b) || a.kind != AN_PR_NUMBER) break;
      int64_t number = an_pr_whole(a.v.number, AN_PR_OBJECTS);
      if (number > 0) an_pr_found(p, number, 2, packed[i], (int)k);
      if (number > 0 && !p->root && !catalog && an_pr_is(an_pr_find(p, an_pr_load(p, (int)number), "Type"), AN_PR_NAME, "Catalog")) catalog = (int)number;
    }
  }
  if ((!p->root || an_pr_real(p, p->root)->kind != AN_PR_DICT) && catalog && (p->root || (p->root = an_pr_get(p, &p->keep, sizeof *p->root)))) *p->root = (an_pr_obj){.kind = AN_PR_REF, .count = catalog};
  free(packed);
}

static void an_pr_start(an_pr *p) {
  int64_t tail = p->len > 2048 ? p->len - 2048 : 0, at = -1;
  for (int64_t i = tail; i + 9 <= p->len; i++) if (!memcmp(p->data + i, "startxref", 9)) at = i;
  if (at >= 0) {
    an_pr_in in = {p->data, p->len, at + 9};
    an_pr_obj n;
    at = an_pr_next(p, &in, &p->keep, false, 0, &n) && n.kind == AN_PR_NUMBER ? an_pr_whole(n.v.number, p->len) : -1;
  }
  for (int i = 0; at >= 0 && i < 500 && p->result == AN_PR_GOOD; i++) { // each change of the file added a list
    const an_pr_obj *t = an_pr_places(p, at);
    if (!t) { p->root = NULL; break; }
    an_pr_trailer(p, t, false);
    const an_pr_obj *more = an_pr_raw(p, t, "XRefStm"), *before = an_pr_raw(p, t, "Prev");
    if (more->kind == AN_PR_NUMBER) an_pr_places(p, an_pr_whole(more->v.number, p->len));
    at = before->kind == AN_PR_NUMBER ? an_pr_whole(before->v.number, p->len) : -1;
  }
  if (p->result == AN_PR_GOOD && !p->rebuilt && (!p->root || an_pr_real(p, p->root)->kind != AN_PR_DICT)) an_pr_rebuild(p);
  if (p->locked) an_pr_stop(p, AN_PR_LOCKED);
}

// ---------- Fonts: which letters the numbers in a text mean ----------

static const struct { const char *name; uint16_t letter; } an_pr_names[] = {
  {"space", 0x20}, {"nbspace", 0x20}, {"nonbreakingspace", 0x20}, {"exclam", 0x21}, {"quotedbl", 0x22}, {"numbersign", 0x23}, {"dollar", 0x24}, {"percent", 0x25},
  {"ampersand", 0x26}, {"quotesingle", 0x27}, {"parenleft", 0x28}, {"parenright", 0x29}, {"asterisk", 0x2A}, {"plus", 0x2B}, {"comma", 0x2C}, {"hyphen", 0x2D},
  {"sfthyphen", 0x2D}, {"softhyphen", 0x2D}, {"period", 0x2E}, {"slash", 0x2F}, {"zero", 0x30}, {"one", 0x31}, {"two", 0x32}, {"three", 0x33}, {"four", 0x34}, {"five",
  0x35}, {"six", 0x36}, {"seven", 0x37}, {"eight", 0x38}, {"nine", 0x39}, {"colon", 0x3A}, {"semicolon", 0x3B}, {"less", 0x3C}, {"equal", 0x3D}, {"greater", 0x3E},
  {"question", 0x3F}, {"at", 0x40}, {"bracketleft", 0x5B}, {"backslash", 0x5C}, {"bracketright", 0x5D}, {"asciicircum", 0x5E}, {"underscore", 0x5F}, {"grave", 0x60},
  {"braceleft", 0x7B}, {"bar", 0x7C}, {"braceright", 0x7D}, {"asciitilde", 0x7E}, {"exclamdown", 0xA1}, {"cent", 0xA2}, {"sterling", 0xA3}, {"currency", 0xA4}, {"yen",
  0xA5}, {"brokenbar", 0xA6}, {"section", 0xA7}, {"dieresis", 0xA8}, {"copyright", 0xA9}, {"ordfeminine", 0xAA}, {"guillemotleft", 0xAB}, {"logicalnot", 0xAC},
  {"registered", 0xAE}, {"macron", 0xAF}, {"overscore", 0xAF}, {"degree", 0xB0}, {"plusminus", 0xB1}, {"twosuperior", 0xB2}, {"threesuperior", 0xB3}, {"acute", 0xB4},
  {"mu", 0xB5}, {"paragraph", 0xB6}, {"periodcentered", 0xB7}, {"middot", 0xB7}, {"cedilla", 0xB8}, {"onesuperior", 0xB9}, {"ordmasculine", 0xBA}, {"guillemotright", 0xBB},
  {"onequarter", 0xBC}, {"onehalf", 0xBD}, {"threequarters", 0xBE}, {"questiondown", 0xBF}, {"AE", 0xC6}, {"Eth", 0xD0}, {"multiply", 0xD7}, {"Oslash", 0xD8}, {"Thorn",
  0xDE}, {"germandbls", 0xDF}, {"ae", 0xE6}, {"eth", 0xF0}, {"divide", 0xF7}, {"oslash", 0xF8}, {"thorn", 0xFE}, {"Dcroat", 0x110}, {"dcroat", 0x111}, {"Hbar", 0x126},
  {"hbar", 0x127}, {"dotlessi", 0x131}, {"IJ", 0x132}, {"ij", 0x133}, {"kgreenlandic", 0x138}, {"Ldot", 0x13F}, {"ldot", 0x140}, {"Lslash", 0x141}, {"lslash", 0x142},
  {"napostrophe", 0x149}, {"Eng", 0x14A}, {"eng", 0x14B}, {"OE", 0x152}, {"oe", 0x153}, {"Tbar", 0x166}, {"tbar", 0x167}, {"longs", 0x17F}, {"Schwa", 0x18F}, {"florin",
  0x192}, {"Ohorn", 0x1A0}, {"ohorn", 0x1A1}, {"Uhorn", 0x1AF}, {"uhorn", 0x1B0}, {"dotlessj", 0x237}, {"schwa", 0x259}, {"circumflex", 0x2C6}, {"caron", 0x2C7}, {"breve",
  0x2D8}, {"dotaccent", 0x2D9}, {"ring", 0x2DA}, {"ogonek", 0x2DB}, {"tilde", 0x2DC}, {"hungarumlaut", 0x2DD}, {"tonos", 0x384}, {"dieresistonos", 0x385}, {"Alpha", 0x391},
  {"Beta", 0x392}, {"Gamma", 0x393}, {"Delta", 0x394}, {"Epsilon", 0x395}, {"Zeta", 0x396}, {"Eta", 0x397}, {"Theta", 0x398}, {"Iota", 0x399}, {"Kappa", 0x39A}, {"Lambda",
  0x39B}, {"Mu", 0x39C}, {"Nu", 0x39D}, {"Xi", 0x39E}, {"Omicron", 0x39F}, {"Pi", 0x3A0}, {"Rho", 0x3A1}, {"Sigma", 0x3A3}, {"Tau", 0x3A4}, {"Upsilon", 0x3A5}, {"Phi",
  0x3A6}, {"Chi", 0x3A7}, {"Psi", 0x3A8}, {"Omega", 0x3A9}, {"alpha", 0x3B1}, {"beta", 0x3B2}, {"gamma", 0x3B3}, {"delta", 0x3B4}, {"epsilon", 0x3B5}, {"zeta", 0x3B6},
  {"eta", 0x3B7}, {"theta", 0x3B8}, {"iota", 0x3B9}, {"kappa", 0x3BA}, {"lambda", 0x3BB}, {"nu", 0x3BD}, {"xi", 0x3BE}, {"omicron", 0x3BF}, {"pi", 0x3C0}, {"rho", 0x3C1},
  {"sigma1", 0x3C2}, {"sigma", 0x3C3}, {"tau", 0x3C4}, {"upsilon", 0x3C5}, {"phi", 0x3C6}, {"chi", 0x3C7}, {"psi", 0x3C8}, {"omega", 0x3C9}, {"theta1", 0x3D1}, {"Upsilon1",
  0x3D2}, {"phi1", 0x3D5}, {"omega1", 0x3D6}, {"endash", 0x2013}, {"emdash", 0x2014}, {"afii00208", 0x2015}, {"quoteleft", 0x2018}, {"quoteright", 0x2019},
  {"quotesinglbase", 0x201A}, {"quotedblleft", 0x201C}, {"quotedblright", 0x201D}, {"quotedblbase", 0x201E}, {"dagger", 0x2020}, {"daggerdbl", 0x2021}, {"bullet", 0x2022},
  {"ellipsis", 0x2026}, {"perthousand", 0x2030}, {"minute", 0x2032}, {"second", 0x2033}, {"guilsinglleft", 0x2039}, {"guilsinglright", 0x203A}, {"exclamdbl", 0x203C},
  {"fraction", 0x2044}, {"zerosuperior", 0x2070}, {"foursuperior", 0x2074}, {"fivesuperior", 0x2075}, {"sixsuperior", 0x2076}, {"sevensuperior", 0x2077}, {"eightsuperior",
  0x2078}, {"ninesuperior", 0x2079}, {"zeroinferior", 0x2080}, {"oneinferior", 0x2081}, {"twoinferior", 0x2082}, {"threeinferior", 0x2083}, {"fourinferior", 0x2084},
  {"fiveinferior", 0x2085}, {"sixinferior", 0x2086}, {"seveninferior", 0x2087}, {"eightinferior", 0x2088}, {"nineinferior", 0x2089}, {"franc", 0x20A3}, {"lira", 0x20A4},
  {"peseta", 0x20A7}, {"dong", 0x20AB}, {"Euro", 0x20AC}, {"euro", 0x20AC}, {"afii61289", 0x2113}, {"afii61352", 0x2116}, {"numero", 0x2116}, {"trademark", 0x2122},
  {"estimated", 0x212E}, {"oneeighth", 0x215B}, {"threeeighths", 0x215C}, {"fiveeighths", 0x215D}, {"seveneighths", 0x215E}, {"arrowleft", 0x2190}, {"arrowup", 0x2191},
  {"arrowright", 0x2192}, {"arrowdown", 0x2193}, {"arrowboth", 0x2194}, {"arrowdblleft", 0x21D0}, {"arrowdblright", 0x21D2}, {"arrowdblboth", 0x21D4}, {"universal",
  0x2200}, {"partialdiff", 0x2202}, {"existential", 0x2203}, {"emptyset", 0x2205}, {"increment", 0x2206}, {"gradient", 0x2207}, {"element", 0x2208}, {"notelement", 0x2209},
  {"suchthat", 0x220B}, {"product", 0x220F}, {"summation", 0x2211}, {"minus", 0x2212}, {"asteriskmath", 0x2217}, {"radical", 0x221A}, {"proportional", 0x221D}, {"infinity",
  0x221E}, {"angle", 0x2220}, {"logicaland", 0x2227}, {"logicalor", 0x2228}, {"intersection", 0x2229}, {"union", 0x222A}, {"integral", 0x222B}, {"therefore", 0x2234},
  {"similar", 0x223C}, {"congruent", 0x2245}, {"approxequal", 0x2248}, {"notequal", 0x2260}, {"equivalence", 0x2261}, {"lessequal", 0x2264}, {"greaterequal", 0x2265},
  {"propersubset", 0x2282}, {"propersuperset", 0x2283}, {"reflexsubset", 0x2286}, {"reflexsuperset", 0x2287}, {"circleplus", 0x2295}, {"circlemultiply", 0x2297},
  {"perpendicular", 0x22A5}, {"periodcentered.math", 0x22C5}, {"dotmath", 0x22C5}, {"angleleft", 0x2329}, {"angleright", 0x232A}, {"filledbox", 0x25A0}, {"H22073", 0x25A1},
  {"H18543", 0x25AA}, {"triagup", 0x25B2}, {"triagdn", 0x25BC}, {"lozenge", 0x25CA}, {"circle", 0x25CB}, {"H18533", 0x25CF}, {"openbullet", 0x25E6}, {"spade", 0x2660},
  {"club", 0x2663}, {"heart", 0x2665}, {"diamond", 0x2666}, {"checkmark", 0x2713}};
static const uint16_t an_pr_mac[128] = {
  0xC4, 0xC5, 0xC7, 0xC9, 0xD1, 0xD6, 0xDC, 0xE1, 0xE0, 0xE2, 0xE4, 0xE3, 0xE5, 0xE7, 0xE9, 0xE8, 0xEA, 0xEB, 0xED, 0xEC, 0xEE, 0xEF, 0xF1, 0xF3, 0xF2, 0xF4, 0xF6, 0xF5,
  0xFA, 0xF9, 0xFB, 0xFC, 0x2020, 0xB0, 0xA2, 0xA3, 0xA7, 0x2022, 0xB6, 0xDF, 0xAE, 0xA9, 0x2122, 0xB4, 0xA8, 0x2260, 0xC6, 0xD8, 0x221E, 0xB1, 0x2264, 0x2265, 0xA5, 0xB5,
  0x2202, 0x2211, 0x220F, 0x3C0, 0x222B, 0xAA, 0xBA, 0x3A9, 0xE6, 0xF8, 0xBF, 0xA1, 0xAC, 0x221A, 0x192, 0x2248, 0x2206, 0xAB, 0xBB, 0x2026, 0x20, 0xC0, 0xC3, 0xD5, 0x152,
  0x153, 0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0xF7, 0x25CA, 0xFF, 0x178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02, 0x2021, 0xB7, 0x201A, 0x201E, 0x2030,
  0xC2, 0xCA, 0xC1, 0xCB, 0xC8, 0xCD, 0xCE, 0xCF, 0xCC, 0xD3, 0xD4, 0x0, 0xD2, 0xDA, 0xDB, 0xD9, 0x131, 0x2C6, 0x2DC, 0xAF, 0x2D8, 0x2D9, 0x2DA, 0xB8, 0x2DD, 0x2DB, 0x2C7};
static const uint16_t an_pr_win[32] = {0x20AC, 0x2022, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x2022, 0x17D, 0x2022, 0x2022, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x2022, 0x17E, 0x178};
static const uint16_t an_pr_standard[128] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xA1, 0xA2, 0xA3, 0x2044, 0xA5, 0x192, 0xA7, 0xA4, 0x27, 0x201C, 0xAB,
  0x2039, 0x203A, 0xFB01, 0xFB02, 0, 0x2013, 0x2020, 0x2021, 0xB7, 0, 0xB6, 0x2022, 0x201A, 0x201E, 0x201D, 0xBB, 0x2026, 0x2030, 0, 0xBF, 0, 0x60, 0xB4, 0x2C6, 0x2DC,
  0xAF, 0x2D8, 0x2D9, 0xA8, 0, 0x2DA, 0xB8, 0, 0x2DD, 0x2DB, 0x2C7, 0x2014, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xC6, 0, 0xAA, 0, 0, 0, 0, 0x141, 0xD8, 0x152,
  0xBA, 0, 0, 0, 0, 0, 0xE6, 0, 0, 0, 0x131, 0, 0, 0x142, 0xF8, 0x153, 0xDF, 0, 0, 0, 0};
static const uint16_t an_pr_symbol[256] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x20, 0x21, 0x2200, 0x23, 0x2203, 0x25, 0x26, 0x220B, 0x28, 0x29, 0x2217,
  0x2B, 0x2C, 0x2212, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x2245, 0x391, 0x392, 0x3A7, 0x394, 0x395,
  0x3A6, 0x393, 0x397, 0x399, 0x3D1, 0x39A, 0x39B, 0x39C, 0x39D, 0x39F, 0x3A0, 0x398, 0x3A1, 0x3A3, 0x3A4, 0x3A5, 0x3C2, 0x3A9, 0x39E, 0x3A8, 0x396, 0x5B, 0x2234, 0x5D,
  0x22A5, 0x5F, 0, 0x3B1, 0x3B2, 0x3C7, 0x3B4, 0x3B5, 0x3C6, 0x3B3, 0x3B7, 0x3B9, 0x3D5, 0x3BA, 0x3BB, 0x3BC, 0x3BD, 0x3BF, 0x3C0, 0x3B8, 0x3C1, 0x3C3, 0x3C4, 0x3C5, 0x3D6,
  0x3C9, 0x3BE, 0x3C8, 0x3B6, 0x7B, 0x7C, 0x7D, 0x223C, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x20AC, 0x3D2,
  0x2032, 0x2264, 0x2044, 0x221E, 0x192, 0x2663, 0x2666, 0x2665, 0x2660, 0x2194, 0x2190, 0x2191, 0x2192, 0x2193, 0xB0, 0xB1, 0x2033, 0x2265, 0xD7, 0x221D, 0x2202, 0x2022,
  0xF7, 0x2260, 0x2261, 0x2248, 0x2026, 0, 0, 0, 0, 0, 0, 0, 0x2297, 0x2295, 0x2205, 0x2229, 0x222A, 0x2283, 0x2287, 0, 0x2282, 0x2286, 0x2208, 0x2209, 0x2220, 0x2207,
  0xAE, 0xA9, 0x2122, 0x220F, 0x221A, 0x22C5, 0xAC, 0x2227, 0x2228, 0x21D4, 0x21D0, 0, 0x21D2, 0, 0x25CA, 0x2329, 0, 0, 0, 0x2211, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x232A,
  0x222B, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

// The name of a letter in a font, such as A, eacute, uni0627 or f_i. 0: not known. Two or three letters in one sign give their U+FB00 number.
static uint32_t an_pr_name(const char *s, int64_t len) {
  static const struct { const char *name; uint16_t mark; } marks[] = {{"acute", 0x301}, {"grave", 0x300}, {"circumflex", 0x302}, {"tilde", 0x303}, {"dieresis", 0x308}, {"ring", 0x30A}, {"caron", 0x30C},
    {"cedilla", 0x327}, {"commaaccent", 0x327}, {"ogonek", 0x328}, {"macron", 0x304}, {"breve", 0x306}, {"dotaccent", 0x307}, {"hungarumlaut", 0x30B}};
  static const struct { const char *name; uint16_t letter; } joined[] = {{"ff", 0xFB00}, {"fi", 0xFB01}, {"fl", 0xFB02}, {"ffi", 0xFB03}, {"ffl", 0xFB04}, {"f_f", 0xFB00}, {"f_i", 0xFB01}, {"f_l", 0xFB02}, {"f_f_i", 0xFB03}, {"f_f_l", 0xFB04},
    {"scommaaccent", 0x219}, {"Scommaaccent", 0x218}};
#define IS(word) (strlen(word) == (size_t)len && !memcmp(word, s, (size_t)len))
  const char *dot = len > 1 ? memchr(s + 1, '.', (size_t)len - 1) : NULL; // a.sc, one.alt
  if (dot) len = dot - s;
  if (len < 1 || len > 40) return 0;
  if (len == 1) return (*s >= 'A' && *s <= 'Z') || (*s >= 'a' && *s <= 'z') ? (uint32_t)*s : 0;
  for (size_t i = 0; i < sizeof an_pr_names / sizeof *an_pr_names; i++) if (IS(an_pr_names[i].name)) return an_pr_names[i].letter;
  for (size_t i = 0; i < sizeof joined / sizeof *joined; i++) if (IS(joined[i].name)) return joined[i].letter;
  int64_t skip = len >= 7 && !memcmp(s, "uni", 3) ? 3 : *s == 'u' && len >= 5 && len <= 7 ? 1 : 0;
  if (skip) {
    uint32_t v = 0;
    int64_t i = skip, end = skip == 3 ? 7 : len;
    for (; i < end && an_pr_hex((unsigned char)s[i]) >= 0; i++) v = v << 4 | (uint32_t)an_pr_hex((unsigned char)s[i]);
    if (i == end) return v;
  }
  if (len == 9 && !memcmp(s, "afii", 4)) { // the names of Adobe for Russian and Arabic letters
    int v = 0;
    for (int64_t i = 4; i < 9; i++) v = v * 10 + (s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : 0);
    if (v == 10023 || v == 10071) return v == 10023 ? 0x401 : 0x451;
    if (v >= 10017 && v <= 10049) return (uint32_t)(0x410 + v - 10017 - (v > 10023));
    if (v >= 10065 && v <= 10097) return (uint32_t)(0x430 + v - 10065 - (v > 10071));
    if (v >= 57392 && v <= 57401) return (uint32_t)(0x660 + v - 57392);
    if (v >= 57409 && v <= 57434) return (uint32_t)(0x621 + v - 57409);
    if (v >= 57440 && v <= 57458) return (uint32_t)(0x640 + v - 57440);
    return v == 57388 ? 0x60C : v == 57403 ? 0x61B : v == 57407 ? 0x61F : v == 57506 ? 0x67E : v == 57507 ? 0x686 : v == 57508 ? 0x698 : v == 57509 ? 0x6AF : v == 57511 ? 0x679 : v == 57512 ? 0x688 : v == 57513 ? 0x691 : v == 57514 ? 0x6BA : v == 57519 ? 0x6D2 : 0;
  }
  for (size_t i = 0; i < sizeof marks / sizeof *marks; i++) if (IS(marks[i].name) == 0 && strlen(marks[i].name) == (size_t)len - 1 && !memcmp(s + 1, marks[i].name, (size_t)len - 1)) {
    unsigned c[2] = {(unsigned char)*s, marks[i].mark};
    return an_uni_compose(c, 2) == 1 ? c[0] : (unsigned char)*s;
  }
#undef IS
  return 0;
}

static uint32_t an_pr_code(const an_pr_obj *text) { // up to 4 bytes as a number
  return text->kind == AN_PR_TEXT && text->count <= 4 ? (uint32_t)an_pr_big(text->v.s, text->count) : UINT32_MAX;
}

static int an_pr_halves(const char *s, int len, uint32_t *out, int most) { // UTF-16, the high byte first
  int n = 0;
  for (int i = 0; i + 1 < len && n < most; i += 2) {
    uint32_t c = (uint32_t)((unsigned char)s[i] << 8 | (unsigned char)s[i + 1]);
    if (c >= 0xD800 && c < 0xDC00 && i + 3 < len) {
      uint32_t low = (uint32_t)((unsigned char)s[i + 2] << 8 | (unsigned char)s[i + 3]);
      if (low >= 0xDC00 && low < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00), i += 2;
    }
    out[n++] = c;
  }
  if (len == 1 && most) out[n++] = (unsigned char)*s; // against the rules, but seen
  return n;
}

static bool an_pr_range_add(an_pr *p, an_pr_range **list, int *count, int *room, an_pr_range r, const an_pr_obj *text) {
  if (r.from > r.to || r.to == UINT32_MAX) return true;
  if (text) {
    uint32_t *to = text->kind == AN_PR_TEXT ? an_pr_get(p, &p->keep, (text->count / 2 + 1) * (int64_t)sizeof *to) : NULL;
    if (!to) return p->result == AN_PR_GOOD;
    r.letters = to, r.count = an_pr_halves(text->v.s, text->count, to, text->count / 2 + 1);
  }
  if (!an_pr_grow_int(p, (void **)list, room, *count + 1, sizeof **list, 1 << 20)) return false;
  r.order = *count;
  (*list)[(*count)++] = r;
  return true;
}

static int an_pr_range_order(const void *a, const void *b) {
  const an_pr_range *x = a, *y = b;
  return x->from != y->from ? (x->from < y->from ? -1 : 1) : (x->order > y->order) - (x->order < y->order);
}

// Reads a map from codes to letters, or from codes to signs.
static bool an_pr_map_read(an_pr *p, const an_pr_stream *s, an_pr_map *map) {
  an_pr_in in = {s->data, s->data_len, 0};
  an_pr_obj o, had[2] = {{0}, {0}};
  an_pr_range *list = NULL;
  int count = 0, room = 0, mode = 0, n = 0;
  bool ok = true;
  while (ok && (ok = an_pr_next(p, &in, &p->keep, false, 0, &o)) && o.kind != AN_PR_END) {
    if (o.kind == AN_PR_WORD) {
      mode = an_pr_is(&o, AN_PR_WORD, "begincodespacerange") ? 1 : an_pr_is(&o, AN_PR_WORD, "beginbfchar") ? 2 : an_pr_is(&o, AN_PR_WORD, "beginbfrange") ? 3 : an_pr_is(&o, AN_PR_WORD, "begincidchar") ? 4 : an_pr_is(&o, AN_PR_WORD, "begincidrange") ? 5 : 0;
      n = 0;
      continue;
    }
    if (!mode) continue;
    if (n < ((mode & 1) && mode > 1 ? 2 : 1)) { had[n++] = o; continue; }
    n = 0;
    an_pr_range r = {.from = an_pr_code(&had[0]), .to = an_pr_code(&had[mode & 1])};
    if (mode == 1) {
      if (had[0].kind == AN_PR_TEXT && o.kind == AN_PR_TEXT && had[0].count == o.count && o.count >= 1 && o.count <= 4)
        for (int c = (unsigned char)had[0].v.s[0]; c <= (unsigned char)o.v.s[0]; c++) map->sizes[c] = (uint8_t)o.count;
    } else if (mode >= 4) {
      r.number = (uint32_t)(o.kind == AN_PR_NUMBER && o.v.number >= 0 && o.v.number < 65536 ? o.v.number : 0);
      ok = an_pr_range_add(p, &list, &count, &room, r, NULL);
    } else if (o.kind != AN_PR_LIST) ok = an_pr_range_add(p, &list, &count, &room, r, &o);
    else for (int i = 0; ok && i < o.count && r.from <= r.to - (uint32_t)i && (uint32_t)i <= r.to; i++) ok = an_pr_range_add(p, &list, &count, &room, (an_pr_range){.from = r.from + (uint32_t)i, .to = r.from + (uint32_t)i}, &o.v.items[i]);
  }
  if (ok && count && (map->items = an_pr_get(p, &p->keep, count * (int64_t)sizeof *list))) {
    qsort(list, (size_t)count, sizeof *list, an_pr_range_order);
    memcpy(map->items, list, (size_t)count * sizeof *list);
    map->count = count;
  }
  free(list);
  return ok;
}

static const an_pr_range *an_pr_map_find(const an_pr_map *map, uint32_t code) {
  int low = 0, high = map->count;
  while (low < high) {
    int mid = (low + high) / 2;
    if (map->items[mid].from <= code) low = mid + 1;
    else high = mid;
  }
  for (int i = low; i-- && i >= low - 4;) if (map->items[i].to >= code) return &map->items[i];
  return NULL;
}

static int an_pr_wide_order(const void *a, const void *b) {
  const an_pr_wide *x = a, *y = b;
  return (x->from > y->from) - (x->from < y->from);
}

static bool an_pr_has_name(const an_pr_obj *name, const char *part) { return name->kind == AN_PR_NAME && an_pr_has(name->v.s, name->count, part); }

static void an_pr_font_simple(an_pr *p, const an_pr_obj *dict, an_pr_font *f) {
  const an_pr_obj *base = an_pr_find(p, dict, "BaseFont"), *encoding = an_pr_find(p, dict, "Encoding"), *kind = an_pr_find(p, dict, "Subtype"), *about = an_pr_find(p, dict, "FontDescriptor");
  const an_pr_obj *name = encoding->kind == AN_PR_DICT ? an_pr_find(p, encoding, "BaseEncoding") : encoding;
  bool symbol = an_pr_has_name(base, "Symbol") && !an_pr_has_name(base, "Segoe"), signs = an_pr_has_name(base, "ZapfDingbats"), mac = an_pr_is(name, AN_PR_NAME, "MacRomanEncoding");
  bool standard = an_pr_is(name, AN_PR_NAME, "StandardEncoding") || (name->kind != AN_PR_NAME && !an_pr_is(kind, AN_PR_NAME, "TrueType"));
  for (int c = 32; c < 256; c++) {
    static const uint8_t other[][2] = {{0x25, 0}, {0x2A, 1}, {0x2B, 2}, {0x48, 3}, {0x6C, 4}, {0x6E, 5}, {0x73, 6}, {0x74, 7}, {0x75, 8}, {0x77, 9}};
    static const uint16_t to[] = {0x260E, 0x261B, 0x261E, 0x2605, 0x25CF, 0x25A0, 0x25B2, 0x25BC, 0x25C6, 0x25D7};
    f->letters[c] = signs ? (c > 32 && c < 127 ? 0x2701 + (uint32_t)c - 33 : c == 32 ? 32 : 0) : symbol ? an_pr_symbol[c] : c == 127 ? 0 : c < 127 ? (uint32_t)c : mac ? an_pr_mac[c - 128] : standard ? an_pr_standard[c - 128] : c < 160 ? an_pr_win[c - 128] : (uint32_t)c;
    for (int i = 0; signs && i < 10; i++) if (other[i][0] == c) f->letters[c] = to[other[i][1]];
  }
  if (standard && !signs && !symbol) f->letters['\''] = 0x2019, f->letters['`'] = 0x2018;
  const an_pr_obj *own = an_pr_find(p, encoding, "Differences");
  for (int i = 0, code = 0; own->kind == AN_PR_LIST && i < own->count && an_pr_work(p, 20); i++) {
    const an_pr_obj *o = an_pr_real(p, &own->v.items[i]);
    if (o->kind == AN_PR_NUMBER) code = (int)an_pr_whole(o->v.number, 255);
    else if (o->kind == AN_PR_NAME && code >= 0 && code < 256) f->letters[code++] = an_pr_name(o->v.s, o->count);
  }
  const an_pr_obj *widths = an_pr_find(p, dict, "Widths"), *matrix = an_pr_find(p, dict, "FontMatrix");
  bool three = an_pr_is(kind, AN_PR_NAME, "Type3"), known = widths->kind == AN_PR_LIST;
  int64_t first = an_pr_whole(an_pr_find_number(p, dict, "FirstChar", 0), 255);
  double missing = an_pr_find_number(p, about, "MissingWidth", 0);
  f->scale = three ? fabs(an_pr_item(p, matrix, 0, 0.001)) : 0.001;
  for (int c = 0; c < 256; c++) {
    double w = missing;
    int ansi = f->letters[c] ? an_pdf_code(f->letters[c]) : 0;
    if (known && first >= 0 && c >= first && c - first < widths->count) w = an_pr_item(p, widths, c - (int)first, missing);
    else if (!known) w = an_pr_has_name(base, "Courier") ? 600 : ansi >= 32 ? an_pdf_widths[an_pr_has_name(base, "Bold")][ansi - 32] : 500;
    f->widths[c] = (float)w;
  }
}

static void an_pr_font_two(an_pr *p, const an_pr_obj *dict, an_pr_font *f) {
  const an_pr_obj *encoding = an_pr_find(p, dict, "Encoding"), *kids = an_pr_find(p, dict, "DescendantFonts");
  const an_pr_obj *kid = kids->kind == AN_PR_LIST && kids->count ? an_pr_real(p, &kids->v.items[0]) : kids;
  f->two = true, f->scale = 0.001, f->normal = an_pr_find_number(p, kid, "DW", 1000);
  if (encoding->stream) f->has_code = true, an_pr_map_read(p, an_pr_open(p, encoding), &f->code), f->down = an_pr_find_number(p, encoding, "WMode", 0) == 1;
  if (encoding->kind == AN_PR_NAME) {
    f->down = encoding->count > 2 && !memcmp(encoding->v.s + encoding->count - 2, "-V", 2);
    f->unicode = an_pr_has_name(encoding, "UCS2") || an_pr_has_name(encoding, "UTF16");
    f->coded = !f->unicode && !an_pr_has_name(encoding, "Identity"); // an old way of writing, with codes of one or two bytes
  }
  const an_pr_obj *w = an_pr_find(p, kid, "W");
  if (w->kind != AN_PR_LIST || !w->count || !(f->wides = an_pr_get(p, &p->keep, (w->count / 2 + 1) * (int64_t)sizeof *f->wides))) return;
  for (int i = 0; i + 1 < w->count && an_pr_work(p, 4);) {
    const an_pr_obj *second = an_pr_real(p, &w->v.items[i + 1]);
    int64_t from = an_pr_whole(an_pr_item(p, w, i, -1), 65535);
    if (second->kind == AN_PR_LIST) {
      if (from >= 0 && second->count) f->wides[f->wide_count++] = (an_pr_wide){(uint32_t)from, (uint32_t)(from + second->count - 1), 0, second};
      i += 2;
    } else {
      int64_t to = an_pr_whole(second->kind == AN_PR_NUMBER ? second->v.number : -1, 65535);
      if (from >= 0 && to >= from) f->wides[f->wide_count++] = (an_pr_wide){(uint32_t)from, (uint32_t)to, an_pr_item(p, w, i + 2, f->normal), NULL};
      i += 3;
    }
  }
  qsort(f->wides, (size_t)f->wide_count, sizeof *f->wides, an_pr_wide_order);
}

static an_pr_font *an_pr_font_of(an_pr *p, const an_pr_obj *dict) {
  if (dict->kind != AN_PR_DICT) return NULL;
  if (dict->font) return dict->font;
  an_pr_font *f = an_pr_get(p, &p->keep, sizeof *f);
  if (!f) return NULL;
  ((an_pr_obj *)dict)->font = f;
  if (an_pr_is(an_pr_find(p, dict, "Subtype"), AN_PR_NAME, "Type0")) an_pr_font_two(p, dict, f);
  else an_pr_font_simple(p, dict, f);
  const an_pr_obj *text = an_pr_find(p, dict, "ToUnicode");
  if (text->stream) an_pr_map_read(p, an_pr_open(p, text), &f->text);
  return f;
}

static double an_pr_wide_of(an_pr *p, const an_pr_font *f, uint32_t sign) {
  if (!f->two) return f->widths[sign & 255] * f->scale;
  int low = 0, high = f->wide_count;
  while (low < high) {
    int mid = (low + high) / 2;
    if (f->wides[mid].from <= sign) low = mid + 1;
    else high = mid;
  }
  const an_pr_wide *w = low ? &f->wides[low - 1] : NULL;
  return (w && sign <= w->to ? w->list ? an_pr_item(p, w->list, (int)(sign - w->from), f->normal) : w->wide : f->normal) * f->scale;
}

// ---------- The commands of a page ----------

static an_pr_matrix an_pr_times(an_pr_matrix m, an_pr_matrix n) {
  return (an_pr_matrix){m.a * n.a + m.b * n.c, m.a * n.b + m.b * n.d, m.c * n.a + m.d * n.c, m.c * n.b + m.d * n.d, m.e * n.a + m.f * n.c + n.e, m.e * n.b + m.f * n.d + n.f};
}
static an_pr_matrix an_pr_matrix_of(an_pr *p, const an_pr_obj *list) {
  if (list->kind != AN_PR_LIST || list->count < 6) return (an_pr_matrix){1, 0, 0, 1, 0, 0};
  return (an_pr_matrix){an_pr_item(p, list, 0, 1), an_pr_item(p, list, 1, 0), an_pr_item(p, list, 2, 0), an_pr_item(p, list, 3, 1), an_pr_item(p, list, 4, 0), an_pr_item(p, list, 5, 0)};
}

static bool an_pr_letter_add(an_pr *p, uint32_t c) {
  if (!an_pr_grow_int(p, (void **)&p->letters, &p->letter_room, p->letter_count + 1, sizeof *p->letters, AN_PR_GLYPHS * 4)) return false;
  p->letters[p->letter_count++] = c;
  return true;
}

static bool an_pr_sign_add(an_pr *p, an_pr_sign s) { // its letters were added last, from s.text on
  s.count = (short)(p->letter_count - s.text);
  if (!s.count) return true;
  if (!isfinite(s.x) || !isfinite(s.y) || !isfinite(s.wide) || !isfinite(s.size)) return p->letter_count = s.text, true;
  if (!an_pr_grow_int(p, (void **)&p->signs, &p->sign_room, p->sign_count + 1, sizeof *p->signs, AN_PR_GLYPHS)) return false;
  p->signs[p->sign_count++] = s;
  return true;
}

static bool an_pr_show(an_pr *p, an_pr_state *t, an_pr_matrix *text, const an_pr_obj *o) {
  const an_pr_font *f = t->font;
  if (o->kind != AN_PR_TEXT || !f) return true;
  an_pr_matrix m = an_pr_times(*text, t->at);
  double way_x = f->down ? -m.c : m.a * t->stretch, way_y = f->down ? -m.d : m.b * t->stretch;
  if (t->size < 0) way_x = -way_x, way_y = -way_y;
  double angle = atan2(way_y, way_x), size = fabs(t->size) * hypot(m.c, m.d), along = fabs(t->size) * hypot(way_x, way_y);
  int turn = (int)lround(angle * 180 / 3.14159265358979323846);
  if (turn == -180) turn = 180;
  double across_x = cos(turn * 3.14159265358979323846 / 180), across_y = sin(turn * 3.14159265358979323846 / 180);
  if (!an_pr_work(p, 8 + o->count * 8)) return false;
  for (int i = 0; i < o->count;) {
    int n = 1;
    unsigned char first = (unsigned char)o->v.s[i];
    if (f->two) n = f->has_code && f->code.sizes[first] ? f->code.sizes[first] : f->coded && f->text.sizes[first] ? f->text.sizes[first] : 2;
    if (n > o->count - i) n = o->count - i;
    uint32_t code = (uint32_t)an_pr_big(o->v.s + i, n), sign = code;
    i += n;
    if (f->has_code) {
      const an_pr_range *r = an_pr_map_find(&f->code, code);
      sign = r ? r->number + (code - r->from) : 0;
    }
    double wide = f->down ? 1 : an_pr_wide_of(p, f, sign), x = t->rise * m.c + m.e, y = t->rise * m.d + m.f;
    an_pr_sign s = {.x = (float)(x * across_x + y * across_y), .y = (float)(y * across_x - x * across_y), .wide = (float)(wide * along), .size = (float)size, .text = p->letter_count, .angle = (short)turn};
    if (p->hidden) { // the marks say what is written here
      if (!p->has_box) p->box[0] = s.x, p->box[1] = s.x + s.wide, p->box[2] = s.y, p->box[3] = s.size, p->box_angle = s.angle, p->has_box = true;
      else if (s.angle == p->box_angle) p->box[0] = fmin(p->box[0], s.x), p->box[1] = fmax(p->box[1], s.x + s.wide);
    } else {
      const an_pr_range *r = an_pr_map_find(&f->text, code);
      bool ok = true;
      if (r && r->count) {
        int most = r->count > 60 ? 60 : r->count;
        for (int k = 0; ok && k < most; k++) if (r->letters[k]) ok = an_pr_letter_add(p, r->letters[k] + (k == r->count - 1 ? code - r->from : 0));
      } else ok = an_pr_letter_add(p, f->two ? (f->unicode ? code : 0xFFFD) : f->letters[code & 255] ? f->letters[code & 255] : 0xFFFD);
      if (!ok || !an_pr_sign_add(p, s)) return false;
    }
    double move = wide * t->size + t->space + (n == 1 && code == 32 ? t->word : 0);
    an_pr_matrix step = {1, 0, 0, 1, f->down ? 0 : move * t->stretch, f->down ? -move : 0};
    *text = an_pr_times(step, *text);
    m = an_pr_times(*text, t->at);
  }
  return true;
}

static bool an_pr_marks_end(an_pr *p) { // writes the text that the marks gave
  const an_pr_obj *o = p->own;
  p->hidden = 0, p->own = NULL;
  if (!p->has_box || o->kind != AN_PR_TEXT) return true;
  const unsigned char *s = (const unsigned char *)o->v.s;
  an_pr_sign sign = {.x = (float)p->box[0], .y = (float)p->box[2], .wide = (float)(p->box[1] - p->box[0]), .size = (float)p->box[3], .text = p->letter_count, .angle = p->box_angle};
  int n = o->count < 20000 ? o->count : 20000;
  if (n > 1 && s[0] == 0xFE && s[1] == 0xFF) {
    for (int i = 2; i + 1 < n; i += 2) {
      uint32_t c[1];
      int pair = s[i] >= 0xD8 && s[i] < 0xDC && i + 3 < n ? 4 : 2;
      if (an_pr_halves(o->v.s + i, pair, c, 1) && !an_pr_letter_add(p, c[0])) return false;
      if (pair == 4) i += 2;
    }
  } else for (int i = 0; i < n; i++) if (!an_pr_letter_add(p, s[i] >= 128 && s[i] < 160 ? an_pr_win[s[i] - 128] : s[i])) return false;
  return an_pr_sign_add(p, sign);
}

static const an_pr_obj *an_pr_resource(an_pr *p, const an_pr_obj *all, const char *kind, const an_pr_obj *name) {
  const an_pr_obj *some = an_pr_find(p, all, kind);
  if (name->kind != AN_PR_NAME || some->kind != AN_PR_DICT || !an_pr_work(p, 1 + some->count / 4)) return &an_pr_nothing;
  for (int i = 0; i < some->count; i++) {
    const an_pr_obj *key = &some->v.items[2 * i];
    if (key->kind == AN_PR_NAME && key->count == name->count && !memcmp(key->v.s, name->v.s, (size_t)key->count)) return an_pr_real(p, key + 1);
  }
  return &an_pr_nothing;
}

static void an_pr_picture_skip(an_pr *p, an_pr_in *in) { // after BI: a small picture in the page. Its bytes end with EI
  const char *s = in->data;
  int64_t i = in->at;
  while (i + 2 < in->len && !(s[i] == 'I' && s[i + 1] == 'D' && an_pr_blank((unsigned char)s[i + 2]) && i && (an_pr_blank((unsigned char)s[i - 1]) || an_pr_mark((unsigned char)s[i - 1]) || s[i - 1] == 'e'))) i++;
  for (i += 3; i + 1 < in->len; i++) {
    if (s[i] != 'E' || s[i + 1] != 'I' || !an_pr_blank((unsigned char)s[i - 1]) || (i + 2 < in->len && !an_pr_blank((unsigned char)s[i + 2]))) continue;
    bool text = true; // the same letters can be in the picture. After its end only text follows
    for (int64_t k = i + 2; k < in->len && k < i + 12; k++) if ((unsigned char)s[k] > 126 || ((unsigned char)s[k] < 32 && !an_pr_blank((unsigned char)s[k]))) text = false;
    if (text) break;
  }
  if (!an_pr_work(p, (i - in->at) / 4)) return;
  in->at = i + 2 < in->len ? i + 2 : in->len;
}

static bool an_pr_run(an_pr *p, const char *data, int64_t len, const an_pr_obj *with, an_pr_state t, int deep);

static bool an_pr_form(an_pr *p, const an_pr_obj *form, const an_pr_obj *with, an_pr_state t, int deep) {
  if (!form->stream || deep >= AN_PR_FORMS || form->stream->busy) return p->result == AN_PR_GOOD;
  const an_pr_stream *s = an_pr_open(p, form);
  const an_pr_obj *own = an_pr_find(p, form, "Resources");
  t.at = an_pr_times(an_pr_matrix_of(p, an_pr_find(p, form, "Matrix")), t.at);
  form->stream->busy = true;
  bool ok = an_pr_run(p, s->data, s->data_len, own->kind == AN_PR_DICT ? own : with, t, deep + 1);
  form->stream->busy = false;
  return ok;
}

static bool an_pr_run(an_pr *p, const char *data, int64_t len, const an_pr_obj *with, an_pr_state t, int deep) {
  an_pr_in in = {data, len, 0};
  an_pr_obj had[8] = {{0}}, o;
  an_pr_matrix text = {1, 0, 0, 1, 0, 0}, line = text;
  an_pr_state *saved = NULL;
  int n = 0, saves = 0, room = 0, lost = 0, marks = p->marks;
  bool ok = true;
#define NUMBER(i) ((i) < n && had[i].kind == AN_PR_NUMBER ? had[i].v.number : 0)
#define WORD(s) an_pr_is(&o, AN_PR_WORD, s)
#define MOVE(x, y) (line = an_pr_times((an_pr_matrix){1, 0, 0, 1, (x), (y)}, line), text = line)
  while (ok && (ok = an_pr_next(p, &in, &p->brief, false, 0, &o)) && o.kind != AN_PR_END) {
    if (o.kind != AN_PR_WORD) {
      if (n == 8) memmove(had, had + 1, 7 * sizeof *had), n--; // only the last ones count
      had[n++] = o;
      continue;
    }
    if (WORD("Tj")) ok = n < 1 || an_pr_show(p, &t, &text, &had[n - 1]);
    else if (WORD("TJ")) {
      const an_pr_obj *list = n ? &had[n - 1] : &an_pr_nothing;
      for (int i = 0; ok && list->kind == AN_PR_LIST && i < list->count; i++) {
        const an_pr_obj *item = &list->v.items[i];
        double move = item->kind == AN_PR_NUMBER ? -item->v.number / 1000 * t.size : 0;
        if (item->kind == AN_PR_NUMBER) text = an_pr_times((an_pr_matrix){1, 0, 0, 1, t.font && t.font->down ? 0 : move * t.stretch, t.font && t.font->down ? move : 0}, text);
        else ok = an_pr_show(p, &t, &text, item);
      }
    } else if (WORD("'")) MOVE(0, -t.lead), ok = n < 1 || an_pr_show(p, &t, &text, &had[n - 1]);
    else if (WORD("\"")) t.word = NUMBER(0), t.space = NUMBER(1), MOVE(0, -t.lead), ok = n < 3 || an_pr_show(p, &t, &text, &had[2]);
    else if (WORD("Td")) MOVE(NUMBER(0), NUMBER(1));
    else if (WORD("TD")) t.lead = -NUMBER(1), MOVE(NUMBER(0), NUMBER(1));
    else if (WORD("T*")) MOVE(0, -t.lead);
    else if (WORD("Tm")) line = text = (an_pr_matrix){NUMBER(0), NUMBER(1), NUMBER(2), NUMBER(3), NUMBER(4), NUMBER(5)};
    else if (WORD("BT")) line = text = (an_pr_matrix){1, 0, 0, 1, 0, 0};
    else if (WORD("Tf")) t.font = n > 1 ? an_pr_font_of(p, an_pr_resource(p, with, "Font", &had[0])) : NULL, t.size = NUMBER(1);
    else if (WORD("Tc")) t.space = NUMBER(0);
    else if (WORD("Tw")) t.word = NUMBER(0);
    else if (WORD("Tz")) t.stretch = NUMBER(0) / 100;
    else if (WORD("TL")) t.lead = NUMBER(0);
    else if (WORD("Ts")) t.rise = NUMBER(0);
    else if (WORD("cm")) t.at = an_pr_times((an_pr_matrix){NUMBER(0), NUMBER(1), NUMBER(2), NUMBER(3), NUMBER(4), NUMBER(5)}, t.at);
    else if (WORD("q")) {
      if (saves >= 2000) lost++;
      else if ((ok = an_pr_grow_int(p, (void **)&saved, &room, saves + 1, sizeof *saved, 2000))) saved[saves++] = t;
    } else if (WORD("Q")) { if (lost) lost--; else if (saves) t = saved[--saves]; }
    else if (WORD("Do")) {
      const an_pr_obj *form = n ? an_pr_resource(p, with, "XObject", &had[n - 1]) : &an_pr_nothing;
      if (an_pr_is(an_pr_find(p, form, "Subtype"), AN_PR_NAME, "Form")) ok = an_pr_form(p, form, with, t, deep);
    } else if (WORD("gs")) {
      const an_pr_obj *font = an_pr_find(p, n ? an_pr_resource(p, with, "ExtGState", &had[n - 1]) : &an_pr_nothing, "Font");
      if (font->kind == AN_PR_LIST && font->count == 2) t.font = an_pr_font_of(p, an_pr_real(p, &font->v.items[0])), t.size = an_pr_item(p, font, 1, 0);
    } else if (WORD("BI")) an_pr_picture_skip(p, &in);
    else if (WORD("BMC")) p->marks++;
    else if (WORD("BDC")) {
      const an_pr_obj *about = n > 1 ? &had[1] : &an_pr_nothing;
      if (about->kind == AN_PR_NAME) about = an_pr_resource(p, with, "Properties", about);
      const an_pr_obj *own = an_pr_find(p, about, "ActualText");
      p->marks++;
      if (!p->hidden && own->kind == AN_PR_TEXT) {
        an_pr_obj *copy = an_pr_get(p, &p->keep, (int64_t)sizeof *copy + own->count + 1); // the commands are forgotten after each one
        if (!copy) break;
        *copy = (an_pr_obj){.kind = AN_PR_TEXT, .count = own->count, .v.s = (char *)(copy + 1)};
        memcpy(copy + 1, own->v.s, (size_t)own->count);
        p->hidden = p->marks, p->own = copy, p->has_box = false;
      }
    } else if (WORD("EMC") && p->marks > marks) {
      if (p->hidden == p->marks) ok = an_pr_marks_end(p);
      p->marks--;
    }
    n = 0;
    if (!deep || p->brief.first) an_pr_empty(p, &p->brief, false);
  }
#undef NUMBER
#undef WORD
#undef MOVE
  if (p->result == AN_PR_GOOD && p->hidden > marks) an_pr_marks_end(p);
  p->marks = marks;
  free(saved);
  return p->result == AN_PR_GOOD;
}

// ---------- From places to lines ----------

typedef struct { an_pr_sign s; int group, order; } an_pr_place;
typedef struct { int from, to, lines, letters; float left, right, top, bottom; } an_pr_part; // signs that were drawn after each other, going down

static bool an_pr_put(an_pr *p, uint32_t c) {
  char b[4];
  int n;
  if (c == 0xA0 || c == '\t' || c == '\n' || c == '\r') c = ' ';
  if (c < 32 || (c >= 127 && c < 160) || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000) || c == 0xFEFF) return true;
  if (c < 0x80) b[0] = (char)c, n = 1;
  else if (c < 0x800) b[0] = (char)(0xC0 | c >> 6), b[1] = (char)(0x80 | (c & 63)), n = 2;
  else if (c < 0x10000) b[0] = (char)(0xE0 | c >> 12), b[1] = (char)(0x80 | (c >> 6 & 63)), b[2] = (char)(0x80 | (c & 63)), n = 3;
  else b[0] = (char)(0xF0 | c >> 18), b[1] = (char)(0x80 | (c >> 12 & 63)), b[2] = (char)(0x80 | (c >> 6 & 63)), b[3] = (char)(0x80 | (c & 63)), n = 4;
  if (!an_pr_grow(p, (void **)&p->out, &p->out_room, p->out_len + n + 1, 1, p->most + 1)) return false;
  memcpy(p->out + p->out_len, b, (size_t)n);
  p->out_len += n;
  return true;
}
static bool an_pr_put_break(an_pr *p, char c) { // a tab or a new line
  if (!an_pr_grow(p, (void **)&p->out, &p->out_room, p->out_len + 2, 1, p->most + 1)) return false;
  return p->out[p->out_len++] = c, true;
}

// Signs such as the ones for `fi`, or for an Arabic letter at the end of a word, are written as the letters that they show.
static bool an_pr_put_plain(an_pr *p, uint32_t c) {
  static const char *const joined[] = {"ff", "fi", "fl", "ffi", "ffl", "st", "st"};
  if (c >= 0xFB00 && c <= 0xFB06) {
    for (const char *s = joined[c - 0xFB00]; *s; s++) if (!an_pr_put(p, (uint32_t)*s)) return false;
    return true;
  }
  if (c >= 0xFEF5 && c <= 0xFEFC) return an_pr_put(p, 0x644) && an_pr_put(p, (uint32_t[]){0x622, 0x623, 0x625, 0x627}[(c - 0xFEF5) / 2]);
  if (c >= 0xFB50 && c <= 0xFEF4) for (size_t i = 0; i < sizeof an_uni_forms / sizeof *an_uni_forms; i += 5)
    for (int k = 1; k < 5; k++) if (an_uni_forms[i + (size_t)k] == c) return an_pr_put(p, an_uni_forms[i]);
  return an_pr_put(p, c);
}

static int an_pr_place_order(const void *a, const void *b) { // the group, the direction, and from top to bottom
  const an_pr_place *x = a, *y = b;
  if (x->group != y->group) return x->group < y->group ? -1 : 1;
  if (x->s.angle != y->s.angle) return x->s.angle < y->s.angle ? -1 : 1;
  if (x->s.y != y->s.y) return x->s.y > y->s.y ? -1 : 1;
  return (x->order > y->order) - (x->order < y->order);
}
static int an_pr_row_order(const void *a, const void *b) {
  const an_pr_place *x = a, *y = b;
  if (x->s.x != y->s.x) return x->s.x < y->s.x ? -1 : 1;
  return (x->order > y->order) - (x->order < y->order);
}

static bool an_pr_empty_sign(const an_pr *p, const an_pr_sign *s) {
  for (int i = 0; i < s->count; i++) {
    uint32_t c = p->letters[s->text + i];
    if (c != ' ' && c != 0xA0 && c != '\t' && c != '\n' && c != '\r' && c != 0x3000 && !(c >= 0x2000 && c <= 0x200B)) return false;
  }
  return true;
}

// 0: from left to right, 1: from right to left, 2: a number, 3: goes with the others, 4: a mark on a letter
static int an_pr_way(const an_pr *p, const an_pr_sign *s) {
  int found = 3;
  for (int i = 0; i < s->count && i < 200; i++) {
    uint8_t k = p->letters[s->text + i] < 0x590 && p->letters[s->text + i] >= 0x250 ? 0 : an_uni_class(p->letters[s->text + i]);
    if (k == AN_BIDI_L) return 0;
    if (k == AN_BIDI_R || k == AN_BIDI_AL) return 1;
    if (k == AN_BIDI_EN || k == AN_BIDI_AN) found = 2;
    else if (k == AN_BIDI_NSM && found == 3 && s->count == 1) found = 4;
  }
  return found;
}

static bool an_pr_put_sign(an_pr *p, const an_pr_sign *s, bool rtl) {
  for (int i = 0; i < s->count; i++) {
    uint32_t c = p->letters[s->text + i];
    if (rtl && s->count == 1) c = an_uni_mirror(c, NULL);
    if (!an_pr_put_plain(p, c)) return false;
  }
  return true;
}

// One line, sorted from left to right as one sees it. Text such as Arabic is turned into the order in which it is read.
static bool an_pr_line(an_pr *p, an_pr_place *row, int count) {
  int n = 0, rights = 0, lefts = 0;
  bool blank = false;
  double end = 0;
  typedef struct { int at, next, marks; uint8_t way, level, gap; } cell; // gap: 1 a space before it, 2 a tab. marks: the first mark on it
  if (!an_pr_work(p, count * 8)) return false;
  cell *cells = malloc((size_t)count * sizeof *cells);
  if (!cells) return an_pr_stop(p, AN_PR_NO_MEMORY);
  for (int i = 0; i < count; i++) {
    const an_pr_sign *s = &row[i].s, *old = n ? &row[cells[n - 1].at].s : NULL;
    if (an_pr_empty_sign(p, s)) { blank = true; continue; }
    if (old && old->count == s->count && fabsf(old->x - s->x) < 0.2f * s->wide && !memcmp(p->letters + old->text, p->letters + s->text, (size_t)s->count * sizeof *p->letters)) continue; // drawn twice, to look bold
    int way = an_pr_way(p, s);
    double gap = s->x - end;
    if (way == 4 && old && (s->x <= old->x + old->wide || i + 1 == count) && !blank) {
      int *to = &cells[n - 1].marks;
      int has = 0;
      while (*to >= 0 && has < 8) to = &cells[*to].next, has++;
      if (*to >= 0) continue; // no letter has so many
      cells[n] = (cell){.at = i, .next = -1, .marks = -1};
      // a mark has its own cell, behind the others, so that a cell is never used twice
      cells[count - 1 - (i - n)] = cells[n];
      *to = count - 1 - (i - n);
      continue;
    }
    if (n) blank |= gap > 0.17 * s->size;
    cells[n] = (cell){.at = i, .next = -1, .marks = -1, .way = (uint8_t)way, .gap = n && blank ? gap > 2 * s->size ? 2 : 1 : 0};
    rights += way == 1, lefts += way == 0;
    double stop = s->x + s->wide;
    end = n && end > stop ? end : stop;
    blank = false, n++;
  }
  int base = rights > lefts;
  if (rights) {
    for (int i = 0, last = -1; i < n; i++) { // letters first, then what is between two of the same kind goes with them
      cells[i].level = cells[i].way == 1 ? 1 : cells[i].way == 0 || cells[i].way == 2 ? (uint8_t)(2 * base) : 9;
      if (cells[i].level == 9) continue;
      bool numbers = last >= 0 && cells[last].way != 1 && cells[i].way != 1 && (cells[last].way == 2 || cells[i].way == 2) && base;
      if (last >= 0 && cells[last].level == cells[i].level && !(numbers && (i - last > 2 || cells[i].gap || cells[last + 1].gap))) for (int k = last + 1; k < i; k++) cells[k].level = cells[i].level;
      last = i;
    }
    for (int i = 0; i < n; i++) if (cells[i].level == 9) cells[i].level = (uint8_t)base;
    if (!base) for (int i = 0; i < n; i++) { // a number between Arabic words belongs to them
      int to = i;
      while (to < n && cells[to].level == 0 && cells[to].way >= 2) to++;
      if (to > i && i && to < n && cells[i - 1].level && cells[to].level == 1) for (int k = i; k < to; k++) cells[k].level = cells[k].way == 2 ? 2 : 1;
      if (to > i) i = to - 1;
    }
    for (int level = 2; level; level--) for (int i = 0; i < n; i++) {
      int to = i;
      while (to < n && cells[to].level >= level) to++;
      for (int a = i, b = to - 1; a < b; a++, b--) {
        cell c = cells[a];
        cells[a] = cells[b], cells[b] = c;
      }
      if (to - i > 1) { // a gap is before a sign, and now that is its other side
        uint8_t before = cells[to - 1].gap;
        for (int k = to - 1; k > i; k--) cells[k].gap = cells[k - 1].gap;
        cells[i].gap = before;
      }
      if (to > i) i = to - 1;
    }
  }
  bool ok = p->result == AN_PR_GOOD;
  for (int i = 0; ok && i < n; i++) {
    if (cells[i].gap && i) ok = cells[i].gap == 2 ? an_pr_put_break(p, '\t') : an_pr_put(p, ' ');
    ok = ok && an_pr_put_sign(p, &row[cells[i].at].s, cells[i].level & 1);
    for (int m = cells[i].marks; ok && m >= 0; m = cells[m].next) ok = an_pr_put_sign(p, &row[cells[m].at].s, false);
  }
  free(cells);
  return ok;
}

// Text in columns is drawn one column after the other, and it is read so too. A table is read row by row.
static bool an_pr_groups(an_pr *p, an_pr_place *all, int count) {
  an_pr_part *parts = NULL;
  int n = 0, room = 0, group = 0;
  for (int i = 0; i < count; i++) {
    const an_pr_sign *s = &all[i].s, *old = i ? &all[i - 1].s : NULL;
    bool far_away = !old || old->angle != s->angle || s->y - old->y > 2 * s->size;
    if (far_away) {
      if (!an_pr_grow_int(p, (void **)&parts, &room, n + 1, sizeof *parts, AN_PR_GLYPHS)) return free(parts), false;
      parts[n++] = (an_pr_part){.from = i, .left = s->x, .right = s->x, .top = s->y, .bottom = s->y};
    }
    an_pr_part *t = &parts[n - 1];
    if (far_away || old->y - s->y > 0.5f * s->size) t->lines++;
    t->letters += s->count, t->to = i + 1;
    if (s->x < t->left) t->left = s->x;
    if (s->x + s->wide > t->right) t->right = s->x + s->wide;
    if (s->y > t->top) t->top = s->y;
    if (s->y < t->bottom) t->bottom = s->y;
  }
  for (int i = 1; i < n; i++) {
    const an_pr_part *a = &parts[i - 1], *b = &parts[i];
    int lines = 0, letters = 0;
    bool column = b->lines >= 4 && b->letters / b->lines >= 25 && all[a->from].s.angle == all[b->from].s.angle && an_pr_work(p, a->to - a->from);
    for (int k = a->from; column && k < a->to; k++) {
      const an_pr_sign *s = &all[k].s;
      if (s->y > b->top + s->size / 2 || s->y < b->bottom - s->size / 2) continue;
      if (s->x + s->wide > b->left) column = false;
      letters += s->count, lines += !lines || all[k - 1].s.y - s->y > 0.5f * s->size;
    }
    if (column && lines >= 4 && letters / lines >= 25) group++;
    int own = !(column && lines >= 4) && b->bottom > parts[0].top ? 0 : group; // the head of the page is sometimes drawn last
    for (int k = b->from; k < b->to; k++) all[k].group = own;
  }
  free(parts);
  return p->result == AN_PR_GOOD;
}

static bool an_pr_lines(an_pr *p) {
  int n = p->sign_count;
  if (!n) return true;
  if (!an_pr_work(p, (int64_t)n * 20)) return false;
  an_pr_place *all = malloc((size_t)n * sizeof *all);
  if (!all) return an_pr_stop(p, AN_PR_NO_MEMORY);
  for (int i = 0; i < n; i++) all[i] = (an_pr_place){p->signs[i], 0, i};
  bool ok = an_pr_groups(p, all, n);
  if (ok) qsort(all, (size_t)n, sizeof *all, an_pr_place_order);
  for (int i = 0; ok && i < n;) {
    int to = i + 1;
    float y = all[i].s.y, size = all[i].s.size; // of the biggest sign so far: small ones can be a bit higher or lower
    for (; to < n && all[to].group == all[i].group && all[to].s.angle == all[i].s.angle; to++) {
      const an_pr_sign *s = &all[to].s;
      if (y - s->y > 0.45f * (s->size > size ? s->size : size)) break;
      if (s->size > size * 1.05f) y = s->y, size = s->size;
    }
    qsort(all + i, (size_t)(to - i), sizeof *all, an_pr_row_order);
    int64_t before = p->out_len, from = p->pages ? p->ends[p->pages - 1] : 0;
    ok = (before == from || an_pr_put_break(p, '\n')) && an_pr_line(p, all + i, to - i);
    if (ok && p->out_len == before + 1 && before > from) p->out_len = before; // only spaces
    i = to;
  }
  free(all);
  return ok;
}

// ---------- Pages ----------

static bool an_pr_page(an_pr *p, const an_pr_obj *page, const an_pr_obj *with) {
  const an_pr_obj *body = an_pr_find(p, page, "Contents"), *notes = an_pr_find(p, page, "Annots");
  an_pr_state t = {.at = {1, 0, 0, 1, 0, 0}, .stretch = 1};
  p->sign_count = p->letter_count = p->marks = p->hidden = 0;
  if (body->kind == AN_PR_LIST) { // the parts are one text: a part can end between two words
    an_pr_bytes all = {0};
    bool ok = true;
    for (int i = 0; ok && i < body->count; i++) {
      const an_pr_stream *s = an_pr_open(p, an_pr_real(p, &body->v.items[i]));
      ok = an_pr_work(p, 1 + s->data_len / 8) && an_pr_add(p, &all, s->data, s->data_len) && an_pr_add(p, &all, "\n", 1);
    }
    if (ok && all.len) an_pr_run(p, all.data, all.len, with, t, 0);
    free(all.data);
  } else {
    const an_pr_stream *s = an_pr_open(p, body);
    an_pr_run(p, s->data, s->data_len, with, t, 0);
  }
  for (int i = 0; notes->kind == AN_PR_LIST && i < notes->count && an_pr_work(p, 8); i++) { // the filled boxes of a form
    const an_pr_obj *note = an_pr_real(p, &notes->v.items[i]), *look = an_pr_find(p, an_pr_find(p, note, "AP"), "N"), *place = an_pr_find(p, note, "Rect");
    if (!an_pr_is(an_pr_find(p, note, "Subtype"), AN_PR_NAME, "Widget") || ((int64_t)an_pr_whole(an_pr_find_number(p, note, "F", 0), 1 << 20) & 2)) continue;
    if (!look->stream && look->kind == AN_PR_DICT) {
      const an_pr_obj *now = an_pr_find(p, note, "AS");
      for (int k = 0; now->kind == AN_PR_NAME && k < look->count; k++) {
        const an_pr_obj *key = &look->v.items[2 * k];
        if (key->kind == AN_PR_NAME && key->count == now->count && !memcmp(key->v.s, now->v.s, (size_t)now->count)) { look = an_pr_real(p, key + 1); break; }
      }
    }
    if (!look->stream) continue;
    const an_pr_obj *box = an_pr_find(p, look, "BBox");
    an_pr_state own = t;
    own.at.e = fmin(an_pr_item(p, place, 0, 0), an_pr_item(p, place, 2, 0)) - an_pr_item(p, box, 0, 0), own.at.f = fmin(an_pr_item(p, place, 1, 0), an_pr_item(p, place, 3, 0)) - an_pr_item(p, box, 1, 0);
    an_pr_form(p, look, with, own, 0);
  }
  if (p->result != AN_PR_GOOD || !an_pr_lines(p) || !an_pr_grow_int(p, (void **)&p->ends, &p->page_room, p->pages + 1, sizeof *p->ends, AN_PR_PAGES)) return false;
  p->ends[p->pages++] = p->out_len;
  return true;
}

static bool an_pr_tree(an_pr *p, const an_pr_obj *ref, const an_pr_obj *with, int deep) {
  if (ref->kind == AN_PR_REF) { // each one only once, so a circle ends
    if (ref->count < 0 || ref->count >= p->entry_count || p->entries[ref->count].seen) return true;
    p->entries[ref->count].seen = true;
  }
  const an_pr_obj *o = an_pr_real(p, ref), *kids = an_pr_find(p, o, "Kids"), *own = an_pr_find(p, o, "Resources");
  if (o->kind != AN_PR_DICT || deep > AN_PR_DEEP) return p->result == AN_PR_GOOD;
  if (own->kind == AN_PR_DICT) with = own;
  if (kids->kind != AN_PR_LIST) {
    if (p->pages >= AN_PR_PAGES) return an_pr_stop(p, AN_PR_TOO_MANY);
    return an_pr_page(p, o, with);
  }
  for (int i = 0; i < kids->count; i++) if (!an_pr_tree(p, &kids->v.items[i], with, deep + 1)) return false;
  return p->result == AN_PR_GOOD;
}

static bool an_pr_begin(an_pr *p) { // finds the start of the file, and where its objects are
  const char *start = p->data;
  int64_t look = p->len < 1024 ? p->len : 1024;
  while (start && !(p->data + p->len - start >= 5 && !memcmp(start, "%PDF-", 5))) start = start < p->data + look ? memchr(start + 1, '%', (size_t)(p->data + p->len - start - 1)) : NULL;
  if (!start || start >= p->data + look) return an_pr_stop(p, AN_PR_OTHER);
  p->len -= start - p->data, p->data = start;
  an_pr_start(p);
  return p->result == AN_PR_GOOD;
}

static void an_pr_do(an_pr *p) {
  if (!an_pr_begin(p)) return;
  for (int i = 0; i < 2 && p->result == AN_PR_GOOD && !p->pages; i++) {
    if (i && p->rebuilt) break;
    if (i) an_pr_rebuild(p);
    if (p->locked) { an_pr_stop(p, AN_PR_LOCKED); break; }
    for (int k = 0; k < p->entry_count; k++) p->entries[k].seen = false;
    if (p->root) an_pr_tree(p, an_pr_raw(p, an_pr_real(p, p->root), "Pages"), &an_pr_nothing, 0);
  }
  if (p->result == AN_PR_GOOD && !p->pages) p->result = AN_PR_BROKEN;
}

static void an_pr_free(void *data) {
  an_pr *p = data;
  if (!p) return;
  for (int i = 0; i < p->opened_count; i++) free(p->opened[i]);
  an_pr_empty(p, &p->keep, true), an_pr_empty(p, &p->brief, true);
  free(p->entries), free(p->stack), free(p->opened), free(p->signs), free(p->letters), free(p->out), free(p->ends), free(p);
}

static void an_pr_work_all(void *data) { an_pr_do(data); }

// ---------- What the program calls ----------

static void an_pr_fail(an_pr_result r, int line) {
  static const char *const messages[] = {[AN_PR_OTHER] = "This is not a PDF file", [AN_PR_BROKEN] = "This PDF file is broken or not complete",
    [AN_PR_LOCKED] = "This PDF file is locked with a password. Save it without one, then read it", [AN_PR_TOO_MANY] = "This PDF file has too many pages. The limit is 10000"};
  if (r == AN_PR_TOO_BIG) an_fail_as("badInput", an_from_c("There is too much inside this PDF file. Is it a trap? For a real one, write a higher max"), line);
  else an_fail_as("badInput", an_from_c(messages[r]), line);
}

static an_list *an_pdf_from(const an_type *type, const an_str *data, const an_str *max, int line) {
  int64_t most = an_size_of_text(max, line);
  if (data->len > most) {
    an_std_error e;
    an_std_fail(&e, AN_STD_BAD_INPUT, "This PDF file is bigger than the limit. The limit is %", max);
    return an_std_failed(&e, line), NULL;
  }
  an_pr *p = AN_SYS(calloc(1, sizeof *p), NULL);
  if (!p) an_no_memory();
  p->data = data->data, p->len = data->len, p->most = most * 2, p->work = 400000000 + data->len * 20;
#ifdef AN_TASK_H
  an_end *end = an_task_now ? an_on_end(an_pr_free, p) : NULL;
#endif
  AN_OFF_THREAD(an_pr_work_all, p);
#ifdef AN_TASK_H
  if (end) an_end_done(end, false);
#endif
  an_pr_result r = p->result;
  if (r == AN_PR_NO_MEMORY) an_pr_free(p), an_no_memory();
  if (r != AN_PR_GOOD) {
    an_pr_free(p);
    an_pr_fail(r, line);
    return NULL;
  }
  an_list *pages = an_new_list(type, p->pages);
  for (int i = 0; i < p->pages; i++) {
    int64_t from = i ? p->ends[i - 1] : 0, len = p->ends[i] - from;
    an_str *text = an_new_text(len);
    if (len) memcpy(text->data, p->out + from, (size_t)len);
    ((an_str **)pages->data)[pages->len++] = text;
  }
  an_pr_free(p);
  return pages;
}

static an_list *an_pdf_read(const an_type *type, const an_str *path, const an_str *max, int line) {
  an_str *data = an_std_read_bytes(path, line);
  if (!data) return NULL;
  an_list *pages = an_pdf_from(type, data, max, line);
  an_release(data);
  return pages;
}

#pragma GCC diagnostic pop
#endif
