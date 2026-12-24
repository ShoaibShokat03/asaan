// The command line: asaan run, build, test, check. The other commands are in tools.c, dev.c and lsp.c.
#include "public.h"
#include "tools.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char runtime_text[], values_text[], task_text[], client_text[], std_text[], http_text[], web_text[], login_text[], keyboard_text[], args_text[], cache_text[], email_text[], image_text[], pdf_text[], library_text[], library_std_text[], style_css[], look_js[], browser_js[], library_js[]; // made by tools/embed.c

_Noreturn void stop(const char *message, const char *detail) {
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

wchar_t *wide(const char *s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  wchar_t *w = mem(sizeof *w * (size_t)(n + 1));
  MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}

char *narrow(const wchar_t *w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
  char *s = mem((size_t)n + 1);
  WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
  return s;
}

FILE *open_file(const char *path, const char *how) { return _wfopen(wide(path), wide(how)); }
bool make_folder(const char *path) { return !_wmkdir(wide(path)); }
void remove_file(const char *path) { _wremove(wide(path)); }
void remove_folder(const char *path) { _wrmdir(wide(path)); }
static bool go_to(const char *path) { return !_wchdir(wide(path)); }
static int process_id(void) { return _getpid(); }
static const char *setting(const char *name) {
  const wchar_t *w = _wgetenv(wide(name));
  return w ? narrow(w) : NULL;
}

static bool move_folder(const char *from, const char *to) { return MoveFileW(wide(from), wide(to)); }

// Removes the folders in `base` that were not used for a week. Each one holds only these two files.
static void remove_old_folders(const char *base) {
  WIN32_FIND_DATAW found;
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  HANDLE h = FindFirstFileW(wide(text_format("%s/*", base)), &found);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    const char *folder = text_format("%s/%s", base, narrow(found.cFileName));
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (found.cFileName[0] == '.' || !GetFileAttributesExW(wide(text_format("%s/runtime.h", folder)), GetFileExInfoStandard, &info)) continue;
    uint64_t last = (uint64_t)info.ftLastWriteTime.dwHighDateTime << 32 | info.ftLastWriteTime.dwLowDateTime, today = (uint64_t)now.dwHighDateTime << 32 | now.dwLowDateTime;
    if (today < last + UINT64_C(7) * 24 * 3600 * 10000000) continue;
    const char *made = text_format("%s/runtime.h.gch", folder);
    remove_file(made);
    if (file_exists(made)) continue; // another run is using it
    remove_file(text_format("%s/runtime.h", folder));
    remove_folder(folder);
  } while (FindNextFileW(h, &found));
  FindClose(h);
}

static void mark_used(const char *path) {
  HANDLE h = CreateFileW(wide(path), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  if (h != INVALID_HANDLE_VALUE) SetFileTime(h, NULL, NULL, &now), CloseHandle(h);
}

// Something that changes when the C compiler is replaced.
static const char *stamp_of(const char *path) {
  WIN32_FILE_ATTRIBUTE_DATA info = {0};
  GetFileAttributesExW(wide(path), GetFileExInfoStandard, &info);
  return text_format("%s %lx %lx %lx", path, info.nFileSizeLow, info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime);
}
static const char *cache_folder(void) {
  const char *base = setting("LOCALAPPDATA");
  return base && is_full_path(base) ? text_format("%s/Asaan", base) : NULL;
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
  int count = 0;
  while (args[count]) count++;
  const wchar_t **safe = mem(sizeof *safe * (size_t)(count + 1));
  for (int i = 0; i < count; i++) safe[i] = wide(quoted(args[i]));
  errno = 0;
  intptr_t code = _wspawnv(_P_WAIT, wide(args[0]), safe);
  *started = !(code == -1 && errno);
  return (int)code;
}

bool is_full_path(const char *p) {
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
const char *plain_name(const char *path) {
  for (const char *p = path; *p; p++)
    if ((unsigned char)*p >= 0x80) {
      wchar_t w[4096];
      DWORD n = GetShortPathNameW(wide(path), w, 4096);
      return n && n < 4096 ? narrow(w) : path;
    }
  return path;
}

// The real name of an open file or folder, after all links.
static wchar_t *real_name(HANDLE h) {
  wchar_t *w = mem(sizeof *w * 32768);
  DWORD n = GetFinalPathNameByHandleW(h, w, 32768, 0);
  return n && n < 32768 ? w : NULL;
}

// Looks in the same folder for a file with almost the same name.
static void look_for_similar(const char *folder, const char *name) {
  const char *slash = strrchr(name, '/'), *wanted = slash ? slash + 1 : name, *best = NULL;
  int limit = 4;
  WIN32_FIND_DATAW found;
  HANDLE h = FindFirstFileW(wide(text_format("%s%.*s*" LANG_EXT, folder, (int)(wanted - name), name)), &found);
  if (h == INVALID_HANDLE_VALUE) return;
  do closer(wanted, narrow(found.cFileName), &best, &limit); while (FindNextFileW(h, &found));
  FindClose(h);
  if (best) file_tip = text_format("Did you mean `%s`?", best);
}

// Reads a file of this program. It must really be in the folder of the main file: a link in a
// project from someone else could lead to any file of this computer.
const char *read_from(const char *folder, const char *name, int *len, const char **problem) {
  const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
  char *path = text_copy(name, strlen(name));
  for (char *c = path; *c; c++) if (*c == '/') *c = '\\';
  HANDLE top = CreateFileW(wide(*folder ? folder : "."), FILE_READ_ATTRIBUTES, share, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  HANDLE h = CreateFileW(wide(text_format("%s%s", folder, path)), GENERIC_READ, share, NULL, OPEN_EXISTING, 0, NULL);
  DWORD code = GetLastError();
  const char *text = NULL;
  *problem = "this file cannot be read";
  if (h == INVALID_HANDLE_VALUE && (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND)) *problem = "there is no such file", look_for_similar(folder, name);
  if (h != INVALID_HANDLE_VALUE && top != INVALID_HANDLE_VALUE && GetFileType(h) == FILE_TYPE_DISK) {
    const wchar_t *base = real_name(top), *real = real_name(h);
    size_t n = base ? wcslen(base) : 0;
    if (n && base[n - 1] == '\\') n--;
    const wchar_t *rest = real && n && !wcsncmp(real, base, n) && real[n] == '\\' ? real + n + 1 : NULL, *want = wide(path);
    LARGE_INTEGER size;
    if (rest && wcscmp(rest, want) && !_wcsicmp(rest, want)) *problem = text_format("on the disk, its name is `%s`. Write it in the same way", narrow(rest));
    else if (!real || !base) *problem = "its real place could not be found";
    else if (!rest || wcscmp(rest, want)) *problem = "this is a link to another place, so it cannot be used";
    else if (!GetFileSizeEx(h, &size) || size.QuadPart > 50000000) *problem = "this file is too big";
    else {
      char *data = mem((size_t)size.QuadPart + 1);
      DWORD got = 0;
      if (ReadFile(h, data, (DWORD)size.QuadPart, &got, NULL)) *len = (int)got, text = data;
    }
  }
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  if (top != INVALID_HANDLE_VALUE) CloseHandle(top);
  return text;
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
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#define EXE ""
#define PATH_SEPARATOR ':'

FILE *open_file(const char *path, const char *how) { return fopen(path, how); }
bool make_folder(const char *path) { return !mkdir(path, 0700); }
void remove_file(const char *path) { remove(path); }
void remove_folder(const char *path) { rmdir(path); }
static bool go_to(const char *path) { return !chdir(path); }
static int process_id(void) { return (int)getpid(); }
static const char *setting(const char *name) { return getenv(name); }
static bool move_folder(const char *from, const char *to) { return !rename(from, to); }
static void remove_old_folders(const char *base) { (void)base; }
static void mark_used(const char *path) { (void)path; }
static const char *stamp_of(const char *path) {
  struct stat info = {0};
  stat(path, &info);
  return text_format("%s %lld %lld", path, (long long)info.st_size, (long long)info.st_mtime);
}
static const char *cache_folder(void) {
  const char *home = getenv("HOME");
  return home && home[0] == '/' ? text_format("%s/.cache/asaan", home) : NULL;
}
bool is_full_path(const char *p) { return p[0] == '/'; }
static const char *own_folder(void) { return NULL; }
const char *plain_name(const char *path) { return path; }
static char **start(int *argc, char **argv) { (void)argc; return argv; }

static const char *current_folder(void) {
  char *p = getcwd(NULL, 0);
  return p ? p : ".";
}

// See the one for Windows.
const char *read_from(const char *folder, const char *name, int *len, const char **problem) {
  char *base = realpath(*folder ? folder : ".", NULL), *real = realpath(text_format("%s%s", folder, name), NULL);
  struct stat info;
  *problem = "there is no such file";
  if (!base || !real) return NULL;
  *problem = "this is a link to another place, so it cannot be used";
  if (strcmp(real, text_format("%s/%s", strcmp(base, "/") ? base : "", name))) return NULL;
  *problem = "this file cannot be read";
  int fd = open(real, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0) return NULL;
  if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size > 50000000) return close(fd), NULL;
  char *data = mem((size_t)info.st_size + 1);
  ssize_t got = read(fd, data, (size_t)info.st_size);
  close(fd);
  if (got < 0) return NULL;
  *len = (int)got;
  return data;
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

bool file_exists(const char *path) {
  FILE *f = open_file(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

const char *read_file(const char *path, int *len) {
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

const char *main_folder; // with a slash at the end, or empty
static const char *read_import_file(const char *name, int *len, const char **problem) { return read_from(main_folder, name, len, problem); }

// Reads the main file of a program, and gets ready to read the files that it imports.
const char *read_main_file(const char *path, int *len) {
  size_t path_len = strlen(path), ext_len = strlen(LANG_EXT);
  if (path_len <= ext_len || strcmp(path + path_len - ext_len, LANG_EXT)) stop("The file name must end with " LANG_EXT ": ", path);
  const char *text = read_file(path, len);
  while (path_len && path[path_len - 1] != '/' && path[path_len - 1] != '\\') path_len--;
  main_folder = text_copy(path, path_len);
  read_import = read_import_file;
  return text;
}

// ---------- Making a program ----------

// The installed version brings its own C compiler. Otherwise gcc is searched in PATH, but
// never in the current folder: a downloaded project could have a harmful gcc.exe in it.
const char *find_c_compiler(void) {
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

const char *new_temp_folder(void) {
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

// The parts of the runtime that this program needs, in the order in which they are read.
static int runtime_parts(const char **parts) {
  int n = 0;
  if (is_dev) parts[n++] = "#define AN_DEV 1\n"; // so the runtime of `asaan dev` is kept apart from the normal one
  if (!uses_task) parts[n++] = "#define AN_NO_OWNERS\n";
  parts[n++] = runtime_text;
  if (uses_library) parts[n++] = library_text;
  if (uses_web || uses_std || uses_json || uses_task || uses_ask) parts[n++] = values_text;
  if (uses_task) parts[n++] = task_text;
  if (uses_std) parts[n++] = std_text;
  if (uses_library && uses_std) parts[n++] = library_std_text;
  if (uses_web || uses_http) parts[n++] = http_text;
  if (uses_web) parts[n++] = web_text;
  if (uses_login) parts[n++] = login_text;
  if (uses_http) parts[n++] = client_text;
  if (uses_ask) parts[n++] = keyboard_text;
  if (uses_args) parts[n++] = args_text;
  if (uses_cache) parts[n++] = cache_text;
  if (uses_email) parts[n++] = email_text;
  if (uses_image) parts[n++] = image_text;
  if (uses_pdf) parts[n++] = pdf_text;
  return n;
}

static bool write_texts(const char *path, const char **texts, int count) {
  FILE *f = open_file(path, "wb");
  bool ok = f != NULL;
  for (int i = 0; ok && i < count; i++) ok = fputs(texts[i], f) >= 0;
  if (f) ok = !fclose(f) && ok;
  return ok;
}

// Runs gcc in `folder`, so the names of your own folders do not matter to it.
static int run_gcc(const char **args, const char *folder, bool *started) {
  const char *home = current_folder();
  if (!go_to(folder)) stop("Cannot open the folder ", folder);
#ifdef _WIN32
  const char *temp = setting("TMP");
  _wputenv(L"TMP=.");
#endif
  int result = run(args, started);
#ifdef _WIN32
  _wputenv(wide(text_format("TMP=%s", temp ? temp : "")));
#endif
  if (!go_to(home)) stop("Cannot go back to the folder ", home);
  return result;
}

// For files and websites, reading the runtime is most of the work of gcc, so what gcc made of it is kept for the next run.
// The name of its folder is made from everything that matters: the text, and the compiler. A new
// folder gets its real name only when it is complete, so two runs at the same time are fine.
// Gives NULL when there is no such folder. Then the program is made without it.
static const char *ready_runtime(const char *compiler, const char **parts, int count) {
  const char *top = cache_folder(), *stamp = stamp_of(compiler);
  // Without the big headers of Windows, reading the text again is just as fast.
  if (!top || !(uses_web || uses_std) || setting("ASAAN_NO_CACHE")) return NULL;
  uint64_t hash = 14695981039346656037u;
  for (int i = -1; i < count; i++)
    for (const char *c = i < 0 ? stamp : parts[i]; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  const char *base = text_format("%s/runtime", top), *folder = text_format("%s/%016llx", base, (unsigned long long)hash);
  const char *header = text_format("%s/runtime.h", folder);
  if (file_exists(header)) {
    mark_used(header);
    return folder;
  }
  make_folder(top);
  make_folder(base);
  const char *fresh = text_format("%s-%d", folder, process_id()), *fresh_header = text_format("%s/runtime.h", fresh), *made = text_format("%s/runtime.h.gch", fresh);
  if (!make_folder(fresh)) return NULL;
  bool started = false;
  const char *args[] = {compiler, "-std=gnu11", "-O0", "-w", "-x", "c-header", "-o", "runtime.h.gch", "runtime.h", NULL};
  bool ok = write_texts(fresh_header, parts, count) && run_gcc(args, fresh, &started) == 0 && started;
  if (ok && move_folder(fresh, folder)) {
    remove_old_folders(base);
    return folder;
  }
  remove_file(made);
  remove_file(fresh_header);
  remove_folder(fresh);
  return ok && file_exists(header) ? folder : NULL; // another run was faster
}

static int public_count; // files from the folder `public` in the program

// Makes program.exe inside `folder`.
void build(const char *compiler, const char *code, const char *folder, bool fast_program) {
  const char *c_path = text_format("%s/program.c", folder), *pack = text_format("%s/public.pack", folder);
  Buf all = {0};
  buf_text(&all, code);
  if (uses_web) {
    const char *problem = add_public(main_folder, fast_program ? pack : NULL, &all, &public_count);
    if (problem) {
      remove_file(pack);
      remove_folder(folder);
      stop(problem, "");
    }
  }
  code = all.data;
  const char *parts[20];
  int part_count = runtime_parts(parts);
  const char *ready = fast_program ? NULL : ready_runtime(compiler, parts, part_count);
  bool started = true;
  int result = 1;
  for (int attempt = ready ? 0 : 1; attempt < 2 && result && started && !(is_dev && was_stopped()); attempt++) { // 0: with the ready runtime
    const char *args[24] = {compiler, "-std=gnu11", fast_program ? "-O2" : "-O0", "-w"};
    int count = 4;
    parts[part_count] = code;
    const char *short_text[] = {"#include \"runtime.h\"\n", code};
    if (!(attempt ? write_texts(c_path, parts, part_count + 1) : write_texts(c_path, short_text, 2))) stop("Cannot write the file ", c_path);
    if (!attempt) args[count++] = "-I", args[count++] = plain_name(ready);
    args[count++] = "-o", args[count++] = "program" EXE, args[count++] = "program.c", args[count++] = "-s";
#ifdef _WIN32
    args[count++] = "-Wl,--stack,67108864";
#endif
    if (uses_task) args[count++] = "-lws2_32";
    if (uses_std) args[count++] = "-lbcrypt";
    if (uses_http) args[count++] = "-lsecur32";
    result = run_gcc(args, folder, &started);
  }
  if (fast_program) remove_file(pack);
  if (!started) {
    remove_file(c_path);
    remove_folder(folder);
    stop("The C compiler could not start: ", compiler);
  }
  if (result && is_dev && was_stopped()) return;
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
       "  " LANG " new name                  Make a folder with a new website. Or: new name login, api or program\n"
       "  " LANG " dev file" LANG_EXT "               Run it, and start again after every change\n"
       "  " LANG " run file" LANG_EXT "               Run a program. Words after the file go to program.args\n"
       "  " LANG " test file" LANG_EXT "              Run the tests in a file\n"
       "  " LANG " check file" LANG_EXT "             Look for mistakes without running. For editors: check --json\n"
       "  " LANG " format file" LANG_EXT "            Write the code in one style. Only look: format --check\n"
       "  " LANG " build file" LANG_EXT " [-o app]    Make a finished, fast program\n"
       "  " LANG " show-c file" LANG_EXT "            Show the C code that is made\n"
       "  " LANG " lsp                       The language server, for editors\n"
       "  " LANG " version                   Show the version");
  return 2;
}

int main(int argc, char **argv) {
  argv = start(&argc, argv);
  if (argc == 2 && !strcmp(argv[1], "version")) return puts(LANG " " LANG_VERSION), 0;
  int code_of_tool;
  if (argc >= 2 && run_tool(argc, argv, &code_of_tool)) return code_of_tool;
  if (argc < 3) return usage();
  const char *command = argv[1], *path = argv[2], *output = NULL;
  bool is_run = !strcmp(command, "run"), is_test = !strcmp(command, "test"), is_build = !strcmp(command, "build");
  bool is_check = !strcmp(command, "check"), is_show = !strcmp(command, "show-c");
  if (!is_run && !is_test && !is_build && !is_check && !is_show) return usage();
  // Used by the right-click menu, so the window does not close at once. Other words after the file are for the program.
  bool wait = is_run && argc == 4 && !strcmp(argv[3], "--wait");
  int given = is_run && !wait ? argc - 3 : 0;
  if (is_build && argc == 5 && !strcmp(argv[3], "-o")) output = argv[4];
  else if (argc != 3 && !wait && !given) return usage();

  int len;
  const char *text = read_main_file(path, &len);
  style_css_text = style_css;
  look_js_text = look_js;
  browser_js_text = browser_js;
  library_js_text = library_js;
  Buf code = {0};
  if (!compile(path, text, len, is_check ? MODE_CHECK : is_test ? MODE_TEST : MODE_PROGRAM, &code)) {
    fputs(error_text.data, stderr);
    if (error_count > 1) fprintf(stderr, "\n%d errors found\n", error_count);
    if (wait) wait_for_enter();
    return 1;
  }
  if ((is_check || is_build) && warning_count) fputs(warning_text.data, stderr);
  if (is_check) return puts(warning_count ? "\nNo errors found" : "No mistakes found"), 0;
  if (is_show) return fputs(code.data, stdout), 0;

  const char *compiler = plain_name(find_c_compiler());
  const char *folder = new_temp_folder(), *exe = text_format("%s/program" EXE, folder);
  build(compiler, code.data, folder, is_build);
  int result = 0;
  if (is_build) {
    if (!output) output = text_copy(path, strlen(path) - strlen(LANG_EXT));
    size_t n = strlen(output);
    if (n <= 4 || strcmp(output + n - 4, ".exe")) output = text_format("%s" EXE, output);
    if (copy_program(exe, output)) printf(public_count ? "Made %s, with %d file%s from the folder public\n" : "Made %s\n", output, public_count, public_count == 1 ? "" : "s");
    else {
      fprintf(stderr, "Error: Cannot write the file %s\nCheck that the folder exists and that the program is not running.\n", output);
      result = 2;
    }
  } else {
#ifdef _WIN32
    SetConsoleCtrlHandler(on_close, TRUE);
#endif
    const char **args = mem(sizeof *args * (size_t)(given + 2));
    args[0] = exe;
    for (int i = 0; i < given; i++) args[i + 1] = argv[i + 3];
    bool started;
    result = run(args, &started);
    if (!started) fprintf(stderr, "Error: The program could not start\n");
  }
  remove_file(exe);
  remove_folder(folder);
  if (wait) wait_for_enter();
  return result;
}
