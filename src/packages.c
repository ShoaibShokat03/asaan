// Reading asaan.json, and finding the file of a package for `import`. See packages.h.
#include "packages.h"
#include <string.h>

bool same_in_windows(const char *a, const char *b) {
  for (; *a && *b; a++, b++) {
    char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a, y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;
    if (x != y) return false;
  }
  return *a == *b;
}

// Windows reads these names as a machine and not as a file, also with an ending: con, con.an, lpt1
static bool is_device(const char *part, size_t len) {
  static const char *const devices[] = {"con", "prn", "aux", "nul", "com", "lpt", "conin$", "conout$"};
  size_t base = 0;
  while (base < len && part[base] != '.') base++;
  while (base && part[base - 1] == ' ') base--;
  for (size_t i = 0; i < sizeof devices / sizeof *devices; i++) {
    size_t n = strlen(devices[i]), k = 0;
    while (k < n && k < base && (part[k] | (part[k] >= 'A' && part[k] <= 'Z' ? 32 : 0)) == devices[i][k]) k++;
    if (k < n) continue;
    if (i < 4 || i > 5 ? base == n : (base == 4 && part[3] >= '0' && part[3] <= '9') || (base == 5 && (unsigned char)part[3] >= 0x80)) return true;
  }
  return false;
}

bool package_name_ok(const char *name, size_t len) {
  if (!len || len > 60 || name[0] < 'a' || name[0] > 'z' || is_device(name, len)) return false;
  for (size_t i = 0; i < len; i++)
    if (!((name[i] >= 'a' && name[i] <= 'z') || (name[i] >= '0' && name[i] <= '9') || name[i] == '-' || name[i] == '_')) return false;
  return true;
}

static bool is_utf8(const char *text) {
  const unsigned char *s = (const unsigned char *)text;
  while (*s) {
    int c = *s, more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
    if (more < 0 || (c == 0xE0 && s[1] < 0xA0) || (c == 0xED && s[1] >= 0xA0) || (c == 0xF0 && s[1] < 0x90) || (c == 0xF4 && s[1] >= 0x90)) return false;
    for (int i = 1; i <= more; i++) if ((s[i] & 0xC0) != 0x80) return false;
    s += more + 1;
  }
  return true;
}

const char *path_problem(const char *path) {
  if (!*path) return "it is empty";
  if (strlen(path) > 180) return "it is too long";
  if (*path == '/') return "it is a full path";
  if (!is_utf8(path)) return "it is not correct text";
  for (const char *c = path; *c; c++) {
    if ((unsigned char)*c < 32 || *c == 127) return "it has a control letter";
    if (*c == ':') return "it has a `:`";
    if (*c == '\\') return "it has a `\\`";
    if (strchr("*?\"<>|", *c)) return "it has a letter that Windows does not allow";
  }
  int depth = 0;
  for (const char *part = path;; part++) {
    size_t n = strcspn(part, "/");
    if (!n) return "a part of it is empty";
    if (n == 2 && !memcmp(part, "..", 2)) return "it leaves its folder with `..`";
    if (part[n - 1] == '.' || part[n - 1] == ' ' || part[0] == ' ') return "a part of it starts with a space, or ends with a point or a space";
    if (is_device(part, n)) return "Windows does not allow this name";
    if (++depth > 20) return "it has too many folders";
    part += n;
    if (!*part) return NULL;
  }
}

// ---------- What a package may use ----------

static const char *const right_names[] = {"files", "internet", "settings", "database", "programs", "email"}; // the order of MAY_FILES and the others

const char *rights_text(unsigned may, const char *between) {
  Buf b = {0};
  for (int i = 0; i < 6; i++) if (may & 1u << i) buf_format(&b, "%s%s", b.len ? between : "", right_names[i]);
  return b.data ? b.data : "nothing";
}

unsigned right_called(const char *word) {
  for (int i = 0; i < 6; i++) if (!strcmp(word, right_names[i])) return 1u << i;
  return 0;
}

// ---------- asaan.json ----------

static const char *text_in(const Json *j, const char *name, const char **problem) {
  const Json *t = json_get(j, name);
  if (!t || t->kind == J_NULL) return NULL;
  bool ok = t->kind == J_TEXT && strlen(t->text) == t->len && t->len <= 1000 && is_utf8(t->text);
  for (size_t i = 0; ok && i < t->len; i++) ok = (unsigned char)t->text[i] >= 32 && t->text[i] != 127;
  if (ok) return t->text;
  *problem = text_format("\"%s\" must be a short text", name);
  return NULL;
}

const char *read_project(const char *text, int len, Project *out) {
  const char *problem = NULL;
  *out = (Project){0};
  if (len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) text += 3, len -= 3; // some editors write this
  const Json *j = json_read(text, (size_t)len);
  if (!j || j->kind != J_OBJECT) return "it is not correct JSON";
  out->json = j;
  out->name = text_in(j, "name", &problem);
  out->version = text_in(j, "version", &problem);
  out->main = text_in(j, "main", &problem);
  const Json *all = json_get(j, "packages");
  if (problem) return problem;
  if (!all || all->kind == J_NULL) return NULL;
  if (all->kind != J_OBJECT) return "\"packages\" must be { }";
  for (const Json *one = all->first; one; one = one->next) {
    if (!package_name_ok(one->name, strlen(one->name))) return text_format("`%s` is not a good name for a package", one->name);
    if (find_need(out, one->name)) return text_format("the package `%s` is there twice", one->name);
    if (one->kind != J_OBJECT) return text_format("the package `%s` must have { \"from\": ..., \"version\": ..., \"sha256\": ... }", one->name);
    const char *from = text_in(one, "from", &problem), *version = text_in(one, "version", &problem), *sha = text_in(one, "sha256", &problem);
    if (!problem && (!from || !*from || !version || !*version)) problem = "it needs \"from\" and \"version\"";
    if (problem) return text_format("the package `%s`: %s", one->name, problem);
    const Json *is_auto = json_get(one, "auto"), *rights = json_get(one, "may");
    unsigned may = 0;
    if (rights && rights->kind != J_LIST) return text_format("the package `%s`: \"may\" must be a list, like: [\"files\", \"internet\"]", one->name);
    for (const Json *r = rights ? rights->first : NULL; r; r = r->next) {
      unsigned right = r->kind == J_TEXT ? right_called(r->text) : 0;
      if (!right) return text_format("the package `%s`: \"may\" can have: %s", one->name, rights_text(MAY_ALL, ", "));
      may |= right;
    }
    if (out->need_count >= 500) return "it has too many packages";
    LIST_ADD(out->needs, out->need_count, out->need_cap, ((Need){one->name, from, version, sha ? sha : "", is_auto && is_auto->kind == J_TRUE, rights != NULL, may}));
  }
  return NULL;
}

const Need *find_need(const Project *p, const char *name) {
  for (int i = 0; i < p->need_count; i++)
    if (!strcmp(p->needs[i].name, name)) return &p->needs[i];
  return NULL;
}

// ---------- While compiling ----------

typedef struct {
  const char *folder; // "" for the program itself, or packages/shop/
  const char *problem; // of its asaan.json
  bool is_there;
  Project project;
} Known;
static Known *known;
static int known_count, known_cap;

const char **used_packages;
static const char **used_mains;
int used_package_count;
static int used_cap, main_count;
const char *(*check_package)(const Need *need, const char **help);

void packages_start(void) {
  known = NULL;
  used_packages = used_mains = NULL;
  known_count = known_cap = used_package_count = used_cap = main_count = 0;
}

static Known project_of(const char *folder) {
  for (int i = 0; i < known_count; i++)
    if (!strcmp(known[i].folder, folder)) return known[i];
  Known k = {.folder = folder};
  int len = 0;
  const char *problem = NULL, *text = read_import ? read_import(text_format("%s" PROJECT_FILE, folder), &len, &problem) : NULL;
  file_tip = NULL;
  k.is_there = text != NULL;
  if (text) k.problem = read_project(text, len, &k.project);
  else if (problem && strcmp(problem, "there is no such file")) k.problem = problem;
  LIST_ADD(known, known_count, known_cap, k);
  return k;
}

size_t package_top(int file) {
  const char *name = files[file].name, *end;
  if (strncmp(name, "packages/", 9) || !(end = strchr(name + 9, '/')) || !project_of("").is_there) return 0;
  return (size_t)(end + 1 - name);
}

bool in_package(int file) { return package_top(file) > 0; }

static const char *package_of(int file) {
  size_t n = package_top(file);
  return n ? text_copy(files[file].name + 9, n - 10) : NULL;
}

const Need *package_need(int file) {
  const char *name = package_of(file);
  if (!name) return NULL;
  for (int i = 0; i < known_count; i++) if (!*known[i].folder) return find_need(&known[i].project, name);
  return NULL;
}

const char *package_called(int file) {
  const char *name = package_of(file);
  return name ? text_format("the package `%s`", name) : files[file].name;
}

void check_own_path(const char *name, int file, Loc loc) {
  size_t top = package_top(file);
  const char *first = text_copy(name + top, strcspn(name + top, "/"));
  if (!same_in_windows(first, "packages") || !name[top + strlen(first)]) return;
  if (top || project_of("").is_there) fatal_at(loc, "Write only the name of the package, like: import { total } from \"shop\"", "A path cannot go into a package");
}

const char *package_main(const char *name, int file, Loc loc) {
  for (int i = 0; i < main_count; i++)
    if (!strcmp(used_packages[i], name) && !in_package(file)) return used_mains[i];
  const char *owner = package_of(file), *help = NULL;
  const Known top = project_of("");
  if (top.problem) fatal_at(loc, NULL, PROJECT_FILE " cannot be used: %s", top.problem);
  if (owner && !strcmp(owner, name)) fatal_at(loc, "Inside a package, write the path of the file: \"./parts" LANG_EXT "\"", "A package cannot import itself");
  if (owner) {
    const Known own = project_of(text_format("packages/%s/", owner));
    if (!own.is_there || own.problem || !find_need(&own.project, name)) fatal_at(loc, "The author of the package can add it with: " LANG " add", "The package `%s` uses `%s`, but its " PROJECT_FILE " does not say so", owner, name);
  }
  const Need *need = find_need(&top.project, name);
  if (!need) fatal_at(loc, text_format("Get it with: " LANG " add github.com/user/%s. For your own file, write: \"./%s" LANG_EXT "\"", name, name), "The package `%s` is not in this project", name);
  const Need *by = owner ? find_need(&top.project, owner) : NULL;
  if (by && by->has_may && need->has_may && need->may & ~by->may) // else `shop` could use files through another package
    fatal_at(loc, text_format("Look at the code of both. Then run: " LANG " allow %s %s", owner, rights_text(need->may & ~by->may, " ")),
             "The package `%s` uses the package `%s`, which may use %s, but `%s` itself may not", owner, name, rights_text(need->may & ~by->may, ", "), owner);
  for (int i = 0; i < main_count; i++)
    if (!strcmp(used_packages[i], name)) return used_mains[i];
  const char *problem = check_package ? check_package(need, &help) : NULL;
  if (problem) fatal_at(loc, help, "%s", problem);
  const char *folder = text_format("packages/%s/", name), *main = NULL;
  const Known own = project_of(folder);
  if (own.problem) fatal_at(loc, "Get it again with: " LANG " install", "The " PROJECT_FILE " of the package `%s` cannot be used: %s", name, own.problem);
  main = own.project.main ? own.project.main : text_format("%s" LANG_EXT, name);
  size_t len = strlen(main), ext = strlen(LANG_EXT);
  if (path_problem(main) || len <= ext || strcmp(main + len - ext, LANG_EXT)) fatal_at(loc, NULL, "The " PROJECT_FILE " of the package `%s` has a wrong \"main\"", name);
  main = text_format("%s%s", folder, main);
  int size = 0;
  if (!read_import(main, &size, &problem)) fatal_at(loc, "Get it with: " LANG " install", "The package `%s` is not installed", name);
  int cap = used_cap;
  LIST_ADD(used_mains, main_count, cap, main);
  LIST_ADD(used_packages, used_package_count, used_cap, name);
  return main;
}

void check_package_part(const Token *t) {
  static const char *const closed[] = {"page", "api", "tool", "webhook", "socket", "group", "before", "after", "server", "sitemap", "layout", "offline", "job", "event", "on", "every", "table", "change", "theme", "state", "saved"};
  const Token *after = t + 1;
  if (t->kind == T_NAME && !strcmp(t->text, "unsafe") && after->kind == T_NAME) fatal_at(t->loc, "A mistake in C code can break the whole program, so only the program itself can use it.", "A package cannot use C libraries");
  if (t->kind != T_NAME && t->kind != T_KEYWORD) return;
  for (size_t i = 0; i < sizeof closed / sizeof *closed; i++)
    if (!strcmp(t->text, closed[i]) && (after->kind == T_NAME || after->kind == T_STRING || after->kind == T_INT || after->kind == T_KEYWORD || after->kind == '{' || after->kind == '('))
      fatal_at(t->loc, "Pages, apis, jobs and tables belong to the program. A package has functions, classes, enums, constants, styles and views.", "A package cannot have `%s`", t->text);
}
