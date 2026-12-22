// The command line: asaan run, build, test, check.
#include "asaan.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char runtime_text[], web_text[]; // made by tools/embed.c

static _Noreturn void stop(const char *message, const char *detail) {
  fprintf(stderr, "Error: %s%s\n", message, detail);
  exit(2);
}

// ---------- Files and programs ----------
// All text inside the compiler is UTF-8. Windows needs its own wide text for names,
// or files with Urdu, Arabic or Chinese names cannot be opened.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#define EXE ".exe"

static wchar_t *wide(const char *s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  wchar_t *w = mem(sizeof *w * (size_t)(n + 1));
  MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}

static char *narrow(const wchar_t *w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
  char *s = mem((size_t)n + 1);
  WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
  return s;
}

static FILE *open_file(const char *path, const char *how) { return _wfopen(wide(path), wide(how)); }
static bool make_folder(const char *path) { return !_wmkdir(wide(path)); }
static void remove_file(const char *path) { _wremove(wide(path)); }
static void remove_folder(const char *path) { _wrmdir(wide(path)); }
static bool go_to(const char *path) { return !_wchdir(wide(path)); }
static int process_id(void) { return _getpid(); }

static const char *setting(const char *name) {
  const wchar_t *w = _wgetenv(wide(name));
  return w ? narrow(w) : NULL;
}

static const char *current_folder(void) {
  wchar_t *w = _wgetcwd(NULL, 0);
  return w ? narrow(w) : ".";
}

// Windows joins all arguments into one line, so each one must be quoted.
static const char *quoted(const char *arg) {
  Buf b = {0};
  buf_text(&b, "\"");
  for (size_t slashes = 0;; arg++) {
    if (*arg == '\\') { slashes++; continue; }
    size_t write = *arg == '"' || !*arg ? slashes * 2 : slashes;
    while (write--) buf_text(&b, "\\");
    slashes = 0;
    if (!*arg) break;
    if (*arg == '"') buf_text(&b, "\\");
    buf_add(&b, arg, 1);
  }
  buf_text(&b, "\"");
  return b.data;
}

// Runs a program and returns its exit code. `started` is false when it could not start.
static int run(const char **args, bool *started) {
  const wchar_t *safe[32] = {0};
  for (int i = 0; args[i]; i++) safe[i] = wide(quoted(args[i]));
  errno = 0;
  intptr_t code = _wspawnv(_P_WAIT, wide(args[0]), safe);
  *started = !(code == -1 && errno);
  return (int)code;
}

static bool is_full_path(const char *p) {
  return (p[0] == '\\' && p[1] == '\\') || (p[0] && p[1] == ':' && (p[2] == '\\' || p[2] == '/'));
}

static const char *own_folder(void) {
  wchar_t w[4096];
  DWORD n = GetModuleFileNameW(NULL, w, 4096);
  if (!n || n >= 4096) return NULL;
  char *path = narrow(w), *slash = strrchr(path, '\\');
  if (slash) *slash = 0;
  return path;
}

// gcc cannot use names outside the old Windows letters. The short name of a folder can help.
static const char *plain_name(const char *path) {
  for (const char *p = path; *p; p++)
    if ((unsigned char)*p >= 0x80) {
      wchar_t w[4096];
      DWORD n = GetShortPathNameW(wide(path), w, 4096);
      return n && n < 4096 ? narrow(w) : path;
    }
  return path;
}

static unsigned old_code_page;
static void restore_console(void) { SetConsoleOutputCP(old_code_page); }

// Ctrl+C is for the program that runs. We stay, to remove the temporary files after it.
static BOOL WINAPI on_close(DWORD event) { return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT; }

static char **start(int *argc, char **argv) {
  _setmode(_fileno(stdout), _O_BINARY);
  _setmode(_fileno(stderr), _O_BINARY);
  old_code_page = GetConsoleOutputCP();
  if (old_code_page) {
    SetConsoleOutputCP(CP_UTF8);
    atexit(restore_console);
  }
  int n;
  wchar_t **all = CommandLineToArgvW(GetCommandLineW(), &n);
  if (!all) return argv;
  char **args = mem(sizeof *args * (size_t)(n + 1));
  for (int i = 0; i < n; i++) args[i] = narrow(all[i]);
  *argc = n;
  return args;
}
#define PATH_SEPARATOR ';'
#else
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#define EXE ""
#define PATH_SEPARATOR ':'

static FILE *open_file(const char *path, const char *how) { return fopen(path, how); }
static bool make_folder(const char *path) { return !mkdir(path, 0700); }
static void remove_file(const char *path) { remove(path); }
static void remove_folder(const char *path) { rmdir(path); }
static bool go_to(const char *path) { return !chdir(path); }
static int process_id(void) { return (int)getpid(); }
static const char *setting(const char *name) { return getenv(name); }
static bool is_full_path(const char *p) { return p[0] == '/'; }
static const char *own_folder(void) { return NULL; }
static const char *plain_name(const char *path) { return path; }
static char **start(int *argc, char **argv) { (void)argc; return argv; }

static const char *current_folder(void) {
  char *p = getcwd(NULL, 0);
  return p ? p : ".";
}

static int run(const char **args, bool *started) {
  pid_t child = fork();
  if (child == 0) {
    execv(args[0], (char *const *)args);
    _exit(127);
  }
  int status;
  *started = child > 0 && waitpid(child, &status, 0) >= 0;
  if (!*started) return 1;
  int code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
  *started = code != 127;
  return code;
}
#endif

static bool file_exists(const char *path) {
  FILE *f = open_file(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

static const char *read_file(const char *path, int *len) {
  FILE *f = open_file(path, "rb");
  if (!f) stop("Cannot open the file ", path);
  Buf b = {0};
  char part[4096];
  for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) {
    buf_add(&b, part, n);
    if (b.len > 50000000) stop("This file is too big: ", path);
  }
  if (ferror(f)) stop("Cannot read the file ", path);
  fclose(f);
  *len = (int)b.len;
  return b.data ? b.data : "";
}

// ---------- Making a program ----------

// The installed version brings its own C compiler. Otherwise gcc is searched in PATH, but
// never in the current folder: a downloaded project could have a harmful gcc.exe in it.
static const char *find_c_compiler(void) {
  const char *chosen = setting("ASAAN_CC");
  if (chosen) {
    if (!is_full_path(chosen)) stop("ASAAN_CC must be a full path, not ", chosen);
    return chosen;
  }
  const char *own = own_folder();
  if (own) {
    own = text_format("%s/gcc/bin/gcc" EXE, own);
    if (file_exists(own)) return own;
  }
  const char *path = setting("PATH");
  while (path && *path) {
    const char *end = strchr(path, PATH_SEPARATOR);
    size_t len = end ? (size_t)(end - path) : strlen(path);
    const char *folder = path;
    size_t size = len;
    if (size > 1 && folder[0] == '"' && folder[size - 1] == '"') folder++, size -= 2;
    folder = text_copy(folder, size);
    if (is_full_path(folder)) {
      const char *found = text_format("%s/gcc" EXE, folder);
      if (file_exists(found)) return found;
    }
    path = end ? end + 1 : NULL;
  }
  stop("A C compiler (gcc) is needed, but it was not found. ", "Install Asaan with AsaanSetup.exe, which includes one.");
}

static const char *new_temp_folder(void) {
  const char *base = setting("TEMP");
  if (!base) base = setting("TMPDIR");
  if (!base) base = "/tmp";
  for (int i = 0; i < 1000; i++) {
    const char *path = text_format("%s/" LANG "-%d-%d", base, process_id(), i);
    if (make_folder(path)) return path;
    if (errno != EEXIST) break;
  }
  stop("Cannot make a temporary folder in ", base);
}

// Makes program.exe inside `folder`. gcc runs in that folder with short names, so the
// names of your own folders do not matter to it.
static void build(const char *compiler, const char *code, const char *folder, bool fast_program) {
  const char *home = current_folder();
  const char *c_path = text_format("%s/program.c", folder);
  FILE *f = open_file(c_path, "wb");
  if (!f || fputs(runtime_text, f) < 0 || (uses_web && fputs(web_text, f) < 0) || fputs(code, f) < 0 || fclose(f)) stop("Cannot write the file ", c_path);
  const char *args[] = {compiler, "-std=gnu11", fast_program ? "-O2" : "-O0", "-w", "-o", "program" EXE, "program.c",
#ifdef _WIN32
                        "-Wl,--stack,67108864",
#endif
                        "-s", uses_web ? "-lws2_32" : NULL, NULL};
  if (!go_to(folder)) stop("Cannot open the folder ", folder);
#ifdef _WIN32
  const char *temp = setting("TMP");
  _wputenv(L"TMP=.");
#endif
  bool started;
  int result = run(args, &started);
#ifdef _WIN32
  _wputenv(wide(text_format("TMP=%s", temp ? temp : "")));
#endif
  if (!go_to(home)) stop("Cannot go back to the folder ", home);
  if (!started) {
    remove_file(c_path);
    remove_folder(folder);
    stop("The C compiler could not start: ", compiler);
  }
  if (result) stop("This is a mistake in the " LANG " compiler, not in your program. The C code is kept in ", c_path);
  remove_file(c_path);
}

static bool copy_program(const char *from, const char *to) {
  FILE *in = open_file(from, "rb"), *out = in ? open_file(to, "wb") : NULL;
  bool ok = out != NULL;
  char part[65536];
  for (size_t n; ok && (n = fread(part, 1, sizeof part, in)) > 0;) ok = fwrite(part, 1, n, out) == n;
  if (in) ok = !ferror(in) && ok, fclose(in);
  if (out) ok = !fclose(out) && ok;
#ifndef _WIN32
  if (ok) ok = !chmod(to, 0755);
#endif
  return ok;
}

static void wait_for_enter(void) {
  fputs("\nPress Enter to close this window.", stderr);
  for (int c; (c = getchar()) != '\n' && c != EOF;) {}
}

static int usage(void) {
  puts(LANG " " LANG_VERSION "\n\n"
       "  " LANG " run file" LANG_EXT "            Run a program\n"
       "  " LANG " test file" LANG_EXT "           Run the tests in a file\n"
       "  " LANG " check file" LANG_EXT "          Look for mistakes without running\n"
       "  " LANG " build file" LANG_EXT " [-o app]  Make a finished, fast program\n"
       "  " LANG " show-c file" LANG_EXT "         Show the C code that is made\n"
       "  " LANG " version                 Show the version");
  return 2;
}

int main(int argc, char **argv) {
  argv = start(&argc, argv);
  if (argc == 2 && !strcmp(argv[1], "version")) return puts(LANG " " LANG_VERSION), 0;
  if (argc < 3) return usage();
  const char *command = argv[1], *path = argv[2], *output = NULL;
  bool is_run = !strcmp(command, "run"), is_test = !strcmp(command, "test"), is_build = !strcmp(command, "build");
  bool is_check = !strcmp(command, "check"), is_show = !strcmp(command, "show-c");
  if (!is_run && !is_test && !is_build && !is_check && !is_show) return usage();
  // Used by the right-click menu, so the window does not close at once.
  bool wait = is_run && argc == 4 && !strcmp(argv[3], "--wait");
  if (is_build && argc == 5 && !strcmp(argv[3], "-o")) output = argv[4];
  else if (argc != 3 && !wait) return usage();

  size_t path_len = strlen(path), ext_len = strlen(LANG_EXT);
  if (path_len <= ext_len || strcmp(path + path_len - ext_len, LANG_EXT)) stop("The file name must end with " LANG_EXT ": ", path);
  int len;
  const char *text = read_file(path, &len);
  Buf code = {0};
  if (!compile(path, text, len, is_check ? MODE_CHECK : is_test ? MODE_TEST : MODE_PROGRAM, &code)) {
    fputs(error_text.data, stderr);
    if (error_count > 1) fprintf(stderr, "\n%d errors found\n", error_count);
    if (wait) wait_for_enter();
    return 1;
  }
  if (is_check) return puts("No mistakes found"), 0;
  if (is_show) return fputs(code.data, stdout), 0;

  const char *compiler = plain_name(find_c_compiler());
  const char *folder = new_temp_folder(), *exe = text_format("%s/program" EXE, folder);
  build(compiler, code.data, folder, is_build);
  int result = 0;
  if (is_build) {
    if (!output) output = text_copy(path, path_len - ext_len);
    size_t n = strlen(output);
    if (n <= 4 || strcmp(output + n - 4, ".exe")) output = text_format("%s" EXE, output);
    if (copy_program(exe, output)) printf("Made %s\n", output);
    else {
      fprintf(stderr, "Error: Cannot write the file %s\nCheck that the folder exists and that the program is not running.\n", output);
      result = 2;
    }
  } else {
#ifdef _WIN32
    SetConsoleCtrlHandler(on_close, TRUE);
#endif
    const char *args[] = {exe, NULL};
    bool started;
    result = run(args, &started);
    if (!started) fprintf(stderr, "Error: The program could not start\n");
  }
  remove_file(exe);
  remove_folder(folder);
  if (wait) wait_for_enter();
  return result;
}
