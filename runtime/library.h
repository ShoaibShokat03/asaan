// The ready functions that need nothing from the computer. The list of them is in src/library.c.
// Programs are often built without optimization, so the heavy ones ask for it themselves.
#ifndef AN_LIBRARY_RUN_H
#define AN_LIBRARY_RUN_H
#include "runtime.h"
#include <math.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_FAST __attribute__((optimize("O2")))
#define AN_TEXT_MOST ((int64_t)1 << 30) // bytes in a text that is made by padding or repeating

// ---------- Text ----------

static int an_letter_size(char c) {
  unsigned char u = (unsigned char)c;
  return u < 0xC0 ? 1 : u < 0xE0 ? 2 : u < 0xF0 ? 3 : 4;
}

static int64_t an_clamp(int64_t n, int64_t least, int64_t most) { return n < least ? least : n > most ? most : n; }

// Reads one character of correct UTF-8, and moves on.
static unsigned an_letter(const char **p) {
  const unsigned char *s = (const unsigned char *)*p;
  int size = an_letter_size(**p);
  unsigned c = size == 1 ? s[0] : s[0] & (0x7Fu >> size);
  for (int i = 1; i < size; i++) c = c << 6 | (s[i] & 63u);
  *p += size;
  return c;
}

// The byte where character number `n` starts. `n` is not more than the length.
static AN_FAST int64_t an_byte_of(const an_str *s, int64_t n) {
  int64_t at = 0;
  while (n-- > 0 && at < s->len) at += an_letter_size(s->data[at]);
  return at;
}

static an_str *an_trim_start(const an_str *s) { return an_trim_sides(s, true, false); }
static an_str *an_trim_end(const an_str *s) { return an_trim_sides(s, false, true); }

static an_str *an_capitalize(const an_str *s) {
  if (!s->len) return an_part(s, 0, 0);
  int64_t first = an_letter_size(s->data[0]);
  an_str *start = an_part(s, 0, first), *big = an_change_case(start, true), *rest = an_part(s, first, s->len);
  an_str *all = an_join(2, (an_str *[]){big, rest});
  an_release(start), an_release(big), an_release(rest);
  return all;
}

static an_maybe_int an_text_index(const an_str *s, const an_str *part, int64_t from) {
  int64_t length = an_text_length(s);
  if (from > length) return (an_maybe_int){0};
  int64_t at = an_find(s, part, an_byte_of(s, from));
  if (at < 0) return (an_maybe_int){0};
  int64_t n = 0;
  for (int64_t i = 0; i < at; i++) n += ((unsigned char)s->data[i] & 0xC0) != 0x80;
  return (an_maybe_int){true, n};
}

// As in JavaScript: a number below zero counts from the end, and a place outside the text is no mistake.
static void an_slice_range(int64_t length, int64_t *start, int64_t *end, an_maybe_int given) {
  *end = given.has ? given.v : length;
  if (*start < 0) *start = *start < -length ? 0 : *start + length;
  if (*end < 0) *end = *end < -length ? 0 : *end + length;
  *end = an_clamp(*end, 0, length);
  *start = an_clamp(*start, 0, *end);
}

static an_str *an_text_slice(const an_str *s, int64_t start, an_maybe_int given) {
  int64_t end;
  an_slice_range(an_text_length(s), &start, &end, given);
  int64_t from = an_byte_of(s, start), to = from;
  for (int64_t i = start; i < end; i++) to += an_letter_size(s->data[to]);
  return an_part(s, from, to);
}

// text[1..3], with the last one. -1 is the last letter, as in `slice`.
static an_maybe_int an_after(int64_t last) { return (an_maybe_int){last != -1, last == INT64_MAX ? last : last + 1}; }
static an_str *an_text_part(const an_str *s, int64_t start, int64_t last) { return an_text_slice(s, start, an_after(last)); }

static an_str *an_repeat(const an_str *s, int64_t times, int line) {
  if (times < 0) an_stop(line, "`repeat` cannot use a number below 0");
  int64_t len;
  if (__builtin_mul_overflow(s->len, times, &len) || len > AN_TEXT_MOST) an_stop(line, "This text is too long");
  an_str *t = an_new_text(len);
  for (int64_t at = 0; at < len; at += s->len) memcpy(t->data + at, s->data, (size_t)s->len);
  return t;
}

static an_str *an_pad(const an_str *s, int64_t length, const an_str *fill, bool start, int line) {
  int64_t missing = length < 0 ? 0 : length - an_text_length(s), fill_length = an_text_length(fill);
  if (!fill->len) an_stop(line, "The text to fill with cannot be empty");
  if (missing <= 0) return an_part(s, 0, s->len);
  if (missing > AN_TEXT_MOST) an_stop(line, "This text is too long");
  an_str *whole = an_repeat(fill, missing / fill_length, line), *rest = an_part(fill, 0, an_byte_of(fill, missing % fill_length));
  an_str *t = start ? an_join(3, (an_str *[]){whole, rest, (an_str *)s}) : an_join(3, (an_str *[]){(an_str *)s, whole, rest});
  an_release(whole), an_release(rest);
  return t;
}
static an_str *an_pad_start(const an_str *s, int64_t length, const an_str *fill, int line) { return an_pad(s, length, fill, true, line); }
static an_str *an_pad_end(const an_str *s, int64_t length, const an_str *fill, int line) { return an_pad(s, length, fill, false, line); }

static an_str *an_first_letter(const an_str *s) { return an_text_slice(s, 0, (an_maybe_int){true, 1}); }
static an_str *an_last_letter(const an_str *s) { return s->len ? an_text_slice(s, -1, (an_maybe_int){0}) : an_part(s, 0, 0); }

// The parts between spaces and line breaks, without empty ones.
static an_list *an_text_words(const an_type *type, const an_str *s) {
  an_list *l = an_new_list(type, 0);
  for (int64_t at = 0, space; at < s->len;) {
    if ((space = an_space_size(s->data + at, s->len - at))) {
      at += space;
      continue;
    }
    int64_t start = at;
    while (at < s->len && !an_space_size(s->data + at, s->len - at)) at++;
    an_str *part = an_part(s, start, at);
    an_list_add(&l, &part);
  }
  return l;
}

// A line break at the very end does not start another line.
static an_list *an_lines(const an_type *type, const an_str *s) {
  an_list *l = an_new_list(type, 0);
  for (int64_t start = 0; start < s->len;) {
    int64_t end = start;
    while (end < s->len && s->data[end] != '\n' && s->data[end] != '\r') end++;
    an_str *part = an_part(s, start, end);
    an_list_add(&l, &part);
    start = end + 1 + (end + 1 < s->len && s->data[end] == '\r' && s->data[end + 1] == '\n');
  }
  return l;
}

// 0: a letter that stays. 1: it goes away. 2: it separates words.
static int an_slug_kind(unsigned c) {
  static const unsigned gone[][2] = {{'\'', '\''}, {0x300, 0x36F}, {0x64B, 0x65F}, {0x670, 0x670}, {0x6D6, 0x6ED}, {0x200C, 0x200D}, {0x2018, 0x2019}, {0xFE00, 0xFE0F}};
  static const unsigned split[][2] = {{0x80, 0xBF}, {0xD7, 0xD7}, {0xF7, 0xF7}, {0x60C, 0x60D}, {0x61B, 0x61F}, {0x66A, 0x66D}, {0x6D4, 0x6D4}, {0x964, 0x965}, {0x2000, 0x2BFF}, {0x3000, 0x3004}, {0x3008, 0x3020}, {0xFE10, 0xFE6F}, {0xFF00, 0xFF0F}, {0x1F000, 0x1FFFF}};
  for (size_t i = 0; i < sizeof gone / sizeof *gone; i++) if (c >= gone[i][0] && c <= gone[i][1]) return 1;
  if (c < 0x80) return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? 0 : 2;
  for (size_t i = 0; i < sizeof split / sizeof *split; i++) if (c >= split[i][0] && c <= split[i][1]) return 2;
  return 0;
}

// Text for a web address: "Crème Brûlée, 2 kg" gives creme-brulee-2-kg. Urdu and other letters stay.
static an_str *an_slug(const an_str *text) {
  static const char first[] = "aaaaaa\1ceeeeiiiidnooooo-ouuuuy\2y"; // from U+00E0
  static const char second[] = "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllllnnnnnnnnnoooooo\3\3rrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs"; // from U+0100
  an_str *s = an_change_case(text, false);
  an_buf b = {0};
  bool gap = false;
  for (const char *p = s->data, *end = p + s->len; p < end;) {
    const char *start = p;
    unsigned c = an_letter(&p);
    int kind = an_slug_kind(c);
    if (kind == 2) gap = true;
    if (kind) continue;
    if (gap && b.len) an_put(&b, "-", 1);
    gap = false;
    char plain = c >= 0xE0 && c <= 0xFF ? first[c - 0xE0] : c >= 0x100 && c <= 0x17F ? second[c - 0x100] : 0;
    if (c == 0xDF) an_put(&b, "ss", 2);
    else if (plain && plain < 4) an_put(&b, plain == 1 ? "ae" : plain == 2 ? "th" : "oe", 2);
    else if (plain) an_put(&b, &plain, 1);
    else an_put(&b, start, p - start);
  }
  an_release(s);
  return an_buf_text(&b);
}

// Did the last an_parse_... work? Forgets the message.
static bool an_parsed(an_str *trimmed) {
  an_release(trimmed);
  if (!an_failure) return true;
  an_release(an_take_failure());
  return false;
}
static an_maybe_int an_to_int(const an_str *s) {
  an_str *t = an_trim(s);
  int64_t n = an_parse_int(t, 0);
  return an_parsed(t) ? (an_maybe_int){true, n} : (an_maybe_int){0};
}
static an_maybe_float an_to_float(const an_str *s) {
  an_str *t = an_trim(s);
  double n = an_parse_float(t, 0);
  return an_parsed(t) ? (an_maybe_float){true, n} : (an_maybe_float){0};
}
static an_maybe_dec an_to_dec(const an_str *s) {
  an_str *t = an_trim(s);
  an_dec n = an_parse_dec(t, 0);
  return an_parsed(t) ? (an_maybe_dec){true, n} : (an_maybe_dec){0};
}

static bool an_is_number(const an_str *s) { return an_to_float(s).has; }
static bool an_text_is_empty(const an_str *s) { return !s->len; }

static bool an_is_word_char(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

// Names such as shop.example.com.
static bool an_is_host(const char *p, int64_t len, bool needs_dot) {
  int64_t start = 0;
  bool dot = false;
  if (len < 1 || len > 253) return false;
  for (int64_t i = 0; i <= len; i++) {
    if (i < len && p[i] != '.') {
      if (!an_is_word_char(p[i]) && p[i] != '-') return false;
      continue;
    }
    if (i == start || i - start > 63 || p[start] == '-' || p[i - 1] == '-') return false;
    dot |= i < len;
    start = i + 1;
  }
  return dot || !needs_dot;
}

// The addresses that people really use. Only a mail to it can show that it exists.
static bool an_is_email(const an_str *s) {
  const char *at = memchr(s->data, '@', (size_t)s->len);
  if (!at || s->len > 254) return false;
  int64_t name = at - s->data;
  if (!name || name > 64 || s->data[0] == '.' || at[-1] == '.') return false;
  for (int64_t i = 0; i < name; i++) {
    char c = s->data[i];
    if (!c || (!an_is_word_char(c) && !strchr(".!#$%&'*+/=?^_`{|}~-", c)) || (c == '.' && s->data[i + 1] == '.')) return false;
  }
  return an_is_host(at + 1, s->len - name - 1, true);
}

// A full http or https address, without spaces and without a user name in it.
static bool an_is_url(const an_str *s) {
  an_str *low = an_change_case(s, false);
  int64_t start = low->len > 7 && !memcmp(low->data, "http://", 7) ? 7 : low->len > 8 && !memcmp(low->data, "https://", 8) ? 8 : 0, end = start;
  an_release(low);
  if (!start || s->len > 2048) return false;
  for (int64_t i = start; i < s->len; i++) if ((unsigned char)s->data[i] <= 32 || s->data[i] == 127 || strchr("\"<>\\^`{|}", s->data[i])) return false;
  while (end < s->len && !strchr("/?#:", s->data[end])) end++;
  if (!an_is_host(s->data + start, end - start, false)) return false;
  if (end == s->len || s->data[end] != ':') return true;
  int64_t digits = ++end;
  int port = 0;
  for (; end < s->len && s->data[end] >= '0' && s->data[end] <= '9' && port < 65536; end++) port = port * 10 + (s->data[end] - '0');
  return end > digits && port > 0 && port < 65536 && (end == s->len || strchr("/?#", s->data[end]));
}

// ---------- Patterns ----------
// A pattern becomes a small program, and all ways through it are followed at the same time (Thompson, Pike).
// So the time only grows with the length of the text, also for patterns such as (a+)+b.

typedef enum { AN_P_ONE, AN_P_ANY, AN_P_SET, AN_P_SPLIT, AN_P_JUMP, AN_P_START, AN_P_END, AN_P_DONE } an_p_op;
typedef struct { an_p_op op; int a, b; } an_p_step; // ONE: a is the letter. SET: ranges a to b. SPLIT: first a, then b
typedef struct { unsigned from, to; } an_p_range;
#define AN_P_MOST 5000 // steps in one pattern

typedef struct {
  an_p_step *steps;
  int count, room;
  an_p_range *ranges; // each set starts with {is not, 0}
  int range_count, range_room;
  const char *at, *end, *problem;
  int depth;
} an_pattern;

static int an_p_add(an_pattern *p, an_p_op op, int a, int b) {
  if (p->count >= AN_P_MOST) return p->problem = "it is too big", 0;
  if (p->count == p->room) p->room = p->room ? p->room * 2 : 32, p->steps = an_grow(p->steps, (size_t)p->room, sizeof *p->steps);
  p->steps[p->count] = (an_p_step){op, a, b};
  return p->count++;
}

static void an_p_put_range(an_pattern *p, unsigned from, unsigned to) {
  if (p->range_count == p->range_room) p->range_room = p->range_room ? p->range_room * 2 : 32, p->ranges = an_grow(p->ranges, (size_t)p->range_room, sizeof *p->ranges);
  p->ranges[p->range_count++] = (an_p_range){from, to};
}

// \d \w \s and their opposites. False when it is another letter.
static bool an_p_class(an_pattern *p, unsigned c) {
  switch (c) {
    case 'd': an_p_put_range(p, '0', '9'); return true;
    case 'D': an_p_put_range(p, 0, '0' - 1), an_p_put_range(p, '9' + 1, 0x10FFFF); return true;
    case 'w': an_p_put_range(p, '0', '9'), an_p_put_range(p, 'A', 'Z'), an_p_put_range(p, '_', '_'), an_p_put_range(p, 'a', 'z'); return true;
    case 'W': an_p_put_range(p, 0, '0' - 1), an_p_put_range(p, '9' + 1, 'A' - 1), an_p_put_range(p, 'Z' + 1, '_' - 1), an_p_put_range(p, '`', '`'), an_p_put_range(p, 'z' + 1, 0x10FFFF); return true;
    case 's': an_p_put_range(p, 9, 13), an_p_put_range(p, ' ', ' '), an_p_put_range(p, 0xA0, 0xA0); return true;
    case 'S': an_p_put_range(p, 0, 8), an_p_put_range(p, 14, 31), an_p_put_range(p, 33, 0x9F), an_p_put_range(p, 0xA1, 0x10FFFF); return true;
    default: return false;
  }
}

// The letter after a backslash.
static unsigned an_p_escape(an_pattern *p) {
  if (p->at == p->end) return p->problem = "it ends with a `\\`", 0;
  unsigned c = an_letter(&p->at);
  if (c == 'n') return '\n';
  if (c == 't') return '\t';
  if (c == 'r') return '\r';
  if (c < 0x80 && an_is_word_char((char)c)) p->problem = "after `\\` it can have d, w, s, n, t, r, or a sign such as `.`";
  return c;
}

static void an_p_set(an_pattern *p) {
  int start = p->range_count;
  bool is_not = p->at < p->end && *p->at == '^';
  p->at += is_not;
  an_p_put_range(p, is_not, 0);
  for (bool first = true; !p->problem; first = false) {
    if (p->at == p->end) { p->problem = "a `[` is not closed"; return; }
    if (*p->at == ']' && !first) break;
    unsigned from = an_letter(&p->at);
    if (from == '\\') {
      if (p->at < p->end && an_p_class(p, (unsigned char)*p->at)) { p->at++; continue; }
      from = an_p_escape(p);
    }
    unsigned to = from;
    if (p->end - p->at > 1 && *p->at == '-' && p->at[1] != ']') {
      p->at++;
      to = an_letter(&p->at);
      if (to == '\\') to = an_p_escape(p);
      if (to < from) p->problem = "a range in `[ ]` goes backwards";
    }
    an_p_put_range(p, from, to);
  }
  p->at++;
  an_p_add(p, AN_P_SET, start, p->range_count);
}

static void an_p_either(an_pattern *p);

static void an_p_piece(an_pattern *p) {
  unsigned c = an_letter(&p->at);
  if (c == '(') {
    if (p->end - p->at >= 2 && !memcmp(p->at, "?:", 2)) p->at += 2;
    if (++p->depth > 50) { p->problem = "it has too many `(` inside each other"; return; }
    an_p_either(p);
    p->depth--;
    if (p->problem) return;
    if (p->at == p->end) { p->problem = "a `(` is not closed"; return; }
    p->at++;
  } else if (c == '[') an_p_set(p);
  else if (c == '.') an_p_add(p, AN_P_ANY, 0, 0);
  else if (c == '^') an_p_add(p, AN_P_START, 0, 0);
  else if (c == '$') an_p_add(p, AN_P_END, 0, 0);
  else if (c == '*' || c == '+' || c == '?' || c == '{') p->problem = "`*`, `+`, `?` and `{ }` must come after something";
  else if (c == '\\') {
    int start = p->range_count;
    an_p_put_range(p, 0, 0);
    if (p->at < p->end && an_p_class(p, (unsigned char)*p->at)) p->at++, an_p_add(p, AN_P_SET, start, p->range_count);
    else an_p_add(p, AN_P_ONE, (int)an_p_escape(p), 0);
  } else an_p_add(p, AN_P_ONE, (int)c, 0);
}

static bool an_p_number(an_pattern *p, int *n) {
  const char *start = p->at;
  for (*n = 0; p->at < p->end && *p->at >= '0' && *p->at <= '9' && *n < 100000; p->at++) *n = *n * 10 + (*p->at - '0');
  return p->at > start;
}

// Puts the steps `once`, which were made for the place `start`, at the end.
static void an_p_again(an_pattern *p, int start, const an_p_step *once, int size) {
  int move = p->count - start;
  for (int i = 0; i < size && !p->problem; i++) {
    bool jumps = once[i].op == AN_P_SPLIT || once[i].op == AN_P_JUMP;
    an_p_add(p, once[i].op, once[i].a + (jumps ? move : 0), once[i].b + (once[i].op == AN_P_SPLIT ? move : 0));
  }
}

// `least` to `most` times the steps from `start`. most: -1 for no limit.
static void an_p_times(an_pattern *p, int start, int least, int most) {
  int end = p->count, size = end - start, splits = 0;
  an_p_step *once = an_grow(NULL, (size_t)size, sizeof *once);
  memcpy(once, p->steps + start, (size_t)size * sizeof *once);
  p->count = start;
  for (int i = 0; i < least && !p->problem; i++) an_p_again(p, start, once, size);
  if (most < 0) {
    int split = an_p_add(p, AN_P_SPLIT, 0, 0);
    an_p_again(p, start, once, size);
    an_p_add(p, AN_P_JUMP, split, 0);
    if (!p->problem) p->steps[split].a = split + 1, p->steps[split].b = p->count;
  } else {
    int first = p->count;
    for (int i = least; i < most && !p->problem; i++) {
      int split = an_p_add(p, AN_P_SPLIT, 0, 0);
      p->steps[split] = (an_p_step){AN_P_SPLIT, split + 1, -1};
      an_p_again(p, start, once, size);
      splits++;
    }
    for (int i = first; i < p->count && splits; i++) if (p->steps[i].op == AN_P_SPLIT && p->steps[i].b == -1) p->steps[i].b = p->count;
  }
  free(once);
}

static void an_p_row(an_pattern *p) {
  while (!p->problem && p->at < p->end && *p->at != '|' && *p->at != ')') {
    int start = p->count, least = 1, most = 1;
    an_p_piece(p);
    if (p->problem || p->at == p->end) return;
    char c = *p->at;
    if (c == '*') least = 0, most = -1;
    else if (c == '+') most = -1;
    else if (c == '?') least = 0;
    else if (c != '{') continue;
    p->at++;
    if (c == '{') {
      bool ok = an_p_number(p, &least);
      most = least;
      if (ok && p->at < p->end && *p->at == ',') {
        p->at++;
        if (!an_p_number(p, &most)) most = -1;
      }
      if (!ok || p->at == p->end || *p->at++ != '}' || (most >= 0 && most < least) || least > 1000 || most > 1000) {
        p->problem = "`{ }` must look like {3}, {2,5} or {2,}, with at most 1000";
        return;
      }
    }
    if (p->at < p->end && strchr("*+?{", *p->at)) p->problem = "only one of `*`, `+`, `?` and `{ }` can follow each other";
    else an_p_times(p, start, least, most);
  }
}

static void an_p_either(an_pattern *p) {
  int start = p->count;
  an_p_row(p);
  if (p->problem || p->at == p->end || *p->at != '|') return;
  // Makes room for a split before the first way, by writing it once more behind it.
  int end = p->count, size = end - start;
  an_p_step *way = an_grow(NULL, (size_t)size, sizeof *way);
  memcpy(way, p->steps + start, (size_t)size * sizeof *way);
  p->count = start;
  int split = an_p_add(p, AN_P_SPLIT, start + 1, 0);
  an_p_again(p, start, way, size);
  free(way);
  int jump = an_p_add(p, AN_P_JUMP, 0, 0);
  p->steps[split].b = p->count;
  p->at++;
  an_p_either(p);
  p->steps[jump].a = p->count;
}

static an_pattern an_p_last; // often the same pattern is used many times
static an_buf an_p_last_text;

static const an_pattern *an_p_read(const an_str *text, int line) {
  if (an_p_last.count && an_p_last_text.len == text->len && !memcmp(an_p_last_text.data, text->data, (size_t)text->len)) return &an_p_last;
  an_owner *owner = an_owner_use(NULL); // it must live longer than one visit
  free(an_p_last.steps), free(an_p_last.ranges);
  an_p_last = (an_pattern){.at = text->data, .end = text->data + text->len};
  if (text->len > 1000) an_p_last.problem = "it is too long";
  else an_p_either(&an_p_last);
  if (!an_p_last.problem && an_p_last.at < an_p_last.end) an_p_last.problem = "it has a `)` too much";
  an_p_add(&an_p_last, AN_P_DONE, 0, 0);
  an_p_last_text.len = 0;
  an_put(&an_p_last_text, text->data, text->len);
  an_owner_use(owner);
  if (an_p_last.problem) {
    char b[300];
    int len = (int)(text->len < 100 ? text->len : 100);
    while (len < text->len && ((unsigned char)text->data[len] & 0xC0) == 0x80) len--;
    snprintf(b, sizeof b, "The pattern `%.*s` is not correct: %s", len, text->data, an_p_last.problem);
    an_p_last.count = 0;
    an_stop(line, b);
  }
  return &an_p_last;
}

typedef struct { int step; int64_t start; } an_p_way;
typedef struct {
  const an_pattern *p;
  an_p_way *now, *next; // the ways that are still open, best first
  int *stack;
  int64_t *seen; // the last place where a step was added
  int64_t work;  // how much is still allowed
} an_p_run;

static void an_p_begin(an_p_run *r, const an_pattern *p) {
  size_t n = (size_t)p->count;
  *r = (an_p_run){p, an_grow(NULL, n, sizeof *r->now), an_grow(NULL, n, sizeof *r->next), an_grow(NULL, n * 2 + 2, sizeof(int)), an_grow(NULL, n, sizeof(int64_t)), 400000000};
}
static void an_p_finish(an_p_run *r) { free(r->now), free(r->next), free(r->stack), free(r->seen); }

// Finds the first match at or after byte `from`. As in JavaScript, `*` takes as much as it can.
// With `whole`, the match must be the whole text.
static AN_FAST bool an_p_find(an_p_run *r, const an_str *s, int64_t from, bool whole, int64_t *start, int64_t *end, int line) {
  const an_p_step *steps = r->p->steps;
  const an_p_range *ranges = r->p->ranges;
  int count = 0;
  bool found = false;
  memset(r->seen, -1, (size_t)r->p->count * sizeof *r->seen);
  for (int64_t at = from;;) {
    an_tick(line);
    const char *p = s->data + at;
    bool ended = at == s->len;
    unsigned c = ended ? 0 : an_letter(&p);
    int next = 0;
    if (!found && (!whole || at == 0)) r->now[count++] = (an_p_way){0, at};
    // First the steps that take no letter, in order.
    for (int i = 0; i < count; i++) {
      int top = 0;
      r->stack[top++] = r->now[i].step;
      while (top) {
        int k = r->stack[--top];
        if (r->seen[k] == at) continue;
        r->seen[k] = at;
        r->work--;
        if (steps[k].op == AN_P_SPLIT) r->stack[top++] = steps[k].b, r->stack[top++] = steps[k].a;
        else if (steps[k].op == AN_P_JUMP) r->stack[top++] = steps[k].a;
        else if (steps[k].op == AN_P_START) { if (!at) r->stack[top++] = k + 1; }
        else if (steps[k].op == AN_P_END) { if (ended) r->stack[top++] = k + 1; }
        else r->next[next++] = (an_p_way){k, r->now[i].start};
      }
    }
    if (r->work < 0) an_stop(line, "This text is too long for this pattern");
    // Then all ways take one letter.
    count = 0;
    for (int i = 0; i < next; i++) {
      const an_p_step *k = &steps[r->next[i].step];
      bool ok = k->op == AN_P_ONE ? c == (unsigned)k->a : k->op == AN_P_ANY ? c != '\n' : false;
      if (k->op == AN_P_DONE) {
        if (whole && !ended) continue;
        found = true;
        *start = r->next[i].start;
        *end = at;
        break; // the ways after this one are worse
      }
      if (ended) continue;
      if (k->op == AN_P_SET) {
        for (int j = k->a + 1; j < k->b && !ok; j++) ok = c >= ranges[j].from && c <= ranges[j].to;
        ok ^= ranges[k->a].from;
      }
      if (ok) r->now[count++] = (an_p_way){r->next[i].step + 1, r->next[i].start};
    }
    if (ended || (!count && (found || whole))) return found;
    at = p - s->data;
  }
}

static bool an_matches(const an_str *s, const an_str *pattern, int line) {
  an_p_run r;
  int64_t start, end;
  an_p_begin(&r, an_p_read(pattern, line));
  bool found = an_p_find(&r, s, 0, true, &start, &end, line);
  an_p_finish(&r);
  return found;
}

// All matches: a list of them, or the text with `new` in their place.
static an_list *an_p_all(const an_type *type, const an_str *s, const an_str *pattern, const an_str *new, an_buf *b, int line) {
  an_p_run r;
  an_list *l = type ? an_new_list(type, 0) : NULL;
  int64_t start, end, done = 0;
  an_p_begin(&r, an_p_read(pattern, line));
  for (int64_t from = 0; from <= s->len && an_p_find(&r, s, from, false, &start, &end, line);) {
    if (l) {
      an_str *part = an_part(s, start, end);
      an_list_add(&l, &part);
    } else {
      an_put(b, s->data + done, start - done);
      an_put(b, new->data, new->len);
      done = end;
    }
    from = end > start ? end : end < s->len ? end + an_letter_size(s->data[end]) : end + 1;
  }
  if (!l) an_put(b, s->data + done, s->len - done);
  an_p_finish(&r);
  return l;
}
static an_list *an_find_all(const an_type *type, const an_str *s, const an_str *pattern, int line) { return an_p_all(type, s, pattern, NULL, NULL, line); }
static an_str *an_replace_pattern(const an_str *s, const an_str *pattern, const an_str *new, int line) {
  an_buf b = {0};
  an_p_all(NULL, s, pattern, new, &b, line);
  return an_buf_text(&b);
}

// ---------- Numbers as text ----------
// Rounding looks at the digits that `print` shows. An exact half goes away from zero, as people learn at
// school: 2.5 is 3, -2.5 is -3, and 1.005 with 2 decimals is 1.01, also for a float.

typedef struct {
  char d[64];
  int count, before; // `before` digits are before the point. Below 0: zeros come after the point first
  bool minus;
} an_number;

static an_number an_number_dec(an_dec x) {
  an_number n = {.minus = x < 0};
  an_str *s = an_text_dec(x);
  n.before = -1;
  for (int64_t i = n.minus; i < s->len; i++) {
    if (s->data[i] == '.') n.before = n.count;
    else n.d[n.count++] = s->data[i];
  }
  if (n.before < 0) n.before = n.count;
  an_release(s);
  return n;
}
static an_number an_number_int(int64_t x) { return an_number_dec((an_dec)x * AN_ONE); }
static an_number an_number_float(double x) {
  an_number n = {.minus = x < 0};
  if (x == 0) n.d[0] = '0', n.count = n.before = 1;
  else n.count = an_digits(x, n.d, &n.before);
  return n;
}

static void an_number_round(an_number *n, int64_t decimals, int line) {
  if (decimals < 0 || decimals > 20) an_stop(line, "The number of decimals must be from 0 to 20");
  int keep = n->before + (int)decimals;
  if (keep < n->count) {
    bool up = keep >= 0 && n->d[keep] >= '5';
    n->count = keep < 0 ? 0 : keep;
    for (int i = n->count - 1; up && i >= 0; i--) {
      up = n->d[i] == '9';
      n->d[i] = up ? '0' : (char)(n->d[i] + 1);
    }
    if (up) {
      memmove(n->d + 1, n->d, (size_t)n->count);
      n->d[0] = '1';
      n->count++, n->before++;
    }
  }
  bool zero = true;
  for (int i = 0; i < n->count; i++) zero &= n->d[i] == '0';
  if (zero) n->minus = false;
}

static an_str *an_number_show(an_number n, const an_str *sign, int64_t decimals, bool groups, const char *after, int line) {
  an_number_round(&n, decimals, line);
  an_buf b = {0};
  if (n.minus) an_put(&b, "-", 1);
  if (sign) an_put(&b, sign->data, sign->len);
  int i = 0;
  while (i < n.before - 1 && (i >= n.count || n.d[i] == '0')) i++;
  if (n.before <= 0 || !n.count) an_put(&b, "0", 1);
  else for (; i < n.before; i++) {
    an_put(&b, i < n.count ? &n.d[i] : "0", 1);
    if (groups && i < n.before - 1 && (n.before - 1 - i) % 3 == 0) an_put(&b, ",", 1);
  }
  if (decimals) an_put(&b, ".", 1);
  for (int k = 0; k < decimals; k++) {
    int at = n.before + k;
    an_put(&b, at >= 0 && at < n.count ? &n.d[at] : "0", 1);
  }
  an_put_c(&b, after);
  return an_buf_text(&b);
}

#define AN_SHOW(name, type)                                                                                                                                 \
  static an_str *an_format_##name(type x, int64_t decimals, int line) { return an_number_show(an_number_##name(x), NULL, decimals, true, "", line); }       \
  static an_str *an_fixed_##name(type x, int64_t decimals, int line) { return an_number_show(an_number_##name(x), NULL, decimals, false, "", line); }       \
  static an_str *an_money_##name(type x, const an_str *sign, int64_t decimals, int line) { return an_number_show(an_number_##name(x), sign, decimals, true, "", line); } \
  static an_str *an_percent_##name(type x, int64_t decimals, int line) {                                                                                    \
    an_number n = an_number_##name(x);                                                                                                                      \
    n.before += 2;                                                                                                                                          \
    return an_number_show(n, NULL, decimals, true, "%", line);                                                                                              \
  }
AN_SHOW(int, int64_t)
AN_SHOW(float, double)
AN_SHOW(dec, an_dec)

// ---------- Maths ----------

static int64_t an_round_int(int64_t x, int64_t decimals, int line) {
  if (decimals < 0 || decimals > 20) an_stop(line, "The number of decimals must be from 0 to 20");
  return x;
}
static double an_round_float(double x, int64_t decimals, int line) {
  an_number n = an_number_float(x);
  an_number_round(&n, decimals, line);
  if (!n.count) return 0;
  char b[100];
  snprintf(b, sizeof b, "%s%.*se%d", n.minus ? "-" : "", n.count, n.d, n.before - n.count);
  return an_real(strtod(b, NULL), line);
}
static an_dec an_round_dec(an_dec x, int64_t decimals, int line) {
  if (decimals < 0 || decimals > 20) an_stop(line, "The number of decimals must be from 0 to 20");
  an_big unit = 1, size = an_size(x);
  for (int64_t i = decimals; i < 12; i++) unit *= 10;
  return an_with_sign((size + unit / 2) / unit * unit, x < 0, line);
}

static int64_t an_floor_int(int64_t x, int line) { (void)line; return x; }
static int64_t an_ceil_int(int64_t x, int line) { (void)line; return x; }
static double an_floor_float(double x, int line) { (void)line; return floor(x) + 0.0; }
static double an_ceil_float(double x, int line) { (void)line; return ceil(x) + 0.0; }
static an_dec an_floor_dec(an_dec x, int line) {
  an_dec rest = x % AN_ONE;
  return rest < 0 ? an_sub_dec(x - rest, AN_ONE, line) : x - rest;
}
static an_dec an_ceil_dec(an_dec x, int line) {
  an_dec rest = x % AN_ONE;
  return rest > 0 ? an_add_dec(x - rest, AN_ONE, line) : x - rest;
}
static int64_t an_abs_int(int64_t x, int line) { return x < 0 ? an_sub_int(0, x, line) : x; }
static double an_abs_float(double x, int line) { (void)line; return fabs(x); }
static an_dec an_abs_dec(an_dec x, int line) { return x < 0 ? an_sub_dec(0, x, line) : x; }

#define AN_PICKS(name, type)                                              \
  static type an_min_##name(type a, type b) { return b < a ? b : a; } \
  static type an_max_##name(type a, type b) { return b > a ? b : a; }
AN_PICKS(int, int64_t)
AN_PICKS(float, double)
AN_PICKS(dec, an_dec)

static int64_t an_pow_int(int64_t x, int64_t power, int line) {
  if (power < 0) an_stop(line, "A power of an `int` cannot be below 0. Use a float, like: math.pow(2.0, -1.0)");
  int64_t result = 1;
  while (power) {
    if (power & 1) result = an_mul_int(result, x, line);
    if (power >>= 1) {
      if (x == 0 || x == 1) return x == 0 ? 0 : result;
      if (x == -1) return result; // the rest of the power is even
      x = an_mul_int(x, x, line);
    }
  }
  return result;
}
static double an_pow_float(double x, double power, int line) {
  if (x == 0 && power < 0) an_stop(line, AN_ZERO);
  if (x < 0 && floor(power) != power) an_stop(line, "This power has no answer, because the number is below 0");
  return an_real(pow(x, power), line);
}
static an_dec an_pow_dec(an_dec x, an_dec power, int line) {
  if (power % AN_ONE) an_stop(line, "A power of a `decimal` must be a whole number. Use float(...) for others");
  an_dec n = power / AN_ONE, result = AN_ONE;
  bool under = n < 0;
  if (under) n = -n;
  while (n) {
    if (n & 1) result = an_mul_dec(result, x, line);
    if (n >>= 1) {
      if (x == 0 || x == AN_ONE) return x == 0 && under ? an_divide_dec(AN_ONE, 0, line) : x == 0 ? 0 : under ? an_divide_dec(AN_ONE, result, line) : result;
      if (x == -(an_dec)AN_ONE) break;
      x = an_mul_dec(x, x, line);
    }
  }
  return under ? an_divide_dec(AN_ONE, result, line) : result;
}
static double an_sqrt(double x, int line) {
  if (x < 0) an_stop(line, "A number below 0 has no square root");
  return sqrt(x);
}

// ---------- Lists ----------

static const void *an_item_at(const an_list *l, int64_t i) { return i >= 0 && i < l->len ? l->data + (size_t)i * l->head.type->item->size : NULL; }
static const void *an_first(const an_list *l) { return an_item_at(l, 0); }
static bool an_list_is_empty(const an_list *l) { return !l->len; }
static bool an_map_is_empty(const an_map *m) { return !m->len; }
static const void *an_last(const an_list *l) { return an_item_at(l, l->len - 1); }
static an_maybe_int an_found_index(const an_list *l, int64_t i) { (void)l; return i < 0 ? (an_maybe_int){0} : (an_maybe_int){true, i}; }
static bool an_found_any(const an_list *l, int64_t i) { (void)l; return i >= 0; }
static bool an_found_none(const an_list *l, int64_t i) { (void)l; return i < 0; }

static int64_t an_count(const an_list *l, const an_list *yes) {
  int64_t n = 0;
  for (int64_t i = 0; i < l->len; i++) n += ((const bool *)yes->data)[i];
  return n;
}

static an_list *an_list_slice(const an_list *l, int64_t start, an_maybe_int given) {
  int64_t end;
  an_slice_range(l->len, &start, &end, given);
  an_list *part = an_list_of(l->head.type, end - start, l->data + (size_t)start * l->head.type->item->size);
  an_visit(&part->head, an_keep_part);
  return part;
}

static an_list *an_list_part(const an_list *l, int64_t start, int64_t last) { return an_list_slice(l, start, an_after(last)); }

static AN_FAST an_list *an_reverse(const an_list *l) {
  size_t size = l->head.type->item->size;
  an_list *r = an_new_list(l->head.type, l->len);
  for (int64_t i = 0; i < l->len; i++) memcpy(r->data + (size_t)i * size, l->data + (size_t)(l->len - 1 - i) * size, size);
  r->len = l->len;
  an_visit(&r->head, an_keep_part);
  return r;
}

static an_maybe_int an_list_index(const an_list *l, const void *item) {
  const an_type *t = l->head.type->item;
  for (int64_t i = 0; i < l->len; i++)
    if (an_equal(t, l->data + (size_t)i * t->size, item)) return (an_maybe_int){true, i};
  return (an_maybe_int){0};
}

// `key` keeps the order of the first 8 bytes. Only equal ones need a closer look.
typedef struct { uint64_t key; int64_t at; } an_sort_item;

static AN_FAST uint64_t an_sort_key(const an_type *t, const char *place) {
  uint64_t key = 0;
  if (t->kind == AN_INT || t->kind == AN_TIME) return *(const uint64_t *)place ^ (uint64_t)1 << 63;
  if (t->kind == AN_DECIMAL) return (uint64_t)(*(const an_dec *)place >> 64) ^ (uint64_t)1 << 63;
  if (t->kind == AN_FLOAT) {
    double x = *(const double *)place + 0.0; // no -0
    memcpy(&key, &x, 8);
    return key >> 63 ? ~key : key | (uint64_t)1 << 63;
  }
  const an_str *s = *(void *const *)place;
  memcpy(&key, s->data, s->len < 8 ? (size_t)s->len : 8);
  return __builtin_bswap64(key);
}

// Sorts by one byte of the key after the other, so no two items are compared. Gives the list with the result.
static AN_FAST an_sort_item *an_sort_bytes(an_sort_item *from, an_sort_item *to, int64_t n, int line) {
  uint32_t counts[8][256] = {0};
  for (int64_t i = 0; i < n; i++)
    for (int b = 0; b < 8; b++) counts[b][from[i].key >> (b * 8) & 255]++;
  for (int b = 0; b < 8; b++) {
    uint32_t *count = counts[b], at = 0;
    if (count[from[0].key >> (b * 8) & 255] == n) continue; // the same in all of them
    for (int i = 0; i < 256; i++) { uint32_t next = at + count[i]; count[i] = at; at = next; }
    for (int64_t i = 0; i < n; i++) an_tick(line), to[count[from[i].key >> (b * 8) & 255]++] = from[i];
    an_sort_item *swap = from;
    from = to;
    to = swap;
  }
  return from;
}

// Whole numbers without `by`: only the numbers move, because equal ones are the same.
static AN_FAST an_list *an_sort_numbers(const an_list *l, bool descending, int line) {
  int64_t n = l->len;
  uint32_t counts[8][256] = {0};
  uint64_t flip = descending ? ~((uint64_t)1 << 63) : (uint64_t)1 << 63;
  an_list *result = an_new_list(l->head.type, n);
  uint64_t *all = an_grow(NULL, (size_t)n, sizeof *all), *from = (uint64_t *)result->data, *to = all;
  for (int64_t i = 0; i < n; i++) {
    uint64_t key = from[i] = ((const uint64_t *)l->data)[i] ^ flip;
    for (int b = 0; b < 8; b++) counts[b][key >> (b * 8) & 255]++;
  }
  for (int b = 0; b < 8; b++) {
    uint32_t *count = counts[b], at = 0;
    if (count[from[0] >> (b * 8) & 255] == n) continue; // the same in all of them
    for (int i = 0; i < 256; i++) { uint32_t next = at + count[i]; count[i] = at; at = next; }
    for (int64_t i = 0; i < n; i++) to[count[from[i] >> (b * 8) & 255]++] = from[i];
    an_ticks_of((unsigned)n, line);
    uint64_t *swap = from;
    from = to;
    to = swap;
  }
  for (int64_t i = 0; i < n; i++) ((uint64_t *)result->data)[i] = from[i] ^ flip;
  result->len = n;
  free(all);
  return result;
}

// The order of the items. Items with equal keys keep their order, also when it is descending.
static AN_FAST an_list *an_sort(const an_list *l, const an_list *keys, bool descending, int line) {
  const an_type *t = l->head.type->item, *k = keys->head.type->item;
  int64_t n = l->len;
  if (l == keys && (k->kind == AN_INT || k->kind == AN_TIME) && n >= 512 && n < UINT32_MAX) {
    int64_t i = 1; // is it in order already?
    for (const int64_t *all = (const int64_t *)l->data; i < n && (descending ? all[i - 1] >= all[i] : all[i - 1] <= all[i]); i++) {}
    if (i < n) return an_sort_numbers(l, descending, line);
  }
  bool exact = k->kind == AN_INT || k->kind == AN_TIME || k->kind == AN_FLOAT;
  an_sort_item *from = an_grow(NULL, (size_t)n, sizeof *from), *to = an_grow(NULL, (size_t)n, sizeof *to);
  bool ready = true; // it is in order already
  for (int64_t i = 0; i < n; i++) {
    uint64_t key = an_sort_key(k, keys->data + (size_t)i * k->size);
    from[i] = (an_sort_item){descending ? ~key : key, i};
    ready &= !i || from[i - 1].key <= from[i].key;
  }
  bool bytes = exact && n >= 512 && n < UINT32_MAX;
  if (bytes && !ready && an_sort_bytes(from, to, n, line) == to) { an_sort_item *swap = from; from = to; to = swap; }
#define AFTER(x, y) ((x).key > (y).key || ((x).key == (y).key && !exact && an_sort_tie(k, keys, (x).at, (y).at, descending)))
#define KEY(i) (keys->data + (size_t)(i) * k->size)
#define an_sort_tie(k, keys, x, y, down) ({ int c = an_compare(k, KEY(x), KEY(y)); (down) ? c < 0 : c > 0; })
  if (!bytes) for (int64_t start = 0; start < n; start += 16) // short pieces are sorted by moving items down
    for (int64_t i = start + 1; i < n && i < start + 16; i++) {
      an_sort_item item = from[i];
      int64_t at = i;
      for (; at > start && AFTER(from[at - 1], item); at--) from[at] = from[at - 1];
      from[at] = item;
    }
  if (!bytes) for (int64_t width = 16; width < n; width *= 2) {
    for (int64_t start = 0; start < n; start += width * 2) {
      int64_t middle = start + width < n ? start + width : n, end = middle + width < n ? middle + width : n, a = start, b = middle, i = start;
      if (b < end && AFTER(from[b - 1], from[b]))
        while (a < middle && b < end) {
          an_tick(line);
          to[i++] = AFTER(from[a], from[b]) ? from[b++] : from[a++];
        }
      memcpy(to + i, from + a, (size_t)(middle - a) * sizeof *to);
      i += middle - a;
      memcpy(to + i, from + b, (size_t)(end - b) * sizeof *to);
    }
    an_sort_item *swap = from;
    from = to;
    to = swap;
  }
#undef AFTER
#undef KEY
#undef an_sort_tie
  an_list *result = an_new_list(l->head.type, n);
  for (int64_t i = 0; i < n; i++) memcpy(result->data + (size_t)i * t->size, l->data + (size_t)from[i].at * t->size, t->size);
  result->len = n;
  an_visit(&result->head, an_keep_part);
  free(from);
  free(to);
  return result;
}

static const void *an_best(const an_list *l, const an_list *keys, int sign) {
  const an_type *k = keys->head.type->item;
  int64_t best = 0;
  for (int64_t i = 1; i < l->len; i++)
    if (an_compare(k, keys->data + (size_t)i * k->size, keys->data + (size_t)best * k->size) * sign > 0) best = i;
  return an_item_at(l, best);
}
static const void *an_least(const an_list *l, const an_list *keys) { return an_best(l, keys, -1); }
static const void *an_most(const an_list *l, const an_list *keys) { return an_best(l, keys, 1); }

#define AN_SUM(name, type)                                                                \
  static type an_sum_##name(const an_list *l, const an_list *keys, int line) {            \
    type sum = 0;                                                                         \
    for (int64_t i = 0; i < l->len; i++) sum = an_add_##name(sum, ((const type *)keys->data)[i], line); \
    return sum;                                                                           \
  }
AN_SUM(int, int64_t)
AN_SUM(float, double)
AN_SUM(dec, an_dec)
static an_maybe_float an_average_int(const an_list *l, const an_list *keys, int line) { return l->len ? (an_maybe_float){true, (double)an_sum_int(l, keys, line) / (double)l->len} : (an_maybe_float){0}; }
static an_maybe_float an_average_float(const an_list *l, const an_list *keys, int line) { return l->len ? (an_maybe_float){true, an_sum_float(l, keys, line) / (double)l->len} : (an_maybe_float){0}; }
static an_maybe_dec an_average_dec(const an_list *l, const an_list *keys, int line) { return l->len ? (an_maybe_dec){true, an_divide_dec(an_sum_dec(l, keys, line), (an_dec)l->len * AN_ONE, line)} : (an_maybe_dec){0}; }

// Two values that are equal for an_equal have the same hash.
static uint64_t an_hash_value(const an_type *t, const void *place) {
  if (an_is_null(t, place)) return 7;
  place = an_inside(t, place);
  const void *p = t->kind >= AN_TEXT ? *(void *const *)place : NULL;
  uint64_t h = 1;
  switch (t->kind) {
    case AN_BOOL: return *(const bool *)place + 2;
    case AN_FLOAT: {
      double x = *(const double *)place + 0.0;
      return an_hash((const char *)&x, 8);
    }
    case AN_TEXT: return an_hash(((const an_str *)p)->data, (size_t)((const an_str *)p)->len);
    case AN_LIST: {
      const an_list *l = p;
      for (int64_t i = 0; i < l->len; i++) h = h * 1099511628211u + an_hash_value(t->item, l->data + (size_t)i * t->item->size);
      return h;
    }
    case AN_MAP: { // the order does not matter
      const an_map *m = p;
      for (int64_t i = 0; i < m->used; i++)
        if (m->hashes[i]) h += (an_hash_value(t->key, &m->keys[i]) * 31 + an_hash_value(t->item, m->values + (size_t)i * t->item->size)) * 1099511628211u;
      return h;
    }
    case AN_ENUM: {
      const an_enum *e = p;
      const an_choice *c = &t->choices[e->choice];
      h = (uint64_t)e->choice + 11;
      for (int i = 0; i < c->field_count; i++) h = h * 1099511628211u + an_hash_value(c->fields[i].type, (const char *)e + c->fields[i].offset);
      return h;
    }
    case AN_OBJECT: if (((const an_head *)p)->type->equal) return 13; // only its own == knows what is equal
      return an_hash((const char *)&p, sizeof p);
    case AN_FN: return an_hash((const char *)&p, sizeof p);
    default: return an_hash(place, t->kind == AN_DECIMAL ? 16 : 8);
  }
}

// Leaves out items with a key that was there before.
static an_list *an_unique(const an_list *l, const an_list *keys) {
  const an_type *t = l->head.type->item, *k = keys->head.type->item;
  size_t room = 16;
  while (room < (size_t)l->len * 2) room *= 2;
  struct { uint64_t hash; int64_t item; } *places = an_get(room * sizeof *places); // item number + 1
  an_list *r = an_new_list(l->head.type, l->len);
  for (int64_t i = 0; i < l->len; i++) {
    const char *key = keys->data + (size_t)i * k->size;
    uint64_t hash = an_hash_value(k, key) * 0x9E3779B97F4A7C15u;
    size_t at = (hash >> 20) & (room - 1);
    while (places[at].item && !(places[at].hash == hash && an_equal(k, keys->data + (size_t)(places[at].item - 1) * k->size, key))) at = (at + 1) & (room - 1);
    if (places[at].item) continue;
    places[at].hash = hash;
    places[at].item = i + 1;
    memcpy(r->data + (size_t)r->len++ * t->size, l->data + (size_t)i * t->size, t->size);
  }
  free(places);
  an_visit(&r->head, an_keep_part);
  return r;
}

static void an_add_shared(an_list **to, const void *item) {
  const an_type *t = (*to)->head.type->item;
  an_list_add(to, item);
  if (t->kind >= AN_TEXT) an_keep_part(t, (void *)item);
}

static an_key an_key_at(const an_type *t, const char *place) {
  if (t->kind == AN_BOOL) return (an_key){.i = *(const bool *)place};
  if (t->kind == AN_TEXT) return (an_key){.s = an_keep(*(an_str *const *)place)};
  return *(const an_key *)place;
}

static an_map *an_group(const an_type *type, const an_list *l, const an_list *keys) {
  const an_type *k = keys->head.type->item, *t = l->head.type->item;
  an_map *m = an_new_map(type);
  for (int64_t i = 0; i < l->len; i++) {
    an_key key = an_key_at(k, keys->data + (size_t)i * k->size);
    an_list **group = an_map_get(m, key);
    if (!group) {
      an_list *new = an_new_list(type->item, 0);
      if (k->kind == AN_TEXT) an_keep(key.s);
      an_map_set(&m, key, &new);
      group = an_map_get(m, key);
    }
    if (k->kind == AN_TEXT) an_release(key.s);
    an_add_shared(group, l->data + (size_t)i * t->size);
  }
  return m;
}

static an_list *an_flat(const an_type *type, const an_list *l) {
  int64_t len = 0;
  for (int64_t i = 0; i < l->len; i++) len += ((an_list **)l->data)[i]->len;
  an_list *r = an_new_list(type, len);
  for (int64_t i = 0; i < l->len; i++) {
    const an_list *part = ((an_list **)l->data)[i];
    if (part->len) memcpy(r->data + (size_t)r->len * type->item->size, part->data, (size_t)part->len * type->item->size);
    r->len += part->len;
  }
  an_visit(&r->head, an_keep_part);
  return r;
}

// The list takes over the item. The end of the list is a correct place too.
static void an_insert(an_list **place, int64_t at, const void *item, int line) {
  int64_t len = (*place)->len;
  size_t size = (*place)->head.type->item->size;
  if (at < 0 || at > len) {
    char b[120];
    snprintf(b, sizeof b, "Position %lld is not in this list. Here, `insert` can use 0 to %lld", (long long)at, (long long)len);
    an_stop(line, b);
  }
  an_list_add(place, item);
  char *to = (*place)->data + (size_t)at * size;
  memmove(to + size, to, (size_t)(len - at) * size);
  memcpy(to, item, size);
}

static void an_add_all(an_list **place, const an_list *items) {
  size_t size = items->head.type->item->size;
  for (int64_t i = 0; i < items->len; i++) an_add_shared(place, items->data + (size_t)i * size);
}

// ---------- Maps ----------

static an_list *an_map_values(const an_type *type, const an_map *m) {
  an_list *l = an_new_list(type, m->len);
  size_t size = type->item->size;
  for (int64_t i = 0; i < m->used; i++)
    if (m->hashes[i]) memcpy(l->data + (size_t)l->len++ * size, m->values + (size_t)i * size, size);
  an_visit(&l->head, an_keep_part);
  return l;
}

// A new map. When both have a key, the value of `other` is used.
static void an_put_all(an_map **place, const an_map *other) {
  const an_type *key = other->head.type->key, *item = other->head.type->item;
  for (int64_t i = 0; i < other->used; i++) {
    if (!other->hashes[i]) continue;
    void *value = other->values + (size_t)i * item->size;
    if (key->kind == AN_TEXT) an_keep(other->keys[i].s);
    if (item->kind >= AN_TEXT) an_keep_part(item, value);
    an_map_set(place, other->keys[i], value);
  }
}

static an_map *an_merge(an_map *m, const an_map *other) {
  an_map *r = an_share(m);
  an_put_all(&r, other);
  return r;
}

// ---------- Sets ----------
// A set is a map where every value is true.

static void an_set_add(an_map **place, an_key key) {
  if (an_find_key(*place, key) >= 0) return;
  if (an_text_keys(*place)) an_keep(key.s);
  an_map_set(place, key, (bool[]){true});
}

static an_map *an_set_of(const an_type *type, const an_list *items) {
  an_map *m = an_new_map(type);
  size_t size = type->key->size;
  for (int64_t i = 0; i < items->len; i++) {
    an_key key = {0};
    memcpy(&key, items->data + (size_t)i * size, size);
    an_set_add(&m, key);
  }
  return m;
}

static an_map *an_set_joined(an_map *m, const an_map *other) {
  an_map *r = an_share(m);
  for (int64_t i = 0; i < other->used; i++) if (other->hashes[i]) an_set_add(&r, other->keys[i]);
  return r;
}

static an_map *an_set_common(const an_map *m, const an_map *other) {
  an_map *r = an_new_map(m->head.type);
  for (int64_t i = 0; i < m->used; i++) if (m->hashes[i] && an_find_key(other, m->keys[i]) >= 0) an_set_add(&r, m->keys[i]);
  return r;
}

static an_map *an_set_without(const an_map *m, const an_map *other) {
  an_map *r = an_new_map(m->head.type);
  for (int64_t i = 0; i < m->used; i++) if (m->hashes[i] && an_find_key(other, m->keys[i]) < 0) an_set_add(&r, m->keys[i]);
  return r;
}

// ---------- Time ----------

#define AN_TIME_RANGE "This time is out of range. A time can be in the years 1 to 9999"

static int64_t an_time_from_ms(int64_t ms, int line) {
  if (!an_time_ok(ms)) an_stop(line, AN_TIME_RANGE);
  return ms;
}
static int64_t an_time_ms(int64_t t) { return t; }

#define AN_TIME_STEP(name, unit)                                          \
  static int64_t an_add_##name(int64_t t, int64_t count, int line) {      \
    if (!an_time_add(t, count, unit, &t)) an_stop(line, AN_TIME_RANGE);   \
    return t;                                                             \
  }                                                                       \
  static int64_t an_##name##_until(int64_t t, int64_t other) { return (other - t) / (unit); }
AN_TIME_STEP(seconds, 1000)
AN_TIME_STEP(minutes, 60000)
AN_TIME_STEP(hours, 3600000)
AN_TIME_STEP(days, AN_TIME_DAY)

static int64_t an_add_months(int64_t t, int64_t count, int line) {
  if (!an_time_add_months(t, count, &t)) an_stop(line, AN_TIME_RANGE);
  return t;
}
static int64_t an_add_years(int64_t t, int64_t count, int line) {
  if (count < -10000 || count > 10000) an_stop(line, AN_TIME_RANGE);
  return an_add_months(t, count * 12, line);
}

// ---------- Base64 and web addresses ----------

static an_str *an_base64_encode(const an_str *s) {
  static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  an_str *t = an_new_text((s->len + 2) / 3 * 4);
  const unsigned char *p = (const unsigned char *)s->data;
  for (int64_t i = 0, k = 0; i < s->len; i += 3) {
    int64_t left = s->len - i;
    unsigned n = (unsigned)p[i] << 16 | (left > 1 ? (unsigned)p[i + 1] << 8 : 0) | (left > 2 ? p[i + 2] : 0);
    t->data[k++] = letters[n >> 18];
    t->data[k++] = letters[n >> 12 & 63];
    t->data[k++] = left > 1 ? letters[n >> 6 & 63] : '=';
    t->data[k++] = left > 2 ? letters[n & 63] : '=';
  }
  return t;
}

// Text in the program is always correct UTF-8, so other bytes cannot become text.
static bool an_is_text(const char *s, int64_t len) {
  const unsigned char *p = (const unsigned char *)s, *end = p + len;
  while (p < end) {
    int size = an_letter_size((char)*p);
    if (size == 1 ? *p >= 0x80 : *p < 0xC2 || *p > 0xF4 || end - p < size) return false;
    for (int i = 1; i < size; i++) if ((p[i] & 0xC0) != 0x80) return false;
    if ((*p == 0xE0 && p[1] < 0xA0) || (*p == 0xED && p[1] > 0x9F) || (*p == 0xF0 && p[1] < 0x90) || (*p == 0xF4 && p[1] > 0x8F)) return false;
    p += size;
  }
  return true;
}

// `bytes` is an an_str that may hold anything.
static an_str *an_text_to_bytes(an_str *s) { return an_keep(s); }

static an_str *an_bytes_to_text(an_str *s, int line) {
  if (an_is_text(s->data, s->len)) return an_keep(s);
  an_fail(an_from_c("These bytes are not UTF-8 text"), false, line);
  return NULL;
}

static an_str *an_bytes_shown(const an_str *s) {
  char b[40];
  snprintf(b, sizeof b, "%lld byte%s", (long long)s->len, s->len == 1 ? "" : "s");
  return an_from_c(b);
}

// ---------- Bytes that are read, changed and built ----------

#define AN_BYTES_MOST ((int64_t)1 << 38)

// Bytes that grow have room for 2 to the power of the highest bits of `count`. Others have no room left.
static inline int64_t an_bytes_room(const an_str *s) { return s->count >> AN_ROOM_AT > 0 ? (int64_t)1 << (s->count >> AN_ROOM_AT) : s->len; }
static inline bool an_bytes_alone(const an_str *s) { return (s->count & (((int64_t)1 << AN_ROOM_AT) - 1)) == 1; }

static __attribute__((noinline)) void an_bytes_grow(an_str **place, int64_t more) {
  an_str *s = *place, *t;
  int64_t len = s->len;
  int bits = 6;
  if (more > AN_BYTES_MOST - len) an_stop(0, "These bytes are too long");
  while ((int64_t)1 << bits < len + more) bits++;
  if (an_bytes_alone(s)) {
    if (!(t = realloc(s, sizeof(an_str) + ((size_t)1 << bits)))) an_no_memory();
  } else {
    t = an_new_text((int64_t)1 << bits);
    memcpy(t->data, s->data, (size_t)len);
    an_release(s);
  }
  t->count = 1 | (int64_t)bits << AN_ROOM_AT;
  t->len = len;
  *place = t;
}

// The place for `more` new bytes at the end.
static inline char *an_bytes_more(an_str **place, int64_t more) {
  if (__builtin_expect(!an_bytes_alone(*place) || an_bytes_room(*place) - (*place)->len < more, 0)) an_bytes_grow(place, more);
  an_str *s = *place;
  s->len += more;
  return s->data + s->len - more;
}

// Bytes are values: a change to one copy never changes another one.
static inline void an_own_bytes(an_str **place) {
  if (__builtin_expect(!an_bytes_alone(*place), 0)) an_bytes_grow(place, 0);
}

static _Noreturn __attribute__((cold, noinline)) void an_bad_bytes(const an_str *s, int64_t at, int size, int line) {
  char b[160], what[40] = "";
  if (size > 1) snprintf(what, sizeof what, " with the %d bytes of this number", size);
  if (s->len) snprintf(b, sizeof b, "Position %lld%s is not in these bytes. Their positions are 0 to %lld", (long long)at, what, (long long)s->len - 1);
  else snprintf(b, sizeof b, "Position %lld is not in these bytes, because they are empty", (long long)at);
  an_stop(line, b);
}

static inline void an_check_byte(const an_str *s, int64_t at, int line) {
  if (__builtin_expect(at < 0 || at >= s->len, 0)) an_bad_bytes(s, at, 1, line);
}

static _Noreturn __attribute__((cold, noinline)) void an_bytes_wrong(int64_t value, const char *name, const char *range, int line) {
  char b[160];
  snprintf(b, sizeof b, "%lld does not fit in %s. It must be %s", (long long)value, name, range);
  an_stop(line, b);
}

static inline int64_t an_byte(int64_t value, int line) {
  if (__builtin_expect(value < 0 || value > 255, 0)) an_bytes_wrong(value, "one byte", "from 0 to 255", line);
  return value;
}

// The usual order has the smallest part first, as in the memory of the computer. `big` is the other one.
#define AN_TURNED(x) (sizeof(x) == 8 ? __builtin_bswap64((uint64_t)(x)) : sizeof(x) == 4 ? __builtin_bswap32((uint32_t)(x)) : sizeof(x) == 2 ? __builtin_bswap16((uint16_t)(x)) : (uint64_t)(x))
#define AN_BYTES_PLACE(s, at, size, line) if (__builtin_expect((at) < 0 || (at) > (s)->len - (int64_t)(size), 0)) an_bad_bytes(s, at, size, line)
#define AN_BYTES_NUMBER(name, type, least, most, range) \
  static inline int64_t an_bytes_read_##name(const an_str *s, int64_t at, bool big, int line) { \
    type x; \
    AN_BYTES_PLACE(s, at, sizeof x, line); \
    memcpy(&x, s->data + at, sizeof x); \
    if (big) x = (type)AN_TURNED(x); \
    uint64_t whole = (uint64_t)x; \
    if (sizeof x == 8 && (type)-1 > 0 && whole > INT64_MAX) an_stop(line, "This uint64 is too big for an `int`"); \
    return (int64_t)x; \
  } \
  static inline type an_bytes_as_##name(int64_t value, bool big, int line) { \
    if (__builtin_expect(value < (int64_t)(least) || value > (int64_t)(most), 0)) an_bytes_wrong(value, #name, range, line); \
    return big ? (type)AN_TURNED((type)value) : (type)value; \
  } \
  static inline void an_bytes_add_##name(an_str **place, int64_t value, bool big, int line) { \
    type x = an_bytes_as_##name(value, big, line); \
    memcpy(an_bytes_more(place, sizeof x), &x, sizeof x); \
  } \
  static inline void an_bytes_set_##name(an_str **place, int64_t at, int64_t value, bool big, int line) { \
    type x = an_bytes_as_##name(value, big, line); \
    AN_BYTES_PLACE(*place, at, sizeof x, line); \
    an_own_bytes(place); \
    memcpy((*place)->data + at, &x, sizeof x); \
  }
AN_BYTES_NUMBER(int8, int8_t, INT8_MIN, INT8_MAX, "from -128 to 127")
AN_BYTES_NUMBER(uint8, uint8_t, 0, UINT8_MAX, "from 0 to 255")
AN_BYTES_NUMBER(int16, int16_t, INT16_MIN, INT16_MAX, "from -32768 to 32767")
AN_BYTES_NUMBER(uint16, uint16_t, 0, UINT16_MAX, "from 0 to 65535")
AN_BYTES_NUMBER(int32, int32_t, INT32_MIN, INT32_MAX, "from -2147483648 to 2147483647")
AN_BYTES_NUMBER(uint32, uint32_t, 0, UINT32_MAX, "from 0 to 4294967295")
AN_BYTES_NUMBER(int64, int64_t, INT64_MIN, INT64_MAX, "")
AN_BYTES_NUMBER(uint64, uint64_t, 0, INT64_MAX, "0 or more")
// One byte has no order.
static inline int64_t an_bytes_read1_int8(const an_str *s, int64_t at, int line) { return an_bytes_read_int8(s, at, false, line); }
static inline void an_bytes_add1_int8(an_str **place, int64_t value, int line) { an_bytes_add_int8(place, value, false, line); }
static inline void an_bytes_set1_int8(an_str **place, int64_t at, int64_t value, int line) { an_bytes_set_int8(place, at, value, false, line); }
static inline int64_t an_bytes_read1_uint8(const an_str *s, int64_t at, int line) { return an_bytes_read_uint8(s, at, false, line); }
static inline void an_bytes_add1_uint8(an_str **place, int64_t value, int line) { an_bytes_add_uint8(place, value, false, line); }
static inline void an_bytes_set1_uint8(an_str **place, int64_t at, int64_t value, int line) { an_bytes_set_uint8(place, at, value, false, line); }

#define AN_BYTES_FLOAT(name, type, number) \
  static inline double an_bytes_read_##name(const an_str *s, int64_t at, bool big, int line) { \
    number n; \
    type x; \
    AN_BYTES_PLACE(s, at, sizeof n, line); \
    memcpy(&n, s->data + at, sizeof n); \
    if (big) n = (number)AN_TURNED(n); \
    memcpy(&x, &n, sizeof x); \
    if (AN_NOT_REAL((double)x)) an_stop(line, "These bytes are not a number for " #name); \
    return (double)x; \
  } \
  static inline number an_bytes_as_##name(double value, bool big, int line) { \
    type x = (type)value; \
    number n; \
    if (AN_NOT_REAL((double)x)) an_stop(line, "This number is too big for " #name); \
    memcpy(&n, &x, sizeof n); \
    return big ? (number)AN_TURNED(n) : n; \
  } \
  static inline void an_bytes_add_##name(an_str **place, double value, bool big, int line) { \
    number n = an_bytes_as_##name(value, big, line); \
    memcpy(an_bytes_more(place, sizeof n), &n, sizeof n); \
  } \
  static inline void an_bytes_set_##name(an_str **place, int64_t at, double value, bool big, int line) { \
    number n = an_bytes_as_##name(value, big, line); \
    AN_BYTES_PLACE(*place, at, sizeof n, line); \
    an_own_bytes(place); \
    memcpy((*place)->data + at, &n, sizeof n); \
  }
AN_BYTES_FLOAT(float32, float, uint32_t)
AN_BYTES_FLOAT(float64, double, uint64_t)

static void an_bytes_add(an_str **place, const an_str *part) {
  int64_t len = part->len; // `part` can be the same bytes, but then it has its own count of them, so they stay
  char *at = an_bytes_more(place, len);
  an_copy(at, part->data, (size_t)len);
}

static an_str *an_bytes_new(void) { return an_new_text(0); }

static an_str *an_bytes_zeros(int64_t size, int line) {
  if (size < 0) an_stop(line, "Bytes cannot have a size below 0");
  if (size > AN_BYTES_MOST) an_stop(line, "These bytes are too long");
  an_str *s = an_new_text(size);
  memset(s->data, 0, (size_t)size);
  return s;
}

static an_str *an_bytes_of(const an_list *l, int line) {
  an_str *s = an_new_text(l->len);
  const int64_t *from = (const int64_t *)l->data;
  for (int64_t i = 0; i < l->len; i++) s->data[i] = (char)an_byte(from[i], line);
  return s;
}

static an_list *an_bytes_list(const an_type *t, const an_str *s) {
  an_list *l = an_new_list(t, s->len);
  int64_t *to = (int64_t *)l->data;
  for (int64_t i = 0; i < s->len; i++) to[i] = (unsigned char)s->data[i];
  l->len = s->len;
  return l;
}

static an_str *an_bytes_slice(const an_str *s, int64_t start, an_maybe_int given) {
  int64_t end;
  an_slice_range(s->len, &start, &end, given);
  return an_part(s, start, end);
}
static an_str *an_bytes_part(const an_str *s, int64_t start, int64_t last) { return an_bytes_slice(s, start, an_after(last)); }

static bool an_bytes_start(const an_str *s, const an_str *part) { return part->len <= s->len && !memcmp(s->data, part->data, (size_t)part->len); }

static an_maybe_int an_bytes_index(const an_str *s, const an_str *part, int64_t from) {
  int64_t last = s->len - part->len;
  if (from < 0) from = from < -s->len ? 0 : from + s->len;
  if (!part->len) return (an_maybe_int){from <= s->len, from <= s->len ? from : 0};
  while (from <= last) {
    const char *at = memchr(s->data + from, part->data[0], (size_t)(last - from + 1));
    if (!at) break;
    if (!memcmp(at, part->data, (size_t)part->len)) return (an_maybe_int){true, at - s->data};
    from = at - s->data + 1;
  }
  return (an_maybe_int){0};
}

static an_str *an_bytes_hex(const an_str *s) {
  static const char hex[] = "0123456789abcdef";
  if (s->len > AN_BYTES_MOST / 2) an_stop(0, "These bytes are too long");
  an_str *t = an_new_text(s->len * 2);
  for (int64_t i = 0; i < s->len; i++) t->data[2 * i] = hex[(unsigned char)s->data[i] >> 4], t->data[2 * i + 1] = hex[s->data[i] & 15];
  return t;
}

// Gives the text, or fails.
static an_str *an_decoded(an_buf *b, bool ok, const char *problem, int line) {
  if (ok && an_is_text(b->data ? b->data : "", b->len)) return an_buf_text(b);
  free(b->data);
  an_fail(an_from_c(problem), false, line);
  return NULL;
}

// Also reads the form for web addresses (- and _), and text without the = at the end.
static bool an_base64_read(const an_str *s, an_buf *b) {
  unsigned bits = 0;
  int have = 0;
  int64_t len = s->len;
  while (len && len > s->len - 2 && s->data[len - 1] == '=') len--;
  bool ok = len % 4 != 1 && (len == s->len || s->len % 4 == 0);
  for (int64_t i = 0; ok && i < len; i++) {
    char c = s->data[i];
    int n = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
    ok = n >= 0;
    bits = bits << 6 | (unsigned)n;
    if ((have += 6) >= 8) {
      char byte = (char)(bits >> (have -= 8));
      an_put(b, &byte, 1);
      bits &= (1u << have) - 1;
    }
  }
  return ok && !bits;
}

static an_str *an_base64_decode(const an_str *s, int line) {
  an_buf b = {0};
  bool ok = an_base64_read(s, &b);
  return an_decoded(&b, ok, "This is not correct base64 of a text", line);
}

static an_str *an_base64_to_bytes(const an_str *s, int line) {
  an_buf b = {0};
  if (an_base64_read(s, &b)) return an_buf_text(&b);
  free(b.data);
  an_fail(an_from_c("This is not correct base64"), false, line);
  return NULL;
}

static an_str *an_url_encode(const an_str *s) {
  static const char hex[] = "0123456789ABCDEF";
  an_buf b = {0};
  for (int64_t i = 0; i < s->len; i++) {
    unsigned char c = (unsigned char)s->data[i];
    if (an_is_word_char((char)c) || (c && strchr("-_.~", c))) an_put(&b, (char *)&c, 1);
    else an_put(&b, (char[]){'%', hex[c >> 4], hex[c & 15]}, 3);
  }
  return an_buf_text(&b);
}

static int an_hex_of(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

static an_str *an_url_decode(const an_str *s, int line) {
  an_buf b = {0};
  bool ok = true;
  for (int64_t i = 0; ok && i < s->len; i++) {
    char c = s->data[i];
    if (c == '%') {
      int high = -1, low = -1;
      if (s->len - i > 2) high = an_hex_of(s->data[i + 1]), low = an_hex_of(s->data[i + 2]);
      ok = high >= 0 && low >= 0;
      c = (char)(high * 16 + low);
      i += 2;
    }
    an_put(&b, &c, 1);
  }
  return an_decoded(&b, ok, "This is not a correct part of a web address", line);
}

// ---------- CSV ----------

static char an_csv_separator(const an_str *s, int line) {
  if (s->len != 1 || strchr("\"\r\n", s->data[0]) || !s->data[0]) an_stop(line, "The separator of CSV must be one sign, such as `,` or `;`");
  return s->data[0];
}

// Empty lines are left out. A value in quotes can have separators, line breaks and "" for one quote.
static an_list *an_csv_read(const an_type *type, const an_str *s, const an_str *separator, int line) {
  char by = an_csv_separator(separator, line);
  const char *p = s->data, *end = p + s->len, *problem = NULL;
  an_list *rows = an_new_list(type, 0), *row = NULL;
  int64_t at_line = 1;
  if (s->len >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3)) p += 3;
  while (p < end && !problem) {
    if (!row && (*p == '\n' || *p == '\r')) {
      at_line += *p == '\n' || p + 1 == end || p[1] != '\n';
      p++;
      continue;
    }
    if (!row) row = an_new_list(type->item, 0);
    an_buf b = {0};
    if (*p == '"') {
      int64_t started = at_line;
      for (p++;; p++) {
        if (p == end) { problem = "a quote is not closed", at_line = started; break; }
        if (*p == '"' && (++p == end || *p != '"')) break;
        at_line += *p == '\n';
        an_put(&b, p, 1);
      }
      if (!problem && p < end && *p != by && *p != '\n' && *p != '\r') problem = "after a closing quote, only a separator or a new line can come";
    } else {
      const char *start = p;
      while (p < end && *p != by && *p != '\n' && *p != '\r') p++;
      an_put(&b, start, p - start);
    }
    an_str *value = an_buf_text(&b);
    an_list_add(&row, &value);
    if (problem) break;
    if (p < end && *p == by) {
      if (++p < end && *p != '\n' && *p != '\r') continue;
      value = an_new_text(0); // the line ends with a separator
      an_list_add(&row, &value);
    }
    an_list_add(&rows, &row);
    row = NULL;
  }
  if (row) an_drop(row);
  if (!problem) return rows;
  an_drop(rows);
  char b[200];
  snprintf(b, sizeof b, "The CSV is not correct in line %lld: %s", (long long)at_line, problem);
  an_fail(an_from_c(b), false, line);
  return NULL;
}

// A table program runs a value such as =HYPERLINK(...) as a formula. Someone could send you such a value in
// a form, so a ' is put before it. Numbers such as -5 and +92 300 1234567 stay as they are.
static bool an_csv_formula(const an_str *s) {
  if (!s->len || !strchr("=+-@\t\r", s->data[0])) return false;
  if (s->data[0] != '+' && s->data[0] != '-') return true;
  for (int64_t i = 1; i < s->len; i++) if (!strchr("0123456789 .,()-", s->data[i])) return true;
  return false;
}

static an_str *an_csv_write(const an_list *rows, const an_str *separator, int line) {
  char by = an_csv_separator(separator, line);
  an_buf b = {0};
  for (int64_t i = 0; i < rows->len; i++) {
    const an_list *row = ((an_list **)rows->data)[i];
    for (int64_t k = 0; k < row->len; k++) {
      const an_str *s = ((an_str **)row->data)[k];
      bool formula = an_csv_formula(s), quote = !s->len && row->len == 1;
      if (k) an_put(&b, &by, 1);
      for (int64_t j = 0; j < s->len && !quote; j++) quote = s->data[j] == by || strchr("\"\r\n", s->data[j]);
      if (s->len && (s->data[0] == ' ' || s->data[s->len - 1] == ' ')) quote = true;
      if (quote) an_put(&b, "\"", 1);
      if (formula) an_put(&b, "'", 1);
      for (int64_t j = 0; j < s->len; j++) an_put(&b, s->data[j] == '"' ? "\"\"" : &s->data[j], s->data[j] == '"' ? 2 : 1);
      if (quote) an_put(&b, "\"", 1);
    }
    an_put(&b, "\r\n", 2);
  }
  return an_buf_text(&b);
}

#pragma GCC diagnostic pop
#endif
