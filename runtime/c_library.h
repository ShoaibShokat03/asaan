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

static _Noreturn void an_c_stop(int line, const char *message, const char *a, const char *b) {
  static char text[1200];
  snprintf(text, sizeof text, message, a, b);
  an_stop(line, text);
}

static _Noreturn void an_c_range(int line, const char *input, const char *range, const char *function) {
  static char text[400];
  snprintf(text, sizeof text, "The value of `%s` must be %s for the C function `%s`", input, range, function);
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

// ---------- Text ----------

// C needs a zero after its text, so it gets a copy, which goes away after the call. NULL stays NULL.
static const char *an_c_give(const an_str *s, an_str **kept, int *keep, int line, const char *input, const char *function) {
  if (!s) return NULL;
  if (memchr(s->data, 0, (size_t)s->len)) an_c_stop(line, "The text of `%s` has an empty letter (\\0) in it, so it cannot go to the C function `%s`", input, function);
  an_str *text = an_new_text(s->len + 1);
  memcpy(text->data, s->data, (size_t)s->len);
  text->data[s->len] = 0;
  kept[(*keep)++] = text;
  return text->data;
}

static an_str *an_c_result(const char *s, bool maybe, int line, const char *function) {
  if (!s && maybe) return NULL;
  if (!s) an_c_stop(line, "The C function `%s` gave no text back. If that can happen, write its result as `string?`%s", function, "");
  if (!an_utf8_ok(s, (int64_t)strlen(s))) an_c_stop(line, "The C function `%s` gave text that is not UTF-8%s", function, "");
  return an_from_c(s);
}

// Windows wants text in pieces of 16 bits (UTF-16). Gives how many pieces, without the zero. `to` can be NULL.
static int64_t an_c_to16(const an_str *s, uint16_t *to) {
  int64_t n = 0;
  for (int64_t i = 0; i < s->len;) {
    const unsigned char *p = (const unsigned char *)s->data + i;
    int size = p[0] < 0x80 ? 1 : p[0] < 0xE0 ? 2 : p[0] < 0xF0 ? 3 : 4;
    uint32_t letter = size == 1 ? p[0] : size == 2 ? (p[0] & 31u) << 6 | (p[1] & 63u) : size == 3 ? (p[0] & 15u) << 12 | (p[1] & 63u) << 6 | (p[2] & 63u) : (p[0] & 7u) << 18 | (p[1] & 63u) << 12 | (p[2] & 63u) << 6 | (p[3] & 63u);
    i += size;
    if (letter >= 0x10000) {
      if (to) to[n] = (uint16_t)(0xD800 + ((letter - 0x10000) >> 10)), to[n + 1] = (uint16_t)(0xDC00 + ((letter - 0x10000) & 0x3FF));
      n += 2;
    } else {
      if (to) to[n] = (uint16_t)letter;
      n++;
    }
  }
  return n;
}

// A half of a pair alone is not a letter. Windows can have one in the name of a file. It becomes U+FFFD.
static an_str *an_c_from16(const uint16_t *s, int64_t len) {
  an_str *text = NULL;
  for (int pass = 0; pass < 2; pass++) { // first only to know the size
    int64_t n = 0;
    for (int64_t i = 0; i < len; i++) {
      uint32_t letter = s[i];
      if (letter >= 0xD800 && letter < 0xDC00 && i + 1 < len && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) letter = 0x10000 + ((letter - 0xD800) << 10) + (s[++i] - 0xDC00u);
      else if (letter >= 0xD800 && letter < 0xE000) letter = 0xFFFD;
      int size = letter < 0x80 ? 1 : letter < 0x800 ? 2 : letter < 0x10000 ? 3 : 4;
      if (text) {
        char *to = text->data + n;
        if (size == 1) to[0] = (char)letter;
        else for (int k = size - 1, left = (int)letter; k >= 0; k--, left >>= 6) to[k] = (char)(k ? 0x80 | (left & 63) : (0xF00 >> size & 0xFF) | left);
      }
      n += size;
    }
    if (!text) text = an_new_text(n);
  }
  return text;
}

static const uint16_t *an_c_give16(const an_str *s, an_str **kept, int *keep, int line, const char *input, const char *function) {
  if (!s) return NULL;
  if (memchr(s->data, 0, (size_t)s->len)) an_c_stop(line, "The text of `%s` has an empty letter (\\0) in it, so it cannot go to the C function `%s`", input, function);
  int64_t len = an_c_to16(s, NULL);
  an_str *text = an_new_text((len + 1) * 2);
  an_c_to16(s, (uint16_t *)text->data);
  ((uint16_t *)text->data)[len] = 0;
  kept[(*keep)++] = text;
  return (uint16_t *)text->data;
}

static an_str *an_c_result16(const uint16_t *s, bool maybe, int line, const char *function) {
  if (!s && maybe) return NULL;
  if (!s) an_c_stop(line, "The C function `%s` gave no text back. If that can happen, write its result as `string16?`%s", function, "");
  int64_t len = 0;
  while (s[len]) len++;
  return an_c_from16(s, len);
}

// ---------- Text and bytes with a size ----------

static int64_t an_c_room(int64_t size, int line, const char *input, const char *function) {
  if (size < 0 || size > 1 << 30) an_c_stop(line, "`%s` is the size of text or bytes for the C function `%s`, so it must be from 0 to 1073741824", input, function);
  return size;
}

static an_str *an_c_empty(int64_t size) {
  an_str *s = an_new_text(size);
  memset(s->data, 0, (size_t)size);
  return s;
}

static an_str *an_c_text_in(const char *from, int64_t room, int line, const char *function) {
  const char *end = memchr(from, 0, (size_t)room);
  int64_t len = end ? end - from : room;
  if (!an_utf8_ok(from, len)) an_c_stop(line, "The C function `%s` gave text that is not UTF-8. To get it as it is, write `bytes` for `string`%s", function, "");
  an_str *s = an_new_text(len);
  memcpy(s->data, from, (size_t)len);
  return s;
}

static an_str *an_c_text16_in(const uint16_t *from, int64_t room) {
  int64_t len = 0;
  while (len < room && from[len]) len++;
  return an_c_from16(from, len);
}

static an_str *an_c_bytes(const void *from, int64_t size, int line, const char *function) {
  if (!from && size) an_c_stop(line, "The C function `%s` gave no bytes%s", function, "");
  an_str *s = an_new_text(size);
  if (size) memcpy(s->data, from, (size_t)size);
  return s;
}

// The place was already filled with zeros.
static void an_c_put(char *to, int64_t room, const an_str *s, int line, const char *field, const char *function) {
  if (s->len >= room) an_c_stop(line, "The text of `%s` is too long for the struct of the C function `%s`", field, function);
  if (memchr(s->data, 0, (size_t)s->len)) an_c_stop(line, "The text of `%s` has an empty letter (\\0) in it, so it cannot go to the C function `%s`", field, function);
  memcpy(to, s->data, (size_t)s->len);
}

static void an_c_put16(uint16_t *to, int64_t room, const an_str *s, int line, const char *field, const char *function) {
  if (an_c_to16(s, NULL) >= room) an_c_stop(line, "The text of `%s` is too long for the struct of the C function `%s`", field, function);
  if (memchr(s->data, 0, (size_t)s->len)) an_c_stop(line, "The text of `%s` has an empty letter (\\0) in it, so it cannot go to the C function `%s`", field, function);
  an_c_to16(s, to);
}

static void an_c_put_bytes(unsigned char *to, int64_t room, const an_str *s, int line, const char *field, const char *function) {
  if (s->len > room) an_c_stop(line, "The bytes of `%s` are too long for the struct of the C function `%s`", field, function);
  memcpy(to, s->data, (size_t)s->len);
}

// ---------- Lists of numbers ----------

// The numbers of CType in asaan.h
#define AN_C_NUMBERS(X) X(1, int8_t) X(2, int16_t) X(3, int32_t) X(4, int64_t) X(5, uint8_t) X(6, uint16_t) X(7, uint32_t) X(8, uint64_t)

static int64_t an_c_size(int kind) {
  static const unsigned char sizes[] = {0, 1, 2, 4, 8, 1, 2, 4, 8, 4, 8};
  return sizes[kind];
}

// The array of C was already filled with zeros.
static void an_c_put_list(void *to, int64_t room, const an_list *list, int kind, int line, const char *input, const char *function) {
  static const char *const ranges[] = {"", "from -128 to 127", "from -32768 to 32767", "from -2147483648 to 2147483647", "", "from 0 to 255", "from 0 to 65535", "from 0 to 4294967295", "0 or more"};
  if (list->len > room) an_c_stop(line, "The list of `%s` is too long for the struct of the C function `%s`", input, function);
  const int64_t *from = (const int64_t *)list->data;
  bool fits = true;
  switch (kind) {
#define AN_C_PUT(number, type) case number: for (int64_t i = 0; i < list->len; i++) ((type *)to)[i] = (type)from[i], fits &= (int64_t)(type)from[i] == from[i] && ((type)-1 < 0 || from[i] >= 0); break;
    AN_C_NUMBERS(AN_C_PUT)
#undef AN_C_PUT
    case 9: for (int64_t i = 0; i < list->len; i++) {
      double x = ((const double *)list->data)[i];
      if (x < -FLT_MAX || x > FLT_MAX) an_c_stop(line, "A value of `%s` is too big for the C function `%s`", input, function);
      ((float *)to)[i] = (float)x;
    } break;
    case 10: if (list->len) memcpy(to, list->data, (size_t)list->len * sizeof(double));
  }
  if (!fits) an_c_range(line, input, ranges[kind], function);
}

static an_str *an_c_pack(const an_list *list, int kind, int line, const char *input, const char *function) {
  an_str *s = an_c_empty(list->len * an_c_size(kind));
  an_c_put_list(s->data, list->len, list, kind, line, input, function);
  return s;
}

static an_list *an_c_list(const an_type *type, const void *from, int64_t count, int kind, int line, const char *function) {
  if (!from && count) an_c_stop(line, "The C function `%s` gave no list%s", function, "");
  an_list *list = an_new_list(type, count);
  if (!count) return list;
  list->len = count;
  int64_t *to = (int64_t *)list->data;
  double *floats = (double *)list->data;
  bool fits = true;
  switch (kind) {
#define AN_C_TAKE(number, type) case number: for (int64_t i = 0; i < count; i++) to[i] = (int64_t)((const type *)from)[i]; break;
    AN_C_NUMBERS(AN_C_TAKE)
#undef AN_C_TAKE
    case 9: for (int64_t i = 0; i < count; i++) floats[i] = ((const float *)from)[i]; break;
    case 10: memcpy(floats, from, (size_t)count * sizeof(double));
  }
  for (int64_t i = 0; kind == 8 && i < count; i++) fits &= to[i] >= 0;
  if (!fits) an_c_stop(line, "A number from the C function `%s` is too big for an int%s", function, "");
  for (int64_t i = 0; kind > 8 && i < count; i++) fits &= floats[i] >= -DBL_MAX && floats[i] <= DBL_MAX;
  if (!fits) an_c_stop(line, "The C function `%s` gave something that is not a number%s", function, "");
  return list;
}

// ---------- Handles ----------
// A handle with `closed by` closes when nothing uses it any more. The open ones are in a table, for two reasons:
// C can give the same address two times, and it must be closed one time. And when a visit of a website stops in the
// middle, its memory goes away at once, but its handles must still be closed.

typedef struct an_c_box { // the same as the class that parse_handle makes. Without `closed by`, only `address` is there
  an_head head;
  int64_t address;
  struct an_c_box *next;
  void (*shut)(void *); // NULL: closed, or another one closes it
} an_c_box;

enum { AN_C_PLACES = 1024 };
static an_c_box *an_c_open[AN_C_PLACES];
static int64_t an_c_open_count;

static an_c_box **an_c_place(int64_t address) { return &an_c_open[((uint64_t)address * 0x9E3779B97F4A7C15u) >> 54]; }

// Takes it out of the table.
static void an_c_forget(an_c_box *box) {
  for (an_c_box **b = an_c_place(box->address); *b; b = &(*b)->next)
    if (*b == box) {
      *b = box->next;
      an_c_open_count--;
      break;
    }
  box->next = NULL;
  box->shut = NULL;
}

// Nothing uses this handle any more.
static void an_c_end(an_head *h) {
  an_c_box *box = (an_c_box *)h;
  void (*shut)(void *) = box->shut;
  if (!shut) return;
  an_c_forget(box);
  shut((void *)(intptr_t)box->address);
}

#ifndef AN_NO_OWNERS
static void an_c_owner_end(an_owner *o) {
  for (int i = 0; an_c_open_count && i < AN_C_PLACES; i++)
    for (an_c_box *b = an_c_open[i]; b;)
      if (an_owner_of(b) == o) an_c_end(&b->head), b = an_c_open[i]; // the list has changed
      else b = b->next;
}
#endif

static an_head *an_c_handle(const an_type *type, size_t size, void *address, void (*shut)(void *), bool maybe, int line, const char *name, const char *function) {
  if (!address && maybe) return NULL;
  if (!address) an_c_stop(line, "The C function `%s` gave nothing back. If that can happen, write its result as `%s?`", function, name);
  int64_t number = (int64_t)(intptr_t)address;
  for (an_c_box *b = shut ? *an_c_place(number) : NULL; b; b = b->next) {
    if (b->address != number || b->shut != shut) continue;
    if (!an_owner_of(b) || an_owner_of(b) == an_now) return an_share(b);
    shut = NULL; // another visit has it open, and closes it
    break;
  }
  an_c_box *box = an_new(type, size);
  box->address = number;
  if (!shut) return &box->head;
  box->shut = shut;
  box->next = *an_c_place(number);
  *an_c_place(number) = box;
  an_c_open_count++;
#ifndef AN_NO_OWNERS
  an_on_owner_end = an_c_owner_end;
#endif
  return &box->head;
}

// The address for C. NULL stays NULL. `closes`: the handle has `closed by`, so it can be closed already
static void *an_c_address(const an_head *h, bool closes, int line, const char *name, const char *function) {
  if (!h) return NULL;
  int64_t address = ((const an_c_box *)h)->address;
  if (closes && !address) an_c_stop(line, "This `%s` is closed already, so the C function `%s` cannot use it", name, function);
  return (void *)(intptr_t)address;
}

// The program closes it itself, before nothing uses it any more.
static void *an_c_take(an_head *h, int line, const char *name, const char *function) {
  void *address = an_c_address(h, true, line, name, function);
  if (!address) return NULL;
  an_c_box *box = (an_c_box *)h;
  for (an_c_box *b = *an_c_place(box->address), *next; b; b = next) { // also one of another visit with the same address
    next = b->next;
    if (b->address == box->address && b != box && (!box->shut || b->shut == box->shut)) an_c_forget(b), b->address = 0;
  }
  if (box->shut) an_c_forget(box);
  box->address = 0;
  return address;
}

// ---------- Functions that C calls ----------

typedef struct {
  an_head *function; // of the program. NULL: the C function that got it is not running
  int line;          // of the call of the C function
  an_owner *owner;   // the visit that called it
} an_c_slot;

static an_head *an_c_call(const an_c_slot *slot, const char *input, const char *function) {
  if (!an_on_main()) an_c_stop(slot->line, "The C function `%s` called `%s` from another thread. That is not possible", function, input);
  if (!slot->function || slot->owner != an_now) an_c_stop(slot->line, "The C code called `%s` after the C function `%s` ended. That is not possible", input, function);
  return slot->function;
}
#pragma GCC diagnostic pop
#endif
