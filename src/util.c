// Memory, text building, error messages, and the steps of compiling.
#include "asaan.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Chunk {
  struct Chunk *next;
  size_t used, size;
  _Alignas(16) char data[];
} Chunk;

static Chunk *chunks;

void *mem(size_t size) {
  size = (size + 15) & ~(size_t)15;
  if (!chunks || chunks->size - chunks->used < size) {
    size_t want = size > 65536 ? size : 65536;
    Chunk *c = malloc(sizeof(Chunk) + want);
    if (!c) {
      fputs(LANG ": the computer is out of memory\n", stderr);
      exit(1);
    }
    c->next = chunks;
    c->used = 0;
    c->size = want;
    chunks = c;
  }
  void *p = chunks->data + chunks->used;
  chunks->used += size;
  return memset(p, 0, size);
}

void mem_free_all(void) {
  while (chunks) {
    Chunk *next = chunks->next;
    free(chunks);
    chunks = next;
  }
}

char *text_copy(const char *s, size_t len) {
  char *p = mem(len + 1);
  memcpy(p, s, len);
  return p;
}

unsigned hash_text(const char *s) {
  unsigned h = 2166136261u;
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return h ^ h >> 15;
}

void buf_add(Buf *b, const char *s, size_t len) {
  if (b->cap - b->len < len + 1) {
    size_t cap = b->cap ? b->cap * 2 : 256;
    while (cap < b->len + len + 1) cap *= 2;
    char *data = mem(cap);
    if (b->len) memcpy(data, b->data, b->len);
    b->data = data;
    b->cap = cap;
  }
  memcpy(b->data + b->len, s, len);
  b->len += len;
  b->data[b->len] = 0;
}

void buf_text(Buf *b, const char *s) { buf_add(b, s, strlen(s)); }

static void buf_vformat(Buf *b, const char *fmt, va_list args) {
  va_list again;
  va_copy(again, args);
  int len = vsnprintf(NULL, 0, fmt, args);
  char *s = mem((size_t)len + 1);
  vsnprintf(s, (size_t)len + 1, fmt, again);
  va_end(again);
  buf_add(b, s, (size_t)len);
}

void buf_format(Buf *b, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  buf_vformat(b, fmt, args);
  va_end(args);
}

char *text_format(const char *fmt, ...) {
  Buf b = {0};
  va_list args;
  va_start(args, fmt);
  buf_vformat(&b, fmt, args);
  va_end(args);
  return b.data ? b.data : text_copy("", 0);
}

// ---------- Errors ----------

Source source;
Buf error_text;
int error_count;
static jmp_buf stop;
static int *line_starts;
static int line_count, line_cap;

static void find_lines(void) {
  line_starts = NULL;
  line_count = line_cap = 0;
  LIST_ADD(line_starts, line_count, line_cap, 0);
  for (int i = 0; i < source.len; i++)
    if (source.text[i] == '\n') LIST_ADD(line_starts, line_count, line_cap, i + 1);
}

int line_of(int pos) {
  int low = 0, high = line_count - 1;
  while (low < high) {
    int mid = (low + high + 1) / 2;
    if (line_starts[mid] <= pos) low = mid; else high = mid - 1;
  }
  return low + 1;
}

static bool starts_letter(char c) { return ((unsigned char)c & 0xC0) != 0x80; }

static void report(Loc loc, const char *help, const char *fmt, va_list args) {
  error_count++;
  int line = line_of(loc.pos);
  int start = line_starts[line - 1], end = start;
  while (end < source.len && source.text[end] != '\n' && source.text[end] != '\r') end++;
  int column = 1;
  for (int i = start; i < loc.pos; i++) column += starts_letter(source.text[i]);

  if (error_count > 1) buf_text(&error_text, "\n");
  buf_text(&error_text, "Error: ");
  buf_vformat(&error_text, fmt, args);
  buf_format(&error_text, "\n  in %s, line %d, column %d\n\n", source.path, line, column);
  buf_format(&error_text, "%5d | %.*s\n      | ", line, end - start, source.text + start);
  for (int i = start; i < loc.pos && i < end; i++)
    if (starts_letter(source.text[i])) buf_text(&error_text, source.text[i] == '\t' ? "\t" : " ");
  buf_text(&error_text, "^");
  for (int i = loc.pos + 1; i < loc.pos + loc.len && i < end; i++)
    if (starts_letter(source.text[i])) buf_text(&error_text, "^");
  buf_text(&error_text, "\n");
  if (help) buf_format(&error_text, "\n  Help: %s\n", help);
}

void error_at(Loc loc, const char *help, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  report(loc, help, fmt, args);
  va_end(args);
  if (error_count >= 20) longjmp(stop, 1);
}

void fatal_at(Loc loc, const char *help, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  report(loc, help, fmt, args);
  va_end(args);
  longjmp(stop, 1);
}

// ---------- Compiling ----------

bool uses_web;

static void check_utf8(void) {
  const unsigned char *s = (const unsigned char *)source.text;
  for (int i = 0; i < source.len;) {
    int c = s[i], more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
    bool ok = c != 0 && more >= 0 && i + more < source.len;
    for (int k = 1; ok && k <= more; k++) ok = (s[i + k] & 0xC0) == 0x80;
    if (ok && c == 0xE0) ok = s[i + 1] >= 0xA0;
    if (ok && c == 0xED) ok = s[i + 1] < 0xA0;
    if (ok && c == 0xF0) ok = s[i + 1] >= 0x90;
    if (ok && c == 0xF4) ok = s[i + 1] < 0x90;
    if (!ok) fatal_at((Loc){i, 1}, "Save the file as UTF-8 text.", "This file has a character that is not valid text");
    i += more + 1;
  }
}

bool compile(const char *path, const char *text, int len, Mode mode, Buf *out) {
  error_text = (Buf){0};
  error_count = 0;
  uses_web = false;
  if (len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) text += 3, len -= 3;
  source = (Source){path, text, len};
  find_lines();
  if (setjmp(stop)) return false;
  check_utf8();
  Program *program = parse();
  check(program, mode);
  if (error_count) return false;
  if (mode != MODE_CHECK) generate(program, mode, out);
  return true;
}
