// Only what a program uses of runtime/browser.js and library.js goes to the browser.
//
// The file is cut into pieces: everything that starts at the edge of a line, and inside a class or a list with `//= pieces` each
// method or entry. A piece stays when its name can be reached from the code of the program, directly or through another piece that
// stays. This looks only at names, so it sometimes keeps too much, and never too little, as long as runtime/browser.js follows this:
//   - a method or entry is used as x.name or { name: ... }. When a name is only known while the program runs, the piece is needed always
//   - `code //? word other` is only there when the program has one of these words. `//? word {` until `//? }`: the same for many lines
//   - words with $ come from here: $pages, when the visitor can go to another page
#include "asaan.h"
#include <stdlib.h>
#include <string.h>

enum { PLAIN = 1, MEMBER = 2 }; // how a word was used: name, or x.name
typedef struct { const char *at; int len, how; } Word;
typedef struct { Word *all; int count, room; } Words;

typedef struct {
  const char *text;
  size_t len;
  int inside;         // a method or entry: the number of its class or list. Else -1
  bool always, kept;
  bool only_app;      // `export { a as b }`: browser.js itself does not use b
  const char *names[8];
  int name_lens[8], name_count;
} Piece;

static bool in_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$'; }
static int word_len(const char *s, const char *end) { int n = 0; while (s + n < end && in_word(s[n])) n++; return n; }

static Word *word_place(Words *w, const char *at, int len) {
  unsigned hash = 2166136261u;
  for (int i = 0; i < len; i++) hash = (hash ^ (unsigned char)at[i]) * 16777619u;
  int i = (int)(hash % (unsigned)w->room);
  while (w->all[i].at && (w->all[i].len != len || memcmp(w->all[i].at, at, (size_t)len))) i = (i + 1) % w->room;
  return &w->all[i];
}

static void add_word(Words *w, const char *at, int len, int how) {
  if (w->count * 2 >= w->room) {
    Words bigger = {mem((size_t)(w->room ? w->room * 2 : 1024) * sizeof(Word)), 0, w->room ? w->room * 2 : 1024};
    for (int i = 0; i < w->room; i++) if (w->all[i].at) *word_place(&bigger, w->all[i].at, w->all[i].len) = w->all[i], bigger.count++;
    *w = bigger;
  }
  Word *place = word_place(w, at, len);
  if (!place->at) *place = (Word){at, len, 0}, w->count++;
  place->how |= how;
}

static int has_word(const Words *w, const char *at, int len) { return w->room ? word_place((Words *)w, at, len)->how : 0; }

// `an`: the code of the program. There an.name is a function of browser.js.
static void read_words(Words *w, const char *s, size_t len, const char *an) {
  const char *start = s, *end = s + len;
  while (s < end) {
    if (!in_word(*s)) { s++; continue; }
    int n = word_len(s, end);
    const char *before = s - 1, *after = s + n;
    while (before > start && (*before == ' ' || *before == '\n')) before--;
    while (after < end && *after == ' ') after++;
    bool dot = s > start && s[-1] == '.' && !(s - start > 2 && s[-2] == '.');
    bool key = after < end && *after == ':' && before >= start && (*before == '{' || *before == ',');
    int how = dot || key ? MEMBER : an ? 0 : PLAIN; // the own names of the program mean nothing in browser.js
    if (dot && an) {
      size_t k = strlen(an);
      if (s - start > (ptrdiff_t)k && !memcmp(s - 1 - k, an, k) && (s - 1 - k == start || !in_word(s[-2 - (ptrdiff_t)k]))) how = PLAIN;
    }
    if (how) add_word(w, s, n, how);
    s += n;
  }
}

static bool wanted(const Words *program, const char *s, const char *end) { // the words after //?
  for (; s < end; s++) {
    int n = word_len(s, end);
    if (n && has_word(program, s, n)) return true;
    s += n;
  }
  return false;
}

// Takes out comments, empty lines, and lines that this program does not need.
static void take_out(Buf *b, const char *s, const Words *program) {
  bool skips = false;
  while (*s) {
    size_t n = strcspn(s, "\n");
    const char *line = s, *end = s + n;
    s = *end ? end + 1 : end;
    if (end > line && end[-1] == '\r') end--;
    const char *first = line;
    while (first < end && *first == ' ') first++;
    if (end - first >= 3 && !memcmp(first, "//?", 3)) {
      skips = end[-1] == '{' && !wanted(program, first + 3, end);
      continue;
    }
    if (skips || first == end || (end - first >= 2 && !memcmp(first, "//", 2))) continue;
    int quotes[3] = {0};
    bool pieces = false, leave = false;
    for (const char *c = first; c + 3 < end; c++) {
      quotes[0] += *c == '"', quotes[1] += *c == '\'', quotes[2] += *c == '`';
      if (memcmp(c, " //", 3) || quotes[0] % 2 || quotes[1] % 2 || quotes[2] % 2) continue;
      if (c[3] == '?') leave = !wanted(program, c + 4, end);
      else if (c[3] == '=') pieces = true;
      else if (c[3] != ' ') continue;
      end = c;
      break;
    }
    if (leave) continue;
    buf_add(b, line, (size_t)(end - line));
    buf_text(b, pieces ? "\1\n" : "\n");
  }
}

static void add_name(Piece *p, const char *at, int len) { if (len && p->name_count < 8) p->name_lens[p->name_count] = len, p->names[p->name_count++] = at; }
static bool skip(const char **s, const char *word) { size_t n = strlen(word); return !strncmp(*s, word, n) && (*s += n, true); }

static void name_top(Piece *p) {
  const char *s = p->text, *end = memchr(s, '\n', p->len);
  if (skip(&s, "export { ")) { // export { around_ as around }
    const char *as = strstr(s, " as ");
    p->only_app = true;
    if (as) add_name(p, as + 4, word_len(as + 4, end));
    return;
  }
  skip(&s, "export "), skip(&s, "async ");
  if (skip(&s, "function")) {
    while (*s == '*' || *s == ' ') s++;
    add_name(p, s, word_len(s, end));
  } else if (skip(&s, "class ")) add_name(p, s, word_len(s, end));
  else if (skip(&s, "const ") || skip(&s, "let ")) {
    if (!in_word(*s)) { p->always = true; return; }
    add_name(p, s, word_len(s, end));
    for (; s < end; s++) if (s[0] == ',' && s[1] == ' ') { // let a = 1, b = 2
      int n = word_len(s + 2, end);
      if (n && (!strncmp(s + 2 + n, " = ", 3) || s[2 + n] == ',')) add_name(p, s + 2, n);
    }
    if (p->name_count == 8) p->always = true;
  } else p->always = true;
}

static void name_inside(Piece *p, bool list) {
  const char *s = p->text + 2, *end = memchr(s, '\n', p->len - 2);
  skip(&s, "static "), skip(&s, "async ");
  while (*s == '*') s++;
  if (skip(&s, "get ") || skip(&s, "set ")) { p->always = true; return; }
  int n = word_len(s, end);
  static const char *const ready[] = {"constructor", "toString", "toJSON", "valueOf"}; // JavaScript itself uses these
  for (size_t i = 0; i < sizeof ready / sizeof *ready; i++) if (n == (int)strlen(ready[i]) && !memcmp(s, ready[i], (size_t)n)) p->always = true;
  if (!n || (s[n] != '(' && !(list && s[n] == ':'))) p->always = true; // a field
  add_name(p, s, n);
}

// Cuts a file into pieces.
static int cut(const Buf *b, Piece **pieces) {
  Piece *all = NULL;
  int count = 0, cap = 0;
  bool splits = false, list = false;
  int top = -1;
  for (const char *s = b->data, *end = b->data + b->len; s < end;) {
    const char *next = memchr(s, '\n', (size_t)(end - s));
    next = next ? next + 1 : end;
    bool edge = *s != ' ' && !strchr("})]", *s);
    if (edge) {
      Piece p = {.text = s, .inside = -1};
      top = count;
      list = next - s > 2 && next[-2] == '\1';
      splits = list || !strncmp(s, "class ", 6) || !strncmp(s, "export class ", 13);
      p.len = (size_t)(next - s);
      name_top(&p);
      LIST_ADD(all, count, cap, p);
    } else if (splits && s[0] == ' ' && s[1] == ' ' && s[2] != ' ' && !strchr("})]", s[2])) {
      Piece p = {.text = s, .len = (size_t)(next - s), .inside = top};
      name_inside(&p, list);
      LIST_ADD(all, count, cap, p);
    } else if (*s != ' ' && top >= 0 && splits) { // the end of the class
      Piece p = {.text = s, .len = (size_t)(next - s), .inside = top, .always = true};
      LIST_ADD(all, count, cap, p);
    } else if (count) all[count - 1].len += (size_t)(next - s);
    s = next;
  }
  *pieces = all;
  return count;
}

// `text` without what `app` does not use. `an`: how the app names it. `more`: names that something else needs, such as library.js.
// `needs`: gets the names that `text` imports.
void small_js(Buf *out, const char *text, const char *app, const char *an, const char *more, const char *words, Buf *needs) {
  Words program = {0}, used = {0}, asked = {0};
  Buf b = {0};
  read_words(&program, app, strlen(app), NULL);
  read_words(&program, words, strlen(words), NULL);
  take_out(&b, text, &program);
  if (!b.data) return;
  Piece *all;
  int count = cut(&b, &all);
  read_words(&used, app, strlen(app), an);
  read_words(&asked, app, strlen(app), an);
  read_words(&used, more, strlen(more), NULL);
  for (bool again = true; again;) {
    again = false;
    for (int i = 0; i < count; i++) {
      Piece *p = &all[i];
      if (p->kept || (p->inside >= 0 && !all[p->inside].kept)) continue;
      bool import = !strncmp(p->text, "import ", 7), stays = p->always;
      for (int k = 0; !stays && k < p->name_count; k++) stays = has_word(p->only_app ? &asked : &used, p->names[k], p->name_lens[k]) & (p->inside >= 0 ? MEMBER : PLAIN);
      if (!stays) continue;
      p->kept = again = true;
      if (!import) read_words(&used, p->text, p->len, NULL);
    }
  }
  for (int i = 0; i < count; i++) {
    const Piece *p = &all[i];
    if (!p->kept) continue;
    if (!strncmp(p->text, "import {", 8)) { // only the names that are still used
      const char *s = p->text + 8, *end = strchr(s, '}');
      Buf names = {0};
      for (; s < end; s++) {
        int n = word_len(s, end);
        if (n && has_word(&used, s, n) & PLAIN) buf_text(&names, names.len ? ", " : ""), buf_add(&names, s, (size_t)n), buf_text(needs, " "), buf_add(needs, s, (size_t)n);
        s += n;
      }
      if (names.len) buf_text(out, "import { "), buf_add(out, names.data, names.len), buf_text(out, " "), buf_add(out, end, (size_t)(p->text + p->len - end));
      continue;
    }
    for (const char *s = p->text, *end = s + p->len; s < end;) { // without the spaces at the start of each line
      const char *next = memchr(s, '\n', (size_t)(end - s));
      while (*s == ' ') s++;
      size_t n = (size_t)(next - s);
      if (n && next[-1] == '\1') n--;
      buf_add(out, s, n), buf_text(out, "\n");
      s = next + 1;
    }
  }
}

#define BIG_PAGE 1500 // a smaller one stays in app.js, because a file of its own costs a question to the server

// The code that only one page uses goes into a file of its own, and comes when a visitor opens that page.
int split_js(Buf *out, const char *app, JsPage **pages) {
  Buf b = {0};
  Piece *all;
  int page_count = 0, cap = 0, first = 0;
  buf_text(&b, app);
  int count = cut(&b, &all);
  int *owner = mem((size_t)(count + 1) * sizeof *owner); // 0: nobody. -1: app.js. Else 1 + the number of the piece with the page
  bool whole = count == 0;
  for (int i = 0; i < count; i++) if (all[i].inside >= 0) { // here a class stays in one piece
    Piece *p = &all[i], *before = &all[i - 1];
    while (before->inside >= 0) before--;
    before->len = (size_t)(p->text + p->len - before->text);
  }
  int live = 0;
  for (int i = 0; i < count; i++) {
    if (all[i].inside >= 0) continue;
    if (!strncmp(all[i].text, "an.page(", 8)) live++;
    else if (all[i].always && strncmp(all[i].text, "import ", 7)) owner[i] = -1;
    whole |= !strncmp(all[i].text, "let ", 4) || !strncmp(all[i].text, "export ", 7); // another file cannot change it
  }
  if (whole || live < 2) { buf_text(out, app); return 0; }
  // Who uses what: first app.js itself, then page after page. What two of them use is for app.js.
  for (int page = -1; page < count; page++) {
    if (page >= 0 && (all[page].inside >= 0 || strncmp(all[page].text, "an.page(", 8))) continue;
    int me = page < 0 ? -1 : page + 1;
    Words used = {0};
    bool *seen = mem((size_t)count);
    if (page >= 0) owner[page] = me;
    for (int i = 0; i < count; i++) if (owner[i] == me) seen[i] = true, read_words(&used, all[i].text, all[i].len, NULL);
    for (bool again = true; again;) {
      again = false;
      for (int i = 0; i < count; i++) {
        const Piece *p = &all[i];
        if (seen[i] || p->inside >= 0 || p->always) continue;
        bool use = false;
        for (int k = 0; !use && k < p->name_count; k++) use = has_word(&used, p->names[k], p->name_lens[k]) != 0;
        if (!use) continue;
        seen[i] = again = true;
        owner[i] = owner[i] && owner[i] != me ? -1 : me;
        read_words(&used, p->text, p->len, NULL);
      }
    }
  }
  // A page with little code stays in app.js, with all that it uses.
  for (int page = 0; page < count; page++) {
    if (owner[page] != page + 1) continue;
    size_t len = 0;
    for (int i = 0; i < count; i++) if (owner[i] == page + 1) len += all[i].len;
    if (len < BIG_PAGE) for (int i = 0; i < count; i++) if (owner[i] == page + 1) owner[i] = -1;
  }
  Buf outside = {0}, numbers = {0}; // the names of app.js that the pages use
  Words given = {0};
  for (int i = 0; i < count; i++) {
    const Piece *p = &all[i];
    if (p->inside >= 0) continue;
    if (!strncmp(p->text, "import ", 7)) { buf_add(out, p->text, p->len); continue; }
    if (owner[i] <= 0) buf_add(out, p->text, p->len);
  }
  for (int page = 0; page < count; page++) {
    if (owner[page] != page + 1) continue;
    Buf code = {0}, names = {0}, text = {0};
    Words used = {0};
    for (int i = 0; i < count; i++) if (owner[i] == page + 1) buf_add(&code, all[i].text, all[i].len);
    read_words(&used, code.data, code.len, NULL);
    for (int i = 0; i < count; i++) {
      if (all[i].inside >= 0 || owner[i] != -1) continue;
      for (int k = 0; k < all[i].name_count; k++) {
        const char *name = all[i].names[k];
        int len = all[i].name_lens[k];
        if (!has_word(&used, name, len)) continue;
        buf_format(&names, "%s%.*s", names.len ? ", " : "", len, name);
        if (!has_word(&given, name, len)) add_word(&given, name, len, PLAIN), buf_format(&outside, "%s%.*s", outside.len ? ", " : "", len, name);
      }
    }
    buf_text(&text, "import * as an from \"./browser.js\"\n");
    if (has_word(&used, "lib", 3)) buf_text(&text, "import * as lib from \"./library.js\"\n");
    for (int i = 0; i < program_now->js_library_count; i++) {
      const char *own = text_format("js%d", i + 1);
      if (has_word(&used, own, (int)strlen(own))) buf_format(&text, "import * as %s from \"./%s.js\"\n", own, own);
    }
    if (names.len) buf_format(&text, "import { %s } from \"./app.js\"\n", names.data);
    buf_add(&text, code.data, code.len);
    int number = atoi(all[page].text + 8);
    buf_format(&numbers, "%s%d", first++ ? ", " : "", number);
    LIST_ADD(*pages, page_count, cap, ((JsPage){number, text}));
  }
  if (outside.len) buf_format(out, "export { %s }\n", outside.data);
  if (page_count) buf_format(out, "an.apart(%s)\n", numbers.data);
  return page_count;
}
