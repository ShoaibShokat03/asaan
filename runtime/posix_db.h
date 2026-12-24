// Linux and macOS: finding the database libraries for db.h.
#ifndef AN_POSIX_DB_H
#define AN_POSIX_DB_H

typedef char an_db_letter;
#define AN_DB_NAME(name) name
#define an_db_win_find(lib, name) dlsym(lib, name)
#define an_db_win_free(lib) dlclose(lib)

#ifdef __APPLE__ // the first folder of Homebrew is for Apple's own processors, the second one for Intel
static const char *const an_db_sqlite_names[] = {"/usr/lib/libsqlite3.dylib", NULL};
static const char *const an_db_mysql_names[] = {
  "/opt/homebrew/opt/mariadb-connector-c/lib/mariadb/libmariadb.3.dylib", "/usr/local/opt/mariadb-connector-c/lib/mariadb/libmariadb.3.dylib",
  "/opt/homebrew/opt/mariadb-connector-c/lib/libmariadb.3.dylib", "/usr/local/opt/mariadb-connector-c/lib/libmariadb.3.dylib",
  "/opt/homebrew/opt/mysql-client/lib/libmysqlclient.dylib", "/usr/local/opt/mysql-client/lib/libmysqlclient.dylib", NULL};
static const char *const an_db_postgres_names[] = {"/opt/homebrew/opt/libpq/lib/libpq.5.dylib", "/usr/local/opt/libpq/lib/libpq.5.dylib", NULL};
#else
static const char *const an_db_sqlite_names[] = {"libsqlite3.so.0", NULL};
static const char *const an_db_mysql_names[] = {"libmariadb.so.3", "libmysqlclient.so.24", "libmysqlclient.so.23", "libmysqlclient.so.22", "libmysqlclient.so.21", NULL};
static const char *const an_db_postgres_names[] = {"libpq.so.5", NULL};
#endif

static void *an_db_load(const char *const *names, const char *path_setting, const char *what, an_db_error *e) {
  const char *path = path_setting ? getenv(path_setting) : NULL;
  void *lib = NULL;
  if (path && *path) {
    if (path[0] != '/') { an_db_fail(e, AN_DB_BAD_USE, "%s must be the full path of a file, such as /usr/lib/file.so", path_setting); return NULL; }
    lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) an_db_fail(e, AN_DB_BAD_USE, "The file in %s could not be loaded. It must be the %s", path_setting, what);
    return lib;
  }
  for (; *names && !lib; names++) lib = dlopen(*names, RTLD_NOW | RTLD_LOCAL); // only the folders of the system
  if (!lib && path_setting) an_db_fail(e, AN_DB_BAD_USE, "The %s was not found. Install it, or write its full path in %s", what, path_setting);
  else if (!lib) an_db_fail(e, AN_DB_BAD_USE, "The %s was not found. Install it", what);
  return lib;
}
#endif
