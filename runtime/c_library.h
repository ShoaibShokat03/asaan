// C libraries of a program: unsafe library "./lib/shapes.dll" { }.
// On Linux the same line takes shapes.so, and on macOS shapes.dylib.
#ifndef AN_C_LIBRARY_H
#define AN_C_LIBRARY_H
#include "values.h"
#include <float.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#ifdef _WIN32
#define SetUnhandledExceptionFilter an_hidden_SetUnhandledExceptionFilter // runtime.h has its own
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef SetUnhandledExceptionFilter
#endif

typedef struct {
  const char *name; // of a file of the program: its path from the folder of the main file
  bool is_system;   // one of the system
#ifdef _WIN32
  HMODULE module;
#else
  void *module;
#endif
} an_c_library;

static const char *an_c_home; // the folder of the main file. NULL: the folder of the finished program

static _Noreturn void an_c_wrong(int line, const char *message) { an_stop(line, message); }

static _Noreturn void an_c_stop(int line, const char *message, const char *a, const char *b) {
  static char text[1200];
  snprintf(text, sizeof text, message, a, b);
  an_stop(line, text);
}

#ifdef _WIN32
// Only the full path is used, so a file with the same name in another folder is never taken.
static bool an_c_path(const an_c_library *l, wchar_t *path, int room) {
  int used = 0;
  if (!l->is_system && an_c_home) used = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, an_c_home, -1, path, room) - 1;
  else if (!l->is_system) {
    used = (int)GetModuleFileNameW(NULL, path, (DWORD)room);
    if (used >= room) return false;
    while (used && path[used - 1] != '\\') used--;
  }
  if (used < 0 || (!used && !l->is_system) || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, l->name, -1, path + used, room - used)) return false;
  for (wchar_t *c = path; *c; c++) if (*c == '/') *c = '\\';
  return true;
}

static void *an_c_find(an_c_library *l, const char *name, int line) {
  if (!l->module) {
    static wchar_t path[32768];
    // 0x800: the folder of Windows. 0x100: also the folder of the library, for the files that it needs itself.
    if (an_c_path(l, path, 32768)) l->module = LoadLibraryExW(path, NULL, l->is_system ? 0x800 : 0x100 | 0x800);
    DWORD why = l->module ? 0 : GetLastError();
    if (why == ERROR_BAD_EXE_FORMAT) an_c_stop(line, "The C library %s cannot be used, because it is not a 64-bit library%s", l->name, "");
    if (why == ERROR_MOD_NOT_FOUND) an_c_stop(line, "The C library %s, or another library that it needs, was not found%s", l->name, l->is_system || an_c_home ? "" : ". It must be next to the program");
    if (!l->module) an_c_stop(line, "The C library %s could not be loaded%s", l->name, "");
  }
  void *found = (void *)GetProcAddress(l->module, name);
#else
// Only the full path is used for a file of the program, so a file with the same name in another folder is never taken.
static bool an_c_path(const an_c_library *l, char *path, size_t room) {
  if (l->is_system) return snprintf(path, room, "%s", l->name) < (int)room;
  if (an_c_home) return snprintf(path, room, "%s%s", an_c_home, l->name) < (int)room;
#ifdef __APPLE__
  uint32_t size = (uint32_t)room;
  char *real = _NSGetExecutablePath(path, &size) ? NULL : realpath(path, NULL);
  bool ok = real && strlen(real) < room;
  if (ok) strcpy(path, real);
  an_system_free(real);
  if (!ok) return false;
#else
  ssize_t n = readlink("/proc/self/exe", path, room - 1);
  if (n <= 0) return false;
  path[n] = 0;
#endif
  char *last = strrchr(path, '/');
  if (!last) return false;
  size_t used = (size_t)(last + 1 - path);
  return snprintf(path + used, room - used, "%s", l->name) < (int)(room - used);
}

static void *an_c_find(an_c_library *l, const char *name, int line) {
  if (!l->module) {
    static char path[4096];
    if (an_c_path(l, path, sizeof path)) l->module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!l->module && !l->is_system && access(path, F_OK)) an_c_stop(line, "The C library %s was not found%s", l->name, an_c_home ? "" : ". It must be next to the program");
    if (!l->module) an_c_stop(line, "The C library %s could not be loaded%s. It must be made for this system, and the libraries that it needs must be there", l->name, "");
  }
  void *found = dlsym(l->module, name);
#endif
  if (!found) an_c_stop(line, "The C library %s has no function called `%s`", l->name, name);
  return found;
}

// C needs a zero after its text, so it gets a copy. NULL stays NULL.
static an_str *an_c_text(const an_str *s, int line, const char *input, const char *function) {
  if (!s) return NULL;
  if (memchr(s->data, 0, (size_t)s->len)) an_c_stop(line, "The text of `%s` has an empty letter (\\0) in it, so it cannot go to the C function `%s`", input, function);
  an_str *text = an_new_text(s->len + 1);
  memcpy(text->data, s->data, (size_t)s->len);
  text->data[s->len] = 0;
  return text;
}

static an_str *an_c_result(const char *s, bool maybe, int line, const char *function) {
  if (!s && maybe) return NULL;
  if (!s) an_c_stop(line, "The C function `%s` gave no text back. If that can happen, write its result as `string?`%s", function, "");
  if (!an_utf8_ok(s, (int64_t)strlen(s))) an_c_stop(line, "The C function `%s` gave text that is not UTF-8%s", function, "");
  return an_from_c(s);
}
#pragma GCC diagnostic pop
#endif
