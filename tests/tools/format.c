// Proves that `asaan format` never changes a program: the C code before and after it is the same,
// and formatting twice gives the same text. Also with the spaces of the program in a mess.
// Built with -DAN_NO_LINES, because line numbers may change. Usage: format file...
#include "../../src/asaan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char folder[1000];
const char *main_folder = folder; // these two are in main.c, which is not part of this test

int read_start(const char *path, unsigned char *b, int most) {
  FILE *f = fopen(path, "rb");
  int got = f ? (int)fread(b, 1, (size_t)most, f) : -1;
  if (f) fclose(f);
  return got;
}

bool file_exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

static char *read_all(const char *path, int *len) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  char *text = calloc(1, 1000000);
  *len = (int)fread(text, 1, 999999, f);
  fclose(f);
  return text;
}

static const char *read_import_file(const char *name, int *len, const char **problem) {
  char path[2000];
  snprintf(path, sizeof path, "%s%s", folder, name);
  const char *text = read_all(path, len);
  *problem = "there is no such file";
  return text;
}

static char *make(const char *path, const char *text, int len, Mode mode, int *size) {
  Buf out = {0};
  bool ok = compile(path, text, len, mode, &out);
  char *copy = ok ? calloc(1, out.len + 1) : NULL;
  if (ok) memcpy(copy, out.data, out.len), *size = (int)out.len;
  mem_free_all();
  return copy;
}

static bool same(const char *a, int a_len, const char *b, int b_len) { return a && b && a_len == b_len && !memcmp(a, b, (size_t)a_len); }

// Takes away the spaces at the start of lines, and adds others where that means nothing.
static char *mess(const char *path, const char *text, int len, int *size) {
  compile(path, text, len, MODE_FORMAT, &(Buf){0}); // only to have the text in `source`
  int count;
  Token *t = lex(files[0].start, files[0].end, false, &count);
  Buf b = {0};
  int end = 0;
  for (int i = 0; i < count; i++) {
    int at = t[i].kind == T_EOF ? files[0].end : t[i].loc.pos;
    bool comment = false, line = false;
    for (int k = end; k < at; k++) comment |= source.text[k] == '/', line |= source.text[k] == '\n';
    if (comment || line) buf_add(&b, source.text + end, (size_t)(at - end));
    else if (at > end) buf_text(&b, i % 3 ? "   " : "\t ");
    else if (i && t[i].kind == '>' && t[i - 1].kind == '>') {} // a >> 2 is not a > > 2
    else if (t[i].kind != T_NEWLINE && i && !(t[i].kind == T_STRING && t[i - 1].kind == T_NAME) && t[i].kind != T_EOF) buf_text(&b, " ");
    if (t[i].kind == T_EOF) break;
    buf_add(&b, source.text + at, (size_t)t[i].loc.len);
    end = at + t[i].loc.len;
    if (t[i].kind == T_NEWLINE) buf_text(&b, i % 5 ? "" : "\n\n\n"), end = at + 1;
  }
  char *copy = calloc(1, b.len + 1);
  memcpy(copy, b.data ? b.data : "", b.len);
  *size = (int)b.len;
  mem_free_all();
  return copy;
}

int main(int argc, char **argv) {
  int bad = 0, compared = 0;
  read_import = read_import_file;
  for (int i = 1; i < argc; i++) {
    const char *path = argv[i], *slash = strrchr(path, '\\');
    int len, c_len = 0, f_len = 0, again_len = 0, after_len = 0, m_len = 0;
    snprintf(folder, sizeof folder, "%.*s", slash ? (int)(slash + 1 - path) : 0, path);
    char *text = read_all(path, &len);
    if (!text) return printf("cannot read %s\n", path), 1;
    char *code = make(path, text, len, MODE_TEST, &c_len); // NULL when this file has a mistake on purpose
    char *good = make(path, text, len, MODE_FORMAT, &f_len);
    if (!good) { // only right when the text cannot be read at all
      if (code) printf("FAIL format refused a good program: %s\n", path), bad++;
      continue;
    }
    char *again = make(path, good, f_len, MODE_FORMAT, &again_len);
    if (!same(good, f_len, again, again_len)) printf("FAIL twice is different: %s\n", path), bad++;
    char *messy = mess(path, text, len, &m_len), *from_mess = make(path, messy, m_len, MODE_FORMAT, &again_len);
    if (!from_mess) printf("FAIL format refused the messy text: %s\n", path), bad++;
    if (code) {
      char *after = make(path, good, f_len, MODE_TEST, &after_len);
      if (!same(code, c_len, after, after_len)) printf("FAIL the program changed: %s\n", path), bad++;
      if (from_mess) {
        after = make(path, from_mess, again_len, MODE_TEST, &after_len);
        if (!same(code, c_len, after, after_len)) printf("FAIL the messy program changed: %s\n", path), bad++;
      }
      compared++;
    }
  }
  printf("format: %d files, %d programs compared, %d failed\n", argc - 1, compared, bad);
  return bad != 0;
}
