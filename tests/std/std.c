// Tests for runtime/std.h: files, env, log and time. Usage: std.exe FOLDER
#include <string.h>
#include "../auth/fail.h"
static void off_thread(void (*work)(void *), void *data);
#define AN_OFF_THREAD(work, data) off_thread(work, data)
#include "../../runtime/runtime.h"
#include "../../runtime/std.h"

static void off_thread(void (*work)(void *), void *data) {
  HANDLE t = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)(void *)work, data, 0, NULL);
  if (!t) an_stop(0, "no thread for the test");
  WaitForSingleObject(t, INFINITE);
  CloseHandle(t);
}

static int checks, failures;
static an_std_error bad;
static bool check_(bool ok, int line, const char *what, const char *why) {
  checks++;
  if (!ok) failures++, printf("FAIL std.c:%d: %s %s\n", line, what, why);
  return ok;
}
#define CHECK(x) check_(x, __LINE__, #x, "")
#define OK(x) check_(x, __LINE__, #x, bad.message)
#define REFUSED(x, wanted, words) (bad = (an_std_error){0}, check_(!(x) && bad.kind == (wanted) && strstr(bad.message, words), __LINE__, #x, bad.message))

static an_str *made[20000];
static int made_count;
static an_str *text_of(const char *s, size_t len) {
  if (made_count == 20000) an_stop(0, "too many texts in the test");
  an_str *t = an_new_text((int64_t)len);
  memcpy(t->data, s, len);
  return made[made_count++] = t;
}
#define T(s) text_of(s, strlen(s))
#define B(s) text_of(s, sizeof s - 1)

static an_str *base; // the folder of this test
static bool holds(const char *path, const char *want, size_t len) {
  an_str *s = NULL;
  if (!an_file_read(T(path), base, false, &s, &bad)) return printf("  %s\n", bad.message), false;
  bool same = (size_t)s->len == len && !memcmp(s->data, want, len);
  an_release(s);
  return same;
}
#define HOLDS(path, want) CHECK(holds(path, want, sizeof want - 1))

static int64_t names_in(const char *path) {
  an_names n;
  if (!an_file_list(T(path), base, &n, &bad)) return -1;
  int64_t count = n.count;
  an_names_free(&n);
  return count;
}

static wchar_t *wide(const char *path, wchar_t out[600]) { // the full name, for calls to Windows
  char b[900];
  snprintf(b, sizeof b, "%.*s\\%s", (int)base->len, base->data, path);
  MultiByteToWideChar(CP_UTF8, 0, b, -1, out, 600);
  return out;
}

// ---------- Files ----------

static void files(void) {
  an_str *s = NULL;
  wchar_t w[600];
  OK(an_file_write(T("a.txt"), base, B("one\r\ntwo\n"), &bad)); HOLDS("a.txt", "one\r\ntwo\n");
  OK(an_file_write(T("a.txt"), base, B(""), &bad)); HOLDS("a.txt", "");
  OK(an_file_write(T("a.txt"), base, B("x\0y\xFF"), &bad)); HOLDS("a.txt", "x\0y\xFF");
  REFUSED(an_file_read(T("a.txt"), base, true, &s, &bad), AN_STD_BAD_INPUT, "not UTF-8");
  OK(an_file_append(T("log.txt"), base, B("1\n"), &bad) && an_file_append(T("log.txt"), base, B("2\n"), &bad)); HOLDS("log.txt", "1\n2\n");
  OK(an_file_write(T("mark.txt"), base, B("\xEF\xBB\xBFhi"), &bad));
  OK(an_file_read(T("mark.txt"), base, true, &s, &bad)); CHECK(s && s->len == 2);
  if (s) an_release(s);
  HOLDS("mark.txt", "\xEF\xBB\xBFhi");

  // Urdu, spaces, and signs outside the first 65536 letters.
  OK(an_file_write(T("میری فائل.txt"), base, T("سلام"), &bad)); CHECK(holds("میری فائل.txt", "سلام", strlen("سلام")));
  OK(an_file_write(T("😀 smile.txt"), base, B("ok"), &bad)); HOLDS("😀 smile.txt", "ok");
  CHECK(an_file_exists(T("میری فائل.txt"), base) && an_file_exists(T("MARK.TXT"), base) && an_file_exists(T("."), base) && !an_file_exists(T("nothing"), base));
  an_names n;
  OK(an_file_list(T("."), base, &n, &bad));
  static const char *const want[] = {"a.txt", "log.txt", "mark.txt", "میری فائل.txt", "😀 smile.txt"};
  CHECK(n.count == 5);
  for (int i = 0; i < n.count && i < 5; i++) CHECK((size_t)n.items[i]->len == strlen(want[i]) && !memcmp(n.items[i]->data, want[i], strlen(want[i])));
  an_names_free(&n);

  // Without a base folder: a full path, and one that starts here.
  char full[900];
  snprintf(full, sizeof full, "%.*s/a.txt", (int)base->len, base->data);
  OK(an_file_write(T(full), NULL, B("full"), &bad)); HOLDS("a.txt", "full");
  CHECK(SetCurrentDirectoryW(wide("", w)));
  OK(an_file_write(T("./here.txt"), NULL, B("here"), &bad)); HOLDS("here.txt", "here");
  CHECK(an_file_exists(T("../files/here.txt"), NULL) && an_file_exists(T("."), NULL) && an_file_exists(T("C:\\"), NULL) && an_file_exists(T("C:/"), NULL));
  OK(an_file_list(T("C:\\"), NULL, &n, &bad)); CHECK(n.count > 0);
  an_names_free(&n);
  // The folder of the program must not stay locked.
  wchar_t windows[MAX_PATH];
  GetWindowsDirectoryW(windows, MAX_PATH);
  SetCurrentDirectoryW(windows);

  REFUSED(an_file_read(T("no.txt"), base, true, &s, &bad), AN_STD_NOT_FOUND, "The file `no.txt` was not found");
  REFUSED(an_file_read(T("no/no.txt"), base, true, &s, &bad), AN_STD_NOT_FOUND, "was not found");
  REFUSED(an_file_write(T("no/no.txt"), base, B(""), &bad), AN_STD_NOT_FOUND, "The folder for the file");
  REFUSED(an_file_append(T("no/no.txt"), base, B(""), &bad), AN_STD_NOT_FOUND, "The folder for the file");
  REFUSED(an_file_list(T("no"), base, &n, &bad), AN_STD_NOT_FOUND, "The folder `no` was not found");
  REFUSED(an_file_list(T("a.txt"), base, &n, &bad), AN_STD_SERVER, "is not a folder");
  CreateDirectoryW(wide("sub", w), NULL);
  CHECK(names_in("sub") == 0 && an_file_exists(T("sub"), base));
  REFUSED(an_file_read(T("sub"), base, true, &s, &bad), AN_STD_SERVER, "is a folder");
  REFUSED(an_file_write(T("sub"), base, B(""), &bad), AN_STD_SERVER, "is a folder");
  REFUSED(an_file_append(T("sub"), base, B(""), &bad), AN_STD_SERVER, "is a folder");
  REFUSED(an_file_write(T("."), base, B(""), &bad), AN_STD_BAD_INPUT, "not correct");
  REFUSED(an_file_write(T("a.txt/b"), base, B(""), &bad), AN_STD_NOT_FOUND, "was not found");
  OK(an_file_write(T("sub/deep.txt"), base, B("d"), &bad) && an_file_append(T("sub\\deep.txt"), base, B("e"), &bad)); HOLDS("sub/deep.txt", "de");

  // A very long path.
  char deep[500] = "sub";
  for (int i = 0; i < 4; i++) {
    snprintf(deep + strlen(deep), sizeof deep - strlen(deep), "/%d%0*d", i, 90, 0);
    wchar_t *p = wide(deep, w), with[620] = L"\\\\?\\";
    for (wchar_t *c = p; *c; c++) if (*c == '/') *c = '\\';
    wcscat(with, p);
    CreateDirectoryW(with, NULL);
  }
  strcat(deep, "/f.txt");
  OK(an_file_write(T(deep), base, B("long"), &bad)); HOLDS(deep, "long");
  // Take it away again: many programs cannot remove a path that long.
  for (int i = 0; i < 5; i++) {
    wchar_t *p = wide(deep, w), with[620] = L"\\\\?\\";
    for (wchar_t *c = p; *c; c++) if (*c == '/') *c = '\\';
    wcscat(with, p);
    CHECK(i ? RemoveDirectoryW(with) : DeleteFileW(with));
    *strrchr(deep, '/') = 0;
  }

  // Read-only, and a file that another program holds.
  SetFileAttributesW(wide("mark.txt", w), FILE_ATTRIBUTE_READONLY);
  REFUSED(an_file_write(T("mark.txt"), base, B("no"), &bad), AN_STD_SERVER, "not allowed");
  REFUSED(an_file_append(T("mark.txt"), base, B("no"), &bad), AN_STD_SERVER, "not allowed");
  SetFileAttributesW(w, FILE_ATTRIBUTE_NORMAL);
  HANDLE h = CreateFileW(wide("mark.txt", w), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
  REFUSED(an_file_read(T("mark.txt"), base, false, &s, &bad), AN_STD_SERVER, "Another program");
  REFUSED(an_file_append(T("mark.txt"), base, B("no"), &bad), AN_STD_SERVER, "Another program");
  bad.kind = AN_STD_OK;
  CHECK(!an_file_write(T("mark.txt"), base, B("no"), &bad) && bad.kind == AN_STD_SERVER);
  CHECK(an_file_exists(T("mark.txt"), base));
  CloseHandle(h);
  HOLDS("mark.txt", "\xEF\xBB\xBFhi");

  // A file over the limit. It uses no real space on the disk.
  h = CreateFileW(wide("big.bin", w), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  LARGE_INTEGER size = {.QuadPart = AN_FILE_MOST + 1};
  DWORD n_bytes;
  DeviceIoControl(h, 0x900C4 /* sparse */, NULL, 0, NULL, 0, &n_bytes, NULL);
  SetFilePointerEx(h, size, NULL, FILE_BEGIN), SetEndOfFile(h), CloseHandle(h);
  REFUSED(an_file_read(T("big.bin"), base, false, &s, &bad), AN_STD_SERVER, "too big");
  DeleteFileW(w);
}

static void path_tricks(void) {
  wchar_t w[600], w2[600];
  an_str *s = NULL;
  // `outside.txt` stands next to the base folder.
  HANDLE h = CreateFileW(wide("..\\outside.txt", w), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  DWORD n;
  WriteFile(h, "secret", 6, &n, NULL), CloseHandle(h);
  static const char *const tricks[] = {"../outside.txt", "..\\outside.txt", "sub/../../outside.txt", "sub/..", "..", "./a.txt", "sub/./deep.txt", "/a.txt", "\\a.txt", "C:/Windows/win.ini", "C:a.txt", "c:", "//localhost/c$/Windows/win.ini",
      "\\\\?\\C:\\Windows\\win.ini", "\\\\.\\PhysicalDrive0", "a.txt:hidden", "a.txt::$DATA", "a.txt.", "a.txt ", "sub /deep.txt", "sub./deep.txt", ".. /outside.txt", "... /x", "sub//deep.txt", "sub/", "CON", "nul", "NUL.txt", "sub/con.tar.gz", "COM1", "com9.txt", "LPT\xC2\xB9", "CONIN$", "aux .txt",
      "a*.txt", "a?.txt", "a|b", "<a>", "a\"b", "a\nb", "a\tb", "\x7F", "\xFF", "\xC0\xAE\xC0\xAE/outside.txt", "\xED\xA0\x80", ""};
  for (size_t i = 0; i < sizeof tricks / sizeof *tricks; i++) {
    an_str *t = T(tricks[i]);
    if (!REFUSED(an_file_read(t, base, false, &s, &bad), AN_STD_BAD_INPUT, "file name")) printf("  trick: %s\n", tricks[i]);
    CHECK(!an_file_write(t, base, B("x"), &bad) && !an_file_append(t, base, B("x"), &bad) && !an_file_exists(t, base));
    an_names names;
    CHECK(!an_file_list(t, base, &names, &bad));
  }
  REFUSED(an_file_read(B("a.txt\0.png"), base, false, &s, &bad), AN_STD_BAD_INPUT, "not correct");
  static const char *const never[] = {"//localhost/c$/x", "\\\\.\\C:", "\\\\?\\C:\\x", "C:x", "NUL", "C:/nul", "a.txt:x", "1:/x"};
  for (size_t i = 0; i < sizeof never / sizeof *never; i++) CHECK(!an_file_read(T(never[i]), NULL, false, &s, &bad) && bad.kind == AN_STD_BAD_INPUT);
  // These only look like tricks.
  static const char *const fine[] = {"..a", "a..b", "console.txt", "com10", "com", "null", "50% off.txt", "a;b&c.txt", "~x"};
  for (size_t i = 0; i < sizeof fine / sizeof *fine; i++) { OK(an_file_write(T(fine[i]), base, B("f"), &bad)); HOLDS(fine[i], "f"); }

  // A junction in the folder that points outside. Making one needs no special rights.
  char command[1400];
  snprintf(command, sizeof command, "mklink /J \"%.*s\\door\" \"%.*s\\..\" >nul 2>&1", (int)base->len, base->data, (int)base->len, base->data);
  system(command);
  if (CHECK(GetFileAttributesW(wide("door", w)) != INVALID_FILE_ATTRIBUTES)) {
    REFUSED(an_file_read(T("door/outside.txt"), base, false, &s, &bad), AN_STD_BAD_INPUT, "not correct");
    REFUSED(an_file_write(T("door/outside.txt"), base, B("x"), &bad), AN_STD_BAD_INPUT, "not correct");
    REFUSED(an_file_append(T("door/outside.txt"), base, B("x"), &bad), AN_STD_BAD_INPUT, "not correct");
    REFUSED(an_file_append(T("door/new.txt"), base, B("x"), &bad), AN_STD_BAD_INPUT, "not correct");
    an_names names;
    REFUSED(an_file_list(T("door"), base, &names, &bad), AN_STD_BAD_INPUT, "not correct");
    CHECK(!an_file_exists(T("door/outside.txt"), base) && !an_file_exists(T("door"), base));
    CHECK(GetFileAttributesW(wide("..\\new.txt", w2)) == INVALID_FILE_ATTRIBUTES);
    // Back in through the door is really inside, so it is allowed.
    CHECK(holds("door/files/..a", "f", 1));
    RemoveDirectoryW(wide("door", w));
  }
  // A folder whose name only starts the same.
  char other[700];
  snprintf(other, sizeof other, "%.*s-other", (int)base->len, base->data);
  MultiByteToWideChar(CP_UTF8, 0, other, -1, w, 600);
  CreateDirectoryW(w, NULL);
  snprintf(command, sizeof command, "mklink /J \"%.*s\\door\" \"%s\" >nul 2>&1", (int)base->len, base->data, other);
  system(command);
  CHECK(!an_file_write(T("door/x.txt"), base, B("x"), &bad) && !an_file_exists(T("door"), base));
  RemoveDirectoryW(wide("door", w));

  // `outside.txt` was never touched.
  h = CreateFileW(wide("..\\outside.txt", w), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
  char b[20];
  CHECK(ReadFile(h, b, 20, &n, NULL) && n == 6 && !memcmp(b, "secret", 6));
  CloseHandle(h);

  // Random names: whatever is accepted must stay inside.
  int accepted = 0;
  for (int turn = 0; turn < 200000; turn++) {
    char name[60] = "sub/deep.txt";
    int len = change_text(name, 12, 50, "/\\..: conCON1*\xD8\xB3");
    an_str *t = an_new_text(len);
    memcpy(t->data, name, (size_t)len);
    wchar_t *x = an_file_name(t, true, &bad);
    if (x) {
      accepted++;
      bool wrong = x[0] == '\\' || wcschr(x, ':') || wcschr(x, '/') || wcsstr(x, L"\\\\") || wcsstr(x, L"..\\") || !wcscmp(x, L"..") || (wcslen(x) > 2 && !wcscmp(x + wcslen(x) - 3, L"\\.."));
      // Windows itself must not change the name.
      wchar_t joined[200], full[200];
      _snwprintf(joined, 200, L"C:\\base\\%ls", x);
      DWORD m = GetFullPathNameW(joined, 200, full, NULL);
      wrong = wrong || (wcscmp(x, L".") && (!m || m >= 200 || wcscmp(joined, full)));
      free(x);
      if (wrong) { CHECK(!"a random name got out"); printf("  %.*s\n", len, name); turn = 200000; }
    }
    an_release(t);
  }
  CHECK(accepted > 1000);
}

// The list does not show files that are being written, so look for them directly.
static bool unfinished(void) {
  wchar_t w[600];
  WIN32_FIND_DATAW d;
  HANDLE h = FindFirstFileW(wide(".asaan-*", w), &d);
  if (h != INVALID_HANDLE_VALUE) FindClose(h);
  return h != INVALID_HANDLE_VALUE;
}

static void broken_files(void) {
  wchar_t w[600];
  char big[3000];
  memset(big, 'b', sizeof big);
  int failed = 0;
  for (int what = 0; what < 5; what++)
    for (int at = 0; at < 60; at++) {
      OK(an_file_write(T("safe.txt"), base, B("old"), &bad));
      DeleteFileW(wide("fresh.txt", w));
      int64_t before = names_in(".");
      an_str *s = NULL, *more = text_of(big, sizeof big);
      an_names names = {0};
      fail_in = at, fail_hits = 0, bad.kind = AN_STD_OK;
      bool ok = what == 0 ? an_file_write(T("safe.txt"), base, more, &bad) : what == 1 ? an_file_append(T("safe.txt"), base, more, &bad) : what == 2 ? an_file_read(T("safe.txt"), base, true, &s, &bad)
              : what == 3 ? an_file_list(T("."), base, &names, &bad) : an_file_append(T("fresh.txt"), base, more, &bad);
      fail_in = -1;
      if (s) an_release(s);
      an_names_free(&names);
      if (!ok) {
        failed++;
        CHECK(fail_hits && bad.kind == AN_STD_SERVER && bad.message[0]);
        HOLDS("safe.txt", "old"); // never a half
        CHECK(!unfinished() && names_in(".") - before <= (what == 4)); // and no file left behind, except an empty new one
      } else if (what == 0) CHECK(holds("safe.txt", big, sizeof big));
      if (!fail_hits) break;
    }
  CHECK(failed > 40);
  printf("     %d failures of files were made on purpose\n", failed);
}

// Readers must see a whole old file or a whole new one while it is replaced.
static volatile LONG stop_reading, wrong_reads, good_reads;
static wchar_t shared_path[600];
static DWORD WINAPI reader(void *unused) {
  (void)unused;
  static char b[70000];
  while (!stop_reading) {
    HANDLE h = CreateFileW(shared_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD n = 0;
    if (h != INVALID_HANDLE_VALUE) {
      bool ok = ReadFile(h, b, sizeof b, &n, NULL) && n == 65536;
      for (DWORD i = 1; ok && i < n; i++) ok = b[i] == b[0];
      InterlockedIncrement(ok ? &good_reads : &wrong_reads);
      CloseHandle(h);
    }
    Sleep(1);
  }
  return 0;
}

static void while_read(void) {
  char *data = malloc(65536);
  if (!data) return;
  wide("shared.bin", shared_path);
  HANDLE t = NULL;
  for (int i = 0; i < 60; i++) {
    memset(data, 'a' + i % 26, 65536);
    an_str *s = an_new_text(65536);
    memcpy(s->data, data, 65536);
    OK(an_file_write(T("shared.bin"), base, s, &bad));
    an_release(s);
    if (!t) t = CreateThread(NULL, 0, reader, NULL, 0, NULL);
  }
  stop_reading = 1;
  WaitForSingleObject(t, INFINITE), CloseHandle(t);
  CHECK(!wrong_reads && good_reads > 0);
  free(data);
}

// ---------- env ----------

static bool env_is(const an_settings *s, const char *name, const char *want) {
  an_str *v = an_settings_find(s, name, (int64_t)strlen(name));
  return want ? v && (size_t)v->len == strlen(want) && !memcmp(v->data, want, strlen(want)) : !v;
}

static void env(void) {
  an_settings s;
  static const char good[] = "# settings\r\n\r\nDATABASE_URL=sqlite:app.db\n  KEY = a b  \t\nHASH=ab#cd # note\nEMPTY=\nEMPTY2= # nothing\nQ=\"a # \\\"b\\\"\\n\\\\\" # x\nS='c:\\new $x'\nURDU=سلام\n_x1=1=2\nLAST=end";
  OK(an_env_parse(good, sizeof good - 1, &s, &bad));
  CHECK(s.count == 10 && env_is(&s, "DATABASE_URL", "sqlite:app.db") && env_is(&s, "KEY", "a b") && env_is(&s, "HASH", "ab#cd") && env_is(&s, "EMPTY", "") && env_is(&s, "EMPTY2", ""));
  CHECK(env_is(&s, "Q", "a # \"b\"\n\\") && env_is(&s, "S", "c:\\new $x") && env_is(&s, "URDU", "سلام") && env_is(&s, "_x1", "1=2") && env_is(&s, "LAST", "end") && env_is(&s, "key", NULL));
  an_settings_free(&s);
  static const struct { const char *text, *why; } wrong[] = {{"A=1\nB", "Line 2"}, {"=x", "NAME=value"}, {"1A=x", "NAME=value"}, {"A B=x", "NAME=value"}, {"export A=x", "NAME=value"}, {"A=1\n\nA=2", "Line 3"}, {"A=\"secret-value", "not closed"},
      {"A='secret-value\nB=1", "not closed"}, {"A=\"secret-value\\", "not closed"}, {"A=\"secret-value\\q\"", "after \\"}, {"A='x' secret-value", "closing quote"}, {"A=x\x01secret-value", "control"}, {"A=#secret-value", "needs quotes"}, {"A=\xFFsecret-value", "UTF-8"}};
  for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
    REFUSED(an_env_parse(wrong[i].text, (int64_t)strlen(wrong[i].text), &s, &bad), AN_STD_BAD_INPUT, wrong[i].why);
    CHECK(!strstr(bad.message, "secret") && !s.count && !s.items);
  }
  int accepted = 0;
  for (int turn = 0; turn < 100000; turn++) {
    char text[300] = "A=1\nKEY_2=\"x\\n\" # note\n# c\nB='y'\n";
    int len = change_text(text, (int)strlen(text), 250, "\"'#=\\\n\r AB2n$");
    char *exact = malloc((size_t)len + 1);
    if (!exact) break;
    memcpy(exact, text, (size_t)len);
    if (an_env_parse(exact, len, &s, &bad)) accepted++, an_settings_free(&s);
    free(exact);
  }
  CHECK(accepted > 1000);

  // The system comes first, then the file.
  char path[900];
  OK(an_file_write(T("test.env"), base, T("AN_TEST_ONE=file\nAN_TEST_TWO=file\nAN_TEST_THREE=\n"), &bad));
  snprintf(path, sizeof path, "%.*s\\test.env", (int)base->len, base->data);
  char *large = malloc(5001);
  if (!large) return;
  memset(large, 'v', 5000), large[5000] = 0;
  SetEnvironmentVariableA("AN_TEST_ONE", "system"), SetEnvironmentVariableA("AN_TEST_BIG", large), SetEnvironmentVariableW(L"AN_TEST_URDU", L"\x0633\x0644");
  OK(an_env_load(path, &bad));
  static const struct { const char *name, *want; } get[] = {{"AN_TEST_ONE", "system"}, {"AN_TEST_TWO", "file"}, {"AN_TEST_THREE", ""}, {"AN_TEST_URDU", "سل"}, {"AN_TEST_NOT", NULL}, {"", NULL}, {"A=B", NULL}, {"=C:", NULL}};
  for (int i = 0; i < 8; i++) {
    an_str *v = an_env(T(get[i].name));
    CHECK(get[i].want ? v && (size_t)v->len == strlen(get[i].want) && !memcmp(v->data, get[i].want, (size_t)v->len) : !v);
    if (v) an_release(v);
  }
  an_str *v = an_env(T("AN_TEST_BIG"));
  CHECK(v && v->len == 5000 && !memcmp(v->data, large, 5000));
  if (v) an_release(v);
  free(large);
  strcat(path, "x"), OK(an_env_load(path, &bad)); // no file is fine, and keeps what was there
  v = an_env(T("AN_TEST_TWO")), CHECK(v != NULL);
  if (v) an_release(v);
  OK(an_file_write(T("test.env"), base, B("broken"), &bad)), path[strlen(path) - 1] = 0;
  REFUSED(an_env_load(path, &bad), AN_STD_BAD_INPUT, "Line 1");
  an_settings_free(&an_env_file);
}

// ---------- Time ----------

static bool time_is(const char *text, const char *want) {
  int64_t t;
  char b[AN_TIME_TEXT];
  if (!an_time_read(text, (int64_t)strlen(text), &t)) return !want;
  an_time_write(t, b);
  if (want && !strcmp(b, want)) return true;
  printf("  %s became %s\n", text, b);
  return false;
}

static bool shows(int64_t t, int offset, const char *pattern, const char *want) {
  an_str *s = NULL;
  if (!an_time_format(t, offset, T(pattern), &s, &bad)) return !want;
  bool same = want && (size_t)s->len == strlen(want) && !memcmp(s->data, want, strlen(want));
  if (!same) printf("  %s became %.*s\n", pattern, (int)s->len, s->data);
  an_release(s);
  return same;
}

static void times(void) {
  int64_t t = 0, u = 0;
  CHECK(time_is("1970-01-01", "1970-01-01T00:00:00.000Z") && an_time_read("1970-01-01", 10, &t) && t == 0);
  CHECK(an_time_read("2001-09-09T01:46:40Z", 20, &t) && t == 1000000000000);
  CHECK(an_time_read("0001-01-01", 10, &t) && t == AN_TIME_FIRST && an_time_read("9999-12-31T23:59:59.999Z", 24, &t) && t == AN_TIME_LAST);
  CHECK(time_is("2026-12-23T14:30+05:00", "2026-12-23T09:30:00.000Z") && time_is("2026-12-31 23:30:00-05:30", "2027-01-01T05:00:00.000Z"));
  CHECK(time_is("2024-02-29", "2024-02-29T00:00:00.000Z") && time_is("2000-02-29", "2000-02-29T00:00:00.000Z") && time_is("2026-01-01T00:00:00.5Z", "2026-01-01T00:00:00.500Z") && time_is("2026-01-01T00:00:00.123987654Z", "2026-01-01T00:00:00.123Z"));
  static const char *const wrong[] = {"", "2026", "2026-13-01", "2026-00-01", "2026-02-29", "1900-02-29", "2026-04-31", "2026-01-00", "0000-01-01", "26-01-01", "2026-1-1", "2026-01-01T", "2026-01-01T10:00", "2026-01-01T10:00:00", "2026-01-01T24:00Z", "2026-01-01T10:60Z",
      "2026-01-01T10:00:60Z", "2026-01-01T10:00:00.Z", "2026-01-01T10:00:00.1234567890Z", "2026-01-01T10:00+5:00", "2026-01-01T10:00+15:00", "2026-01-01T10:00+14:30", "2026-01-01T10:00+05:60", "2026-01-01T10:00Zx", " 2026-01-01", "2026-01-01 ", "+026-01-01", "0001-01-01T00:00+01:00", "9999-12-31T23:59-01:00", "2026/01/01"};
  for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) CHECK(time_is(wrong[i], NULL));

  // Every day of 1 to 9999, against counting up one by one.
  int year = 1, month = 1, day = 1, weekday = 1;
  bool same = true;
  for (t = AN_TIME_FIRST; t <= AN_TIME_LAST && same; t += AN_TIME_DAY) {
    an_date d;
    same = an_time_parts(t + AN_TIME_DAY - 1, 0, &d) && d.year == year && d.month == month && d.day == day && d.weekday == weekday && d.hour == 23 && d.ms == 999 && an_time_from(&d, 0, &u) && u == t + AN_TIME_DAY - 1;
    weekday = weekday % 7 + 1;
    bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    int most = month == 2 ? 28 + leap : month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
    if (++day > most) day = 1, month++;
    if (month > 12) month = 1, year++;
  }
  CHECK(same && year == 10000);

  an_time_read("2026-12-23T19:05:09.007Z", 24, &t);
  CHECK(shows(t, 0, "yyyy-MM-dd HH:mm:ss.SSS", "2026-12-23 19:05:09.007") && shows(t, 300, "EEEE, d MMMM yyyy h:mm a", "Thursday, 24 December 2026 12:05 AM"));
  CHECK(shows(t, -420, "EEE dd MMM 'at' hh a ''M/d", "Wed 23 Dec at 12 PM '12/23") && shows(t, 0, "", "") && shows(t, 0, "تاریخ dd", "تاریخ 23") && shows(t, 0, "H", "19") && shows(t, 0, "d.M.yy", "23.12.26"));
  static const char *const bad_patterns[] = {"YYYY", "DD", "MMMMM", "m", "hello", "'open", "ddd", "yyyyy"};
  for (size_t i = 0; i < sizeof bad_patterns / sizeof *bad_patterns; i++) CHECK(shows(t, 0, bad_patterns[i], NULL));
  CHECK(shows(t, 841, "dd", NULL) && shows(AN_TIME_LAST, 300, "dd", NULL) && shows(INT64_MAX, 0, "dd", NULL) && shows(INT64_MIN, -300, "dd", NULL));

  CHECK(an_time_add(0, -1, AN_TIME_DAY, &u) && u == -AN_TIME_DAY && !an_time_add(0, INT64_MAX, AN_TIME_DAY, &u) && !an_time_add(AN_TIME_LAST, 1, 1, &u) && !an_time_add(AN_TIME_FIRST, -1, 1, &u) && !an_time_add(INT64_MAX, 1, 1, &u));
  an_time_read("2024-01-31T10:00Z", 17, &t);
  char b[AN_TIME_TEXT];
  CHECK(an_time_add_months(t, 1, &u) && (an_time_write(u, b), !strcmp(b, "2024-02-29T10:00:00.000Z")));
  CHECK(an_time_add_months(t, -2, &u) && (an_time_write(u, b), !strcmp(b, "2023-11-30T10:00:00.000Z")));
  CHECK(an_time_add_months(t, 12 * 7975 + 11, &u) && !an_time_add_months(t, 12 * 7976, &u) && !an_time_add_months(t, -12 * 2024, &u) && !an_time_add_months(t, INT64_MIN, &u));
  int64_t now = an_time_now();
  CHECK(now > 1700000000000 && now < 4000000000000);

  int accepted = 0;
  for (int turn = 0; turn < 300000; turn++) {
    char text[60] = "2026-12-23T19:05:09.007+05:00";
    int len = change_text(text, 29, 40, "0123456789-+:.TZ ");
    char *exact = malloc((size_t)len + 1);
    if (!exact) break;
    memcpy(exact, text, (size_t)len);
    if (an_time_read(exact, len, &t)) {
      accepted++;
      an_time_write(t, b);
      if (!an_time_ok(t) || !an_time_read(b, (int64_t)strlen(b), &u) || u != t) { CHECK(!"a random date does not come back"); turn = 300000; }
    }
    free(exact);
  }
  CHECK(accepted > 1000);
}

// ---------- Log ----------

static void logs(void) {
  wchar_t w[600];
  an_log_to = _wopen(wide("log.jsonl", w), _O_CREAT | _O_TRUNC | _O_WRONLY | _O_BINARY, 0600);
  if (!CHECK(an_log_to > 2)) return;
  char id[AN_REQUEST_ID], id2[AN_REQUEST_ID];
  CHECK(an_request_id(id) && an_request_id(id2) && strcmp(id, id2) && strlen(id) == 16);
#define SAY(level, id, text, ...) an_log(level, id, text, sizeof text - 1, __VA_ARGS__)
  static const char fake[] = "bad\n{\"level\":\"info\",\"message\":\"fake\"}\r\xE2\x80\xA8 \xC2\x85 \x1B[31m \0 end\"}";
  CHECK(SAY(AN_LOG_INFO, id, "started", 0, NULL));
  CHECK(SAY(AN_LOG_ERROR, id, fake, 2, ((an_log_field[]){{"level", fake, sizeof fake - 1}, {"user", "7", 1}})));
  CHECK(SAY(AN_LOG_WARN, NULL, "broken \xFF\xC3 text \xF0\x9F\x98", 0, NULL));
  char *large = malloc(100000);
  if (!large) return;
  memset(large, 'x', 100000), large[16383] = '\xD8', large[16384] = '\xB3'; // a letter on the edge
  CHECK(an_log(AN_LOG_INFO, id, large, 100000, 0, NULL));
  int lines = 4;
  for (int turn = 0; turn < 300; turn++, lines++) { // random bytes
    int len = (int)pick(200);
    for (int i = 0; i < len; i++) large[i] = (char)pick(256);
    if (!an_log((an_log_level)pick(3), large[0] > 0 ? id : NULL, large, len, 1, &(an_log_field){"x", large, len / 2})) CHECK(!"a random entry was refused");
  }
  free(large);
  fail_in = 0, CHECK(!SAY(AN_LOG_ERROR, id, "x", 0, NULL)), fail_in = -1, lines++;
  _close(an_log_to);
  an_log_to = 2;

  an_str *all = NULL;
  OK(an_file_read(T("log.jsonl"), base, true, &all, &bad));
  if (!all) return;
  int seen = 0;
  for (int64_t at = 0; at < all->len;) {
    const char *end = memchr(all->data + at, '\n', (size_t)(all->len - at));
    if (!CHECK(end != NULL)) break;
    int64_t len = end - (all->data + at);
    an_json tree;
    an_json_error why;
    if (!CHECK(an_json_parse_bytes(all->data + at, len, NULL, &tree, &why))) break;
    const an_json *level = an_json_find(&tree, "level", 5), *time = an_json_find(&tree, "time", 4), *message = an_json_find(&tree, "message", 7), *request = an_json_find(&tree, "request", 7);
    int64_t t;
    CHECK(level && message && (seen == lines - 1 || (time && an_time_read(time->text->data, time->text->len, &t))));
    if (seen == 1) CHECK(level->text->len == 5 && message->text->len == sizeof fake - 1 && !memcmp(message->text->data, fake, sizeof fake - 1) && request && !memcmp(request->text->data, id, 16) && an_json_find(an_json_find(&tree, "data", 4), "user", 4));
    if (seen == 2) CHECK(!request && message->text->len == 26 + 2 && !memcmp(message->text->data, "broken \xEF\xBF\xBD\xEF\xBF\xBD text ", 19));
    if (seen == 3) CHECK(message->text->len == 16385 + 6 && !memcmp(message->text->data + 16383, "\xD8\xB3 [cut]", 8));
    an_json_free(&tree);
    seen++;
    at += len + 1;
  }
  CHECK(seen == lines);
  an_release(all);
}

static DWORD handles(void) {
  DWORD n = 0;
  GetProcessHandleCount(GetCurrentProcess(), &n);
  return n;
}

int main(int argc, char **argv) {
  an_start("std");
  char path[600];
  snprintf(path, sizeof path, "%s\\files", argc > 1 ? argv[1] : ".");
  base = T(path);
  files();
  DWORD before = handles();
  path_tricks();
  broken_files();
  while_read();
  env();
  times();
  logs();
  CHECK(handles() < before + 20); // thousands of files were opened
  for (int i = 0; i < made_count; i++) an_release(made[i]);
  if (an_live_texts) failures++, printf("FAIL not freed: %lld texts\n", (long long)an_live_texts);
  printf("%s std: %d checks, %d failures\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures != 0;
}
