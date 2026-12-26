// Splits the runtime in two, for `asaan run`, `test` and `dev`: the code of every function goes to one file that gcc
// makes only once, and a program gets only a line for each function. The finished program of `asaan build` stays one piece.
//
// It looks only at the top level of the text. What starts with `static` there is a function or a variable of the runtime:
//   static int an_f(int x) { return x; }   code: int an_f(int x) { return x; }   lines: extern int an_f(int x);
//   static int an_x = 5;                   code: int an_x = 5;                   lines: extern int an_x;
// Everything else, such as types, macros and what a macro makes, is in both. When gcc does not accept the result,
// the program is made in one piece, so a mistake here costs time, but not more.
#include "tools.h"
#include <string.h>

static const char *skip_quoted(const char *s) {
  char end = *s++;
  while (*s && *s != end) s += *s == '\\' && s[1] ? 2 : 1;
  return *s ? s + 1 : s;
}

// A comment, or a line for the preprocessor. Gives `s` when it is something else.
static const char *skip_other(const char *s, const char *from) {
  if (*s == '/' && s[1] == '/') return s + strcspn(s, "\n");
  if (*s == '/' && s[1] == '*') {
    const char *end = strstr(s + 2, "*/");
    return end ? end + 2 : s + strlen(s);
  }
  if (*s != '#') return s;
  const char *before = s;
  while (before > from && (before[-1] == ' ' || before[-1] == '\t')) before--;
  if (before > from && before[-1] != '\n') return s;
  while (*s && *s != '\n') s += *s == '\\' && s[1] ? (s[1] == '\r' && s[2] ? 3 : 2) : 1;
  return s;
}

static bool is_part_of_name(char c) { return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

// `s` is after the word static. Gives the end, or NULL when the text ends too early.
static const char *split_static(const char *s, Buf *code, Buf *lines) {
  if (!strncmp(s, " inline ", 8)) s += 7; // else gcc makes no code for it
  const char *start = s, *copied = s; // of the line
  int depth = 0;
  size_t before = lines->len;
  bool open_size = false;
  bool value = false, after_bracket = false; // in the first value of a variable; the last sign was )
  buf_text(lines, "extern");
  for (const char *next; *s; s = next) {
    if ((next = skip_other(s, start)) != s) continue;
    if (*s == '"' || *s == '\'') {
      next = skip_quoted(s);
      after_bracket = false;
      continue;
    }
    next = s + 1;
    if (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') continue;
    if (!depth && !value && *s == '{' && after_bracket) { // the code of a function
      buf_add(lines, copied, (size_t)(s - copied));
      buf_text(lines, ";");
      for (; *s; s = next) {
        if ((next = skip_other(s, start)) != s) continue;
        next = *s == '"' || *s == '\'' ? skip_quoted(s) : s + 1;
        depth += *s == '{' ? 1 : *s == '}' ? -1 : 0;
        if (*s == '}' && !depth) return buf_add(code, start, (size_t)(next - start)), next;
      }
      return NULL;
    }
    if (*s == '[' && !depth && *next == ']') open_size = true;
    if (!depth && *s == '=' && !value) buf_add(lines, copied, (size_t)(s - copied)), value = true;
    if (!depth && value && (*s == ',' || *s == ';')) copied = s, value = false;
    if (!depth && *s == ';' && open_size) { // static int an_all[] = {1, 2}; only its value says how long it is, so both get all of it
      lines->len = before;
      buf_text(lines, "static");
      buf_add(lines, start, (size_t)(next - start));
      buf_add(code, start, (size_t)(next - start));
      return next;
    }
    if (!depth && *s == ';') {
      buf_add(lines, copied, (size_t)(next - copied));
      buf_add(code, start, (size_t)(next - start));
      return next;
    }
    depth += *s == '(' || *s == '{' || *s == '[' ? 1 : *s == ')' || *s == '}' || *s == ']' ? -1 : 0;
    after_bracket = *s == ')';
  }
  return NULL;
}

bool split_runtime(const char *text, Buf *code, Buf *lines) {
  const char *copied = text;
  int depth = 0;
  for (const char *s = text, *next; *s; s = next) {
    if ((next = skip_other(s, text)) != s) continue;
    next = *s == '"' || *s == '\'' ? skip_quoted(s) : s + 1;
    depth += *s == '(' || *s == '{' || *s == '[' ? 1 : *s == ')' || *s == '}' || *s == ']' ? -1 : 0;
    if (depth < 0) return false;
    if (!is_part_of_name(*s)) continue;
    while (is_part_of_name(*next)) next++;
    if (depth || next - s != 6 || memcmp(s, "static", 6)) continue;
    buf_add(code, copied, (size_t)(s - copied));
    buf_add(lines, copied, (size_t)(s - copied));
    next = split_static(next, code, lines);
    if (!next) return false;
    copied = next;
  }
  buf_text(code, copied);
  buf_text(lines, copied);
  return !depth;
}
