// The files and the computer for `files` and `programs` of `ai.config`. Only for runtime/system.an, which has the plan, the yes and undo.
// Every place is a folder from the program and a name inside it. Before anything happens, the real place on the disk is
// compared: a link, `..`, a short name or a hidden name never leads anywhere else. Nothing here replaces a file by mistake.
#ifndef AN_SYSTEM_H
#define AN_SYSTEM_H
#include "std.h"
#include "task.h"
#ifndef _WIN32
#include <sys/statvfs.h>
#include <sys/syscall.h>
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_GROUND_MANY 20000 // names in one list, and files in one folder that is moved

typedef enum { AN_G_LOOK, AN_G_WEIGH, AN_G_LIST, AN_G_PART, AN_G_FOLDER, AN_G_MOVE, AN_G_COPY, AN_G_WRITE, AN_G_REPLACE, AN_G_ADD, AN_G_DELETE, AN_G_EMPTY, AN_G_SAME, AN_G_ROOT, AN_G_ZIP } an_ground_what;
typedef enum { AN_G_GOOD, AN_G_CODE, AN_G_LINK, AN_G_NONE, AN_G_THERE, AN_G_MANY, AN_G_KIND, AN_G_DISKS, AN_G_MEMORY, AN_G_DIFFERENT, AN_G_BIG, AN_G_PLACE } an_ground_result;

#ifdef _WIN32
typedef wchar_t an_ground_char;
#else
typedef char an_ground_char;
#endif

typedef struct {
  an_ground_what what;
  an_ground_char *root[2], *name[2]; // from, and to
  char *data;
  int64_t len, from, most;
  an_ground_result result;
  DWORD code;
  struct { an_ground_char *path; an_str *name; } *files; // for a ZIP file
  int64_t file_count;
  char *out; // what the worker made
  int64_t out_len, out_room;
} an_ground_job;

static void an_ground_free(void *data) {
  an_ground_job *j = data;
  for (int i = 0; i < 2; i++) free(j->root[i]), free(j->name[i]);
  for (int64_t i = 0; i < j->file_count; i++) free(j->files[i].path), free(j->files[i].name);
  free(j->files), free(j->data), free(j->out), free(j);
}

static bool an_ground_no(an_ground_job *j, an_ground_result why) {
#ifdef _WIN32
  j->code = GetLastError();
#else
  j->code = (DWORD)errno;
#endif
  j->result = why;
  return false;
}

static bool an_ground_put(an_ground_job *j, const char *s, int64_t len) {
  if (j->out_len + len > j->out_room) {
    int64_t room = (j->out_len + len) * 2 + 256;
    char *more = AN_SYS(realloc(j->out, (size_t)room), NULL);
    if (!more) return an_ground_no(j, AN_G_MEMORY);
    j->out = more, j->out_room = room;
  }
  memcpy(j->out + j->out_len, s, (size_t)len);
  j->out_len += len;
  return true;
}

// What nobody should see in a question, because it hides something: codes, and signs that turn the direction of the letters
static bool an_ground_odd(const char *s, int64_t len) {
  for (int64_t i = 0; i < len; i++) {
    unsigned char a = (unsigned char)s[i], b = i + 1 < len ? (unsigned char)s[i + 1] : 0, c = i + 2 < len ? (unsigned char)s[i + 2] : 0;
    if (a < 32 || a == 127 || (a == 0xC2 && b >= 0x80 && b < 0xA0)) return true;
    if (a == 0xE2 && b == 0x80 && (c == 0x8B || c == 0x8E || c == 0x8F || (c >= 0xA8 && c <= 0xAE))) return true;
    if (a == 0xE2 && b == 0x81 && c >= 0xA0 && c <= 0xAF) return true;
    if ((a == 0xEF && b == 0xBB && c == 0xBF) || (a == 0xD8 && b == 0x9C)) return true;
  }
  return false;
}

// Names that belong to the computer or keep secrets. For the AI they are not there.
static bool an_ground_hidden(const char *s, int64_t len) {
  static const char *const ends[] = {".pem", ".key", ".pfx", ".p12", ".ppk", ".kdbx", ".jks", ".keystore"};
  static const char *const names[] = {"desktop.ini", "autorun.inf", "thumbs.db", "id_rsa", "id_ed25519", "ntuser.dat"};
  if (!len || s[0] == '.') return true;
  for (size_t i = 0; i < sizeof ends / sizeof *ends; i++) {
    int64_t n = (int64_t)strlen(ends[i]);
    if (len > n && !strncasecmp(s + len - n, ends[i], (size_t)n)) return true;
  }
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (len == (int64_t)strlen(names[i]) && !strncasecmp(s, names[i], (size_t)len)) return true;
  return false;
}

static void an_ground_mark(char out[64], int64_t size, int64_t time) { snprintf(out, 64, "%lld %lld", (long long)size, (long long)time); }

static void an_ground_date(char out[64], int64_t size, int64_t time) { // "120 2026-11-30", for a list
#ifdef _WIN32
  int64_t seconds = time / 10000000 - 11644473600LL;
#else
  int64_t seconds = time / 1000000000;
#endif
  time_t t = (time_t)seconds;
  struct tm *d = gmtime(&t); // of this thread on Windows
#ifndef _WIN32
  struct tm own;
  d = gmtime_r(&t, &own);
#endif
  snprintf(out, 64, "%lld %04d-%02d-%02d", (long long)size, d ? d->tm_year + 1900 : 1970, d ? d->tm_mon + 1 : 1, d ? d->tm_mday : 1);
}

typedef struct { int kind; int64_t size, time; } an_ground_info; // 0 nothing, 1 file, 2 folder, 3 something else, such as a link

#ifdef _WIN32

#ifndef IO_REPARSE_TAG_SYMLINK
#define IO_REPARSE_TAG_SYMLINK 0xA000000CL
#endif

typedef struct { HANDLE folder; wchar_t *full; bool top; } an_ground_place; // the open folder cannot be renamed or replaced now

static bool an_ground_same_name(const wchar_t *a, const wchar_t *b) { return CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL; }

static wchar_t *an_ground_join(const wchar_t *a, const wchar_t *b) {
  size_t n = wcslen(a), m = wcslen(b);
  wchar_t *w = AN_SYS(malloc((n + m + 2) * sizeof *w), NULL);
  if (!w) return NULL;
  memcpy(w, a, n * sizeof *w);
  if (n && w[n - 1] != '\\' && m) w[n++] = '\\';
  memcpy(w + n, b, (m + 1) * sizeof *w);
  return w;
}

static void an_ground_leave(an_ground_place *p) {
  DWORD code = GetLastError();
  if (p->folder && p->folder != INVALID_HANDLE_VALUE) CloseHandle(p->folder);
  free(p->full);
  *p = (an_ground_place){0};
  SetLastError(code);
}

// Opens the folder around `name`. Its real path must be exactly the one that was asked for: a link on the way, or a short
// name such as PROGRA~1, gives another one.
static bool an_ground_go(an_ground_job *j, int which, an_ground_place *p) {
  *p = (an_ground_place){.folder = INVALID_HANDLE_VALUE};
  HANDLE root = an_file_open_folder(j->root[which]);
  if (root == INVALID_HANDLE_VALUE) return an_ground_no(j, AN_G_CODE);
  wchar_t *real = an_file_real(root), *name = j->name[which], *slash = wcsrchr(name, '\\');
  if (!real) return CloseHandle(root), an_ground_no(j, AN_G_CODE);
  if (!*name) return p->folder = root, p->full = real, p->top = true, true;
  if (!slash) p->folder = root;
  bool ok = true;
  if (slash) {
    *slash = 0;
    wchar_t *want = an_ground_join(real, name);
    *slash = '\\';
    CloseHandle(root);
    free(real);
    real = want;
    ok = want && (p->folder = an_file_open_folder(want)) != INVALID_HANDLE_VALUE;
    if (!ok) an_ground_no(j, want ? AN_G_CODE : AN_G_MEMORY);
    else {
      wchar_t *is = an_file_real(p->folder);
      ok = is && an_ground_same_name(is, want);
      if (!ok) an_ground_no(j, AN_G_LINK);
      free(is);
    }
  }
  if (ok && !(p->full = an_ground_join(real, slash ? slash + 1 : name))) ok = an_ground_no(j, AN_G_MEMORY);
  free(real);
  if (!ok) an_ground_leave(p);
  return ok;
}

static bool an_ground_info_of(an_ground_job *j, const an_ground_place *p, an_ground_info *info) {
  *info = (an_ground_info){0};
  HANDLE h = AN_SYS(CreateFileW(p->full, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | (p->top ? 0 : FILE_FLAG_OPEN_REPARSE_POINT), NULL), INVALID_HANDLE_VALUE);
  if (h == INVALID_HANDLE_VALUE) {
    DWORD code = GetLastError();
    return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND || an_ground_no(j, AN_G_CODE);
  }
  BY_HANDLE_FILE_INFORMATION f;
  bool ok = GetFileInformationByHandle(h, &f) || an_ground_no(j, AN_G_CODE);
  if (ok) {
    bool link = !p->top && (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
    if (link) { // files of OneDrive have such a sign too, and are normal files
      WIN32_FIND_DATAW found;
      HANDLE look = FindFirstFileW(p->full, &found);
      if (look != INVALID_HANDLE_VALUE) link = (found.dwReserved0 & 0x20000000) != 0, FindClose(look);
    }
    wchar_t *is = an_file_real(h);
    if (!link && (!is || (!p->top && !an_ground_same_name(is, p->full)))) ok = an_ground_no(j, AN_G_LINK); // its short name
    free(is);
    info->kind = link || (f.dwFileAttributes & FILE_ATTRIBUTE_DEVICE) ? 3 : f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? 2 : 1;
    info->size = info->kind == 1 ? (int64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow : 0;
    info->time = (int64_t)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime;
  }
  CloseHandle(h);
  return ok;
}

// The names in a folder. `weigh`: only counts, with all folders inside
typedef struct { int64_t count, size, times; } an_ground_sum;
static bool an_ground_walk(an_ground_job *j, const wchar_t *folder, an_ground_sum *sum, int depth) {
  WIN32_FIND_DATAW f;
  wchar_t *all = an_ground_join(folder, L"*");
  HANDLE h = all ? AN_SYS(FindFirstFileW(all, &f), INVALID_HANDLE_VALUE) : INVALID_HANDLE_VALUE;
  free(all);
  if (h == INVALID_HANDLE_VALUE) return an_ground_no(j, AN_G_CODE);
  bool ok = true;
  do {
    if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
    bool link = (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && (f.dwReserved0 & 0x20000000), dir = f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
    int64_t size = dir ? 0 : (int64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow, time = (int64_t)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime;
    if (++sum->count > AN_GROUND_MANY) ok = an_ground_no(j, AN_G_MANY);
    else if (j->what == AN_G_WEIGH) {
      sum->size += size, sum->times += dir ? 0 : time;
      if (dir && !link) {
        wchar_t *in = an_ground_join(folder, f.cFileName);
        ok = in && depth < 60 ? an_ground_walk(j, in, sum, depth + 1) : an_ground_no(j, AN_G_MANY);
        free(in);
      }
    } else if (!link) {
      char name[1200], line[64];
      int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, f.cFileName, -1, name, sizeof name, NULL, NULL) - 1;
      if (n < 1 || an_ground_hidden(name, n)) continue;
      an_ground_date(line, size, time);
      ok = an_ground_put(j, dir ? "2 " : "1 ", 2) && an_ground_put(j, line, (int64_t)strlen(line)) && an_ground_put(j, " ", 1) && an_ground_put(j, name, n) && an_ground_put(j, "\n", 1);
    }
  } while (ok && FindNextFileW(h, &f));
  if (ok && GetLastError() != ERROR_NO_MORE_FILES) ok = an_ground_no(j, AN_G_CODE);
  FindClose(h);
  return ok;
}

static HANDLE an_ground_read(const an_ground_place *p) { return AN_SYS(CreateFileW(p->full, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL), INVALID_HANDLE_VALUE); }
static int64_t an_ground_take(HANDLE h, char *to, int64_t len) { // fewer only at the end. -1 after an error
  int64_t n = 0;
  for (DWORD got = 1; n < len && got; n += got) if (!ReadFile(h, to + n, (DWORD)(len - n > 1 << 20 ? 1 << 20 : len - n), &got, NULL)) return -1;
  return n;
}
static void an_ground_shut(HANDLE h) { CloseHandle(h); }
#define AN_GROUND_CLOSED INVALID_HANDLE_VALUE
typedef HANDLE an_ground_file;

static wchar_t *an_ground_temp(const an_ground_place *p) { // next to the target, so that it only has to get its name at the end
  unsigned char r[8];
  wchar_t name[40], *cut = wcsrchr(p->full, '\\');
  if (!cut || !an_random(r, sizeof r)) return NULL;
  _snwprintf(name, 40, L".asaan-%02x%02x%02x%02x%02x%02x%02x%02x", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
  *cut = 0;
  wchar_t *w = an_ground_join(p->full, name);
  *cut = '\\';
  return w;
}

static bool an_ground_name_it(an_ground_job *j, wchar_t *temp, const an_ground_place *to, bool replace) {
  if (MoveFileExW(temp, to->full, MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0))) return true;
  DWORD code = GetLastError();
  an_ground_no(j, code == ERROR_ALREADY_EXISTS || code == ERROR_FILE_EXISTS ? AN_G_THERE : AN_G_CODE);
  DeleteFileW(temp);
  return false;
}

static bool an_ground_copy(an_ground_job *j, const an_ground_place *from, const an_ground_place *to, bool replace) {
  wchar_t *temp = an_ground_temp(to);
  bool ok = temp != NULL;
  if (!ok) return an_ground_no(j, AN_G_MEMORY);
  if (!CopyFileExW(from->full, temp, NULL, NULL, NULL, COPY_FILE_FAIL_IF_EXISTS)) {
    ok = an_ground_no(j, AN_G_CODE);
    DeleteFileW(temp);
  } else {
    HANDLE h = CreateFileW(temp, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL); // a file that may only be read cannot be flushed, and is fine too
    if (h != INVALID_HANDLE_VALUE) FlushFileBuffers(h), CloseHandle(h);
    ok = an_ground_name_it(j, temp, to, replace);
  }
  free(temp);
  return ok;
}

static bool an_ground_write(an_ground_job *j, const an_ground_place *to, bool replace) {
  wchar_t *temp = an_ground_temp(to);
  if (!temp) return an_ground_no(j, AN_G_MEMORY);
  HANDLE h = AN_SYS(CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL), INVALID_HANDLE_VALUE);
  bool ok = h != INVALID_HANDLE_VALUE || an_ground_no(j, AN_G_CODE);
  for (int64_t at = 0; ok && at < j->len;) {
    DWORD n = 0, want = j->len - at > 1 << 20 ? 1 << 20 : (DWORD)(j->len - at);
    ok = (WriteFile(h, j->data + at, want, &n, NULL) && n) || an_ground_no(j, AN_G_CODE);
    at += n;
  }
  if (ok && !FlushFileBuffers(h)) ok = an_ground_no(j, AN_G_CODE);
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  if (ok) ok = an_ground_name_it(j, temp, to, replace);
  else if (h != INVALID_HANDLE_VALUE) DeleteFileW(temp);
  free(temp);
  return ok;
}

static bool an_ground_add(an_ground_job *j, const an_ground_place *to) { // one line more, and really on the disk
  HANDLE h = AN_SYS(CreateFileW(to->full, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL), INVALID_HANDLE_VALUE);
  DWORD n = 0;
  if (h == INVALID_HANDLE_VALUE) return an_ground_no(j, AN_G_CODE);
  bool ok = (WriteFile(h, j->data, (DWORD)j->len, &n, NULL) && n == j->len && FlushFileBuffers(h)) || an_ground_no(j, AN_G_CODE);
  CloseHandle(h);
  return ok;
}

static bool an_ground_move(an_ground_job *j, const an_ground_place *from, const an_ground_place *to, int kind) {
  if (MoveFileExW(from->full, to->full, MOVEFILE_WRITE_THROUGH)) return true; // never replaces
  DWORD code = GetLastError();
  if (code == ERROR_ALREADY_EXISTS || code == ERROR_FILE_EXISTS) return an_ground_no(j, AN_G_THERE);
  if (code != ERROR_NOT_SAME_DEVICE) return an_ground_no(j, AN_G_CODE);
  if (kind == 2) return an_ground_no(j, AN_G_DISKS);
  if (!an_ground_copy(j, from, to, false)) return false;
  if (DeleteFileW(from->full)) return true;
  an_ground_no(j, AN_G_CODE);
  DeleteFileW(to->full); // so it is only at its old place
  return false;
}

static bool an_ground_make(const an_ground_place *p) { return CreateDirectoryW(p->full, NULL); }
static bool an_ground_delete(const an_ground_place *p) { return DeleteFileW(p->full); }
static bool an_ground_empty(const an_ground_place *p) { return RemoveDirectoryW(p->full); }
static bool an_ground_was_there(void) { return GetLastError() == ERROR_ALREADY_EXISTS; }

static bool an_ground_under(const wchar_t *path, const wchar_t *folder) { // is `path` this folder, or in it?
  size_t n = wcslen(folder);
  while (n && folder[n - 1] == '\\') n--;
  return wcslen(path) >= n && CompareStringOrdinal(path, (int)n, folder, (int)n, TRUE) == CSTR_EQUAL && (!path[n] || path[n] == '\\');
}

// A folder that may be used at all: not a whole disk, not one of Windows, and not one with the program and its log inside
static bool an_ground_root_ok(an_ground_job *j, const wchar_t *real) {
  static const wchar_t *const names[] = {L"SystemRoot", L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432", L"ProgramData", L"APPDATA", L"LOCALAPPDATA"};
  wchar_t path[2048];
  bool ok = real[0] && wcslen(real) > 7, inside = false;
  for (int i = -2; ok && i < 7; i++) {
    DWORD n = i == -2 ? GetCurrentDirectoryW(2048, path) : i == -1 ? GetModuleFileNameW(NULL, path, 2048) : GetEnvironmentVariableW(names[i], path, 2048);
    if (!n || n >= 2048) continue;
    HANDLE h = AN_SYS(CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL), INVALID_HANDLE_VALUE);
    if (h == INVALID_HANDLE_VALUE) continue;
    wchar_t *other = an_file_real(h);
    CloseHandle(h);
    if (!other) continue;
    ok = !an_ground_under(other, real);
    if (i == -2) {
      inside = an_ground_under(real, other);
      wchar_t *log = an_ground_join(other, L"ai-log");
      if (ok && log) ok = !an_ground_under(real, log);
      free(log);
    } else if (i >= 0 && !inside && ok) ok = !an_ground_under(real, other);
    free(other);
  }
  return ok || an_ground_no(j, AN_G_PLACE);
}

#else

typedef struct { int folder; const char *name; bool top; } an_ground_place;
typedef int an_ground_file;
#define AN_GROUND_CLOSED (-1)

static void an_ground_leave(an_ground_place *p) {
  int code = errno;
  if (p->folder >= 0) close(p->folder);
  *p = (an_ground_place){.folder = -1};
  errno = code;
}

static bool an_ground_go(an_ground_job *j, int which, an_ground_place *p) { // no link is followed after the folder of the program
  *p = (an_ground_place){.folder = open(j->root[which], O_RDONLY | O_DIRECTORY | O_CLOEXEC), .name = j->name[which]};
  if (p->folder < 0) return an_ground_no(j, AN_G_CODE);
  if (!*p->name) return p->name = ".", p->top = true, true;
  for (char *part = j->name[which], *end; (end = strchr(part, '/')); part = end + 1, p->name = part) {
    *end = 0;
    int next = openat(p->folder, part, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC), code = errno;
    struct stat s;
    bool link = next < 0 && !fstatat(p->folder, part, &s, AT_SYMLINK_NOFOLLOW) && S_ISLNK(s.st_mode);
    *end = '/';
    close(p->folder);
    p->folder = next;
    errno = code;
    if (next < 0) return an_ground_no(j, link ? AN_G_LINK : AN_G_CODE);
  }
  return true;
}

static int64_t an_ground_time(const struct stat *s) {
#ifdef __APPLE__
  return s->st_mtimespec.tv_sec * 1000000000LL + s->st_mtimespec.tv_nsec;
#else
  return s->st_mtim.tv_sec * 1000000000LL + s->st_mtim.tv_nsec;
#endif
}

static bool an_ground_info_of(an_ground_job *j, const an_ground_place *p, an_ground_info *info) {
  struct stat s;
  *info = (an_ground_info){0};
  if (fstatat(p->folder, p->name, &s, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT || an_ground_no(j, AN_G_CODE);
  info->kind = S_ISREG(s.st_mode) ? 1 : S_ISDIR(s.st_mode) ? 2 : 3;
  info->size = info->kind == 1 ? s.st_size : 0, info->time = an_ground_time(&s);
  return true;
}

typedef struct { int64_t count, size, times; } an_ground_sum;
static bool an_ground_walk(an_ground_job *j, int folder, an_ground_sum *sum, int depth) { // closes `folder`
  DIR *all = fdopendir(folder);
  bool ok = all != NULL;
  if (!all) return an_ground_no(j, AN_G_CODE), close(folder), false;
  for (struct dirent *f; ok && (f = readdir(all));) {
    struct stat s;
    if (!strcmp(f->d_name, ".") || !strcmp(f->d_name, "..") || fstatat(dirfd(all), f->d_name, &s, AT_SYMLINK_NOFOLLOW)) continue;
    bool dir = S_ISDIR(s.st_mode);
    int64_t n = (int64_t)strlen(f->d_name), size = dir ? 0 : s.st_size;
    if (++sum->count > AN_GROUND_MANY) ok = an_ground_no(j, AN_G_MANY);
    else if (j->what == AN_G_WEIGH) {
      sum->size += size, sum->times += dir ? 0 : an_ground_time(&s);
      if (dir) {
        int in = depth < 60 ? openat(dirfd(all), f->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) : -1;
        ok = in >= 0 ? an_ground_walk(j, in, sum, depth + 1) : an_ground_no(j, depth < 60 ? AN_G_CODE : AN_G_MANY);
      }
    } else if ((dir || S_ISREG(s.st_mode)) && !an_ground_hidden(f->d_name, n) && an_utf8_ok(f->d_name, n) && !strchr(f->d_name, '\n')) {
      char line[64];
      an_ground_date(line, size, an_ground_time(&s));
      ok = an_ground_put(j, dir ? "2 " : "1 ", 2) && an_ground_put(j, line, (int64_t)strlen(line)) && an_ground_put(j, " ", 1) && an_ground_put(j, f->d_name, n) && an_ground_put(j, "\n", 1);
    }
  }
  closedir(all);
  return ok;
}

static int an_ground_read(const an_ground_place *p) { return openat(p->folder, p->name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK); }
static int64_t an_ground_take(int h, char *to, int64_t len) {
  int64_t n = 0;
  while (n < len) {
    ssize_t got = read(h, to + n, (size_t)(len - n));
    if (got < 0 && errno == EINTR) continue;
    if (got < 0) return -1;
    if (!got) break;
    n += got;
  }
  return n;
}
static void an_ground_shut(int h) { close(h); }

static bool an_ground_temp(char out[40]) {
  unsigned char r[8];
  if (!an_random(r, sizeof r)) return false;
  snprintf(out, 40, ".asaan-%02x%02x%02x%02x%02x%02x%02x%02x", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
  return true;
}

// Gives the new name only when nothing has it. 0, or the number of the error
static int an_ground_rename(int a, const char *from, int b, const char *to, bool file) {
#ifdef __APPLE__
  (void)file;
  return renameatx_np(a, from, b, to, RENAME_EXCL) ? errno : 0;
#else
#ifdef SYS_renameat2
  if (!syscall(SYS_renameat2, a, from, b, to, 1u)) return 0; // RENAME_NOREPLACE
  if (errno != ENOSYS && errno != EINVAL) return errno;
#endif
  if (file) { // an old disk, or one of another system
    if (!linkat(a, from, b, to, 0)) return unlinkat(a, from, 0) ? errno : 0;
    if (errno != EPERM && errno != EOPNOTSUPP) return errno;
  }
  struct stat s;
  if (!fstatat(b, to, &s, AT_SYMLINK_NOFOLLOW)) return EEXIST;
  return renameat(a, from, b, to) ? errno : 0;
#endif
}

static bool an_ground_name_it(an_ground_job *j, const char *temp, const an_ground_place *to, bool replace) {
  int code = replace ? (renameat(to->folder, temp, to->folder, to->name) ? errno : 0) : an_ground_rename(to->folder, temp, to->folder, to->name, true);
  if (!code) return fsync(to->folder), true;
  unlinkat(to->folder, temp, 0);
  errno = code;
  return an_ground_no(j, code == EEXIST ? AN_G_THERE : AN_G_CODE);
}

static bool an_ground_put_all(int h, const char *s, int64_t len) {
  while (len) {
    ssize_t n = write(h, s, (size_t)len);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    s += n, len -= n;
  }
  return true;
}

static bool an_ground_copy(an_ground_job *j, const an_ground_place *from, const an_ground_place *to, bool replace) {
  char temp[40], part[65536];
  struct stat s;
  int a = an_ground_read(from), b = a >= 0 && !fstat(a, &s) && an_ground_temp(temp) ? openat(to->folder, temp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, s.st_mode & 0777) : -1;
  bool ok = b >= 0;
  for (ssize_t n; ok && (n = read(a, part, sizeof part));) if (n > 0) ok = an_ground_put_all(b, part, n); else if (errno != EINTR) ok = false;
  if (ok) { // it keeps its time, as on Windows
#ifdef __APPLE__
    struct timespec times[2] = {s.st_atimespec, s.st_mtimespec};
#else
    struct timespec times[2] = {s.st_atim, s.st_mtim};
#endif
    ok = !futimens(b, times) && !fsync(b);
  }
  if (!ok) an_ground_no(j, AN_G_CODE);
  if (a >= 0) close(a);
  if (b >= 0) close(b);
  if (ok) return an_ground_name_it(j, temp, to, replace);
  if (b >= 0) unlinkat(to->folder, temp, 0);
  return false;
}

static bool an_ground_write(an_ground_job *j, const an_ground_place *to, bool replace) {
  char temp[40];
  struct stat s;
  mode_t mode = replace && !fstatat(to->folder, to->name, &s, AT_SYMLINK_NOFOLLOW) ? s.st_mode & 0777 : 0644;
  int h = an_ground_temp(temp) ? openat(to->folder, temp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode) : -1;
  if (h < 0) return an_ground_no(j, AN_G_CODE);
  bool ok = (an_ground_put_all(h, j->data, j->len) && !fsync(h)) || an_ground_no(j, AN_G_CODE);
  close(h);
  if (ok) return an_ground_name_it(j, temp, to, replace);
  unlinkat(to->folder, temp, 0);
  return false;
}

static bool an_ground_add(an_ground_job *j, const an_ground_place *to) {
  int h = openat(to->folder, to->name, O_WRONLY | O_APPEND | O_NOFOLLOW | O_CLOEXEC);
  if (h < 0) return an_ground_no(j, AN_G_CODE);
  bool ok = (an_ground_put_all(h, j->data, j->len) && !fsync(h)) || an_ground_no(j, AN_G_CODE);
  close(h);
  return ok;
}

static bool an_ground_move(an_ground_job *j, const an_ground_place *from, const an_ground_place *to, int kind) {
  int code = an_ground_rename(from->folder, from->name, to->folder, to->name, kind == 1);
  if (!code) return fsync(to->folder), fsync(from->folder), true;
  errno = code;
  if (code == EEXIST || code == ENOTEMPTY) return an_ground_no(j, AN_G_THERE);
  if (code != EXDEV) return an_ground_no(j, AN_G_CODE);
  if (kind == 2) return an_ground_no(j, AN_G_DISKS);
  if (!an_ground_copy(j, from, to, false)) return false;
  if (!unlinkat(from->folder, from->name, 0)) return true;
  an_ground_no(j, AN_G_CODE);
  unlinkat(to->folder, to->name, 0);
  return false;
}

static bool an_ground_make(const an_ground_place *p) { return !mkdirat(p->folder, p->name, 0755); }
static bool an_ground_delete(const an_ground_place *p) { return !unlinkat(p->folder, p->name, 0); }
static bool an_ground_empty(const an_ground_place *p) { return !unlinkat(p->folder, p->name, AT_REMOVEDIR); }
static bool an_ground_was_there(void) { return errno == EEXIST; }

static bool an_ground_under(const char *path, const char *folder) {
  size_t n = strlen(folder);
  while (n && folder[n - 1] == '/') n--;
  return !strncmp(path, folder, n) && (!path[n] || path[n] == '/');
}

static bool an_ground_root_ok(an_ground_job *j, const char *root) {
  static const char *const names[] = {"/bin", "/boot", "/dev", "/etc", "/lib", "/lib64", "/proc", "/root", "/run", "/sbin", "/sys", "/usr", "/System", "/Library", "/Applications", "/private/etc"};
  char real[PATH_MAX > 4096 ? PATH_MAX : 4096], other[sizeof real], log[sizeof real + 10];
  if (!realpath(root, real)) return an_ground_no(j, AN_G_CODE);
  bool ok = strcmp(real, "/") != 0, inside = false;
  if (ok && realpath(".", other)) {
    ok = !an_ground_under(other, real), inside = an_ground_under(real, other);
    snprintf(log, sizeof log, "%s/ai-log", other);
    ok = ok && !an_ground_under(real, log);
  }
#ifdef __linux__
  if (ok && realpath("/proc/self/exe", other)) ok = !an_ground_under(other, real);
#endif
  for (size_t i = 0; ok && i < sizeof names / sizeof *names; i++) ok = !an_ground_under(names[i], real) && (inside || !an_ground_under(real, names[i]));
  return ok || an_ground_no(j, AN_G_PLACE);
}
#endif

// ---------- The work, on another thread ----------

static bool an_ground_same(an_ground_job *j, const an_ground_place *a, const an_ground_place *b) { // the same bytes in both, or in `b` and the text
  an_ground_file x = b ? an_ground_read(b) : AN_GROUND_CLOSED, y = a ? an_ground_read(a) : AN_GROUND_CLOSED;
  bool ok = x != AN_GROUND_CLOSED && (!a || y != AN_GROUND_CLOSED);
  if (!ok) an_ground_no(j, AN_G_CODE);
  static const int64_t size = 1 << 16;
  char *m = ok ? AN_SYS(malloc((size_t)size * 2), NULL) : NULL;
  if (ok && !m) ok = an_ground_no(j, AN_G_MEMORY);
  for (int64_t at = 0, n = size; ok && n == size; at += n) {
    n = an_ground_take(x, m, size);
    int64_t k = a ? an_ground_take(y, m + size, size) : j->len - at < size ? j->len - at : size;
    if (n < 0 || k < 0) ok = an_ground_no(j, AN_G_CODE);
    else if (n != k || memcmp(m, a ? m + size : j->data + at, (size_t)n)) ok = an_ground_no(j, AN_G_DIFFERENT);
  }
  free(m);
  if (x != AN_GROUND_CLOSED) an_ground_shut(x);
  if (y != AN_GROUND_CLOSED) an_ground_shut(y);
  return ok;
}

static bool an_ground_part_of(an_ground_job *j, const an_ground_place *p, int64_t size) {
  if (j->most > size - j->from) j->most = size > j->from ? size - j->from : 0;
  an_ground_file h = an_ground_read(p);
  if (h == AN_GROUND_CLOSED) return an_ground_no(j, AN_G_CODE);
#ifdef _WIN32
  bool ok = SetFilePointerEx(h, (LARGE_INTEGER){.QuadPart = j->from}, NULL, FILE_BEGIN);
#else
  bool ok = lseek(h, j->from, SEEK_SET) >= 0;
#endif
  if (ok && !(j->out = AN_SYS(malloc((size_t)j->most + 1), NULL))) ok = false;
  int64_t n = ok ? an_ground_take(h, j->out, j->most) : -1;
  if (n < 0) an_ground_no(j, AN_G_CODE);
  else j->out_len = n;
  an_ground_shut(h);
  return n >= 0;
}

// Reads one file after the other, so only one of them and the ZIP file are in the memory
static bool an_ground_pack(an_ground_job *j, const an_ground_place *to) {
  an_zip_out o = {0};
  int64_t left = (int64_t)200 << 20;
  bool ok = true;
  an_gzip *z = AN_SYS(malloc(sizeof *z), NULL);
  if (!z) return an_ground_no(j, AN_G_MEMORY);
  for (int64_t i = 0; ok && i < j->file_count; i++) {
    an_ground_job one = {.root = {j->root[1]}, .name = {j->files[i].path}, .most = left + 1};
    an_ground_place p = {0};
    an_ground_info info;
    ok = an_ground_go(&one, 0, &p) && an_ground_info_of(&one, &p, &info) && (info.kind == 1 || an_ground_no(&one, AN_G_LINK)) && (info.size <= left || an_ground_no(&one, AN_G_BIG)) && an_ground_part_of(&one, &p, info.size);
    int64_t room = ok ? an_compress_room(one.out_len) : 0;
    unsigned char *packed = ok ? AN_SYS(malloc((size_t)room), NULL) : NULL;
    if (ok && !packed) ok = an_ground_no(&one, AN_G_MEMORY);
    if (ok) {
      int64_t made = one.out_len ? an_gzip_run(z, one.out, one.out_len, packed, room) : 0;
      if (made > 18 && made - 18 < one.out_len) an_zip_add_packed(&o, j->files[i].name, 8, an_little32(packed + made - 8), packed + 10, made - 18, one.out_len); // see an_zip_add
      else an_zip_add_packed(&o, j->files[i].name, 0, an_crc32(one.out, one.out_len), one.out, one.out_len, one.out_len);
      left -= one.out_len;
      if (o.body.failed || o.list.failed) ok = an_ground_no(&one, AN_G_MEMORY);
    }
    if (!ok) j->result = one.result, j->code = one.code;
    an_ground_leave(&p);
    free(packed), free(one.out);
  }
  free(z);
  int64_t at = o.body.len, size = o.list.len;
  if (ok) {
    an_grow_add(&o.body, o.list.data, size);
    an_zip_put(&o.body, 0x06054B50, 4), an_zip_put(&o.body, 0, 4), an_zip_put(&o.body, (uint32_t)o.count, 2), an_zip_put(&o.body, (uint32_t)o.count, 2);
    an_zip_put(&o.body, (uint32_t)size, 4), an_zip_put(&o.body, (uint32_t)at, 4), an_zip_put(&o.body, 0, 2);
    ok = !o.body.failed || an_ground_no(j, AN_G_MEMORY);
  }
  if (ok) {
    j->data = o.body.data, j->len = o.body.len;
    ok = an_ground_write(j, to, false);
    j->data = NULL;
  }
  an_zip_drop(&o);
  return ok;
}

static void an_ground_work(void *data) {
  an_ground_job *j = data;
  an_ground_place p[2] = {{0}, {0}};
  an_ground_info info[2] = {{0}, {0}};
#ifndef _WIN32
  p[1].folder = -1;
#endif
  bool two = j->root[1] != NULL, ok = an_ground_go(j, 0, &p[0]);
#ifdef _WIN32
  bool missing = !ok && j->result == AN_G_CODE && (j->code == ERROR_FILE_NOT_FOUND || j->code == ERROR_PATH_NOT_FOUND || j->code == ERROR_DIRECTORY);
#else
  bool missing = !ok && j->result == AN_G_CODE && (j->code == ENOENT || j->code == ENOTDIR);
#endif
  if (missing && j->what == AN_G_LOOK && *j->name[0]) { // its folder is not there either
    j->result = AN_G_GOOD;
    an_ground_put(j, "0 0 0", 5);
    an_ground_leave(&p[0]);
    return;
  }
  ok = ok && (!two || an_ground_go(j, 1, &p[1])) && an_ground_info_of(j, &p[0], &info[0]) && (!two || an_ground_info_of(j, &p[1], &info[1]));
  int kind = info[0].kind;
  bool changes = j->what >= AN_G_FOLDER && j->what <= AN_G_EMPTY;
  if (ok && (kind == 3 || info[1].kind == 3)) ok = an_ground_no(j, AN_G_LINK);
  if (ok && changes && (p[0].top || p[1].top)) ok = an_ground_no(j, AN_G_KIND);
  if (ok) switch (j->what) {
    case AN_G_LOOK: case AN_G_WEIGH: {
      char line[64], text[100];
      an_ground_sum sum = {0};
      if (j->what == AN_G_WEIGH && kind == 2) {
#ifdef _WIN32
        ok = an_ground_walk(j, p[0].full, &sum, 0);
#else
        int in = openat(p[0].folder, p[0].name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        ok = in >= 0 ? an_ground_walk(j, in, &sum, 0) : an_ground_no(j, AN_G_CODE);
#endif
        snprintf(line, sizeof line, "%lld %lld %lld", (long long)sum.size, (long long)sum.times, (long long)sum.count);
      } else an_ground_mark(line, info[0].size, kind == 1 ? info[0].time : 0);
      snprintf(text, sizeof text, "%d %s", kind, line);
      if (ok) an_ground_put(j, text, (int64_t)strlen(text));
      break;
    }
    case AN_G_LIST: {
      an_ground_sum sum = {0};
      if (kind != 2) { an_ground_no(j, kind ? AN_G_KIND : AN_G_NONE); break; }
#ifdef _WIN32
      an_ground_walk(j, p[0].full, &sum, 0);
#else
      int in = openat(p[0].folder, p[0].name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
      if (in < 0) an_ground_no(j, AN_G_CODE); else an_ground_walk(j, in, &sum, 0);
#endif
      break;
    }
    case AN_G_PART:
      if (kind != 1) an_ground_no(j, kind ? AN_G_KIND : AN_G_NONE);
      else an_ground_part_of(j, &p[0], info[0].size);
      break;
    case AN_G_FOLDER:
      if (kind) an_ground_no(j, AN_G_THERE);
      else if (!an_ground_make(&p[0])) an_ground_no(j, an_ground_was_there() ? AN_G_THERE : AN_G_CODE);
      break;
    case AN_G_MOVE:
      if (!kind) an_ground_no(j, AN_G_NONE);
      else if (info[1].kind) an_ground_no(j, AN_G_THERE);
      else an_ground_move(j, &p[0], &p[1], kind);
      break;
    case AN_G_COPY:
      if (kind != 1) an_ground_no(j, kind ? AN_G_KIND : AN_G_NONE);
      else if (info[1].kind && (info[1].kind != 1 || !j->most)) an_ground_no(j, AN_G_THERE); // most: 1 replaces, for undo
      else an_ground_copy(j, &p[0], &p[1], j->most);
      break;
    case AN_G_WRITE: case AN_G_REPLACE:
      if (j->what == AN_G_WRITE ? kind != 0 : kind != 1) an_ground_no(j, kind ? AN_G_THERE : AN_G_NONE);
      else an_ground_write(j, &p[0], j->what == AN_G_REPLACE);
      break;
    case AN_G_ADD: an_ground_add(j, &p[0]); break;
    case AN_G_DELETE:
      if (kind != 1) an_ground_no(j, kind ? AN_G_KIND : AN_G_NONE);
      else if (!an_ground_delete(&p[0])) an_ground_no(j, AN_G_CODE);
      break;
    case AN_G_EMPTY:
      if (kind != 2) an_ground_no(j, kind ? AN_G_KIND : AN_G_NONE);
      else if (!an_ground_empty(&p[0])) an_ground_no(j, AN_G_CODE);
      break;
    case AN_G_ZIP:
      if (kind) an_ground_no(j, AN_G_THERE); else an_ground_pack(j, &p[0]);
      break;
    case AN_G_SAME: an_ground_same(j, two ? &p[1] : NULL, &p[0]); break;
    case AN_G_ROOT:
#ifdef _WIN32
      if (kind == 2) an_ground_root_ok(j, p[0].full);
#else
      if (kind == 2) an_ground_root_ok(j, j->root[0]);
#endif
      else an_ground_no(j, kind ? AN_G_KIND : AN_G_NONE);
      break;
  }
  an_ground_leave(&p[0]);
  if (two) an_ground_leave(&p[1]);
}

// ---------- For system.an ----------

static bool an_ground_path(an_ground_char **out_root, an_ground_char **out_name, const an_str *root, const an_str *name) {
  an_std_error e;
#ifdef _WIN32
  wchar_t *w = an_file_name(root, false, &e);
  *out_root = w ? an_file_full(w, &e) : NULL;
  free(w);
#else
  *out_root = an_file_name(root, false, &e);
#endif
  if (!*out_root) return false;
  if (name->len) return (*out_name = an_file_name(name, true, &e)) != NULL;
  return (*out_name = calloc(1, sizeof **out_name)) != NULL;
}

static const struct { const char *name; an_ground_what what; } an_ground_names[] = {
  {"look", AN_G_LOOK}, {"weigh", AN_G_WEIGH}, {"list", AN_G_LIST}, {"folder", AN_G_FOLDER}, {"move", AN_G_MOVE}, {"copy", AN_G_COPY}, {"back", AN_G_COPY}, {"write", AN_G_WRITE},
  {"replace", AN_G_REPLACE}, {"add", AN_G_ADD}, {"delete", AN_G_DELETE}, {"empty", AN_G_EMPTY}, {"same", AN_G_SAME}, {"root", AN_G_ROOT}, {"part", AN_G_PART}, {"zip", AN_G_ZIP}};

static const char *an_ground_problem(const an_ground_job *j) {
  switch (j->result) {
    case AN_G_GOOD: return NULL;
    case AN_G_LINK: return "it is a link or has another real name, so it is not used";
    case AN_G_NONE: return "it is not there";
    case AN_G_THERE: return "there is already something with this name";
    case AN_G_MANY: return "it has too many files";
    case AN_G_KIND: return "this does not work with it: a file was expected, or a folder";
    case AN_G_DISKS: return "a whole folder cannot be moved to another disk. Move its files";
    case AN_G_MEMORY: return AN_STD_NO_MEMORY;
    case AN_G_DIFFERENT: return "it is different";
    case AN_G_BIG: return "the files are too big: together they can have 200 MB";
    case AN_G_PLACE: return "this folder can never be used: it is a whole disk, a folder of the system, or it has this program inside";
    case AN_G_CODE: break;
  }
#ifdef _WIN32
  switch (j->code) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_DIRECTORY: return "its folder is not there";
    case ERROR_ACCESS_DENIED: return "this program is not allowed to use it, or it is open in another program";
    case ERROR_SHARING_VIOLATION: case ERROR_LOCK_VIOLATION: return "another program is using it";
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: return "the disk is full";
    case ERROR_DIR_NOT_EMPTY: return "the folder is not empty";
    case ERROR_FILENAME_EXCED_RANGE: case ERROR_INVALID_NAME: return "the name is too long or not possible";
  }
#else
  switch (j->code) {
    case ENOENT: case ENOTDIR: return "its folder is not there";
    case EACCES: case EPERM: case EROFS: return "this program is not allowed to use it";
    case EBUSY: case ETXTBSY: return "another program is using it";
    case ENOSPC: case EDQUOT: return "the disk is full";
    case ENOTEMPTY: case EEXIST: return "the folder is not empty";
    case ENAMETOOLONG: return "the name is too long or not possible";
  }
#endif
  return "there is a problem with the disk";
}

static an_ground_job *an_ground_new_job(const char *what, const an_str *root, const an_str *name, const an_str *to_root, const an_str *to, const an_str *data, int64_t from, int64_t most) {
  an_ground_job *j = AN_SYS(calloc(1, sizeof *j), NULL);
  if (!j) an_no_memory();
  for (size_t i = 0; i < sizeof an_ground_names / sizeof *an_ground_names; i++) if (!strcmp(what, an_ground_names[i].name)) j->what = an_ground_names[i].what;
  j->from = from, j->most = !strcmp(what, "back") ? 1 : most;
  bool ok = an_ground_path(&j->root[0], &j->name[0], root, name) && (!to_root || !to_root->len || an_ground_path(&j->root[1], &j->name[1], to_root, to));
  if (ok && data) {
    j->data = AN_SYS(malloc((size_t)data->len + 1), NULL);
    if (!j->data) an_no_memory();
    memcpy(j->data, data->data, (size_t)(j->len = data->len));
  }
  if (!ok) j->result = AN_G_CODE, j->code = ERROR_INVALID_NAME;
  return j;
}

static an_ground_job *an_ground_do(an_ground_job *j) {
  if (j->result != AN_G_GOOD) return j;
  an_end *end = an_task_now ? an_on_end(an_ground_free, j) : NULL;
  if (an_task_now && !end) an_no_memory();
  an_off_thread(an_ground_work, j);
  if (end) an_end_done(end, false);
  an_adopt(j->out);
  return j;
}

static an_ground_job *an_ground_run_job(const char *what, const an_str *root, const an_str *name, const an_str *to_root, const an_str *to, const an_str *data, int64_t from, int64_t most) {
  return an_ground_do(an_ground_new_job(what, root, name, to_root, to, data, from, most));
}

// "": it is done. Else what is wrong
static an_str *an_ground_act(const an_str *what, const an_str *root, const an_str *name, const an_str *to_root, const an_str *to, const an_str *data) {
  char word[16];
  snprintf(word, sizeof word, "%.*s", (int)(what->len > 15 ? 15 : what->len), what->data);
  an_ground_job *j = an_ground_run_job(word, root, name, to_root, to, data, 0, 0);
  const char *why = an_ground_problem(j);
  an_ground_free(j);
  return an_from_c(why ? why : "");
}

// What is there: "1 120 1342..." for a file with its size and time, 2 for a folder, 0 for nothing. Or the names in a folder.
static an_str *an_ground_look(const an_str *what, const an_str *root, const an_str *name, int line) {
  char word[16];
  snprintf(word, sizeof word, "%.*s", (int)(what->len > 15 ? 15 : what->len), what->data);
  an_ground_job *j = an_ground_run_job(word, root, name, NULL, NULL, NULL, 0, 0);
  const char *why = an_ground_problem(j);
  an_str *text = why ? NULL : an_new_text(j->out_len);
  if (text && j->out_len) memcpy(text->data, j->out, (size_t)j->out_len);
  an_ground_free(j);
  if (why) an_fail(an_from_c(why), false, line);
  return text;
}

static an_str *an_ground_part(const an_str *root, const an_str *name, int64_t from, int64_t most, int line) {
  an_ground_job *j = an_ground_run_job("part", root, name, NULL, NULL, NULL, from, most);
  const char *why = an_ground_problem(j);
  an_str *text = why ? NULL : an_new_text(j->out_len);
  if (text && j->out_len) memcpy(text->data, j->out, (size_t)j->out_len);
  an_ground_free(j);
  if (why) an_fail(an_from_c(why), false, line);
  return text;
}

static bool an_ground_is_odd(const an_str *s) { return an_ground_odd(s->data, s->len) || !an_utf8_ok(s->data, s->len); }

static an_str *an_ground_text(const an_str *data) { // NULL when it is not text. The last letter can be cut in the middle
  int64_t len = data->len, less = 0;
  if (len && memchr(data->data, 0, (size_t)len)) return NULL;
  while (less < 4 && less < len && !an_utf8_ok(data->data, len - less)) less++;
  if (!an_utf8_ok(data->data, len - less)) return NULL;
  an_str *text = an_new_text(len - less);
  if (len - less) memcpy(text->data, data->data, (size_t)(len - less));
  return text;
}

static bool an_ground_is_hidden(const an_str *s) { return an_ground_hidden(s->data, s->len); }

static bool an_ground_any_case(void) { // Bills and bills are the same folder
#if defined _WIN32 || defined __APPLE__
  return true;
#else
  return false;
#endif
}

static bool an_ground_admin(void) {
#ifdef _WIN32
  HANDLE t;
  TOKEN_ELEVATION e = {0};
  DWORD n = 0;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return true;
  bool yes = !GetTokenInformation(t, TokenElevation, &e, sizeof e, &n) || e.TokenIsElevated;
  CloseHandle(t);
  return yes;
#else
  return geteuid() == 0;
#endif
}

// Only one plan or undo at a time, also when the program runs on several cores. The system opens the lock when the program ends.
typedef struct {
  an_end *end;
#ifdef _WIN32
  HANDLE file;
#else
  int file;
#endif
} an_ground_lock;

static void *an_ground_alone; // in a program without visits, see near.an
static void **an_ground_here(void) { return an_web_now ? &an_web_now->ground : &an_ground_alone; }

static void an_ground_unlock(void *data) {
  an_ground_lock *l = data;
#ifdef _WIN32
  CloseHandle(l->file);
#else
  close(l->file);
#endif
  if (*an_ground_here() == l) *an_ground_here() = NULL;
  free(l);
}

static void an_ground_let_go(void) {
  if (*an_ground_here()) an_end_done(((an_ground_lock *)*an_ground_here())->end, true);
}

static bool an_ground_hold(void) {
  if (*an_ground_here()) return true;
  an_ground_lock *l = calloc(1, sizeof *l);
  if (!l) an_no_memory();
#ifdef _WIN32
  l->file = CreateFileA("ai-log\\undo\\lock", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
  if (l->file == INVALID_HANDLE_VALUE) return free(l), false;
#else
  l->file = open("ai-log/undo/lock", O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (l->file < 0) return free(l), false;
  if (flock(l->file, LOCK_EX | LOCK_NB)) return close(l->file), free(l), false;
#endif
  l->end = an_on_end(an_ground_unlock, l);
  if (!l->end) return an_ground_unlock(l), false;
  *an_ground_here() = l;
  return true;
}

static void an_ground_start(void) { // the folder for undo
#ifdef _WIN32
  CreateDirectoryA("ai-log", NULL), CreateDirectoryA("ai-log\\undo", NULL);
#else
  mkdir("ai-log", 0700), mkdir("ai-log/undo", 0700);
#endif
}

// Packs `paths` of `root` into a new file. In it they are called `names`
static an_str *an_ground_zip(const an_str *root, const an_list *paths, const an_list *names, const an_str *to_root, const an_str *to) {
  an_str *none = an_from_c("");
  an_ground_job *j = an_ground_new_job("zip", to_root, to, root, none, NULL, 0, 0);
  an_release(none);
  j->files = AN_SYS(calloc((size_t)paths->len + 1, sizeof *j->files), NULL);
  if (!j->files) an_no_memory();
  for (int64_t i = 0; i < paths->len; i++) {
    const an_str *path = ((an_str **)paths->data)[i], *name = ((an_str **)names->data)[i];
    an_std_error e;
    j->files[i].path = an_file_name(path, true, &e);
    j->files[i].name = AN_SYS(malloc(sizeof *name + (size_t)name->len + 1), NULL);
    j->file_count = i + 1;
    if (!j->files[i].name) an_no_memory();
    memcpy(j->files[i].name, name, sizeof *name + (size_t)name->len);
    if (!j->files[i].path) j->result = AN_G_CODE, j->code = ERROR_INVALID_NAME;
  }
  const char *why = an_ground_problem(an_ground_do(j));
  an_ground_free(j);
  return an_from_c(why ? why : "");
}

// ---------- Programs and the computer ----------

// Starts one program without a shell. Its folder is checked like every other place. Gives its number, a new line, and what it wrote.
static an_str *an_ground_program(const an_str *program, const an_list *words, const an_str *root, const an_str *name, int64_t seconds, int line) {
  an_ground_job *j = an_ground_run_job("look", root, name, NULL, NULL, NULL, 0, 0);
  const char *why = an_ground_problem(j);
  if (!why && (!j->out_len || j->out[0] != '2')) why = "the folder is not there";
  an_ground_free(j);
  if (why) return an_fail(an_from_c(why), false, line), NULL;
  an_str *slash = an_from_c("/"), *front = an_join2(root, slash), *folder = name->len ? an_join2(front, name) : an_keep((an_str *)root), *text = NULL, *errors = NULL;
  int64_t code = 0;
  void *visit = an_now->visit;
  an_now->visit = NULL; // a visitor can only name files next to the program. This folder comes from the program itself
  an_program_run(&(an_run){program, words, folder, seconds * 1000}, &code, &text, &errors, line);
  an_now->visit = visit;
  an_release(slash), an_release(front), an_release(folder);
  if (!text) return NULL;
  char first[40];
  snprintf(first, sizeof first, "%lld\n", (long long)code);
  an_buf b = {0};
  an_put_c(&b, first), an_put(&b, text->data, text->len), an_put(&b, errors->data, errors->len);
  an_release(text), an_release(errors);
  return an_buf_text(&b);
}

typedef struct { char name[64]; int64_t size; } an_ground_busy;

static void an_ground_busiest(an_ground_busy top[8], const char *name, int64_t size) {
  int k = 8;
  while (k && top[k - 1].size < size) k--;
  if (k == 8) return;
  memmove(top + k + 1, top + k, sizeof *top * (size_t)(7 - k));
  top[k].size = size;
  snprintf(top[k].name, sizeof top[k].name, "%s", name);
  for (char *c = top[k].name; *c; c++) if ((unsigned char)*c < 32) *c = ' ';
}

#ifdef _WIN32
typedef struct { DWORD size, faults; SIZE_T most, now, a, b, c, d, pages, most_pages; } an_ground_memory; // PROCESS_MEMORY_COUNTERS, without the header psapi.h
__declspec(dllimport) BOOL WINAPI K32EnumProcesses(DWORD *all, DWORD size, DWORD *used);
__declspec(dllimport) BOOL WINAPI K32GetProcessMemoryInfo(HANDLE process, an_ground_memory *memory, DWORD size);
#endif

// Space on the disks of the folders, memory, and the programs that use the most of it
static an_str *an_ground_facts(const an_list *roots) {
  an_buf b = {0};
  char line[200];
  int64_t all = 0, left = 0;
  for (int64_t i = 0; i < roots->len; i++) {
    const an_str *r = ((an_str **)roots->data)[i];
    int64_t room = 0, whole = 0;
#ifdef _WIN32
    an_std_error e;
    wchar_t *w = an_file_name(r, false, &e);
    ULARGE_INTEGER mine, total;
    if (w && GetDiskFreeSpaceExW(w, &mine, &total, NULL)) room = (int64_t)mine.QuadPart, whole = (int64_t)total.QuadPart;
    free(w);
#else
    struct statvfs v;
    if (!statvfs(r->data, &v)) room = (int64_t)v.f_bavail * (int64_t)v.f_frsize, whole = (int64_t)v.f_blocks * (int64_t)v.f_frsize;
#endif
    if (!whole) continue;
    an_put_c(&b, "Disk of "), an_put(&b, r->data, r->len);
    snprintf(line, sizeof line, ": %.1f GB free of %.1f GB\n", (double)room / 1073741824, (double)whole / 1073741824);
    an_put_c(&b, line);
  }
  an_ground_busy top[8] = {0};
#ifdef _WIN32
  MEMORYSTATUSEX m = {.dwLength = sizeof m};
  if (GlobalMemoryStatusEx(&m)) all = (int64_t)m.ullTotalPhys, left = (int64_t)m.ullAvailPhys;
  static DWORD ids[4096];
  DWORD used = 0;
  if (K32EnumProcesses(ids, sizeof ids, &used)) for (DWORD i = 0; i < used / sizeof *ids; i++) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ids[i]);
    wchar_t path[1024];
    DWORD n = 1024;
    an_ground_memory now = {.size = sizeof now};
    if (h && QueryFullProcessImageNameW(h, 0, path, &n) && K32GetProcessMemoryInfo(h, &now, sizeof now)) {
      const wchar_t *cut = wcsrchr(path, '\\');
      char name[200];
      if (WideCharToMultiByte(CP_UTF8, 0, cut ? cut + 1 : path, -1, name, sizeof name, NULL, NULL) > 0) an_ground_busiest(top, name, (int64_t)now.now);
    }
    if (h) CloseHandle(h);
  }
#elif defined __linux__
  FILE *f = fopen("/proc/meminfo", "r");
  while (f && fgets(line, sizeof line, f)) {
    long long kb;
    if (sscanf(line, "MemTotal: %lld", &kb) == 1) all = kb * 1024;
    if (sscanf(line, "MemAvailable: %lld", &kb) == 1) left = kb * 1024;
  }
  if (f) fclose(f);
  DIR *d = opendir("/proc");
  for (struct dirent *p; d && (p = readdir(d));) {
    char path[300], name[64] = "";
    long long pages = 0, resident = 0;
    if (*p->d_name < '0' || *p->d_name > '9') continue;
    snprintf(path, sizeof path, "/proc/%s/statm", p->d_name);
    FILE *s = fopen(path, "r");
    if (s && fscanf(s, "%lld %lld", &pages, &resident) != 2) resident = 0;
    if (s) fclose(s);
    snprintf(path, sizeof path, "/proc/%s/comm", p->d_name);
    s = fopen(path, "r");
    if (s && fgets(name, sizeof name, s)) name[strcspn(name, "\n")] = 0;
    if (s) fclose(s);
    if (resident && *name) an_ground_busiest(top, name, resident * sysconf(_SC_PAGESIZE));
  }
  if (d) closedir(d);
#elif defined __APPLE__
  uint64_t whole = 0;
  size_t size = sizeof whole;
  if (!sysctlbyname("hw.memsize", &whole, &size, NULL, 0)) all = (int64_t)whole, left = (int64_t)an_apple_free_memory();
#endif
  if (all) snprintf(line, sizeof line, "Memory: %.1f GB free of %.1f GB\n", (double)left / 1073741824, (double)all / 1073741824), an_put_c(&b, line);
  for (int i = 0; i < 8 && top[i].size; i++) snprintf(line, sizeof line, "%s%s uses %lld MB\n", i ? "" : "Programs with the most memory:\n", top[i].name, (long long)(top[i].size >> 20)), an_put_c(&b, line);
  an_str *text = an_buf_text(&b);
  if (!an_utf8_ok(text->data, text->len)) an_release(text), text = an_from_c("The facts could not be read");
  return text;
}

#pragma GCC diagnostic pop
#endif
