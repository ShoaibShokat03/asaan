// The command line: asaan run, build, test, check. The other commands are in tools.c, dev.c and lsp.c.
#include "packages.h"
#include "public.h"
#include "tools.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char trace_text[], work_text[], work_js[], system_text[], talk_text[], chat_js[], voice_js[], ai_text[], pdf_read_text[], pdf_small_text[], runtime_text[], samples_text[], tries_text[], fakes_text[], sock_text[], table_text[], table_js[], form_js[], form_more_js[], disk_text[], debug_text[], profile_text[], values_text[], task_text[], client_text[], std_text[], http_text[], web_text[], login_text[], keyboard_text[], memory_text[], args_text[], cache_text[], email_text[], image_text[], gzip_text[], style_text[], pdf_text[], expand_text[], zip_text[], office_xml_text[], excel_text[], word_text[], process_text[], parallel_text[], window_text[], setup_text[], markdown_text[], c_library_text[], library_text[], library_std_text[], calls_text[], style_css[], look_js[], docs_js[], docs_css[], browser_js[], library_js[], dev_js[], hot_js[], db_page_text[], db_page_html[], db_page_css[], db_page_js[], move_js[]; // made by tools/embed.c

_Noreturn void stop(const char *message, const char *detail) {
  fprintf(stderr, "Error: %s%s\n", message, detail);
  exit(2);
}

// ---------- Files and programs ----------
// All text inside the compiler is UTF-8. Windows needs its own wide text for names,
// or files with Urdu, Arabic or Chinese names cannot be opened.

#define ONLY_SCREENS "ASAAN_ONLY_SCREENS" // set for the second one of the two programs of a file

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

// Calls `use` for each folder in `base`, with the seconds since it was used. A folder without a runtime.h was never finished.
static void each_kept(const char *base, void (*use)(const char *folder, int64_t age)) {
  WIN32_FIND_DATAW found;
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  HANDLE h = FindFirstFileW(wide(text_format("%s/*", base)), &found);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    const char *folder = text_format("%s/%s", base, narrow(found.cFileName));
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (found.cFileName[0] == '.' || !(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
    if (!GetFileAttributesExW(wide(text_format("%s/runtime.h", folder)), GetFileExInfoStandard, &info)) info.ftLastWriteTime = found.ftLastWriteTime;
    uint64_t last = (uint64_t)info.ftLastWriteTime.dwHighDateTime << 32 | info.ftLastWriteTime.dwLowDateTime, today = (uint64_t)now.dwHighDateTime << 32 | now.dwLowDateTime;
    use(folder, ((int64_t)today - (int64_t)last) / 10000000);
  } while (FindNextFileW(h, &found));
  FindClose(h);
}

static void remove_kept(const char *folder) {
  WIN32_FIND_DATAW found;
  const char *made = text_format("%s/runtime.h.gch", folder);
  remove_file(made);
  if (file_exists(made)) return; // another run is using it
  HANDLE h = FindFirstFileW(wide(text_format("%s/*", folder)), &found);
  if (h == INVALID_HANDLE_VALUE) return;
  do if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) remove_file(text_format("%s/%s", folder, narrow(found.cFileName))); // also what a stopped gcc left
  while (FindNextFileW(h, &found));
  FindClose(h);
  remove_folder(folder);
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
const char *cache_folder(void) {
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

// Shows the screens of a file that also has a server. They are a program of their own, so `asaan` runs once more for them.
// They end when the handle is closed, or when we end.
HANDLE start_screens(const char *command, const char *path) {
  wchar_t own[4000];
  STARTUPINFOW info = {.cb = sizeof info};
  PROCESS_INFORMATION made;
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE};
  HANDLE job = CreateJobObjectW(NULL, NULL);
  if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits) || !GetModuleFileNameW(NULL, own, 4000)) return NULL;
  SetEnvironmentVariableW(L"" ONLY_SCREENS, L"1");
  bool started = CreateProcessW(own, wide(text_format("\"%s\" %s \"%s\"", narrow(own), command, path)), NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL, &info, &made);
  SetEnvironmentVariableW(L"" ONLY_SCREENS, NULL);
  if (!started) return fputs("Error: The screens could not start\n", stderr), CloseHandle(job), NULL;
  AssignProcessToJobObject(job, made.hProcess);
  ResumeThread(made.hThread);
  CloseHandle(made.hThread), CloseHandle(made.hProcess);
  return job;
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

const char *own_folder(void) {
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
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <dlfcn.h>
#include <spawn.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define EXE ""
#define PATH_SEPARATOR ':'
extern char **environ;

FILE *open_file(const char *path, const char *how) {
  FILE *f = fopen(path, how);
  struct stat info;
  if (f && how[0] == 'r' && !fstat(fileno(f), &info) && S_ISDIR(info.st_mode)) return fclose(f), NULL; // Linux also opens folders
  return f;
}
bool make_folder(const char *path) { return !mkdir(path, 0700); }
void remove_file(const char *path) { remove(path); }
void remove_folder(const char *path) { rmdir(path); }
static bool go_to(const char *path) { return !chdir(path); }
static int process_id(void) { return (int)getpid(); }
static const char *setting(const char *name) { return getenv(name); }
static bool move_folder(const char *from, const char *to) { return !rename(from, to); }

// Calls `use` for each folder in `base`, with the seconds since it was used. A folder without a runtime.h was never finished.
static void each_kept(const char *base, void (*use)(const char *folder, int64_t age)) {
  DIR *all = opendir(base);
  for (struct dirent *d; all && (d = readdir(all));) {
    const char *folder = text_format("%s/%s", base, d->d_name);
    struct stat info, header;
    if (d->d_name[0] == '.' || lstat(folder, &info) || !S_ISDIR(info.st_mode)) continue;
    if (!lstat(text_format("%s/runtime.h", folder), &header)) info = header;
    use(folder, (int64_t)time(NULL) - (int64_t)info.st_mtime);
  }
  if (all) closedir(all);
}

static void remove_kept(const char *folder) {
  DIR *all = opendir(folder);
  for (struct dirent *d; all && (d = readdir(all));)
    if (strcmp(d->d_name, ".") && strcmp(d->d_name, "..")) remove_file(text_format("%s/%s", folder, d->d_name)); // also what a stopped compiler left
  if (all) closedir(all);
  remove_folder(folder);
}
static void mark_used(const char *path) { utimes(path, NULL); }

// Something that changes when the C compiler is replaced.
static const char *stamp_of(const char *path) {
  struct stat info = {0};
  char *real = realpath(path, NULL);
  stat(path, &info);
  const char *stamp = text_format("%s %s %lld %lld %lld", path, real ? real : "", (long long)info.st_size, (long long)info.st_mtime, (long long)info.st_ino);
  free(real);
  return stamp;
}
const char *cache_folder(void) {
  const char *home = getenv("HOME"), *chosen = getenv("XDG_CACHE_HOME");
  if (chosen && chosen[0] == '/') home = chosen;
  else if (home && home[0] == '/') home = text_format("%s/.cache", home);
  else return NULL;
  make_folder(home);
  return text_format("%s/asaan", home);
}
bool is_full_path(const char *p) { return p[0] == '/'; }
const char *own_folder(void) {
  char path[4096];
#ifdef __APPLE__
  char given[4096];
  uint32_t size = sizeof given;
  if (_NSGetExecutablePath(given, &size) || !realpath(given, path)) return NULL;
#else
  ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
  if (n <= 0) return NULL;
  path[n] = 0;
#endif
  char *slash = strrchr(path, '/');
  return slash ? text_copy(path, (size_t)(slash - path)) : NULL;
}
const char *plain_name(const char *path) { return path; }

// Big programs need a deep stack. Linux uses the new limit at once; for macOS, build.sh tells the linker.
static char **start(int *argc, char **argv) {
  struct rlimit limit;
  (void)argc;
  if (!getrlimit(RLIMIT_STACK, &limit) && limit.rlim_cur != RLIM_INFINITY && limit.rlim_cur < 64 << 20) {
    limit.rlim_cur = limit.rlim_max == RLIM_INFINITY || limit.rlim_max >= 64 << 20 ? 64 << 20 : limit.rlim_max;
    setrlimit(RLIMIT_STACK, &limit);
  }
  return argv;
}

static const char *current_folder(void) {
  char *p = getcwd(NULL, 0);
  return p ? p : ".";
}

// Looks in the same folder for a file with almost the same name. Gives the name when only capitals are different.
static const char *look_for_similar(const char *folder, const char *name) {
  const char *slash = strrchr(name, '/'), *wanted = slash ? slash + 1 : name, *best = NULL;
  int limit = 4;
  const char *place = text_format("%s%.*s", folder, (int)(wanted - name), name);
  DIR *all = opendir(*place ? place : ".");
  for (struct dirent *d; all && (d = readdir(all));) {
    size_t n = strlen(d->d_name), end = strlen(LANG_EXT);
    if (n <= end || strcmp(d->d_name + n - end, LANG_EXT)) continue;
    const char *found = text_copy(d->d_name, n);
    if (!strcasecmp(found, wanted)) return closedir(all), text_format("%.*s%s", (int)(wanted - name), name, found);
    closer(wanted, found, &best, &limit);
  }
  if (all) closedir(all);
  if (best) file_tip = text_format("Did you mean `%s`?", best);
  return NULL;
}

// See the one for Windows.
const char *read_from(const char *folder, const char *name, int *len, const char **problem) {
  char *base = realpath(*folder ? folder : ".", NULL), *real = realpath(text_format("%s%s", folder, name), NULL);
  const char *text = NULL;
  struct stat info;
  *problem = "this file cannot be read";
  if (!base || !real) {
    if (errno == ENOENT || errno == ENOTDIR) {
      const char *other = look_for_similar(folder, name);
      *problem = other ? text_format("on the disk, its name is `%s`. Write it in the same way", other) : "there is no such file";
    }
  } else {
    const char *want = text_format("%s/%s", strcmp(base, "/") ? base : "", name);
    int fd = -1;
    if (strcmp(real, want) && !strcasecmp(real, want)) *problem = text_format("on the disk, its name is `%s`. Write it in the same way", real + strlen(want) - strlen(name));
    else if (strcmp(real, want)) *problem = "this is a link to another place, so it cannot be used";
    else if ((fd = open(real, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)) >= 0 && !fstat(fd, &info) && S_ISREG(info.st_mode)) {
      if (info.st_size > 50000000) *problem = "this file is too big";
      else {
        char *data = mem((size_t)info.st_size + 1);
        ssize_t got = read(fd, data, (size_t)info.st_size);
        if (got >= 0) *len = (int)got, text = data;
      }
    }
    if (fd >= 0) close(fd);
  }
  free(base);
  free(real);
  return text;
}

static volatile pid_t running;

// Ctrl+C is also for the program that runs, which gets it from the terminal. We stay, to remove the temporary
// files after it. Other signals are only sent to us, so we pass them on.
static void on_signal(int number) {
  if (number != SIGINT && running > 0) kill(running, number);
}

// Runs a program and returns its exit code. `started` is false when it could not start.
static int run(const char **args, bool *started) {
  pid_t child;
  int status;
  *started = !posix_spawn(&child, args[0], NULL, NULL, (char *const *)args, environ);
  if (!*started) return 1;
  running = child;
  while (waitpid(child, &status, 0) < 0)
    if (errno != EINTR) { status = 1 << 8; break; }
  running = 0;
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
#endif

bool file_exists(const char *path) {
  FILE *f = open_file(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

// The first bytes of a file. How many there were, or -1 when there is no such file.
int read_start(const char *path, unsigned char *b, int most) {
  FILE *f = open_file(path, "rb");
  if (!f) return -1;
  int n = (int)fread(b, 1, (size_t)most, f);
  fclose(f);
  return n;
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

const char *main_folder = ""; // with a slash at the end, or empty
static const char *read_import_file(const char *name, int *len, const char **problem) { return read_from(main_folder, name, len, problem); }

// Reads the main file of a program, and gets ready to read the files that it imports.
static bool has_library(const char *name, bool is_system);
const char *read_main_file(const char *path, int *len) {
  size_t path_len = strlen(path), ext_len = strlen(LANG_EXT);
  if (path_len <= ext_len || strcmp(path + path_len - ext_len, LANG_EXT)) stop("The file name must end with " LANG_EXT ": ", path);
  const char *text = read_file(path, len);
  while (path_len && path[path_len - 1] != '/' && path[path_len - 1] != '\\') path_len--;
  main_folder = text_copy(path, path_len);
  read_import = read_import_file;
  library_exists = has_library;
  check_package = check_installed;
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
#ifdef _WIN32
  static const char *const names[] = {"gcc.exe", NULL};
#else
  static const char *const names[] = {"cc", "gcc", "clang", NULL};
#endif
  for (int i = 0; names[i]; i++) for (const char *path = setting("PATH"); path && *path;) {
    const char *end = strchr(path, PATH_SEPARATOR);
    size_t len = end ? (size_t)(end - path) : strlen(path);
    const char *folder = path;
    size_t size = len;
    if (size > 1 && folder[0] == '"' && folder[size - 1] == '"') folder++, size -= 2;
    folder = text_copy(folder, size);
    if (is_full_path(folder)) {
      const char *found = text_format("%s/%s", folder, names[i]);
      if (file_exists(found)) return found;
    }
    path = end ? end + 1 : NULL;
  }
#if defined(_WIN32)
  stop("A C compiler (gcc) is needed, but it was not found. ", "Install Asaan with AsaanSetup.exe, which includes one.");
#elif defined(__APPLE__)
  stop("A C compiler (cc) is needed, but it was not found. ", "This installs one: xcode-select --install");
#else
  stop("A C compiler (cc) is needed, but it was not found. ", "This installs one on Ubuntu and Debian: sudo apt install gcc libc6-dev");
#endif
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

// A file of the runtime as C text.
static void c_text(Buf *b, const char *text) {
  buf_text(b, "\"");
  for (const char *s = text; *s; s++) {
    if (*s == '\n') buf_text(b, "\\n");
    else if (*s == '"' || *s == '\\') buf_format(b, "\\%c", *s);
    else if (*s != '\r') buf_add(b, s, 1);
  }
  buf_text(b, "\"");
}

// runtime/dev.js as C text, for runtime/dev.h.
static const char *dev_script(void) {
  Buf b = {0};
  buf_text(&b, "#define AN_DEV 1\n#define AN_DEV_SCRIPT ");
  c_text(&b, dev_js);
  buf_text(&b, "\n");
  return b.data;
}

static const char *db_page_files(void) {
  Buf b = {0};
  buf_text(&b, "#define AN_DESK_HTML ");
  c_text(&b, db_page_html);
  buf_text(&b, "\nstatic const char an_desk_css[] = ");
  c_text(&b, db_page_css);
  buf_text(&b, ";\nstatic const char an_desk_js[] = ");
  c_text(&b, db_page_js);
  buf_text(&b, ";\n");
  return b.data;
}

// Excel and Word files are ZIP files.
static bool needs_zip(void) { return uses_zip || uses_excel || uses_word; }
static bool needs_expand(void) { return uses_expand || uses_pdf_read || needs_zip(); }

// The parts of the runtime that this program needs, in the order in which they are read.
static int runtime_parts(const char **parts) {
  int n = 0;
  if (is_dev) parts[n++] = dev_script(); // so the runtime of `asaan dev` is kept apart from the normal one
  if (parts_from) parts[n++] = "#define AN_PARTS_PAGE 1\n";
  if (is_db_page) parts[n++] = "#define AN_DB_PAGE 1\n#define AN_DB_MAX_RESULT (128 << 20)\n"; // never in another program
  if (!uses_task) parts[n++] = "#define AN_NO_OWNERS\n";
  if (is_profile) parts[n++] = "#define AN_PROFILE 1\n";
  if (uses_samples) parts[n++] = "#define AN_SAMPLES 1\n";
  if (uses_fakes) parts[n++] = "#define AN_FAKES 1\n";
  parts[n++] = runtime_text;
  if (uses_library) parts[n++] = library_text;
  if (uses_web || uses_std || uses_json || uses_task || uses_ask || uses_c) parts[n++] = values_text;
  if (uses_task) parts[n++] = task_text;
  if (uses_std) parts[n++] = std_text;
  if (uses_fakes) parts[n++] = fakes_text;
  if (is_debug) parts[n++] = is_profile ? profile_text : debug_text;
  if (uses_library && uses_std) parts[n++] = library_std_text;
  if (uses_web || uses_http || uses_calls || uses_update || uses_pdf || needs_expand()) parts[n++] = gzip_text;
  if (uses_web || uses_http || uses_calls || uses_update) parts[n++] = http_text;
  if (uses_web || uses_window) parts[n++] = style_text;
  if (uses_web) parts[n++] = web_text;
  if (uses_markdown) parts[n++] = markdown_text;
  if (uses_ai) parts[n++] = ai_text;
  if (uses_table) parts[n++] = table_text;
  if (uses_login) parts[n++] = login_text;
  if (uses_http || uses_calls || uses_update) parts[n++] = client_text;
  if (uses_sock) parts[n++] = sock_text;
  if (uses_disk) parts[n++] = disk_text;
  if (uses_ask) parts[n++] = keyboard_text;
  if (uses_talk && uses_ask) parts[n++] = "#define AN_TALK_HERE\n";
  if (uses_talk) parts[n++] = talk_text;
  if (uses_work) parts[n++] = work_text;
  if (last_program->traces) parts[n++] = trace_text;
  if (last_program->app_memory) parts[n++] = memory_text;
  if (uses_args) parts[n++] = args_text;
  if (uses_cache) parts[n++] = cache_text;
  if (uses_email) parts[n++] = email_text;
  if (uses_image) parts[n++] = image_text;
  if (uses_pdf) parts[n++] = pdf_text;
  if (needs_expand()) parts[n++] = expand_text;
  if (needs_zip()) parts[n++] = zip_text;
  if (uses_excel || uses_word) parts[n++] = office_xml_text;
  if (uses_excel) parts[n++] = excel_text;
  if (uses_word) parts[n++] = word_text;
  if (uses_pdf_read) parts[n++] = pdf_read_text;
  if (uses_pdf_small) parts[n++] = pdf_small_text;
  if (uses_run) parts[n++] = process_text;
  if (uses_system) parts[n++] = system_text;
  if (uses_parallel) parts[n++] = parallel_text;
  if (uses_window) parts[n++] = window_text;
  if (uses_calls) parts[n++] = calls_text;
  if (uses_c) parts[n++] = c_library_text;
  if (uses_samples) parts[n++] = samples_text;
  if (uses_tries) parts[n++] = tries_text;
  if (is_db_page) parts[n++] = db_page_files(), parts[n++] = db_page_text;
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
#ifndef _WIN32
static bool is_clang(const char *compiler) {
  char *real = realpath(compiler, NULL);
  const char *name = real ? real : compiler;
  bool yes = strstr(name, "clang") != NULL;
#ifdef __APPLE__
  yes = yes || !strstr(name, "gcc"); // `cc` and `gcc` of macOS are clang under another name
#endif
  free(real);
  return yes;
}
#endif

#ifdef _WIN32
// Makes runtime.o with the code of all functions, and a runtime.h with only a line for each one. See split.c.
static bool make_split_runtime(const char *compiler, const char **parts, int count, const char *folder) {
  Buf all = {0}, code = {0}, lines = {0};
  for (int i = 0; i < count; i++) buf_text(&all, parts[i]);
  if (!split_runtime(all.data, &code, &lines)) return false;
  const char *path = text_format("%s/runtime.c", folder), *header = lines.data, *whole = code.data;
  const char *args[] = {compiler, "-std=gnu11", "-O0", "-w", "-c", "runtime.c", "-o", "runtime.o", NULL};
  bool started = false, ok = write_texts(path, &whole, 1) && run_gcc(args, folder, &started) == 0 && started && write_texts(text_format("%s/runtime.h", folder), &header, 1);
  remove_file(path);
  if (!ok) remove_file(text_format("%s/runtime.o", folder));
  return ok;
}
#endif

// Each folder has about 60 MB. A new version of Asaan never uses the old ones again, so only the newest ones stay.
enum { KEPT_FOLDERS = 24, HOUR = 3600, WEEK = 7 * 24 * HOUR };
typedef struct { const char *folder; int64_t age; } Kept;
static Kept *all_kept;
static int kept_count, kept_cap;

static void add_kept(const char *folder, int64_t age) {
  if (kept_count == kept_cap) {
    Kept *more = mem(sizeof *more * (size_t)(kept_cap = kept_cap * 2 + 64));
    if (kept_count) memcpy(more, all_kept, sizeof *more * (size_t)kept_count);
    all_kept = more;
  }
  all_kept[kept_count++] = (Kept){folder, age};
}

static int newest_first(const void *a, const void *b) {
  int64_t x = ((const Kept *)a)->age, y = ((const Kept *)b)->age;
  return (x > y) - (x < y);
}

static void remove_old_folders(const char *base) {
  kept_count = 0;
  each_kept(base, add_kept);
  if (kept_count) qsort(all_kept, (size_t)kept_count, sizeof *all_kept, newest_first);
  for (int i = 0; i < kept_count; i++) // one that was used in the last hour may be in use now
    if (all_kept[i].age >= WEEK || (i >= KEPT_FOLDERS && all_kept[i].age >= HOUR)) remove_kept(all_kept[i].folder);
}

static const char *ready_runtime(const char *compiler, const char **parts, int count) {
  const char *top = cache_folder(), *stamp = text_format("2 %s", stamp_of(compiler)); // the number changes with how it is kept
  // Without the big headers of Windows, reading the text again is just as fast.
  if (!top || !(uses_web || uses_std || uses_c || uses_window) || setting("ASAAN_NO_CACHE")) return NULL;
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
#ifndef _WIN32
  // clang writes into its file in which folder the text was, and looks there again later. So the folder gets its real
  // name first. Until the file is ready, others read the text, which is only slower.
  const char *own = text_format("runtime.h.gch.%d", process_id()), *own_path = text_format("%s/%s", folder, own);
  const char *args[14] = {compiler, "-std=gnu11", "-O0", "-w", "-fsigned-char"}; // signed: on ARM, Linux has it the other way
  int n = 5;
  if (is_clang(compiler)) args[n++] = "-Xclang", args[n++] = "-fno-pch-timestamp"; // mark_used changes the time of the text
  args[n++] = "-x", args[n++] = "c-header", args[n++] = "-o", args[n++] = own, args[n++] = "runtime.h";
  if (write_texts(fresh_header, parts, count) && move_folder(fresh, folder)) {
    if (run_gcc(args, folder, &started) == 0 && started && !rename(own_path, text_format("%s/runtime.h.gch", folder))) {
      remove_old_folders(base);
      return folder;
    }
    remove_file(own_path);
    remove_file(header);
    remove_folder(folder);
    return NULL;
  }
  bool ok = true;
#else
  const char *args[] = {compiler, "-std=gnu11", "-O0", "-w", "-x", "c-header", "-o", "runtime.h.gch", "runtime.h", NULL};
  bool ok = (make_split_runtime(compiler, parts, count, fresh) || write_texts(fresh_header, parts, count)) && run_gcc(args, fresh, &started) == 0 && started;
  if (ok && move_folder(fresh, folder)) {
    remove_old_folders(base);
    return folder;
  }
#endif
  remove_file(made);
  remove_file(text_format("%s/runtime.o", fresh));
  remove_file(fresh_header);
  remove_folder(fresh);
  return ok && file_exists(header) ? folder : NULL; // another run was faster
}

// The full path of a file in the folder of the main file.
static const char *library_path(const char *name) {
  const char *path = text_format("%s%s", main_folder, name);
  return is_full_path(path) ? path : text_format("%s/%s", current_folder(), path);
}

static bool has_library(const char *name, bool is_system) {
#ifdef _WIN32
  if (!is_system) return file_exists(library_path(name));
  wchar_t folder[MAX_PATH + 1];
  UINT n = GetSystemDirectoryW(folder, MAX_PATH);
  return !n || n >= MAX_PATH || file_exists(text_format("%s/%s", narrow(folder), name));
#else
  if (!is_system) return file_exists(library_path(name));
  void *found = dlopen(name, RTLD_LAZY);
  if (found) dlclose(found);
  return found != NULL;
#endif
}

// `asaan run` keeps the program in a temporary folder, so it must know where the .dll files are.
static void c_home(Buf *code) {
  buf_text(code, "\n__attribute__((constructor)) static void c_home(void) { an_c_home = \"");
  for (const char *c = library_path(""); *c; c++) buf_format(code, "\\%03o", (unsigned char)*c);
  buf_text(code, "\"; }\n");
}

#ifdef _WIN32
// Says to Windows: this program wants the modern controls, and draws sharp letters on every screen.
static bool copy_program(const char *from, const char *to);
#include "window_app.h"

// Puts the data that Windows wants into a program with windows, its pictures too. A setup also gets the app and the uninstaller.
static bool finish_program(const char *exe, const char *exe_name, const char *about, bool pictures, const char *app, const char *remover) {
  static const char manifest[] =
    "<?xml version='1.0' encoding='UTF-8' standalone='yes'?>"
    "<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'>"
    "<dependency><dependentAssembly><assemblyIdentity type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'/></dependentAssembly></dependency>"
    "<trustInfo xmlns='urn:schemas-microsoft-com:asm.v3'><security><requestedPrivileges><requestedExecutionLevel level='asInvoker' uiAccess='false'/></requestedPrivileges></security></trustInfo>"
    "<compatibility xmlns='urn:schemas-microsoft-com:compatibility.v1'><application><supportedOS Id='{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}'/></application></compatibility>"
    "<application xmlns='urn:schemas-microsoft-com:asm.v3'><windowsSettings>"
    "<dpiAware xmlns='http://schemas.microsoft.com/SMI/2005/WindowsSettings'>true/pm</dpiAware>"
    "<dpiAwareness xmlns='http://schemas.microsoft.com/SMI/2016/WindowsSettings'>PerMonitorV2, PerMonitor</dpiAwareness>"
    "</windowsSettings></application></assembly>";
  for (int i = 0; i < 20; i++) { // a virus scanner can hold a new file for a moment
    HANDLE file = BeginUpdateResourceW(wide(exe), TRUE);
    bool ok = file && UpdateResourceW(file, (LPCWSTR)MAKEINTRESOURCEW(24), MAKEINTRESOURCEW(1), 0, (void *)manifest, sizeof manifest - 1);
    bool unreadable = false;
    ok = ok && put_version(file, exe_name, about) && put_icon(file, &unreadable);
    for (int k = 0; ok && pictures && k < last_program->picture_count; k++) {
      const char *name = last_program->pictures[k];
      ok = put_file(file, 100 + k, text_format("%s%s", main_folder, name));
      if (!ok) stop("Cannot read this file for the app: ", name);
    }
    if (app) ok = ok && put_file(file, 200, app) && put_file(file, 201, remover);
    if (unreadable) stop("Windows cannot read this picture for the icon: ", last_program->app_icon);
    if (file && EndUpdateResourceW(file, !ok) && ok) return true;
    Sleep(50);
  }
  return false;
}
#endif

#ifdef _WIN32
#include "build_android.h"
#include "phone_run.h"
#endif

static const char *program_name = "program" EXE; // the last part of the name of the finished program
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
  if (uses_c && !fast_program) c_home(&all);
  code = all.data;
  const char *parts[40];
  int part_count = runtime_parts(parts);
  bool uses_archive = false; // a .a file: a problem while joining it is not our mistake
  const char *ready = fast_program || is_profile ? NULL : ready_runtime(compiler, parts, part_count);
  bool started = true;
  int result = 1;
  for (int attempt = ready ? 0 : 1; attempt < 2 && result && started && !(is_dev && was_stopped()); attempt++) { // 0: with the ready runtime
    const char **args = mem(sizeof *args * (size_t)(32 + last_program->library_count));
    const char *const first[] = {compiler, "-std=gnu11", fast_program || is_profile ? "-O2" : "-O0", "-w"};
    int count = 4;
    memcpy(args, first, sizeof first);
    parts[part_count] = code;
#ifndef _WIN32
    args[count++] = "-fsigned-char";
    if (is_clang(compiler)) args[count++] = "-fbracket-depth=100000"; // for a long list of `else if`
    if (!(attempt ? write_texts(c_path, parts, part_count + 1) : write_texts(c_path, &code, 1))) stop("Cannot write the file ", c_path);
    if (!attempt) args[count++] = "-include", args[count++] = text_format("%s/runtime.h", ready); // clang takes the ready one only in this way
    args[count++] = "-o", args[count++] = "program", args[count++] = "program.c";
#ifdef __APPLE__
    args[count++] = "-Wl,-stack_size,0x4000000";
#else
    args[count++] = "-s";
#endif
    for (int i = 0; i < last_program->library_count; i++)
      if (last_program->libraries[i]->is_archive) args[count++] = plain_name(library_path(last_program->libraries[i]->name)), uses_archive = true;
    args[count++] = "-lm", args[count++] = "-lpthread", args[count++] = "-ldl";
#else
    const char *short_text[] = {"#include \"runtime.h\"\n", code};
    if (!(attempt ? write_texts(c_path, parts, part_count + 1) : write_texts(c_path, short_text, 2))) stop("Cannot write the file ", c_path);
    if (!attempt) args[count++] = "-I", args[count++] = plain_name(ready);
    args[count++] = "-o", args[count++] = "program" EXE, args[count++] = "program.c", args[count++] = "-s";
    if (!attempt && file_exists(text_format("%s/runtime.o", ready))) args[count++] = text_format("%s/runtime.o", plain_name(ready));
#ifdef _WIN32
    args[count++] = "-Wl,--stack,67108864";
#endif
    for (int i = 0; i < last_program->library_count; i++)
      if (last_program->libraries[i]->is_archive) args[count++] = plain_name(library_path(last_program->libraries[i]->name)), uses_archive = true;
    if (uses_task) args[count++] = "-lws2_32";
    if (uses_window && fast_program) args[count++] = "-Wl,--subsystem,windows"; // without a black window
    if (uses_window) args[count++] = "-luser32";
    if (uses_std) args[count++] = "-lbcrypt";
    if (uses_http || uses_calls || uses_update) args[count++] = "-lsecur32";
#endif
    result = run_gcc(args, folder, &started);
#ifndef _WIN32
    if (!attempt && result) remove_file(text_format("%s/runtime.h.gch", ready)); // made by an older cc
#endif
  }
  if (fast_program) remove_file(pack);
  if (!started) {
    remove_file(c_path);
    remove_folder(folder);
    stop("The C compiler could not start: ", compiler);
  }
  if (result && is_dev && was_stopped()) return;
  if (result && uses_archive) stop("The .a file of an `unsafe library` could not be joined to the program. The text above says why. Check the names of the functions, and that it was made for this system. The C code is kept in ", c_path);
  if (result) stop("This is a mistake in the " LANG " compiler, not in your program. The C code is kept in ", c_path);
  remove_file(c_path);
#ifdef _WIN32
  if (uses_window && !finish_program(text_format("%s/program" EXE, folder), program_name, app_title(program_name), true, NULL, NULL)) stop("Windows does not let me finish the program in ", folder);
#endif
}

// app.memory(): the program writes there how much it used, and the next run reads it. See runtime/memory.h
static const char *kept_file(const char *kind, const char *path) { // for this program, or NULL
  const char *top = cache_folder(), *folder = top ? text_format("%s/%s", top, kind) : NULL, *full = path;
  if (!folder) return NULL;
  make_folder(top), make_folder(folder); // they may exist already
  if (!is_full_path(path)) full = text_format("%s/%s", current_folder(), path);
  uint64_t hash = 14695981039346656037u;
  for (const char *c = full; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  return text_format("%s/%016llx", folder, (unsigned long long)hash);
}

// Which tests passed. The first line names this asaan: another one runs all tests again. See needed_tests.c
static const char *tests_file, *tests_head;
static const char *small_file(const char *path) {
  FILE *f = open_file(path, "rb");
  Buf b = {0};
  char part[4096];
  for (size_t n; f && (n = fread(part, 1, sizeof part, f)); ) for (size_t i = 0; i < n; i++) buf_format(&b, "%c", part[i]);
  if (f) fclose(f);
  return b.data ? b.data : "";
}
static void find_passed_tests(const char *path, bool all) {
  const char *own = own_folder();
  tests_file = own && !setting("ASAAN_CHECK_MEMORY") ? kept_file("tests", path) : NULL;
  if (!tests_file) return;
  tests_head = text_format("%s\n", stamp_of(text_format("%s/asaan" EXE, own)));
  const char *old = small_file(tests_file);
  tests_before = !all && !strncmp(old, tests_head, strlen(tests_head)) ? old + strlen(tests_head) : NULL;
}
static void keep_passed_tests(const char *folder) {
  const char *place = text_format("%s/passed", folder);
  if (!tests_file) return;
  Buf b = {0};
  buf_format(&b, "%s%s", tests_head, tests_to_keep(small_file(place)));
  replace_file(tests_file, &b);
  remove_file(place);
}

static void remember_memory(const char *path) {
  const char *file = kept_file("memory", path);
  if (!file) return;
#ifdef _WIN32
  SetEnvironmentVariableW(L"ASAAN_MEMORY_FILE", wide(file));
#else
  setenv("ASAAN_MEMORY_FILE", file, 1);
#endif
}

static bool copy_program(const char *from, const char *to) {
#ifndef _WIN32
  const char *last = to;
  to = text_format("%s.new", last); // a program that runs cannot be written over
#endif
  FILE *in = open_file(from, "rb"), *out = in ? open_file(to, "wb") : NULL;
  bool ok = out != NULL;
  char part[65536];
  for (size_t n; ok && (n = fread(part, 1, sizeof part, in)) > 0;) ok = fwrite(part, 1, n, out) == n;
  if (in) ok = !ferror(in) && ok, fclose(in);
  if (out) ok = !fclose(out) && ok;
#ifndef _WIN32
  if (ok) ok = !chmod(to, 0755) && !rename(to, last);
  if (!ok) remove_file(to);
#endif
  return ok;
}

static void tell_libraries(void) {
  for (int i = 0; i < last_program->library_count; i++) {
    const CLibrary *l = last_program->libraries[i];
    if (!l->is_system && !l->is_archive) printf("It needs the file %s, in this place next to the program. Copy it too when you move the program\n", l->name);
  }
}

static void wait_for_enter(void) {
  fputs("\nPress Enter to close this window.", stderr);
  for (int c; (c = getchar()) != '\n' && c != EOF;) {}
}

// For asaan learn. The setup has the finished program. From the code of Asaan it is built one time, and again after a change.
const char *ready_website(const char *home) {
  const char *ready = text_format("%s/website/learn" EXE, home), *path = text_format("%s/website/site" LANG_EXT, home), *cache = cache_folder();
  if (file_exists(ready)) return ready;
  if (!file_exists(path)) stop("The website of the guide is not on this computer. Read it here: ", "https://github.com/ShoaibShokat03/asaan/tree/main/docs/guide");
  int len;
  const char *text = read_main_file(path, &len);
  Buf code = {0};
  if (!compile(path, text, len, MODE_PROGRAM, &code)) {
    fputs(error_text.data, stderr);
    stop("The website of the guide has a mistake: ", path);
  }
  uint64_t hash = 14695981039346656037u;
  const char *stamp = LANG_VERSION " " __DATE__ " " __TIME__;
  for (const char *c = stamp; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  for (size_t i = 0; i < code.len; i++) hash = (hash ^ (unsigned char)code.data[i]) * 1099511628211u;
  if (cache) make_folder(cache), cache = text_format("%s/learn", cache), make_folder(cache);
  // Only one program is kept, and beside it a file that says what it was made from.
  const char *kept = cache ? text_format("%s/website" EXE, cache) : NULL, *made_from = cache ? text_format("%s/website.txt", cache) : NULL, *now = text_format("%016llx", (unsigned long long)hash);
  FILE *f = kept && file_exists(kept) ? open_file(made_from, "rb") : NULL;
  char before[17] = "";
  if (f) before[fread(before, 1, 16, f)] = 0, fclose(f);
  if (!strcmp(before, now)) return kept;
  puts("Building the website. Only the first time.");
  fflush(stdout);
  const char *folder = new_temp_folder(), *exe = text_format("%s/program" EXE, folder);
  build(plain_name(find_c_compiler()), code.data, folder, false);
  if (kept) remove_file(made_from);
  if (!kept || !copy_program(exe, kept)) return exe; // the old one can still be running
  write_texts(made_from, &now, 1);
  remove_file(exe);
  remove_folder(folder);
  return kept;
}

#include "routes.h"
#include "pause.h"
#include "ai_log.h"
#include "c_header.h"

// asaan build apk shop.an, asaan build windows, asaan build setup: easier to remember than --android and --installer.
// Without a file it is main.an, the name that `asaan new` gives.
static char **easy_build(int *argc, char **argv) {
  static const char *const kinds[][2] = {{"apk", "--android"}, {"windows", NULL}, {"setup", "--installer"}, {"aab", "--aab"}};
  int k = 0;
  while (k < 4 && strcmp(kinds[k][0], argv[2])) k++;
  if (k == 4) return argv;
  bool named = *argc > 3 && argv[3][0] != '-';
  if (!named && !file_exists("main" LANG_EXT)) stop(text_format("There is no main" LANG_EXT " here. Write the name of your file: " LANG " build %s shop" LANG_EXT, argv[2]), "");
  char **all = mem(sizeof *all * (size_t)(*argc + 3));
  int n = 0;
  all[n++] = argv[0], all[n++] = argv[1], all[n++] = named ? argv[3] : (char *)"main" LANG_EXT;
  for (int i = named ? 4 : 3; i < *argc; i++) all[n++] = argv[i];
  if (kinds[k][1]) all[n++] = (char *)kinds[k][1];
  *argc = n;
  return all;
}

#ifdef _WIN32
// asaan phone app.an is asaan build apk app.an, and then more
static bool to_phone;
static char **phone_words_of(int *argc, char **argv) {
  static char *all[6];
  bool named = *argc == 3;
  if (*argc > 3) stop("Write it like: " LANG " phone app" LANG_EXT ", or: " LANG " phone check", "");
  if (!named && !file_exists("main" LANG_EXT)) stop("There is no main" LANG_EXT " here. Write the name of your file: " LANG " phone app" LANG_EXT, "");
  all[0] = argv[0], all[1] = (char *)"build", all[2] = named ? argv[2] : (char *)"main" LANG_EXT, all[3] = (char *)"--android";
  *argc = 4, to_phone = true;
  return all;
}
#endif

static int usage(void) {
  puts(LANG " " LANG_VERSION "\n\n"
       "  " LANG " learn                     Open the guide and the tutorials in your browser. Or one page: learn loops\n"
       "  " LANG " new name                  Make a folder with a new website. Or: new name login, api, app, program or package\n"
       "  " LANG " dev file" LANG_EXT "               Run it, and start again after every change\n"
       "  " LANG " dev --https file" LANG_EXT "       The same with https, to try it on this computer\n"
       "  " LANG " run file" LANG_EXT "               Run a program. Words after the file go to program.args\n"
       "  " LANG " parts file" LANG_EXT "             See all parts of a page and your own, with the code to copy\n"
       "  " LANG " phone file" LANG_EXT "             Put an app on the phone at the USB cable, and show what it prints. Is all there? phone check\n"
       "  " LANG " db file" LANG_EXT "                See and change the rows of its tables in your browser\n"
       "  " LANG " db file" LANG_EXT " --copy-from old.db   Put the rows of a SQLite file into its new database\n"
       "  " LANG " profile file" LANG_EXT "           Run it, and show which lines take the time and the memory\n"
       "  " LANG " testdata file" LANG_EXT "          Fill its tables with made-up rows, from: testData { add 50 User }\n"
       "  " LANG " talk file" LANG_EXT "              Talk with its AI helper here in the terminal. As a user: talk file" LANG_EXT " --as 1\n"
       "  " LANG " test file" LANG_EXT "              Run the tests in a file that a change can affect. All: --all\n"
       "  " LANG " check file" LANG_EXT "             Look for mistakes without running. For editors: check --json\n"
       "  " LANG " check --fix file" LANG_EXT "       Also repair the mistakes that are sure\n"
       "  " LANG " guide forms               One topic of the guide, short, here in the terminal. Or: guide \"send email\"\n"
       "  " LANG " ai setup                  Write AGENTS.md, so that AI tools know how to write " LANG "\n"
       "  " LANG " check file" LANG_EXT " --web       Look for what makes its pages slow or hard to use. With --fix, pictures get their size\n"
       "  " LANG " routes file" LANG_EXT "            All addresses of a website, and who may use them\n"
       "  " LANG " logs file" LANG_EXT "              The errors and slow pages of a website that runs, or ran\n"
       "  " LANG " pause file" LANG_EXT " \"Back at 9\"  Visitors see only this text, until: " LANG " resume file" LANG_EXT "\n"
       "  " LANG " ai log file" LANG_EXT "            Was the log of the AI changed by somebody?\n"
       "  " LANG " ai export file" LANG_EXT " log.csv Its lines as a table. Some days: --from 2027-01-01 --to 2027-01-31\n"
       "  " LANG " ai rules file" LANG_EXT "          What the AI may do, and what it was allowed on a day: ai rules file" LANG_EXT " 2027-05-03\n"
       "  " LANG " ai stop file" LANG_EXT " \"Why\"     Stop all AI of a website, until: " LANG " ai go file" LANG_EXT "\n"
       "  " LANG " map file" LANG_EXT "               The whole project in a few lines, with file and line. Or where one name is used: map file" LANG_EXT " total\n"
       "  " LANG " mcp                       For AI tools: they check, test, format and read the guide by themselves\n"
       "  " LANG " format file" LANG_EXT "            Write the code in one style. Only look: format --check\n"
       "  " LANG " build file" LANG_EXT " [-o app]    Make a finished, fast program\n"
       "  " LANG " build windows file" LANG_EXT "     The same: an .exe for Windows\n"
       "  " LANG " build setup file" LANG_EXT "       Also make a setup for a program with windows\n"
       "  " LANG " build apk file" LANG_EXT "         Make an app for Android phones, from a program with a screen\n"
       "  " LANG " build aab file" LANG_EXT "         The same for the Play Store. It needs a key, made once with: " LANG " key\n"
       "  " LANG " add github.com/user/shop  Get a package. Or a folder: add ../shop. Also: remove, update, packages, allow\n"
       "  " LANG " install android           Get the tools for phone apps. Only once\n"
       "  " LANG " install                   Get all packages that are written in asaan.json\n"
       "  " LANG " show-c file" LANG_EXT "            Show the C code that is made\n"
       "  " LANG " c-header shapes.h         Show how to use a C library, from its header file\n"
       "  " LANG " lsp                       The language server, for editors\n"
       "  " LANG " version                   Show the version");
  return 2;
}

static void set_setting(const char *name, const char *value) {
#ifdef _WIN32
  SetEnvironmentVariableA(name, value);
#else
  setenv(name, value, 1);
#endif
}

// The page of the parts is only for this computer, and does not use the settings of the website
static void open_parts(void) {
  static const char *const others[] = {"HTTPS_CERT", "HTTPS_KEY", "SITE_URL", "CORES", "ASAAN_DEV", "ASAAN_DEV_HTTPS"};
  int port = free_port(8700);
  if (!port) stop("There is no free port for the page of the parts", "");
  for (size_t i = 0; i < sizeof others / sizeof *others; i++) set_setting(others[i], ""); // wins over the file .env
  set_setting("PORT", text_format("%d", port));
  set_setting("HOST", "127.0.0.1");
}

int main(int argc, char **argv) {
  argv = start(&argc, argv);
  if (argc == 2 && !strcmp(argv[1], "version")) return puts(LANG " " LANG_VERSION), 0;
  // Before the tools, because `asaan dev` needs them too.
  style_css_text = style_css;
  look_js_text = look_js;
  table_js_text = table_js;
  form_js_text = form_js, form_more_js_text = form_more_js;
  chat_js_text = chat_js, voice_js_text = voice_js, work_js_text = work_js;
  docs_js_text = docs_js, docs_css_text = docs_css;
  browser_js_text = browser_js;
  move_js_text = move_js;
  library_js_text = library_js;
  if (argc > 2 && !strcmp(argv[1], "dev")) hot_js_text = hot_js;
  int code_of_tool;
  if (argc >= 2 && run_tool(argc, argv, &code_of_tool)) return code_of_tool;
  if (argc == 3 && !strcmp(argv[1], "c-header")) return c_header(argv[2]);
  if (!strcmp(argv[1], "logs") && argc < 4) return show_logs(argc == 3 ? argv[2] : NULL);
  if (!strcmp(argv[1], "pause") && (argc == 3 || argc == 4)) return pause_site(argv[2], argc == 4 ? argv[3] : NULL);
  if (!strcmp(argv[1], "resume") && argc == 3) return resume_site(argv[2]);
  if (!strcmp(argv[1], "ai") && argc >= 4 && !strcmp(argv[2], "stop") && argc < 6) return stop_ai(argv[3], argc == 5 ? argv[4] : NULL);
  if (!strcmp(argv[1], "ai") && argc == 4 && !strcmp(argv[2], "go")) return start_ai(argv[3]);
  if (!strcmp(argv[1], "ai") && (argc == 4 || argc == 5) && !strcmp(argv[2], "log")) return check_ai_log(argv[3], argc == 5 ? argv[4] : NULL);
  if (!strcmp(argv[1], "ai") && argc >= 4 && !strcmp(argv[2], "export")) return export_ai_log(argc, argv);
  if (!strcmp(argv[1], "ai") && argc >= 4 && argc < 7 && !strcmp(argv[2], "rules")) return show_ai_rules(argc, argv);
  if (argc == 2 && !strcmp(argv[1], "key")) {
#ifdef _WIN32
    return make_store_key();
#else
    stop("Android apps can only be made on Windows for now", "");
#endif
  }
  bool is_parts = !strcmp(argv[1], "parts") && argc < 4;
  char *only_parts[] = {argv[0], "parts", "", NULL}; // the ready parts, without a program
  if (is_parts && argc == 2) argv = only_parts, argc = 3;
  if (argc < 2 || (argc < 3 && strcmp(argv[1], "phone"))) return usage();
  if (!strcmp(argv[1], "phone")) {
#ifdef _WIN32
    if (argc == 3 && !strcmp(argv[2], "check")) return phone_check();
    argv = phone_words_of(&argc, argv);
#else
    stop("Android apps can only be made on Windows for now", "");
#endif
  }
  if (!strcmp(argv[1], "build")) argv = easy_build(&argc, argv);
  if (!strcmp(argv[1], "db")) {
    is_db_page = true;
    if (argc == 5 && !strcmp(argv[3], "--copy-from")) db_copy_from = argv[4], argc = 3;
    else if (argc == 4 && !strcmp(argv[3], "--edit")) db_page_edits = true, argc--;
    else if (argc == 4 && !strcmp(argv[2], "--edit")) db_page_edits = true, argv[2] = argv[3], argc--;
  }
  if (!strcmp(argv[1], "testdata")) {
    char secret[65];
    fills_tables = true;
    for (; argc > 3 && !strcmp(argv[argc - 1], "--yes"); argc--) fills_at_once = true;
    if (argc == 4) {
      const char *digits = argv[3];
      if (!*digits || strlen(digits) > 9 || strspn(digits, "0123456789") != strlen(digits)) stop("The number is a whole number, like: " LANG " testdata site.an 7", "");
      fill_number = atoi(digits), argc--;
    } else if (new_secret(secret)) secret[4] = 0, fill_number = (int)strtol(secret, NULL, 16) % 9999 + 1;
  }
  bool is_talk = !strcmp(argv[1], "talk");
  if (is_talk) {
    talk_app = "";
    if (argc > 4 && !strcmp(argv[argc - 2], "--as")) {
      talk_as = atoi(argv[argc - 1]), argc -= 2;
      if (talk_as < 1) stop("After --as comes the number of a user, like: " LANG " talk shop.an --as 1", "");
    }
    if (argc == 4) talk_app = argv[3], argc--;
    if (argc != 3) return usage();
  }
  const char *command = (is_db_page || fills_tables || is_parts || is_talk) && argc == 3 ? "run" : argv[1], *path = argv[2], *output = NULL;
  if (!strcmp(command, "debug")) command = "run", is_debug = true; // for editors
  if (!strcmp(command, "profile")) command = "run", is_debug = is_profile = true;
  bool is_run = !strcmp(command, "run"), is_test = !strcmp(command, "test"), is_build = !strcmp(command, "build");
  bool is_check = !strcmp(command, "check"), is_show = !strcmp(command, "show-c"), is_routes = !strcmp(command, "routes"), is_map = !strcmp(command, "map");
  const char *map_name = is_map && argc == 4 ? argv[3] : NULL;
  if (map_name) argc--;
  if (is_routes || is_map) is_check = true;
  if (!is_run && !is_test && !is_build && !is_check && !is_show) return usage();
  // Used by the right-click menu, so the window does not close at once. Other words after the file are for the program.
  bool wait = is_run && argc == 4 && !strcmp(argv[3], "--wait");
  int given = is_run && !wait ? argc - 3 : 0;
  if (is_test && argc == 5 && !strcmp(argv[3], "--again")) { // the same random values again
    if (!argv[4][0] || argv[4][strspn(argv[4], "0123456789")]) stop("Write the number that the test showed, like: " LANG " test shop.an --again 48213", "");
    set_setting("ASAAN_AGAIN", argv[4]);
    argc = 3;
  }
  bool all_tests = is_test && setting("ASAAN_AGAIN");
  if (is_test && argc == 4 && !strcmp(argv[3], "--all")) all_tests = true, argc--;
  bool with_setup = false, for_android = false, for_store = false, is_web = false, repairs = false;
  while (is_check && !is_routes && !is_map && argc > 3) {
    if (!strcmp(argv[argc - 1], "--web")) is_web = true;
    else if (!strcmp(argv[argc - 1], "--fix")) repairs = true;
    else return usage();
    argc--;
  }
  if (repairs && !is_web) stop("Write it like: " LANG " check site.an --web --fix", "");
  for (int i = 3; is_build && i < argc; i++)
    if (!strcmp(argv[i], "--installer") || !strcmp(argv[i], "--android") || !strcmp(argv[i], "--aab")) {
      if (argv[i][2] == 'i') with_setup = true;
      else for_android = true, for_store |= argv[i][3] == 'a';
      argc--;
      for (int k = i--; k < argc; k++) argv[k] = argv[k + 1];
    }
  if (is_build && argc == 5 && !strcmp(argv[3], "-o")) output = argv[4];
  else if (argc != 3 && !wait && !given) return usage();

  if (setting(ONLY_SCREENS) || for_android) program_side = SIDE_APP;
  int len;
  const char *text = is_parts && !*path ? (path = "parts" LANG_EXT, len = 0, "") : read_main_file(path, &len);
  Buf code = {0};
  if (is_parts && compile(path, text, len, MODE_CHECK, &code)) { // the mistakes of the program are shown first
    if (last_program->window_count) stop("`" LANG " parts` shows the parts of websites. For screens, see: " LANG " learn phone-parts", "");
    text = parts_program(path, text, len), len = (int)strlen(text);
    open_parts();
  }
  if (is_test) find_passed_tests(path, all_tests);
  if (!compile(path, text, len, is_check ? MODE_CHECK : is_test ? MODE_TEST : MODE_PROGRAM, &code)) {
    fputs(error_text.data, stderr);
    if (error_count > 1) fprintf(stderr, "\n%d errors found\n", error_count);
    say_codes();
    if (wait) wait_for_enter();
    return 1;
  }
  if (is_routes) return show_routes(last_program);
  if (is_map) return show_map(last_program, map_name);
  if (is_web) {
    if (!last_program->route_count) stop("This program has no pages. --web is for a website", "");
    warning_count = 0, warning_text = (Buf){0};
    check_web(last_program);
    if (repairs && repair_web()) return puts("Look again with: " LANG " check your-file --web"), 0;
    if (!warning_count) return puts("No problems found. " LANG " cannot see how fast the internet of a visitor is, or if a text is good"), 0;
    fputs(warning_text.data, stderr);
    return printf(warning_count > 20 ? "\nThe first 20 of %d things to make better\n" : warning_count == 1 ? "\n%d thing to make better\n" : "\n%d things to make better\n", warning_count), 0;
  }
  if ((is_check || is_build) && warning_count) fputs(warning_text.data, stderr);
  if (is_check) return puts(warning_count ? "\nNo errors found" : "No mistakes found"), show_events(last_program), 0;
  if (is_db_page && !last_program->uses_db) stop("This program has no database, so there is nothing to show. A table is made with: table notes of Note", "");
  if (fills_tables && !last_program->test_data) stop("This program has no test data. Write in it: testData { add 50 User }, with the name of a class that has a table", "");
  if (is_talk && !last_program->ai_app_count) stop("This program has nobody to talk with. Write in it: ai.config(rules: \"You help with ...\")", "");
  if (is_talk && (*talk_app || last_program->ai_app_count > 1)) {
    const char *names = "";
    bool found = false;
    for (int i = 0; i < last_program->ai_app_count; i++) {
      found |= !strcmp(last_program->ai_apps[i].name, talk_app);
      names = text_format("%s%s\"%s\"", names, i ? ", " : "", last_program->ai_apps[i].name);
    }
    if (!found) stop("Say with whom you want to talk, like: " LANG " talk shop.an \"Tea Shop\". This program has: ", names);
  }
  if (is_show) return fputs(code.data, stdout), 0;

  if (for_android) {
    if (!last_program->is_phone) stop("An app for phones is for a program with a screen, like: screen Main() { text(\"Hello\") }", "");
    if (with_setup) stop("Make an app for phones or a setup, not both at once", "");
#ifdef _WIN32
    if (!output) output = text_copy(path, strlen(path) - strlen(LANG_EXT));
    size_t n = strlen(output);
    const char *end = for_store ? ".aab" : ".apk";
    const char *made = n > 4 && !strcmp(output + n - 4, end) ? output : text_format("%s%s", output, end);
    if (to_phone) phone_before();
    build_android(code.data, made, for_store);
    return to_phone ? phone_start(made, made_package) : 0;
#else
    stop("Android apps can only be made on Windows for now", "");
#endif
  }
#ifndef _WIN32
  if (uses_window) stop(last_program->is_phone ? "Screens can only be shown on Windows for now. `asaan check` works here" : "A program with `window` can only be made on Windows for now. `asaan check` works here", "");
#endif
  if (with_setup && !uses_window) stop("A setup is only for programs with `window`. Use `" LANG " build`, and give people the finished program", "");
  if (is_build) {
    if (!output) output = text_copy(path, strlen(path) - strlen(LANG_EXT));
    size_t n = strlen(output);
    if (n <= 4 || strcmp(output + n - 4, ".exe")) output = text_format("%s" EXE, output);
    program_name = output;
    for (const char *c = output; *c; c++) if (*c == '/' || *c == '\\' || *c == ':') program_name = c + 1;
    if (with_setup && !strcasecmp(program_name, "uninstall.exe")) stop("The setup needs the name uninstall.exe itself. Give your program another name with -o", "");
    for (int i = 0; with_setup && i < last_program->library_count; i++)
      if (!last_program->libraries[i]->is_system && !last_program->libraries[i]->is_archive) stop("The setup cannot take this file with it yet: ", last_program->libraries[i]->name);
  }
  if (is_build && last_program->is_phone) printf("This shows the phone on a computer. For a real phone: " LANG " build apk %s\n", path);
  if (is_build && has_two_sides && program_side == SIDE_SERVER) puts("This is the server. The screens are shown with: " LANG " run");
  const bool both = is_run && !fills_tables && has_two_sides && program_side == SIDE_SERVER;
  const char *left_out = is_test && tests_left_out ? text_format("%d test%s left out: %s passed before, and no change can affect %s. To run all: " LANG " test %s --all", tests_left_out, tests_left_out == 1 ? " was" : "s were", tests_left_out == 1 ? "it" : "they", tests_left_out == 1 ? "it" : "them", path) : NULL;
  if (left_out && !last_program->test_count) return puts(left_out), 0;
  const char *compiler = plain_name(find_c_compiler());
  const char *folder = new_temp_folder(), *exe = text_format("%s/program" EXE, folder);
  build(compiler, code.data, folder, is_build);
  int result = 0;
  if (is_build) {
    if (copy_program(exe, output)) {
      printf(public_count ? "Made %s, with %d file%s from the folder public\n" : "Made %s\n", output, public_count, public_count == 1 ? "" : "s"), tell_libraries();
#ifdef _WIN32
      if (with_setup) {
        const char *setup = text_format("%.*s-setup.exe", (int)strlen(output) - 4, output);
        make_setup(compiler, exe, program_name, setup);
        printf("Made %s. Give this file to people: it installs %s %s\n", setup, app_title(program_name), app_number());
      }
#endif
    } else {
      fprintf(stderr, "Error: Cannot write the file %s\nCheck that the folder exists and that the program is not running.\n", output);
      result = 2;
    }
  } else {
#ifdef _WIN32
    SetConsoleCtrlHandler(on_close, TRUE);
#else
    signal(SIGINT, on_signal), signal(SIGTERM, on_signal), signal(SIGHUP, on_signal);
#endif
    const char **args = mem(sizeof *args * (size_t)(given + 2));
    args[0] = exe;
    for (int i = 0; i < given; i++) args[i + 1] = argv[i + 3];
    bool started;
#ifdef _WIN32
    // The server writes its address in this file, so that the screens find it.
    const char *place = text_format("%s/server", folder);
    if (both) SetEnvironmentVariableW(L"ASAAN_SERVER_FILE", wide(place));
    HANDLE screens = both && !is_db_page ? start_screens("run", path) : NULL;
#else
    (void)both;
#endif
    if (last_program->app_memory) remember_memory(path);
    if (tests_file) set_setting("ASAAN_TESTS_FILE", text_format("%s/passed", folder));
    result = run(args, &started);
    if (is_test) keep_passed_tests(folder);
    if (left_out) puts(left_out);
#ifdef _WIN32
    if (screens) CloseHandle(screens); // ends them too
    if (both) remove_file(place);
#endif
    if (!started) fprintf(stderr, "Error: The program could not start\n");
  }
  remove_file(exe);
  remove_folder(folder);
  if (wait) wait_for_enter();
  return result;
}
