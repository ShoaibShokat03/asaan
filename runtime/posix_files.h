// Linux and macOS: file names and the work with files for std.h.
// With a base folder, a path can come from a visitor. Then each folder on the way is opened by itself and no
// link is followed, so nobody can lead the program out of the base folder, also not at the last moment.
#ifndef AN_POSIX_FILES_H
#define AN_POSIX_FILES_H

#define AN_PATH_MOST 32000                // letters in a whole path, as on Windows
#define AN_FILE_MOST ((int64_t)256 << 20) // bytes in one file that is read or written as a whole

// std.h looks at these errors. On Windows they are numbers of Windows, here those of `errno`.
#define ERROR_FILE_NOT_FOUND ENOENT
#define ERROR_PATH_NOT_FOUND ENOENT
#define ERROR_DIRECTORY ENOTDIR
#define ERROR_INVALID_NAME ENAMETOOLONG
#define ERROR_ACCESS_DENIED EACCES
#define ERROR_SHARING_VIOLATION EBUSY
#define ERROR_LOCK_VIOLATION ETXTBSY
#define ERROR_DISK_FULL ENOSPC
#define ERROR_HANDLE_DISK_FULL EDQUOT

#ifdef __linux__
#define AN_FOLDER_ONLY (O_PATH | O_DIRECTORY | O_CLOEXEC) // also works for a folder whose names we may not read
#else
#define AN_FOLDER_ONLY (O_RDONLY | O_DIRECTORY | O_CLOEXEC)
#endif

typedef enum { AN_FILE_READ, AN_FILE_WRITE, AN_FILE_APPEND, AN_FILE_EXISTS, AN_FILE_LIST, AN_FILE_REMOVE, AN_FILE_MAKE, AN_FILE_PART, AN_FILE_NEW } an_file_what; // the last two: see disk.h
typedef enum { AN_FILE_GOOD, AN_FILE_WINDOWS, AN_FILE_OUTSIDE, AN_FILE_IS_FOLDER, AN_FILE_IS_FILE, AN_FILE_TOO_BIG, AN_FILE_MEMORY } an_file_result;

typedef struct { bool open; int folder, file; const char *name; char temp[64]; } an_file_new; // `name` is inside the path of the job

typedef struct {
  an_file_what what;
  char *path, *base; // base may be NULL
  char *data;        // to write, or what was read; for a list: names, each with a zero after it
  int64_t len;
  an_file_result result; // AN_FILE_WINDOWS: `code` says it
  DWORD code;
  int64_t from, size, whole, time; // for AN_FILE_PART
  char *room;
  an_file_new made;
} an_file_job;

static bool an_file_busy(DWORD code) { return code == EBUSY || code == EACCES || code == ETXTBSY; }

// Checks the name, and gives a copy to free, or NULL. `inside`: it must stay in a folder, so it cannot start
// at the top or go up. As on Windows, a \ is also a sign between folders.
static char *an_file_name(const an_str *path, bool inside, an_std_error *e) {
  if (path->len < 1 || path->len > AN_PATH_MOST) return an_std_fail(e, AN_STD_BAD_INPUT, "The file name is empty or too long", NULL), NULL;
  char *s = AN_SYS(malloc((size_t)path->len + 1), NULL);
  if (!s) return an_std_fail(e, AN_STD_SERVER, AN_STD_NO_MEMORY, NULL), NULL;
  int64_t len = path->len;
  bool ok = an_utf8_ok(path->data, len), only_dot = len == 1 && path->data[0] == '.';
  for (int64_t i = 0; ok && i < len; i++) {
    s[i] = path->data[i] == '\\' ? '/' : path->data[i];
    ok = (unsigned char)s[i] >= 32 && s[i] != 127 && (!inside || !strchr("<>\"|?*:", s[i])); // a website must work in the same way everywhere
  }
  s[len] = 0;
  if (ok && !inside) while (len > 1 && s[len - 1] == '/') s[--len] = 0;
  if (ok && inside && !only_dot)
    for (int64_t at = 0; ok && at <= len;) {
      int64_t end = at;
      while (end < len && s[end] != '/') end++;
      ok = end > at && s[end - 1] != '.' && s[end - 1] != ' ' && end - at < 256;
      at = end + 1;
    }
  if (ok) return s;
  free(s);
  return an_std_fail(e, AN_STD_BAD_INPUT, "The file name `%` is not correct", path), NULL;
}

// ---------- The work itself, on another thread: plain bytes only ----------

static void an_file_job_free(void *data) {
  an_file_job *j = data;
  free(j->path);
  free(j->base);
  free(j->data);
  free(j);
}

static bool an_file_bad(an_file_job *j, an_file_result result) {
  int code = errno;
  j->code = (DWORD)(code == EPERM || code == EROFS ? EACCES : code);
  j->result = result;
  return false;
}
static bool an_file_wrong(an_file_job *j, int code) { return errno = code, an_file_bad(j, AN_FILE_WINDOWS); }

static bool an_file_is_own(const struct stat *info) { // the program that runs now. It can have any name
  static dev_t device; // the same for every thread
  static ino_t number;
  static int known; // 1: yes, 2: it could not be found
  if (!__atomic_load_n(&known, __ATOMIC_ACQUIRE)) {
    struct stat own;
#ifdef __APPLE__
    char path[4096];
    uint32_t size = sizeof path;
    bool found = !_NSGetExecutablePath(path, &size) && !stat(path, &own);
#else
    bool found = !stat("/proc/self/exe", &own);
#endif
    if (found) device = own.st_dev, number = own.st_ino;
    __atomic_store_n(&known, found ? 1 : 2, __ATOMIC_RELEASE);
  }
  return known == 1 && info->st_dev == device && info->st_ino == number;
}

// Opens the folder that the file is in, and gives the last part of the path. -1 after an error.
static int an_file_place(an_file_job *j, const char **name) {
  char *slash = strrchr(j->path, '/');
  *name = slash ? slash + 1 : j->path;
  if (!j->base) {
    if (!**name || !strcmp(*name, ".") || !strcmp(*name, "..")) { // the folder itself
      int folder = open(j->path, AN_FOLDER_ONLY);
      *name = ".";
      if (folder < 0) an_file_bad(j, AN_FILE_WINDOWS);
      return folder;
    }
    if (!slash) return AT_FDCWD;
    char first = slash == j->path ? slash[1] : 0;
    *(slash == j->path ? slash + 1 : slash) = 0;
    int folder = open(j->path, AN_FOLDER_ONLY);
    if (folder < 0) an_file_bad(j, AN_FILE_WINDOWS);
    if (slash == j->path) slash[1] = first;
    else *slash = '/';
    return folder;
  }
  int folder = open(j->base, AN_FOLDER_ONLY);
  if (folder < 0) return an_file_bad(j, AN_FILE_WINDOWS), -1;
  char *part = j->path;
  for (char *end; (end = strchr(part, '/')); part = end + 1) {
    *end = 0;
    int next = openat(folder, part, AN_FOLDER_ONLY | O_NOFOLLOW);
    if (next < 0) {
      int code = errno;
      struct stat info;
      bool link = !fstatat(folder, part, &info, AT_SYMLINK_NOFOLLOW) && S_ISLNK(info.st_mode);
      errno = code;
      an_file_bad(j, link ? AN_FILE_OUTSIDE : AN_FILE_WINDOWS);
    }
    *end = '/';
    close(folder);
    if (next < 0) return -1;
    folder = next;
  }
  return folder;
}
static void an_file_leave(int folder) {
  int code = errno;
  if (folder >= 0) close(folder);
  errno = code;
}

// What is at this place? With a base folder, a link or the program itself is as if it were outside.
static bool an_file_look(an_file_job *j, int folder, const char *name, struct stat *info) {
  if (fstatat(folder, name, info, j->base ? AT_SYMLINK_NOFOLLOW : 0)) return an_file_bad(j, AN_FILE_WINDOWS);
  if (j->base && (S_ISLNK(info->st_mode) || an_file_is_own(info))) return an_file_bad(j, AN_FILE_OUTSIDE);
  return true;
}

static bool an_file_do_read(an_file_job *j, int folder, const char *name) {
  struct stat info;
  int h = AN_SYS(openat(folder, name, O_RDONLY | O_CLOEXEC | (j->base ? O_NOFOLLOW | O_NONBLOCK : 0)), -1);
  if (h < 0) {
    int code = errno;
    if (j->base && !an_file_look(j, folder, name, &info) && j->result == AN_FILE_OUTSIDE) return false;
    return an_file_wrong(j, code);
  }
  bool ok = !fstat(h, &info) || an_file_bad(j, AN_FILE_WINDOWS);
  if (ok && S_ISDIR(info.st_mode)) ok = an_file_bad(j, AN_FILE_IS_FOLDER);
  if (ok && j->base && (!S_ISREG(info.st_mode) || an_file_is_own(&info))) ok = an_file_bad(j, AN_FILE_OUTSIDE);
  if (ok && info.st_size > AN_FILE_MOST) ok = an_file_bad(j, AN_FILE_TOO_BIG);
  // Some files of the system, such as those in /proc, say that they have 0 bytes. So read until the end.
  for (int64_t room = 0; ok;) {
    if (j->len == room) {
      int64_t more = room ? room * 2 : info.st_size > 0 ? info.st_size + 1 : 4096;
      char *bigger = AN_SYS(realloc(j->data, (size_t)more), NULL);
      if (!bigger) {
        ok = an_file_bad(j, AN_FILE_MEMORY);
        if (info.st_size > j->len) j->len = info.st_size; // for the message
        break;
      }
      j->data = bigger;
      room = more;
    }
    ssize_t got = AN_SYS(read(h, j->data + j->len, (size_t)(room - j->len > 1 << 20 ? 1 << 20 : room - j->len)), -1);
    if (got < 0 && errno == EINTR) continue;
    if (got < 0) ok = an_file_bad(j, AN_FILE_WINDOWS);
    if (got <= 0) break;
    j->len += got;
    if (j->len > AN_FILE_MOST) ok = an_file_bad(j, AN_FILE_TOO_BIG);
  }
  close(h);
  return ok;
}

static bool an_file_put(an_file_job *j, int h, const char *data, int64_t len) {
  for (int64_t at = 0; at < len;) {
    ssize_t put = AN_SYS(write(h, data + at, (size_t)(len - at > 1 << 20 ? 1 << 20 : len - at)), -1);
    if (put < 0 && errno == EINTR) continue;
    if (put <= 0) return an_file_bad(j, AN_FILE_WINDOWS);
    at += put;
  }
  return true;
}
static bool an_file_keep(an_file_job *j, int h) { return !AN_SYS(fsync(h), -1) || an_file_bad(j, AN_FILE_WINDOWS); } // really on the disk

// A new file is written next to the old one, and then put in its place in one step. So other
// programs, and a computer that loses its power, see the old file or the new one, never a half.
// After this, an_file_new_end must always be called. `folder` stays open until then.
static bool an_file_new_open(an_file_job *j, int folder, const char *name) {
  an_file_new *n = &j->made;
  struct stat info;
  bool there = !fstatat(folder, name, &info, j->base ? AT_SYMLINK_NOFOLLOW : 0);
  if (there && j->base && !an_file_look(j, folder, name, &info)) return false;
  if (there && S_ISDIR(info.st_mode)) return an_file_bad(j, AN_FILE_IS_FOLDER);
  if (there && !S_ISREG(info.st_mode)) return an_file_bad(j, AN_FILE_OUTSIDE);
  if (there && faccessat(folder, name, W_OK, AT_EACCESS)) return an_file_bad(j, AN_FILE_WINDOWS);
  uint64_t number;
  if (!an_random(&number, sizeof number)) return an_file_wrong(j, EIO);
  snprintf(n->temp, sizeof n->temp, ".asaan-%016llx.tmp", (unsigned long long)number);
  int h = AN_SYS(openat(folder, n->temp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0666), -1);
  if (h < 0) return an_file_bad(j, AN_FILE_WINDOWS);
  if (there) { // the new file has the owner and the permissions of the old one
    if (fchown(h, info.st_uid, info.st_gid)) {} // only the administrator may give a file away
    if (fchmod(h, info.st_mode & 0777)) {}
  }
  n->folder = folder, n->file = h, n->name = name, n->open = true;
  return true;
}

// Puts the new file in its place, or removes it when something went wrong. Does not close the folder.
static bool an_file_new_end(an_file_job *j, bool ok) {
  an_file_new *n = &j->made;
  if (!n->open) return false;
  ok = ok && an_file_keep(j, n->file);
  if (close(n->file) && ok) ok = an_file_bad(j, AN_FILE_WINDOWS);
  if (ok && AN_SYS(renameat(n->folder, n->temp, n->folder, n->name), -1)) ok = an_file_bad(j, AN_FILE_WINDOWS);
  int h;
  if (!ok) unlinkat(n->folder, n->temp, 0);
  else if ((h = openat(n->folder, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC)) >= 0) fsync(h), close(h); // its new name too
  n->open = false;
  return ok;
}

static bool an_file_do_write(an_file_job *j, int folder, const char *name) {
  struct stat info;
  if (!j->base && !fstatat(folder, name, &info, 0) && !S_ISREG(info.st_mode) && !S_ISDIR(info.st_mode)) { // such as /dev/stdout
    int h = openat(folder, name, O_WRONLY | O_CLOEXEC);
    if (h < 0) return an_file_bad(j, AN_FILE_WINDOWS);
    bool ok = an_file_put(j, h, j->data, j->len);
    return close(h), ok;
  }
  return an_file_new_end(j, an_file_new_open(j, folder, name) && an_file_put(j, j->made.file, j->data, j->len));
}

// One part of a file, into j->room. With size 0 only its whole size and its time.
static bool an_file_do_part(an_file_job *j, int folder, const char *name) {
  struct stat info;
  if (!an_file_look(j, folder, name, &info)) return false;
  if (S_ISDIR(info.st_mode)) return an_file_bad(j, AN_FILE_IS_FOLDER);
  if (!S_ISREG(info.st_mode)) return an_file_bad(j, AN_FILE_OUTSIDE);
  int h = AN_SYS(openat(folder, name, O_RDONLY | O_CLOEXEC | (j->base ? O_NOFOLLOW | O_NONBLOCK : 0)), -1);
  if (h < 0) return an_file_bad(j, AN_FILE_WINDOWS);
  bool ok = !fstat(h, &info) || an_file_bad(j, AN_FILE_WINDOWS);
  if (ok && (!S_ISREG(info.st_mode) || (j->base && an_file_is_own(&info)))) ok = an_file_bad(j, AN_FILE_OUTSIDE);
  if (ok) {
#ifdef __APPLE__
    j->time = (int64_t)info.st_mtimespec.tv_sec * 1000000000 + info.st_mtimespec.tv_nsec;
#else
    j->time = (int64_t)info.st_mtim.tv_sec * 1000000000 + info.st_mtim.tv_nsec;
#endif
    j->whole = info.st_size;
  }
  while (ok && j->len < j->size) {
    ssize_t got = AN_SYS(pread(h, j->room + j->len, (size_t)(j->size - j->len > 1 << 20 ? 1 << 20 : j->size - j->len), (off_t)(j->from + j->len)), -1);
    if (got < 0 && errno == EINTR) continue;
    if (got < 0) ok = an_file_bad(j, AN_FILE_WINDOWS);
    if (got <= 0) break; // someone made it shorter
    j->len += got;
  }
  close(h);
  return ok;
}

// Adds to the end. If something goes wrong, the file gets its old length again. Only when the
// computer itself stops at that moment, a part can stay.
static bool an_file_do_append(an_file_job *j, int folder, const char *name) {
  struct stat info;
  if (j->base && !fstatat(folder, name, &info, AT_SYMLINK_NOFOLLOW) && !an_file_look(j, folder, name, &info)) return false;
  int h = AN_SYS(openat(folder, name, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | (j->base ? O_NOFOLLOW | O_NONBLOCK : 0), 0666), -1);
  if (h < 0) return an_file_bad(j, errno == EISDIR ? AN_FILE_IS_FOLDER : AN_FILE_WINDOWS);
  bool ok = !fstat(h, &info) || an_file_bad(j, AN_FILE_WINDOWS), is_file = ok && S_ISREG(info.st_mode);
  if (ok && j->base && (!is_file || an_file_is_own(&info))) ok = an_file_bad(j, AN_FILE_OUTSIDE);
  for (int i = 0; ok && is_file && flock(h, LOCK_EX | LOCK_NB); i++) { // others that add to this file must wait for their turn
    if (errno != EWOULDBLOCK && errno != EINTR) break; // some disks of other computers cannot do this
    if (i == 40) ok = an_file_wrong(j, EBUSY);
    else Sleep(25);
  }
  off_t end = ok && is_file ? lseek(h, 0, SEEK_END) : 0;
  if (ok && !(an_file_put(j, h, j->data, j->len) && (!is_file || an_file_keep(j, h)))) {
    ok = false;
    if (is_file && end >= 0 && ftruncate(h, end)) {}
  }
  close(h);
  return ok;
}

static bool an_file_do_exists(an_file_job *j, int folder, const char *name) {
  struct stat info;
  return an_file_look(j, folder, name, &info);
}

static bool an_file_do_list(an_file_job *j, int folder, const char *name) {
  struct stat info;
  if (!an_file_look(j, folder, name, &info)) return false;
  int h = openat(folder, name, O_RDONLY | O_DIRECTORY | O_CLOEXEC | (j->base ? O_NOFOLLOW : 0));
  DIR *all = h < 0 ? NULL : AN_SYS(fdopendir(h), NULL);
  if (!all) {
    an_file_bad(j, AN_FILE_WINDOWS);
    if (h >= 0) close(h);
    return false;
  }
  an_bytes names = {0};
  bool ok = true;
  while (ok) {
    errno = 0;
    struct dirent *d = readdir(all);
    if (!d) {
      if (errno) ok = an_file_bad(j, AN_FILE_WINDOWS);
      break;
    }
    const char *s = d->d_name;
    int64_t n = (int64_t)strlen(s);
    if (!strcmp(s, ".") || !strcmp(s, "..") || !strncmp(s, ".asaan-", 7) || !an_utf8_ok(s, n)) continue; // .asaan-: files that are being written now
    an_grow_add(&names, s, n + 1);
    if (names.failed) ok = an_file_bad(j, AN_FILE_MEMORY);
    else if (names.len > 64 << 20) ok = an_file_bad(j, AN_FILE_TOO_BIG);
  }
  closedir(all);
  j->data = names.data;
  j->len = names.len;
  return ok;
}

// Removes one file. A link is removed itself, never the file that it leads to. Never a folder.
static bool an_file_do_remove(an_file_job *j, int folder, const char *name) {
  struct stat info;
  if (fstatat(folder, name, &info, AT_SYMLINK_NOFOLLOW)) return an_file_bad(j, AN_FILE_WINDOWS);
  if (S_ISDIR(info.st_mode)) return an_file_bad(j, AN_FILE_IS_FOLDER);
  if (j->base && an_file_is_own(&info)) return an_file_bad(j, AN_FILE_OUTSIDE);
  return !unlinkat(folder, name, 0) || an_file_bad(j, AN_FILE_WINDOWS);
}

// Makes one folder, in a folder that exists. It is fine when it is already there.
static bool an_file_do_make(an_file_job *j, int folder, const char *name) {
  struct stat info;
  if (!mkdirat(folder, name, 0777)) return true;
  if (errno != EEXIST) return an_file_bad(j, AN_FILE_WINDOWS);
  return an_file_look(j, folder, name, &info) && (S_ISDIR(info.st_mode) || an_file_bad(j, AN_FILE_IS_FILE));
}

static void an_file_work(void *data) {
  an_file_job *j = data;
  if ((j->what == AN_FILE_WRITE || j->what == AN_FILE_NEW) && !j->base) { // a link: write the file that it leads to, and keep the link
    struct stat info;
    char *real = !lstat(j->path, &info) && S_ISLNK(info.st_mode) ? realpath(j->path, NULL) : NULL;
    size_t n = real ? strlen(real) + 1 : 0;
    char *copy = n ? malloc(n) : NULL;
    if (copy) memcpy(copy, real, n), free(j->path), j->path = copy;
    an_system_free(real);
  }
  const char *name;
  int folder = an_file_place(j, &name);
  if (folder < 0 && folder != AT_FDCWD) return;
  switch (j->what) {
    case AN_FILE_READ: an_file_do_read(j, folder, name); break;
    case AN_FILE_WRITE: an_file_do_write(j, folder, name); break;
    case AN_FILE_APPEND: an_file_do_append(j, folder, name); break;
    case AN_FILE_EXISTS: an_file_do_exists(j, folder, name); break;
    case AN_FILE_LIST: an_file_do_list(j, folder, name); break;
    case AN_FILE_REMOVE: an_file_do_remove(j, folder, name); break;
    case AN_FILE_MAKE: an_file_do_make(j, folder, name); break;
    case AN_FILE_PART: an_file_do_part(j, folder, name); break;
    case AN_FILE_NEW: if (an_file_new_open(j, folder, name)) return; break; // the folder stays open until the file is ready
  }
  an_file_leave(folder);
}

// Prepares the paths of the job. See an_file_run in std.h.
static bool an_file_paths(an_file_job *j, const an_str *path, const an_str *base, an_std_error *e) {
  j->path = an_file_name(path, base != NULL, e);
  if (!j->path || !base) return j->path != NULL;
  j->base = an_file_name(base, false, e);
  if (!j->base) return false;
  if (!strcmp(j->path, ".") && j->what != AN_FILE_LIST && j->what != AN_FILE_EXISTS) return an_std_fail(e, AN_STD_BAD_INPUT, "The file name `%` is not correct", path);
  return true;
}
#endif
