// input("Your name? "): one line from the keyboard, or from a file or another program.
#ifndef AN_KEYBOARD_H
#define AN_KEYBOARD_H
#include "values.h"
#ifdef _WIN32
#ifndef _WINDOWS_
__declspec(dllimport) void *__stdcall GetStdHandle(unsigned long);
__declspec(dllimport) int __stdcall GetConsoleMode(void *, unsigned long *);
__declspec(dllimport) int __stdcall ReadConsoleW(void *, void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned, unsigned long, const wchar_t *, int, char *, int, const char *, int *);
__declspec(dllimport) void __stdcall Sleep(unsigned long);
#endif

// Windows gives the letters of the keyboard only as UTF-16. NULL at the end (Ctrl+Z).
static an_str *an_read_console(void *keyboard) {
  wchar_t *line = NULL;
  size_t len = 0;
  unsigned long got = 0;
  do {
    line = realloc(line, (len + 1024) * sizeof *line);
    if (!line) an_no_memory();
    if (!ReadConsoleW(keyboard, line + len, 1024, &got, NULL) || !got) {
      Sleep(200); // Ctrl+C also comes here, and ends the program in this time
      free(line);
      return NULL;
    }
    len += got;
  } while (line[len - 1] != '\n' && len < 1 << 24);
  an_str *s = NULL;
  if (line[0] != 26) {
    while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
    int size = len ? WideCharToMultiByte(65001, 0, line, (int)len, NULL, 0, NULL, NULL) : 0;
    s = an_new_text(size);
    if (size) WideCharToMultiByte(65001, 0, line, (int)len, s->data, size, NULL, NULL);
  }
  free(line);
  return s;
}
#endif

// NULL at the end of the input.
static an_str *an_read_input(int line) {
  static bool started;
  char *text = NULL;
  size_t len = 0, room = 0;
  int c;
  while ((c = getc(stdin)) != EOF && c != '\n') {
    if (len == room && !(text = realloc(text, room += room + 256))) an_no_memory();
    text[len++] = (char)c;
  }
  if (c == EOF && !len) return NULL;
  if (len && text[len - 1] == '\r') len--;
  size_t skip = !started && len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3) ? 3 : 0; // some programs put this mark first
  started = true;
  if (len > skip && !an_utf8_ok(text + skip, (int64_t)(len - skip))) an_stop(line, "This input is not UTF-8 text, so `input` cannot read it");
  an_str *s = an_new_text((int64_t)(len - skip));
  if (len > skip) memcpy(s->data, text + skip, len - skip);
  free(text);
  return s;
}

static bool an_no_person; // the tests of a program run now

static an_str *an_ask_person(const an_str *question, int line) {
  if (an_no_person) an_stop(line, "`input` cannot be used in a test, because nobody is there to answer");
  bool is_website = an_visiting;
#ifdef AN_WEB_H
  is_website |= an_web_server != NULL;
#endif
  if (is_website) an_stop(line, "`input` cannot be used while a website runs. Visitors answer with a form");
  fwrite(question->data, 1, (size_t)question->len, stdout);
  fflush(stdout);
#ifdef _WIN32
  int64_t start = an_run_until ? (int64_t)GetTickCount64() : 0;
  unsigned long mode;
  void *keyboard = GetStdHandle((unsigned long)-10);
  _setmode(_fileno(stdin), _O_BINARY);
  an_str *s = GetConsoleMode(keyboard, &mode) ? an_read_console(keyboard) : an_read_input(line);
  if (an_run_until) an_run_until += (int64_t)GetTickCount64() - start; // a person may think for a long time
#else
  an_str *s = an_read_input(line);
#endif
  if (!s) an_stop(line, "The input has ended, so `input` gets no answer");
  return s;
}
#endif
