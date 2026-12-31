// Files, settings from the environment, the log, and time.
#ifndef AN_STD_H
#define AN_STD_H
#include "values.h"
#include "crypto.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Errors ----------

typedef enum { AN_STD_OK, AN_STD_BAD_INPUT, AN_STD_NOT_FOUND, AN_STD_SERVER } an_std_problem;
typedef struct { an_std_problem kind; char message[400]; } an_std_error;

// Always false. `about` can be NULL, or is put in place of the % in `message`.
static bool an_std_fail(an_std_error *e, an_std_problem kind, const char *message, const an_str *about) {
  const char *mark = about ? strchr(message, '%') : NULL;
  int64_t n = about ? about->len : 0;
  if (n > 200) n = 200;
  while (n && !an_utf8_ok(about->data, n)) n--;
  e->kind = kind;
  if (mark) snprintf(e->message, sizeof e->message, "%.*s%.*s%s", (int)(mark - message), message, (int)n, about->data, mark + 1);
  else snprintf(e->message, sizeof e->message, "%s", message);
  for (char *p = e->message; *p; p++) if ((unsigned char)*p < 32 || *p == 127) *p = ' ';
  return false;
}
#define AN_STD_NO_MEMORY "There is not enough memory"

// ---------- File names ----------

#ifndef _WIN32
#include "posix_files.h"
#else
#define AN_PATH_MOST 32000              // letters in a whole path, as Windows allows
#define AN_FILE_MOST ((int64_t)256 << 20) // bytes in one file that is read or written as a whole

// Names such as CON and COM1 are devices in every folder, also with something like .txt after them.
static bool an_file_device(const wchar_t *name, size_t len) {
  static const wchar_t *const names[] = {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$", L"COM", L"LPT"};
  size_t n = 0;
  while (n < len && name[n] != '.') n++;
  while (n && name[n - 1] == ' ') n--;
  for (int i = 0; i < 8; i++) {
    size_t m = wcslen(names[i]);
    if (n < m || _wcsnicmp(name, names[i], m)) continue;
    if (i < 6 ? n == m : n == m + 1 && ((name[m] >= '0' && name[m] <= '9') || name[m] == 0xB9 || name[m] == 0xB2 || name[m] == 0xB3)) return true;
  }
  return false;
}

// Changes text to the letters of Windows, and checks every part of the name. `inside`: it must stay in a
// folder, so it cannot start at a disk or go up. Gives memory to free, or NULL.
static wchar_t *an_file_name(const an_str *path, bool inside, an_std_error *e) {
  static const char wrong[] = "The file name `%` is not correct";
  if (path->len < 1 || path->len > AN_PATH_MOST) return an_std_fail(e, AN_STD_BAD_INPUT, "The file name is empty or too long", NULL), NULL;
  wchar_t *w = AN_SYS(malloc(((size_t)path->len + 1) * sizeof *w), NULL);
  if (!w) return an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL), NULL;
  int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path->data, (int)path->len, w, (int)path->len);
  bool ok = len > 0;
  for (int i = 0; ok && i < len; i++) {
    if (w[i] == '/') w[i] = '\\';
    ok = w[i] >= 32 && w[i] != 127 && !wcschr(L"<>\"|?*", w[i]);
    // A colon anywhere else opens a hidden second part of a file.
    if (w[i] == ':') ok = !inside && i == 1 && ((w[0] | 32) >= 'a' && (w[0] | 32) <= 'z') && len > 2 && (w[2] == '\\' || w[2] == '/');
  }
  int start = 0;
  if (ok && !inside) {
    if (len > 1 && w[0] == '\\' && w[1] == '\\') ok = false; // other computers and devices
    else if (len > 2 && w[1] == ':') start = 3;
    else if (w[0] == '\\') start = 1;
  }
  bool only_dot = len == 1 && w[0] == '.';
  for (int at = start; ok && at < len;) {
    int end = at;
    while (end < len && w[end] != '\\') end++;
    int n = end - at;
    bool dots = (n == 1 && w[at] == '.') || (n == 2 && w[at] == '.' && w[at + 1] == '.');
    if (dots) ok = !inside || only_dot;
    else ok = n && w[end - 1] != '.' && w[end - 1] != ' ' && !an_file_device(w + at, (size_t)n); // Windows would quietly remove these
    if (inside && end == len - 1) ok = false; // ends with a slash
    at = end + 1;
  }
  if (!ok) {
    free(w);
    return an_std_fail(e, AN_STD_BAD_INPUT, wrong, path), NULL;
  }
  w[len] = 0;
  return w;
}

// The full path in the form that Windows uses as it is, also when it is very long.
static wchar_t *an_file_full(const wchar_t *name, an_std_error *e) {
  DWORD need = AN_SYS(GetFullPathNameW(name, 0, NULL, NULL), 0);
  wchar_t *full = need && need < AN_PATH_MOST ? AN_SYS(malloc((need + 8) * sizeof *full), NULL) : NULL, *out = full;
  DWORD n = full ? GetFullPathNameW(name, need, full + 7, NULL) : 0;
  if (!n || n >= need) {
    free(full);
    return an_std_fail(e, AN_STD_SERVER, "The full path of a file could not be found", NULL), NULL;
  }
  bool shared = full[7] == '\\' && full[8] == '\\'; // the current folder can be on another computer
  const wchar_t *front = shared ? L"\\\\?\\UNC" : L"\\\\?\\";
  size_t f = wcslen(front), skip = shared ? 8 : 7;
  memmove(out + f, full + skip, (n + 8 - skip) * sizeof *full);
  memcpy(out, front, f * sizeof *front);
  size_t len = wcslen(out);
  if (len > 7 && out[len - 1] == '\\') out[len - 1] = 0; // but a disk keeps its slash
  return out;
}

// ---------- Work with files, on another thread: plain bytes only ----------

typedef enum { AN_FILE_READ, AN_FILE_WRITE, AN_FILE_APPEND, AN_FILE_EXISTS, AN_FILE_LIST, AN_FILE_REMOVE, AN_FILE_MAKE, AN_FILE_PART, AN_FILE_NEW } an_file_what; // the last two: see disk.h
typedef enum { AN_FILE_GOOD, AN_FILE_WINDOWS, AN_FILE_OUTSIDE, AN_FILE_IS_FOLDER, AN_FILE_IS_FILE, AN_FILE_TOO_BIG, AN_FILE_MEMORY } an_file_result;

typedef struct { HANDLE folder, file; wchar_t *target, *temp; } an_file_new; // `temp` is inside the memory of `target`

typedef struct {
  an_file_what what;
  wchar_t *path, *base; // base may be NULL
  char *data;           // to write, or what was read; for a list: names, each with a zero after it
  int64_t len;
  an_file_result result;
  DWORD code;           // the error of Windows
  int64_t from, size, whole, time; // for AN_FILE_PART
  char *room;
  an_file_new made;
} an_file_job;

static void an_file_job_free(void *data) {
  an_file_job *j = data;
  free(j->path);
  free(j->base);
  free(j->data);
  free(j);
}

static bool an_file_bad(an_file_job *j, an_file_result result) {
  j->code = GetLastError();
  j->result = result;
  return false;
}

// The real place of an open file or folder, after following all links. Free it.
static wchar_t *an_file_real(HANDLE h) {
  DWORD need = AN_SYS(GetFinalPathNameByHandleW(h, NULL, 0, 0), 0);
  wchar_t *w = need ? AN_SYS(malloc((need + 1) * sizeof *w), NULL) : NULL;
  DWORD n = w ? GetFinalPathNameByHandleW(h, w, need + 1, 0) : 0;
  if (n && n <= need) return w;
  free(w);
  return NULL;
}

static HANDLE an_file_open_folder(const wchar_t *path) {
  // Others may not rename or remove the folder while it is open.
  return AN_SYS(CreateFileW(path, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL), INVALID_HANDLE_VALUE);
}

// Is this open file or folder really inside the base folder? A link in the folder could point elsewhere.
static bool an_file_inside(an_file_job *j, const wchar_t *real) {
  if (!j->base) return true;
  HANDLE h = an_file_open_folder(j->base);
  if (h == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
  wchar_t *base = an_file_real(h);
  bool known = base != NULL;
  if (!known) an_file_bad(j, AN_FILE_WINDOWS);
  size_t n = base ? wcslen(base) : 0;
  if (n && base[n - 1] == '\\') n--;
  bool ok = known && !wcsncmp(real, base, n) && (!real[n] || real[n] == '\\');
  free(base);
  CloseHandle(h);
  return ok || (known && an_file_bad(j, AN_FILE_OUTSIDE));
}

static bool an_file_check(an_file_job *j, HANDLE h) {
  if (!j->base) return true;
  wchar_t *real = an_file_real(h);
  bool ok = real ? an_file_inside(j, real) : an_file_bad(j, AN_FILE_WINDOWS);
  free(real);
  return ok;
}

static bool an_file_is_folder(const wchar_t *path) {
  DWORD a = GetFileAttributesW(path);
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool an_file_failed_open(an_file_job *j) {
  DWORD code = GetLastError();
  if (code == ERROR_ACCESS_DENIED && an_file_is_folder(j->path)) return an_file_bad(j, AN_FILE_IS_FOLDER);
  SetLastError(code);
  return an_file_bad(j, AN_FILE_WINDOWS);
}

static bool an_file_do_read(an_file_job *j) {
  HANDLE h = AN_SYS(CreateFileW(j->path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL), INVALID_HANDLE_VALUE);
  if (h == INVALID_HANDLE_VALUE) return an_file_failed_open(j);
  LARGE_INTEGER size = {0};
  bool ok = an_file_check(j, h);
  if (ok && !AN_SYS(GetFileSizeEx(h, &size), 0)) ok = an_file_bad(j, AN_FILE_WINDOWS);
  if (ok && size.QuadPart > AN_FILE_MOST) ok = an_file_bad(j, AN_FILE_TOO_BIG);
  if (ok && !(j->data = AN_SYS(malloc((size_t)size.QuadPart + 1), NULL))) j->len = size.QuadPart, ok = an_file_bad(j, AN_FILE_MEMORY);
  while (ok && j->len < size.QuadPart) {
    int64_t left = size.QuadPart - j->len;
    DWORD got = 0;
    if (!AN_SYS(ReadFile(h, j->data + j->len, left > 1 << 20 ? 1 << 20 : (DWORD)left, &got, NULL), 0)) ok = an_file_bad(j, AN_FILE_WINDOWS);
    if (!got) break; // someone made it shorter
    j->len += got;
  }
  CloseHandle(h);
  return ok;
}

static bool an_file_put(an_file_job *j, HANDLE h, const char *data, int64_t len) {
  for (int64_t at = 0; at < len;) {
    DWORD put = 0, n = len - at > 1 << 20 ? 1 << 20 : (DWORD)(len - at);
    if (!AN_SYS(WriteFile(h, data + at, n, &put, NULL), 0) || !put) return an_file_bad(j, AN_FILE_WINDOWS);
    at += put;
  }
  return true;
}
static bool an_file_keep(an_file_job *j, HANDLE h) { return AN_SYS(FlushFileBuffers(h), 0) || an_file_bad(j, AN_FILE_WINDOWS); } // really on the disk

static bool an_file_busy(DWORD code) { return code == ERROR_SHARING_VIOLATION || code == ERROR_ACCESS_DENIED || code == ERROR_LOCK_VIOLATION; }

// A new file is written next to the old one, and then put in its place in one step. So other
// programs, and a computer that loses its power, see the old file or the new one, never a half.
// After this, an_file_new_end must always be called.
static bool an_file_new_open(an_file_job *j) {
  an_file_new *n = &j->made;
  wchar_t *name = wcsrchr(j->path, '\\');
  if (!name || !name[1]) return an_file_bad(j, AN_FILE_IS_FOLDER);
  *name++ = 0;
  if (name - j->path == 7) memmove(name + 1, name, (wcslen(name) + 1) * sizeof *name), *name++ = 0, j->path[6] = '\\'; // a disk needs its slash: \\?\C:\ .
  HANDLE folder = an_file_open_folder(j->path);
  if (folder == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
  n->folder = folder;
  wchar_t *real = an_file_real(folder);
  bool ok = real ? an_file_inside(j, real) : an_file_bad(j, AN_FILE_WINDOWS);
  unsigned char random[8];
  if (ok) {
    size_t room = wcslen(real) + wcslen(name) + 40, len = wcslen(real);
    if (len && real[len - 1] == '\\') real[len - 1] = 0;
    n->target = AN_SYS(malloc(room * 2 * sizeof *n->target), NULL);
    if (!n->target) ok = an_file_bad(j, AN_FILE_MEMORY);
    else if (!an_random(random, sizeof random)) ok = an_file_bad(j, AN_FILE_WINDOWS);
    else {
      uint64_t number;
      memcpy(&number, random, sizeof number);
      n->temp = n->target + room;
      _snwprintf(n->target, room, L"%ls\\%ls", real, name);
      _snwprintf(n->temp, room, L"%ls\\.asaan-%016llx.tmp", real, (unsigned long long)number);
    }
  }
  free(real);
  if (ok) {
    DWORD a = GetFileAttributesW(n->target);
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) ok = an_file_bad(j, AN_FILE_IS_FOLDER);
    else if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY)) SetLastError(ERROR_ACCESS_DENIED), ok = an_file_bad(j, AN_FILE_WINDOWS);
  }
  if (!ok) return false;
  HANDLE h = AN_SYS(CreateFileW(n->temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL), INVALID_HANDLE_VALUE);
  if (h == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
  n->file = h;
  return true;
}

// Puts the new file in its place, or removes it when something went wrong.
static bool an_file_new_end(an_file_job *j, bool ok) {
  an_file_new *n = &j->made;
  if (n->file) {
    ok = ok && an_file_keep(j, n->file);
    if (!CloseHandle(n->file) && ok) ok = an_file_bad(j, AN_FILE_WINDOWS);
    bool moved = false;
    // A virus scanner or a reader can hold the old file for a moment.
    for (int i = 0; ok && !moved && i < 20; i++) {
      if (i) Sleep(25);
      moved = AN_SYS(MoveFileExW(n->temp, n->target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH), 0);
      if (!moved && !an_file_busy(GetLastError())) break;
    }
    if (ok && !moved) ok = an_file_bad(j, AN_FILE_WINDOWS);
    if (!ok) DeleteFileW(n->temp);
  } else ok = false;
  if (n->folder) CloseHandle(n->folder);
  free(n->target);
  *n = (an_file_new){0};
  return ok;
}

static bool an_file_do_write(an_file_job *j) { return an_file_new_end(j, an_file_new_open(j) && an_file_put(j, j->made.file, j->data, j->len)); }

// One part of a file, into j->room. With size 0 only its whole size and its time.
static bool an_file_do_part(an_file_job *j) {
  HANDLE h = AN_SYS(CreateFileW(j->path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL), INVALID_HANDLE_VALUE);
  if (h == INVALID_HANDLE_VALUE) return an_file_failed_open(j);
  BY_HANDLE_FILE_INFORMATION info;
  LARGE_INTEGER from = {.QuadPart = j->from};
  bool ok = an_file_check(j, h);
  if (ok && !AN_SYS(GetFileInformationByHandle(h, &info), 0)) ok = an_file_bad(j, AN_FILE_WINDOWS);
  if (ok) j->whole = (int64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow, j->time = (int64_t)info.ftLastWriteTime.dwHighDateTime << 32 | info.ftLastWriteTime.dwLowDateTime;
  if (ok && j->size && !AN_SYS(SetFilePointerEx(h, from, NULL, FILE_BEGIN), 0)) ok = an_file_bad(j, AN_FILE_WINDOWS);
  while (ok && j->len < j->size) {
    int64_t left = j->size - j->len;
    DWORD got = 0;
    if (!AN_SYS(ReadFile(h, j->room + j->len, left > 1 << 20 ? 1 << 20 : (DWORD)left, &got, NULL), 0)) ok = an_file_bad(j, AN_FILE_WINDOWS);
    if (!got) break; // someone made it shorter
    j->len += got;
  }
  CloseHandle(h);
  return ok;
}

// Adds to the end. If something goes wrong, the file gets its old length again. Only when the
// computer itself stops at that moment, a part can stay.
static bool an_file_do_append(an_file_job *j) {
  HANDLE h = INVALID_HANDLE_VALUE;
  bool made = false;
  for (int i = 0; i < 40; i++) { // others that add to this file must wait for their turn
    if (i) Sleep(25);
    h = AN_SYS(CreateFileW(j->path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL), INVALID_HANDLE_VALUE);
    if (h != INVALID_HANDLE_VALUE) break;
    if (GetLastError() == ERROR_FILE_NOT_FOUND) {
      if (j->base) {
        // The folder must be the real one before anything is made in it.
        wchar_t *name = wcsrchr(j->path, '\\'), first = name[1];
        name[1] = 0;
        HANDLE folder = an_file_open_folder(j->path);
        name[1] = first;
        if (folder == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
        bool ok = an_file_check(j, folder);
        if (ok) h = AN_SYS(CreateFileW(j->path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL), INVALID_HANDLE_VALUE);
        DWORD code = GetLastError();
        CloseHandle(folder);
        SetLastError(code);
        if (!ok) return false;
      } else h = AN_SYS(CreateFileW(j->path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL), INVALID_HANDLE_VALUE);
      made = h != INVALID_HANDLE_VALUE;
      if (made) break;
      if (GetLastError() == ERROR_FILE_EXISTS) continue; // someone else was first, or it is a link to nowhere
    }
    if (GetLastError() != ERROR_SHARING_VIOLATION) break;
  }
  if (h == INVALID_HANDLE_VALUE) return an_file_failed_open(j);
  LARGE_INTEGER end = {0};
  bool ok = made || an_file_check(j, h);
  if (ok && !AN_SYS(SetFilePointerEx(h, end, &end, FILE_END), 0)) ok = an_file_bad(j, AN_FILE_WINDOWS);
  if (ok && !(an_file_put(j, h, j->data, j->len) && an_file_keep(j, h))) {
    ok = false;
    if (SetFilePointerEx(h, end, NULL, FILE_BEGIN)) SetEndOfFile(h);
  }
  CloseHandle(h);
  return ok;
}

static bool an_file_do_exists(an_file_job *j) {
  HANDLE h = AN_SYS(CreateFileW(j->path, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL), INVALID_HANDLE_VALUE);
  if (h == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
  bool ok = an_file_check(j, h);
  CloseHandle(h);
  return ok;
}

static bool an_file_do_list(an_file_job *j) {
  HANDLE folder = an_file_open_folder(j->path), find = INVALID_HANDLE_VALUE;
  if (folder == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
  wchar_t *real = an_file_real(folder);
  bool ok = real ? an_file_inside(j, real) : an_file_bad(j, AN_FILE_WINDOWS);
  if (ok && !an_file_is_folder(real)) SetLastError(ERROR_DIRECTORY), ok = an_file_bad(j, AN_FILE_WINDOWS);
  an_bytes names = {0};
  WIN32_FIND_DATAW *d = NULL;
  wchar_t *all = NULL;
  if (ok) {
    size_t n = wcslen(real);
    all = AN_SYS(malloc((n + 3) * sizeof *all), NULL);
    d = AN_SYS(malloc(sizeof *d), NULL);
    if (!all || !d) ok = an_file_bad(j, AN_FILE_MEMORY);
    else _snwprintf(all, n + 3, n && real[n - 1] == '\\' ? L"%ls*" : L"%ls\\*", real);
  }
  if (ok) {
    find = AN_SYS(FindFirstFileExW(all, FindExInfoBasic, d, FindExSearchNameMatch, NULL, 0), INVALID_HANDLE_VALUE);
    if (find == INVALID_HANDLE_VALUE) ok = GetLastError() == ERROR_FILE_NOT_FOUND || an_file_bad(j, AN_FILE_WINDOWS); // an empty disk
  }
  while (find != INVALID_HANDLE_VALUE && ok) {
    const wchar_t *w = d->cFileName;
    if (wcscmp(w, L".") && wcscmp(w, L"..") && wcsncmp(w, L".asaan-", 7)) { // those are files that are being written now
      char b[MAX_PATH * 3 + 1];
      int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, NULL, NULL);
      if (n > 0 && AN_SYS(true, false)) an_grow_add(&names, b, n);
      else names.failed = true;
      if (names.failed) ok = an_file_bad(j, AN_FILE_MEMORY);
      else if (names.len > 64 << 20) ok = an_file_bad(j, AN_FILE_TOO_BIG);
    }
    if (ok && !AN_SYS(FindNextFileW(find, d), 0)) {
      if (GetLastError() != ERROR_NO_MORE_FILES) ok = an_file_bad(j, AN_FILE_WINDOWS);
      break;
    }
  }
  if (find != INVALID_HANDLE_VALUE) FindClose(find);
  free(d);
  free(all);
  free(real);
  CloseHandle(folder);
  j->data = names.data;
  j->len = names.len;
  return ok;
}

// Removes one file. A link is removed itself, never the file that it leads to. Never a folder.
static bool an_file_do_remove(an_file_job *j) {
  HANDLE h = CreateFileW(j->path, DELETE | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, NULL);
  if (h == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
  BY_HANDLE_FILE_INFORMATION info;
  FILE_DISPOSITION_INFO gone = {TRUE};
  bool ok = an_file_check(j, h);
  if (ok && !GetFileInformationByHandle(h, &info)) ok = an_file_bad(j, AN_FILE_WINDOWS);
  if (ok && (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ok = an_file_bad(j, AN_FILE_IS_FOLDER);
  if (ok && !SetFileInformationByHandle(h, FileDispositionInfo, &gone, sizeof gone)) ok = an_file_bad(j, AN_FILE_WINDOWS);
  CloseHandle(h);
  return ok;
}

// Makes one folder, in a folder that exists. It is fine when it is already there.
static bool an_file_do_make(an_file_job *j) {
  if (an_file_is_folder(j->path)) {
    HANDLE h = an_file_open_folder(j->path);
    if (h == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
    bool inside = an_file_check(j, h);
    CloseHandle(h);
    return inside;
  }
  wchar_t *name = wcsrchr(j->path, '\\'), first = name ? name[1] : 0;
  if (!first) return SetLastError(ERROR_PATH_NOT_FOUND), an_file_bad(j, AN_FILE_WINDOWS);
  name[1] = 0;
  HANDLE folder = an_file_open_folder(j->path); // it cannot be replaced by a link while it is open
  name[1] = first;
  if (folder == INVALID_HANDLE_VALUE) return an_file_bad(j, AN_FILE_WINDOWS);
  bool ok = an_file_check(j, folder);
  if (ok && !CreateDirectoryW(j->path, NULL)) {
    DWORD code = GetLastError();
    bool there = code == ERROR_ALREADY_EXISTS && an_file_is_folder(j->path); // someone else was first
    SetLastError(code);
    if (!there) ok = an_file_bad(j, code == ERROR_ALREADY_EXISTS ? AN_FILE_IS_FILE : AN_FILE_WINDOWS);
  }
  CloseHandle(folder);
  return ok;
}

static void an_file_work(void *data) {
  an_file_job *j = data;
  switch (j->what) {
    case AN_FILE_READ: an_file_do_read(j); break;
    case AN_FILE_WRITE: an_file_do_write(j); break;
    case AN_FILE_APPEND: an_file_do_append(j); break;
    case AN_FILE_EXISTS: an_file_do_exists(j); break;
    case AN_FILE_LIST: an_file_do_list(j); break;
    case AN_FILE_REMOVE: an_file_do_remove(j); break;
    case AN_FILE_MAKE: an_file_do_make(j); break;
    case AN_FILE_PART: an_file_do_part(j); break;
    case AN_FILE_NEW: an_file_new_open(j); break;
  }
}
#endif

// ---------- Files, as the program sees them ----------

// A job with its paths, or NULL. `base` may be NULL: then `path` can be anywhere on
// this computer. With a base folder, a path from a visitor is safe: it can only be inside.
static an_file_job *an_file_job_new(an_file_what what, const an_str *path, const an_str *base, const an_str *data, an_std_error *e) {
  if (data && data->len > AN_FILE_MOST) return an_std_fail(e, AN_STD_BAD_INPUT, "This is too big for the file `%`", path), NULL;
  an_file_job *j = AN_SYS(calloc(1, sizeof *j), NULL);
  if (!j) return an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL), NULL;
  j->what = what;
#ifdef AN_FAKES
  an_str *inside = NULL; // `base` in the folder of this test. A path with .. or a disk is refused then
  if (an_fake_folder && base && !(base->len == 1 && *base->data == '.')) {
    an_buf b = {0};
    if (base->len && (*base->data == '/' || *base->data == '\\' || memchr(base->data, ':', (size_t)base->len) || strstr(base->data, ".."))) an_stop(0, "With `fake files`, a folder must be inside the folder of the test");
    an_put(&b, an_fake_folder->data, an_fake_folder->len), an_put_c(&b, "/"), an_put(&b, base->data, base->len);
    base = inside = an_buf_text(&b);
  } else if (an_fake_folder) base = an_fake_folder;
#endif
#ifndef _WIN32
  bool ok = an_file_paths(j, path, base, e);
#else
  wchar_t *name = an_file_name(path, base != NULL, e), *folder = NULL;
  bool ok = name != NULL;
  if (ok && base) {
    folder = an_file_name(base, false, e);
    ok = folder && (j->base = an_file_full(folder, e));
    bool here = name[0] == '.' && !name[1];
    if (ok && here && what != AN_FILE_LIST && what != AN_FILE_EXISTS) ok = an_std_fail(e, AN_STD_BAD_INPUT, "The file name `%` is not correct", path);
    if (ok) {
      size_t room = wcslen(j->base) + wcslen(name) + 2;
      j->path = AN_SYS(malloc(room * sizeof *j->path), NULL);
      if (!j->path) ok = an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL);
      else _snwprintf(j->path, room, here ? L"%ls" : j->base[wcslen(j->base) - 1] == '\\' ? L"%ls%ls" : L"%ls\\%ls", j->base, name);
    }
  } else if (ok) ok = (j->path = an_file_full(name, e)) != NULL;
  free(name);
  free(folder);
#endif
#ifdef AN_FAKES
  if (inside) an_release(inside);
#endif
  if (ok && data) {
    j->data = AN_SYS(malloc((size_t)data->len + 1), NULL);
    if (!j->data) ok = an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL);
    else memcpy(j->data, data->data, (size_t)(j->len = data->len));
  }
  if (ok) return j;
  an_file_job_free(j);
  return NULL;
}

// Does the work, and gives the finished job, or NULL.
static an_file_job *an_file_job_run(an_file_job *j, an_std_error *e) {
  bool ok = j != NULL;
  (void)e;
#ifdef AN_TASK_H
  // A cancelled task does not come back from the wait, and the worker's memory has no other owner.
  an_end *end = ok && an_task_now ? an_on_end(an_file_job_free, j) : NULL;
  if (ok && an_task_now && !end) ok = an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL);
#endif
  if (ok) AN_OFF_THREAD(an_file_work, j);
#ifdef AN_TASK_H
  if (end) an_end_done(end, false);
  if (ok) an_adopt(j->data); // made by the worker
#endif
  if (ok) return j;
  if (j) an_file_job_free(j);
  return NULL;
}
static an_file_job *an_file_run(an_file_what what, const an_str *path, const an_str *base, const an_str *data, an_std_error *e) { return an_file_job_run(an_file_job_new(what, path, base, data, e), e); }

// True when the work was done. Frees the job after an error.
static bool an_file_ok(an_file_job *j, const an_str *path, an_std_error *e) {
  if (!j) return false;
  if (j->result == AN_FILE_GOOD) return true;
  DWORD code = j->code;
  bool list = j->what == AN_FILE_LIST, missing = code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND;
  char text[120];
  const char *m = "The file `%` could not be used. There may be a problem with the disk";
  an_std_problem kind = AN_STD_SERVER;
  if (j->result == AN_FILE_OUTSIDE) m = "The file name `%` is not correct", kind = AN_STD_BAD_INPUT;
  else if (j->result == AN_FILE_IS_FOLDER) m = "`%` is a folder, not a file";
  else if (j->result == AN_FILE_IS_FILE) m = "`%` is a file, not a folder";
  else if (j->result == AN_FILE_TOO_BIG) m = list ? "The folder `%` has too many files" : "The file `%` is too big. The limit is 256 MB";
  else if (j->result == AN_FILE_MEMORY && j->what == AN_FILE_READ && j->len >= 1 << 20) {
    char need[24], left[24];
    an_memory_words(need, (uint64_t)j->len), an_memory_words(left, an_memory_left());
    if (*an_memory_most) snprintf(text, sizeof text, "The file `%%` has %s, and this program may use only %s of memory", need, an_memory_most);
    else snprintf(text, sizeof text, "The file `%%` has %s, and only %s of memory is free", need, left);
    m = text;
  } else if (j->result == AN_FILE_MEMORY) m = AN_STD_NO_MEMORY;
  else if (missing && j->what == AN_FILE_MAKE) m = "The place for the folder `%` was not found", kind = AN_STD_NOT_FOUND;
  else if (missing && (j->what == AN_FILE_WRITE || j->what == AN_FILE_APPEND || j->what == AN_FILE_NEW)) m = "The folder for the file `%` was not found", kind = AN_STD_NOT_FOUND;
  else if (missing) m = list ? "The folder `%` was not found" : "The file `%` was not found", kind = AN_STD_NOT_FOUND;
  else if (code == ERROR_DIRECTORY || code == ERROR_INVALID_NAME) m = list ? "`%` is not a folder" : "The file name `%` is not correct";
  else if (code == ERROR_ACCESS_DENIED) m = "This program is not allowed to use `%`";
  else if (code == ERROR_SHARING_VIOLATION || code == ERROR_LOCK_VIOLATION) m = "Another program is using the file `%`";
  else if (code == ERROR_DISK_FULL || code == ERROR_HANDLE_DISK_FULL) m = "The disk is full, so the file `%` could not be saved";
  an_std_fail(e, kind, m, path);
  an_file_job_free(j);
  return false;
}

// With `text`, the file must be UTF-8. The mark that some programs put at its start is left out.
static bool an_file_read(const an_str *path, const an_str *base, bool text, an_str **out, an_std_error *e) {
  an_file_job *j = an_file_run(AN_FILE_READ, path, base, NULL, e);
  if (!an_file_ok(j, path, e)) return false;
  int64_t skip = text && j->len >= 3 && !memcmp(j->data, "\xEF\xBB\xBF", 3) ? 3 : 0;
  bool ok = !text || an_utf8_ok(j->data + skip, j->len - skip) || an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` is not UTF-8 text", path);
  if (ok) {
    *out = an_new_text(j->len - skip);
    memcpy((*out)->data, j->data + skip, (size_t)(j->len - skip));
  }
  an_file_job_free(j);
  return ok;
}

static bool an_file_save(an_file_what what, const an_str *path, const an_str *base, const an_str *data, an_std_error *e) {
  an_file_job *j = an_file_run(what, path, base, data, e);
  if (!an_file_ok(j, path, e)) return false;
  an_file_job_free(j);
  return true;
}
static bool an_file_write(const an_str *path, const an_str *base, const an_str *data, an_std_error *e) { return an_file_save(AN_FILE_WRITE, path, base, data, e); }
static bool an_file_append(const an_str *path, const an_str *base, const an_str *data, an_std_error *e) { return an_file_save(AN_FILE_APPEND, path, base, data, e); }

// Files and folders. A name that is not allowed does not exist.
static bool an_file_exists(const an_str *path, const an_str *base) {
  an_std_error e;
  an_file_job *j = an_file_run(AN_FILE_EXISTS, path, base, NULL, &e);
  if (!j) return false;
  bool yes = j->result == AN_FILE_GOOD || (!j->base && j->result == AN_FILE_WINDOWS && an_file_busy(j->code)); // it is there, but closed for us
  an_file_job_free(j);
  return yes;
}

typedef struct { an_str **items; int64_t count; } an_names;

static void an_names_free(an_names *n) {
  for (int64_t i = 0; i < n->count; i++) an_release(n->items[i]);
  free(n->items);
  *n = (an_names){0};
}

static int an_names_compare(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

// The names in a folder, without the folder itself, sorted by their letters' numbers. Not the folders inside those.
static bool an_file_list(const an_str *path, const an_str *base, an_names *out, an_std_error *e) {
  *out = (an_names){0};
  an_file_job *j = an_file_run(AN_FILE_LIST, path, base, NULL, e);
  if (!an_file_ok(j, path, e)) return false;
  int64_t count = 0, k = 0;
  for (int64_t i = 0; i < j->len; i++) count += !j->data[i];
  const char **sorted = AN_SYS(malloc((size_t)(count + 1) * sizeof *sorted), NULL);
  out->items = AN_SYS(malloc((size_t)(count + 1) * sizeof *out->items), NULL);
  bool ok = (sorted && out->items) || an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL);
  if (ok) {
    for (int64_t i = 0; i < j->len; i += (int64_t)strlen(j->data + i) + 1) sorted[k++] = j->data + i;
    qsort(sorted, (size_t)count, sizeof *sorted, an_names_compare);
    for (k = 0; k < count; k++) out->items[k] = an_from_c(sorted[k]);
    out->count = count;
  } else an_names_free(out);
  free(sorted);
  an_file_job_free(j);
  return ok;
}

// ---------- file.read and others, as the compiler calls them ----------

// While a visitor is served, a path can come from that visitor. Then it stays in the folder where
// the program runs, and these files in it cannot be used: names that start with a dot, such as
// .env, and code, programs and databases. `~` is refused because Windows gives files a second, short name.
static bool an_visitor_file_ok(const an_str *path) {
  static const char *const closed[] = {"an", "db", "db-wal", "db-shm", "db-journal", "sqlite", "sqlite3", "exe", "dll", "com", "scr", "bat", "cmd", "ps1", "vbs", "lnk"
#ifndef _WIN32
    , "so", "dylib", "sh"
#endif
  };
  const char *p = path->data, *end = p + path->len;
  while (p < end) {
    const char *part = p, *dot = NULL;
    for (; p < end && *p != '/' && *p != '\\'; p++) {
      if (*p == '~') return false;
      if (*p == '.') dot = p;
    }
    if (*part == '.' && p - part > 1) return false;
    for (size_t i = 0; dot && i < sizeof closed / sizeof *closed; i++) {
      size_t n = strlen(closed[i]);
      if ((size_t)(p - dot - 1) == n && !_strnicmp(dot + 1, closed[i], n)) return false;
    }
    p++;
  }
  return true;
}

static an_str an_here = {-1, 1, "."};
static const an_str *an_base(void) { return an_visiting ? &an_here : NULL; }

static bool an_path_ok(const an_str *path, an_std_error *e) {
  return !an_visiting || an_visitor_file_ok(path) || an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` cannot be used while serving a visitor", path);
}

static void an_std_failed(const an_std_error *e, int line) { an_fail_as(e->kind == AN_STD_BAD_INPUT ? "badInput" : "server", an_from_c(e->message), line); }

static an_str *an_std_read(const an_str *path, int line) {
  an_std_error e;
  an_str *text = NULL;
  if (an_path_ok(path, &e) && an_file_read(path, an_base(), true, &text, &e)) return text;
  an_std_failed(&e, line);
  return NULL;
}

static an_str *an_std_read_bytes(const an_str *path, int line) {
  an_std_error e;
  an_str *bytes = NULL;
  if (an_path_ok(path, &e) && an_file_read(path, an_base(), false, &bytes, &e)) return bytes;
  an_std_failed(&e, line);
  return NULL;
}

static void an_std_save(an_file_what what, const an_str *path, const an_str *text, int line) {
  an_std_error e;
  if (!an_path_ok(path, &e) || !an_file_save(what, path, an_base(), text, &e)) an_std_failed(&e, line);
}
static void an_std_write(const an_str *path, const an_str *text, int line) { an_std_save(AN_FILE_WRITE, path, text, line); }
static void an_std_append(const an_str *path, const an_str *text, int line) { an_std_save(AN_FILE_APPEND, path, text, line); }
static void an_std_remove(const an_str *path, int line) { an_std_save(AN_FILE_REMOVE, path, NULL, line); }

static bool an_std_exists(const an_str *path) {
  an_std_error e;
  return an_path_ok(path, &e) && an_file_exists(path, an_base());
}

static an_list *an_std_list(const an_type *type, const an_str *path, int line) {
  an_std_error e;
  an_names names;
  if (!an_path_ok(path, &e) || !an_file_list(path, an_base(), &names, &e)) return an_std_failed(&e, line), NULL;
  an_list *l = an_list_of(type, names.count, names.items); // takes over the names
  free(names.items);
  return l;
}

// Also makes the folders on the way to it.
static void an_std_make_folder(const an_str *path, int line) {
  an_std_error e;
  bool ok = an_path_ok(path, &e) && (path->len || an_std_fail(&e, AN_STD_BAD_INPUT, "The file name is empty or too long", NULL));
  for (int64_t i = 1; ok && i <= path->len; i++) {
    bool end = i == path->len, slash = !end && (path->data[i] == '/' || path->data[i] == '\\');
    if (!end && (!slash || strchr("/\\:", path->data[i - 1]))) continue;
    an_str *part = an_new_text(i);
    memcpy(part->data, path->data, (size_t)i);
    ok = an_file_save(AN_FILE_MAKE, part, an_base(), NULL, &e);
    an_release(part);
  }
  if (!ok) an_std_failed(&e, line);
}

// ---------- Settings: env and the .env file ----------

typedef struct { an_str *name, *value; } an_setting;
typedef struct { an_setting *items; int count, room; } an_settings;
static an_settings an_env_file; // from the .env file

static void an_settings_free(an_settings *s) {
  for (int i = 0; i < s->count; i++) {
    an_release(s->items[i].name);
    an_wipe(s->items[i].value->data, (size_t)s->items[i].value->len);
    an_release(s->items[i].value);
  }
  free(s->items);
  *s = (an_settings){0};
}

static an_str *an_settings_find(const an_settings *s, const char *name, int64_t len) {
  for (int i = 0; i < s->count; i++)
    if (s->items[i].name->len == len && !memcmp(s->items[i].name->data, name, (size_t)len)) return s->items[i].value;
  return NULL;
}

static bool an_env_letter(char c, bool first) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (!first && c >= '0' && c <= '9'); }

// Reads one value at *at, up to the end of the line. NULL or a reason why it is wrong.
static const char *an_env_value(const char **at, const char *end, an_bytes *out) {
  const char *p = *at;
  char quote = p < end && (*p == '"' || *p == '\'') ? *p++ : 0;
  if (!quote) {
    // A # starts a comment only after a space, because passwords can have one inside.
    const char *start = p, *stop;
    while (p < end && !((*p == '#') && (p == start || p[-1] == ' ' || p[-1] == '\t'))) p++;
    for (stop = p; stop > start && (stop[-1] == ' ' || stop[-1] == '\t'); stop--) {}
    an_grow_add(out, start, stop - start);
    *at = end;
    return NULL;
  }
  for (;; p++) {
    if (p == end) return "a quote is not closed";
    char c = *p;
    if (c == quote) break;
    if (c == '\\' && quote == '"') {
      if (++p == end) return "a quote is not closed";
      if (*p == 'n') c = '\n';
      else if (*p == 't') c = '\t';
      else if (*p == 'r') c = '\r';
      else if (*p == '"' || *p == '\\' || *p == '$') c = *p;
      else return "after \\ only n, t, r, \", $ or \\ can come. Use '...' to keep every \\ as it is";
    }
    an_grow_add(out, &c, 1);
  }
  for (p++; p < end && (*p == ' ' || *p == '\t'); p++) {}
  if (p < end && *p != '#') return "there is something after the closing quote";
  *at = end;
  return NULL;
}

// Reads lines such as KEY=value. The messages never show what is in the file, because it has secrets.
static bool an_env_parse(const char *text, int64_t len, an_settings *out, an_std_error *e) {
  const char *p = text, *all = text + len, *reason = NULL;
  *out = (an_settings){0};
  int line = 0;
  if (!an_utf8_ok(text, len)) return an_std_fail(e, AN_STD_BAD_INPUT, "The .env file is not UTF-8 text", NULL);
  while (p < all && !reason) {
    const char *end = memchr(p, '\n', (size_t)(all - p)), *next = end ? end + 1 : all;
    if (!end) end = all;
    if (end > p && end[-1] == '\r') end--;
    line++;
    while (p < end && (*p == ' ' || *p == '\t')) p++;
    const char *name = p;
    if (p < end && *p != '#') {
      while (p < end && an_env_letter(*p, p == name)) p++;
      int64_t n = p - name;
      while (p < end && (*p == ' ' || *p == '\t')) p++;
      an_bytes value = {0};
      if (!n || n > 200 || p == end || *p != '=') reason = "it must look like NAME=value";
      else if (an_settings_find(out, name, n)) reason = "this name was already given a value";
      else {
        if (++p < end && *p == '#') reason = "a value that starts with # needs quotes";
        for (; p < end && (*p == ' ' || *p == '\t'); p++) {}
        for (const char *c = p; c < end && !reason; c++) if ((unsigned char)*c < 32 && *c != '\t') reason = "it has a control character";
        if (!reason) reason = an_env_value(&p, end, &value);
      }
      if (!reason && out->count == out->room) {
        int room = out->room ? out->room * 2 : 16;
        an_setting *items = AN_SYS(realloc(out->items, (size_t)room * sizeof *items), NULL);
        if (items) out->items = items, out->room = room;
      }
      if (!reason && (value.failed || out->count == out->room)) reason = "there is not enough memory";
      if (!reason) {
        an_setting s = {an_new_text(n), an_new_text(value.len)};
        memcpy(s.name->data, name, (size_t)n);
        if (value.len) memcpy(s.value->data, value.data, (size_t)value.len);
        out->items[out->count++] = s;
      }
      if (value.data) an_wipe(value.data, (size_t)value.len);
      an_grow_free(&value);
    }
    p = next;
  }
  if (!reason) return true;
  an_settings_free(out);
  e->kind = AN_STD_BAD_INPUT;
  snprintf(e->message, sizeof e->message, "Line %d of the .env file is not correct: %s", line, reason);
  return false;
}

// Call once at the start. Without a file, there are only the settings of the system.
static bool an_env_load(const char *path, an_std_error *e) {
  an_str *name = an_from_c(path), *text = NULL;
  bool ok = an_file_read(name, NULL, true, &text, e);
  an_release(name);
  if (!ok) return e->kind == AN_STD_NOT_FOUND;
  an_settings read;
  ok = an_env_parse(text->data, text->len, &read, e);
  an_wipe(text->data, (size_t)text->len);
  an_release(text);
  if (!ok) return false;
  an_settings_free(&an_env_file);
  an_env_file = read;
  return true;
}

static void an_env_end(void) { an_settings_free(&an_env_file); }

static void an_env_start(void) {
  an_std_error e;
  if (!an_env_load(".env", &e)) an_stop(0, e.message);
}

// env("NAME") and env.secret("NAME"): a new text, or NULL. The system comes before the .env file, so that
// a server can have its own settings.
static an_str *an_env(const an_str *name) {
#ifndef _WIN32
  char plain[201];
  if (name->len < 1 || name->len > 200) return NULL;
  for (int i = 0; i < name->len; i++) if (!an_env_letter(plain[i] = name->data[i], i == 0)) return NULL;
  plain[name->len] = 0;
  const char *found = getenv(plain);
  if (found) return an_system_text(found);
  an_str *kept = an_settings_find(&an_env_file, name->data, name->len);
  if (!kept) return NULL;
  an_str *out = an_new_text(kept->len);
  memcpy(out->data, kept->data, (size_t)kept->len);
  return out;
#else
  wchar_t w[201], small[512], *big = NULL, *value = small;
  int n = 0;
  if (name->len < 1 || name->len > 200) return NULL;
  for (; n < name->len; n++) {
    if (!an_env_letter(name->data[n], n == 0)) return NULL;
    w[n] = (wchar_t)name->data[n];
  }
  w[n] = 0;
  SetLastError(0);
  DWORD len = GetEnvironmentVariableW(w, small, 512);
  if (len >= 512) {
    value = big = malloc(len * sizeof *big);
    if (!big) an_stop(0, "The computer is out of memory");
    DWORD again = GetEnvironmentVariableW(w, big, len);
    if (again >= len) again = 0; // it was changed just now
    len = again;
  }
  an_str *out = NULL;
  if (len || GetLastError() != ERROR_ENVVAR_NOT_FOUND) {
    int bytes = len ? WideCharToMultiByte(CP_UTF8, 0, value, (int)len, NULL, 0, NULL, NULL) : 0;
    out = an_new_text(bytes);
    if (bytes) WideCharToMultiByte(CP_UTF8, 0, value, (int)len, out->data, bytes, NULL, NULL);
  } else if ((out = an_settings_find(&an_env_file, name->data, name->len))) {
    an_str *copy = an_new_text(out->len);
    memcpy(copy->data, out->data, (size_t)out->len);
    out = copy;
  }
  an_wipe(small, sizeof small);
  if (big) an_wipe(big, len * sizeof *big);
  free(big);
  return out;
#endif
}

// ---------- Time ----------
// Dates themselves are in dates.h.

static int64_t an_time_now(void) {
#ifdef AN_FAKES
  if (an_fake_ms) return an_fake_ms;
#endif
  FILETIME t;
  GetSystemTimeAsFileTime(&t);
  return (int64_t)(((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) / 10000) - 11644473600000;
}

// Writes a date as the pattern says: yyyy, MMMM (December), MMM (Dec), MM, M, dd, d, EEEE (Wednesday), EEE,
// HH, H, hh and h (1 to 12), mm, ss, SSS, a (AM or PM). Other letters must be in '...'.
static bool an_time_format(int64_t t, int offset, const an_str *pattern, an_str **out, an_std_error *e) {
  static const char *const months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
  static const char *const days[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
  an_date d;
  if (!an_time_parts(t, offset, &d)) return an_std_fail(e, AN_STD_BAD_INPUT, "This time or time zone is out of range", NULL);
  if (pattern->len > 1000) return an_std_fail(e, AN_STD_BAD_INPUT, "The date pattern is too long", NULL);
  an_bytes g = {0};
  int twelve = d.hour % 12 ? d.hour % 12 : 12;
  bool ok = true;
  for (int64_t i = 0; ok && i < pattern->len;) {
    char c = pattern->data[i], b[16] = "";
    int64_t n = 1;
    if (c == '\'') {
      const char *close = memchr(pattern->data + i + 1, '\'', (size_t)(pattern->len - i - 1));
      ok = close != NULL;
      if (!ok) break;
      n = close - (pattern->data + i) + 1;
      an_grow_add(&g, n == 2 ? "'" : pattern->data + i + 1, n == 2 ? 1 : n - 2); // '' is one '
      i += n;
      continue;
    }
    if (!((c | 32) >= 'a' && (c | 32) <= 'z')) {
      an_grow_add(&g, &c, 1);
      i++;
      continue;
    }
    while (i + n < pattern->len && pattern->data[i + n] == c) n++;
    const char *word = NULL;
    int number = -1;
    if (c == 'y' && n == 4) number = d.year;
    else if (c == 'y' && n == 2) number = d.year % 100;
    else if (c == 'M' && n <= 2) number = d.month;
    else if (c == 'M' && n <= 4) word = months[d.month - 1];
    else if (c == 'd' && n <= 2) number = d.day;
    else if (c == 'E' && (n == 3 || n == 4)) word = days[d.weekday - 1];
    else if (c == 'H' && n <= 2) number = d.hour;
    else if (c == 'h' && n <= 2) number = twelve;
    else if (c == 'm' && n == 2) number = d.minute;
    else if (c == 's' && n == 2) number = d.second;
    else if (c == 'S' && n == 3) number = d.ms;
    else if (c == 'a' && n == 1) word = d.hour < 12 ? "AM" : "PM";
    else ok = false;
    if (word) snprintf(b, sizeof b, n == 3 ? "%.3s" : "%s", word);
    else if (ok) snprintf(b, sizeof b, "%0*d", (int)n, number);
    an_grow_add(&g, b, (int64_t)strlen(b));
    i += n;
  }
  if (!ok) an_std_fail(e, AN_STD_BAD_INPUT, "The date pattern `%` is not correct. Example: dd MMM yyyy, HH:mm", pattern);
  else if (g.failed) ok = an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL);
  if (ok) {
    *out = an_new_text(g.len);
    if (g.len) memcpy((*out)->data, g.data, (size_t)g.len);
  }
  an_grow_free(&g);
  return ok;
}

// ---------- Log ----------

typedef enum { AN_LOG_INFO, AN_LOG_WARN, AN_LOG_ERROR } an_log_level;
typedef struct { const char *name, *data; int64_t len; } an_log_field;
static int an_log_to = 2; // where the lines go: the error output

#define AN_REQUEST_ID 17
static bool an_request_id(char out[AN_REQUEST_ID]) {
  unsigned char b[8];
  bool ok = an_random(b, sizeof b);
  for (int i = 0; i < 8; i++) snprintf(out + i * 2, 3, "%02x", b[i]);
  return ok;
}

// Broken UTF-8 becomes U+FFFD, and very long text is cut, so that a log entry is never lost.
static void an_log_text(an_json_out *o, const char *data, int64_t len) {
  an_bytes clean = {0};
  int64_t most = len > 16384 ? 16384 : len, from = 0, i = 0;
  while (i < most) {
    int size = an_utf8_size(data + i, len - i);
    if (size) { i += size; continue; }
    an_grow_add(&clean, data + from, i - from);
    an_grow_add(&clean, "\xEF\xBF\xBD", 3);
    from = ++i;
  }
  an_grow_add(&clean, data + from, i - from);
  if (i < len) an_grow_add(&clean, " [cut]", 6);
  an_json_before(o);
  if (clean.failed) o->bytes.failed = true;
  else an_json_quoted(o, clean.data ? clean.data : "", clean.len);
  an_grow_free(&clean);
}

// One line of JSON for each entry. A line break in a value is written as \n, so text from a visitor cannot
// start a line of its own. `request` may be NULL. Other threads may call this too.
static bool an_log(an_log_level level, const char *request, const char *text, int64_t len, int count, const an_log_field *fields) {
  static const char *const names[] = {"info", "warn", "error"};
  char time[AN_TIME_TEXT];
  an_json_out o = {0};
  an_time_write(an_time_now(), time);
  an_json_open(&o, '{');
  an_json_put_name(&o, "time", 4), an_log_text(&o, time, (int64_t)strlen(time));
  an_json_put_name(&o, "level", 5), an_log_text(&o, names[level], (int64_t)strlen(names[level]));
  if (request) an_json_put_name(&o, "request", 7), an_log_text(&o, request, (int64_t)strlen(request));
  an_json_put_name(&o, "message", 7), an_log_text(&o, text, len);
  if (count) { // apart, so that a field cannot replace the level or the time
    an_json_put_name(&o, "data", 4), an_json_open(&o, '{');
    for (int i = 0; i < count; i++) an_json_put_name(&o, fields[i].name, (int64_t)strlen(fields[i].name)), an_log_text(&o, fields[i].data, fields[i].len);
    an_json_close(&o, '}');
  }
  an_json_close(&o, '}');
  an_json_put(&o, "\n");
  static const char lost[] = "{\"level\":\"error\",\"message\":\"There was not enough memory to write a log entry\"}\n";
  bool ok = AN_SYS(!o.bytes.failed && !o.problem, false);
  const char *line = ok ? o.bytes.data : lost;
  int size = ok ? (int)o.bytes.len : (int)sizeof lost - 1;
  ok = _write(an_log_to, line, (unsigned)size) == size && ok; // in one step, so that lines do not mix
  an_grow_free(&o.bytes);
  return ok;
}

#pragma GCC diagnostic pop
#endif
