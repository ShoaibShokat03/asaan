// Gives the compiler thousands of broken programs. It must never crash on any of them.
// Usage: fuzz seconds seed file...
#include "../src/editor.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// These are in main.c. No broken program finds a file here.
const char *main_folder = "";
bool file_exists(const char *path) { (void)path; return false; }
int read_start(const char *path, unsigned char *b, int most) { (void)path, (void)b, (void)most; return -1; }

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

// Gives the same small file for every import, so that wrong imports are tried too.
static const char *read_import_file(const char *name, int *len, const char **problem) {
  static const char text[] = "import { total } from \"./main.an\"\nexport fn total(n: int): int { return n }\nclass Hidden { id: int }\nexport class Product { id: int }\nexport enum Kind {\n  small\n  big(size: int)\n}\n";
  if (strstr(name, "missing")) return *problem = "it is not there", NULL;
  *len = (int)sizeof text - 1;
  return text;
}

int main(int argc, char **argv) {
  static const char *const pieces[] = {"{", "}", "(", ")", "\"", "\"\"\"", "if ", "else ", "\n", "\\", "let x = ", "var ", "fn f(", "return ",
                                       "1", "9223372036854775808", "0.1", " + ", " / ", "-", "!", "&&", "for i in 1..3 {", "while true {", "break", "continue",
                                       ": decimal", ": string", "/*", "//", "=", "+=", ",", "\\u{", "expect(", "test \"t\" {", "\xC3",
                                       "null", "??", "?.", "?", "=>", "[", "]", ".", ":", "[1, 2]", "{ 1: 2 }", "(x) => x", "() => {", "match x {", "enum E {", "a(b: int)", "_", "class C {",
                                       "class C extends ", " implements ", "interface I {", "override ", "private ", "super.", "this", "this.", "fails", "fail ", "try ", " catch 0", " catch err {",
                                       "for a, b in ", ".map(", ".add(", ".sort()", ".length", "[0]", "int.parse(\"5\")", "fn(int): int", ": [int]", ": {string: int}", "string?", "PublicError(", "async ", "await ", "file.read(", "file.write(a, b)", "file.list(\".\")", "json.text(", "json.parse<", "json.parse<Product>(", "env(\"A\")", "let (a, b) = ", "try await all(f(1), f(2))", "all(", "await sleep(1)", "sleep(", "http.get(\"http://a.b/{c}\")", "http.post(a, b)", "query: {\"a\": \"b\"}", "timeoutMs: 5", ".json<Product>()", ".json<", "file", "json", "import { total, Product } from \"./a.an\"\n", "import { Hidden } from \"./b/c.an\"\n", "from ", "export ", "./missing.an", "Product(1)", "total(1)", "sql\"a {1}\"", "html\"<b>{1}</b>\"", "'", "<", ">", "</", "db.", "db.run(", "db.all<Note>(", "db.insert<Note>(", "table t of Note {", "id: auto", "unique, max 5", "references users",
                                       "api GET \"/a/{id}\" (id: int)", "page \"/\" (", "allow public ", "allow user ", "allow role(\"a\") ", "user.id", "owner", "secret ", "auth.", "await auth.hash(a)", "try await auth.check(a, b, login: c)", "auth.signIn(user", "user_id = ", " where ", ", anyUser: true", "text(", "raw(", "goTo(", "title: ", "\xF0\x9F\x98\x80", "print(", "input(\"a\")", "async () => ", "async (x) => ", "await f()", ": async fn(int): int fails", "() => ", "f(", "a.b = ",

                                       "math.round(", "math.max(1, ", "time.now()", "time.parse(", ".addDays(1)", ": time", "random.pick(", "log.info(\"a\", b: 1)", "log", "csv.read(", ".first()", ".sort((x) => x, descending: true)", ".groupBy(", ".sum()", ".find((x) => ", ".insert(0, ", ".values()", ".slice(1)", ".format(2)", ".toInt()", ".strlen()", "strlen(",
                                       "style: card", "style card {", "theme { primary: \"#2456e6\" }", "theme.primary", "hover {", "when width < 600 {", "row(gap: 2) {", "tabs {", "tab(\"a\") {", "color: \"#abc\"", "padding: ", "grid(columns: 2) {", "icon(\"cart\")", "state a = 0\n", "computed b = a\n", "load c = f()\n", "watch a {", "view V(", "server fn ", "bind: a", "onClick: () => ", " by a.id"};

  if (argc < 4) return 2;
  read_import = read_import_file;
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
      // What editors do with broken programs.
      if (pick(4) == 0) {
        int count, at = (int)pick((unsigned)n + 1);
        editor_about(at);
        editor_suggest("fuzz", copy, n, at, &count);
        Buf first = {0}, second = {0};
        if (compile("fuzz", copy, n, MODE_FORMAT, &first)) {
          if (!compile("fuzz", first.data, (int)first.len, MODE_FORMAT, &second) || first.len != second.len || memcmp(first.data, second.data, first.len)) {
            printf("Formatting twice is different\n");
            on_crash(99);
          }
        } else if (strstr(error_text.data, "could not be formatted")) on_crash(98);
      }
      mem_free_all();
    }
  }
  printf("fuzz: %ld programs, %ld had no mistakes, no crash\n", tries, good);
  return 0;
}
