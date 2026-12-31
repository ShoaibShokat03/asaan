// Packages: code of other people, in the folder packages\name next to the main file. The file asaan.json says which ones.
// This part only reads. Getting and removing packages is in packages_install.h.
#ifndef AN_PACKAGES_H
#define AN_PACKAGES_H
#include "json_read.h"

#define PROJECT_FILE "asaan.json"

// What a package may use. The words are in packages.c
enum { MAY_FILES = 1, MAY_INTERNET = 2, MAY_SETTINGS = 4, MAY_DATABASE = 8, MAY_PROGRAMS = 16, MAY_EMAIL = 32, MAY_ALL = 63 };
const char *rights_text(unsigned may, const char *between); // files, internet
unsigned right_called(const char *word); // 0: there is no such right

// One line of "packages" in asaan.json.
typedef struct {
  const char *name;    // for import
  const char *from;    // github.com/user/name, or a folder
  const char *version; // the tag, such as v1.2.0
  const char *sha256;  // of the content. "" when it is not there
  bool is_auto;        // only here because another package needs it
  bool has_may;        // "may" is there
  unsigned may;
} Need;

typedef struct {
  const Json *json;
  const char *name, *version, *main; // NULL when they are not there
  Need *needs;
  int need_count, need_cap;
} Project;

const char *read_project(const char *text, int len, Project *out); // gives a problem, or NULL
const Need *find_need(const Project *p, const char *name);
bool package_name_ok(const char *name, size_t len); // small letters, digits, - and _
const char *path_problem(const char *path); // NULL: this path stays in its folder, and every system can have it
bool same_in_windows(const char *a, const char *b); // big and small letters are the same

// ---------- While compiling ----------

void packages_start(void); // forgets the last program
bool in_package(int file); // is this file part of a package?
size_t package_top(int file); // the letters of packages/shop/ in the name of the file, or 0
const Need *package_need(int file); // the line in asaan.json of the package of this file, or NULL
const char *package_called(int file); // "the package `shop`", or the name of the file
const char *package_main(const char *name, int file, Loc loc); // for import { x } from "shop"
void check_own_path(const char *name, int file, Loc loc); // stops when a path goes into a package
void check_package_part(const Token *t); // packages cannot have pages and the like
extern const char **used_packages; // the names of the packages that the last program uses
extern int used_package_count;
extern const char **used_mains; // the main file of each of them
// Is the content still the one of asaan.json? Gives a problem, or NULL. The command line sets this.
extern const char *(*check_package)(const Need *need, const char **help);

#endif
