// Gives the compiler thousands of broken programs. It must never crash on any of them.
// Usage: fuzz seconds seed file...
#include "../src/asaan.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t state;
static char changed[200000];
static int n;

static void on_crash(int code) {
  FILE *f = fopen("build/fuzz-last.an", "wb");
  if (f) fwrite(changed, 1, (size_t)n, f), fclose(f);
  _Exit(100 + code);
}

static unsigned pick(unsigned n) {
  state = state * 6364136223846793005u + 1442695040888963407u;
  return (unsigned)((state >> 33) % n);
}

int main(int argc, char **argv) {
  static const char *const pieces[] = {"{", "}", "(", ")", "\"", "\"\"\"", "if ", "else ", "\n", "\\", "let x = ", "var ", "fn f(", "return ",
                                       "1", "9223372036854775808", "0.1", " + ", " / ", "-", "!", "&&", "for i in 1..3 {", "while true {", "break", "continue",
                                       ": decimal", ": string", "/*", "//", "=", "+=", ",", "\\u{", "expect(", "test \"t\" {", "\xC3",
                                       "null", "??", "?.", "?", "=>", "[", "]", ".", ":", "[1, 2]", "{ 1: 2 }", "(x) => x", "() => {", "match x {", "enum E {", "a(b: int)", "_", "class C {",
                                       "class C extends ", " implements ", "interface I {", "override ", "private ", "super.", "this", "this.", "fails", "fail ", "try ", " catch 0", " catch err {",
                                       "for a, b in ", ".map(", ".add(", ".sort()", ".length", "[0]", "int.parse(\"5\")", "fn(int): int", ": [int]", ": {string: int}", "string?", "PublicError(", "async ", "await ", "sql\"a {1}\"", "html\"<b>{1}</b>\"", "'", "<", ">", "</", "db.", "db.run(", "db.all<Note>(", "db.insert<Note>(", "table t of Note {", "id: auto", "unique, max 5", "references users",
                                       "api GET \"/a/{id}\" (id: int)", "page \"/\" (", "allow public ", "text(", "raw(", "goTo(", "title: ", "\xF0\x9F\x98\x80", "print("};
  if (argc < 4) return 2;
  signal(SIGSEGV, on_crash);
  signal(SIGILL, on_crash);
  signal(SIGABRT, on_crash);
  time_t end = time(NULL) + atoi(argv[1]);
  state = strtoull(argv[2], NULL, 10);
  long tries = 0, good = 0;
  while (time(NULL) < end) {
    static char text[200000];
    FILE *f = fopen(argv[3 + pick((unsigned)argc - 3)], "rb");
    if (!f) return 2;
    int len = (int)fread(text, 1, 60000, f);
    fclose(f);
    for (int round = 0; round < 200; round++, tries++) {
      n = len;
      memcpy(changed, text, (size_t)len);
      for (unsigned k = 1 + pick(3); k; k--) {
        int at = (int)pick((unsigned)n + 1), size = (int)pick(12);
        if (pick(2) && at + size <= n) {
          memmove(changed + at, changed + at + size, (size_t)(n - at - size));
          n -= size;
        } else {
          const char *p = pieces[pick(sizeof pieces / sizeof *pieces)];
          int add = (int)strlen(p);
          memmove(changed + at + add, changed + at, (size_t)(n - at));
          memcpy(changed + at, p, (size_t)add);
          n += add;
        }
      }
      Buf out = {0};
      char *copy = text_copy(changed, (size_t)n);
      bool ok = compile("fuzz", copy, n, MODE_TEST, &out);
      if (ok != (error_count == 0)) return printf("Wrong error count\n"), 1;
      good += ok;
      mem_free_all();
    }
  }
  printf("fuzz: %ld programs, %ld had no mistakes, no crash\n", tries, good);
  return 0;
}
