// Which files of the folder `public` visitors may get. The compiler uses the same rule when it puts
// the folder inside a program.
#ifndef AN_PUBLIC_H
#define AN_PUBLIC_H
#include <stdbool.h>
#include <string.h>

static bool an_public_same(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++)
    if ((a[i] >= 'A' && a[i] <= 'Z' ? a[i] + 32 : a[i]) != b[i]) return false;
  return true;
}

// One name in a path. Never: names that start with a dot (.env, .git), code, databases, keys and backups,
// and names that Windows reads in its own way.
static inline bool an_public_name_ok(const char *name, size_t n) {
  static const char *const closed[] = {"an", "env", "db", "db-wal", "db-shm", "db-journal", "sqlite", "sqlite3", "sql", "key", "pem", "pfx", "p12", "bak", "log", "ini"};
  static const char well_known[] = ".well-known";
  const char *dot = NULL;
  if (!n || n > 200) return false;
  if (*name == '.' && (n != sizeof well_known - 1 || memcmp(name, well_known, n))) return false;
  if (name[n - 1] == '.' || name[n - 1] == ' ') return false;
  for (size_t i = 0; i < n; i++) {
    if ((unsigned char)name[i] < 0x20 || name[i] == 0x7F || strchr("\\/:*?\"<>|~", name[i])) return false;
    if (name[i] == '.') dot = name + i + 1;
  }
  for (size_t i = 0; dot && i < sizeof closed / sizeof *closed; i++)
    if ((size_t)(name + n - dot) == strlen(closed[i]) && an_public_same(dot, closed[i], strlen(closed[i]))) return false;
  return true;
}

// A whole path without a / in front, such as images/logo.png
static inline bool an_public_path_ok(const char *path, size_t n) {
  for (size_t from = 0, i = 0; i <= n; i++) {
    if (i < n && path[i] != '/') continue;
    if (!an_public_name_ok(path + from, i - from)) return false;
    from = i + 1;
  }
  return n > 0;
}

#endif
