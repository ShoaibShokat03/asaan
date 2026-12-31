// asaan add, remove, install, update and packages. Part of tools.c.
// Nothing of a package runs here. All packages are first read into memory and checked, and only then written.
#include "packages_system.h"
#include "unpack.h"
#include <stdarg.h>

#define MOST_FILES 2000
#define MOST_BYTES (20u << 20)     // in one package, and in one download
#define MOST_OPENED (100u << 20)   // of an archive, with the files that are left out

static const char *trouble; // why the last step did not work
static const char *trouble_help;

static bool wrong(const char *help, const char *fmt, ...) __attribute__((format(AN_PRINTF, 2, 3)));
static bool wrong(const char *help, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  char text[3000];
  vsnprintf(text, sizeof text, fmt, args);
  va_end(args);
  trouble = text_copy(text, strlen(text));
  trouble_help = help;
  return false;
}

static const char *project_top = ""; // the folder of asaan.json, with a slash at the end, or empty
static const char *in_top(const char *path) { return is_full_path(path) ? path : text_format("%s%s", project_top, path); }
static const char *place_of_package(const char *name) { return in_top(text_format("packages/%s", name)); }

// ---------- What is in a package ----------

typedef struct { const char *path; const unsigned char *data; size_t len; } Piece;
typedef struct {
  Piece *files;
  int count, cap;
  size_t size;
  const char *sha256, *name;
  const char *top; // of an archive
  Project project;
} Content;

// Only code, text, and the files for visitors. Everything else stays outside: programs, settings, tests with odd files.
static bool is_kept(const char *path) {
  static const char *const endings[] = {"an", "md", "txt", "json", "csv"}, *const names[] = {"LICENSE", "README", "NOTICE", "CHANGELOG"};
  if (same_in_windows(text_copy(path, strcspn(path, "/")), "packages")) return false;
  for (const char *part = path; part; part = strchr(part, '/') ? strchr(part, '/') + 1 : NULL) if (*part == '.') return false;
  if (!strncmp(path, "public/", 7)) return true;
  const char *slash = strrchr(path, '/'), *name = slash ? slash + 1 : path, *dot = strrchr(name, '.');
  for (size_t i = 0; dot && i < sizeof endings / sizeof *endings; i++) if (!strcmp(dot + 1, endings[i])) return true;
  for (size_t i = 0; !dot && i < sizeof names / sizeof *names; i++) if (!strcmp(name, names[i])) return true;
  return false;
}

static const char *add_piece(Content *c, const char *path, const unsigned char *data, size_t len) {
  if (c->count >= MOST_FILES) return "it has more than 2000 files";
  if (len > MOST_BYTES - c->size) return "it is bigger than 20 MB";
  c->size += len;
  LIST_ADD(c->files, c->count, c->cap, ((Piece){path, data, len}));
  return NULL;
}

static int by_path(const void *a, const void *b) { return strcmp(((const Piece *)a)->path, ((const Piece *)b)->path); }

// The SHA-256 of every path, size and content, in the order of the paths.
static bool finish_content(Content *c) {
  Sha sha = {0};
  if (c->count) qsort(c->files, (size_t)c->count, sizeof *c->files, by_path);
  for (int i = 0; i < c->count; i++) {
    const char *size = text_format("%llu", (unsigned long long)c->files[i].len);
    sha_add(&sha, c->files[i].path, strlen(c->files[i].path) + 1);
    sha_add(&sha, size, strlen(size) + 1);
    sha_add(&sha, c->files[i].data, c->files[i].len);
  }
  c->sha256 = sha_text(&sha);
  return true;
}

static const Piece *piece_called(const Content *c, const char *path) {
  for (int i = 0; i < c->count; i++) if (!strcmp(c->files[i].path, path)) return &c->files[i];
  return NULL;
}

// Is this really a package? `from` gives its name when its asaan.json does not.
static bool check_content(Content *c, const char *from) {
  const Piece *file = piece_called(c, PROJECT_FILE);
  if (file) {
    const char *problem = file->len > 1000000 ? "it is too big" : read_project(text_copy((const char *)file->data, file->len), (int)file->len, &c->project);
    if (problem) return wrong(NULL, "The " PROJECT_FILE " of %s cannot be used: %s", from, problem);
  }
  for (int i = 0; i < c->count; i++)
    for (int k = 0; k < i; k++) // Windows can keep only one of them
      if (same_in_windows(c->files[i].path, c->files[k].path)) return wrong(NULL, "%s cannot be used: `%s` and `%s` have the same name on Windows", from, c->files[k].path, c->files[i].path);
  const char *slash = strrchr(from, '/'), *last = slash ? slash + 1 : from;
  char *name = text_copy(last, strlen(last));
  for (char *s = name; *s; s++) if (*s >= 'A' && *s <= 'Z') *s = (char)(*s + 32);
  c->name = c->project.name ? c->project.name : name;
  if (!package_name_ok(c->name, strlen(c->name))) return wrong("The name is written in its " PROJECT_FILE ", with small letters, digits, - and _: { \"name\": \"shop\" }", "%s has no good name for a package: `%s`", from, c->name);
  const char *main = c->project.main ? c->project.main : text_format("%s" LANG_EXT, c->name);
  size_t len = strlen(main), ext = strlen(LANG_EXT);
  if (path_problem(main) || len <= ext || strcmp(main + len - ext, LANG_EXT) || !piece_called(c, main))
    return wrong("A package needs a file with its name, or \"main\" in its " PROJECT_FILE ".", "%s is not an Asaan package: it has no file `%s`", from, main);
  return true;
}

static bool load_file(const char *path, size_t most, const unsigned char **data, size_t *len) {
  FILE *f = open_file(path, "rb");
  if (!f) return wrong(NULL, "The file %s cannot be read", path);
  Buf b = {0};
  static char part[65536];
  for (size_t n; b.len <= most && (n = fread(part, 1, sizeof part, f)) > 0;) buf_add(&b, part, n);
  bool ok = !ferror(f);
  fclose(f);
  if (!ok) return wrong(NULL, "The file %s cannot be read", path);
  if (b.len > most) return wrong(NULL, "The file %s is too big", path);
  *data = (const unsigned char *)(b.data ? b.data : "");
  *len = b.len;
  return true;
}

static int seen_entries;

static bool read_part(Content *c, const char *folder, const char *path) {
  Entry *list;
  int count;
  if (!list_folder(text_format("%s/%s", folder, path), &list, &count)) return wrong(NULL, "The folder %s/%s cannot be read", folder, path);
  for (int i = 0; i < count; i++) {
    const char *one = text_format("%s%s", path, list[i].name), *full = text_format("%s/%s", folder, one), *problem;
    if (++seen_entries > 20000) return wrong("Put the package in its own folder.", "The folder %s has too many files", folder);
    if (*list[i].name == '.' || (!*path && same_in_windows(list[i].name, "packages"))) continue;
    if (!list[i].is_folder && !is_kept(one)) continue;
    if (list[i].is_link) return wrong(NULL, "%s is a link to another place, so it cannot be used", full);
    if ((problem = path_problem(one))) return wrong(NULL, "%s cannot be used: %s", full, problem);
    if (list[i].is_folder) {
      if (!read_part(c, folder, text_format("%s/", one))) return false;
      continue;
    }
    const unsigned char *data;
    size_t len;
    if (!load_file(full, MOST_BYTES, &data, &len)) return false;
    if ((problem = add_piece(c, one, data, len))) return wrong(NULL, "The package in %s cannot be used: %s", folder, problem);
  }
  return true;
}

static Content *read_folder(const char *folder) {
  Content *c = mem(sizeof *c);
  seen_entries = 0;
  int kind = kind_of(folder);
  if (kind != IS_FOLDER) return wrong(NULL, kind == IS_LINK ? "%s is a link to another place, so it cannot be used" : "There is no folder %s", folder), NULL;
  return read_part(c, folder, "") && finish_content(c) ? c : NULL;
}

static const char *from_archive(void *with, const char *path, bool is_folder, const unsigned char *data, size_t len) {
  Content *c = with;
  size_t n = strlen(path);
  if (is_folder && n && path[n - 1] == '/') path = text_copy(path, n - 1);
  const char *problem = path_problem(path);
  if (problem) return text_format("the path `%.100s` in it is not allowed: %s", path, problem);
  size_t top = strcspn(path, "/"); // everything is in one folder, such as shop-1.2.0
  if (!c->top) c->top = text_copy(path, top);
  if (strlen(c->top) != top || memcmp(c->top, path, top) || (!path[top] && !is_folder)) return "its files are not in one folder";
  if (is_folder || !is_kept(path + top + 1)) return NULL;
  return add_piece(c, path + top + 1, data, len);
}

// ---------- Versions ----------

typedef struct { long part[3]; const char *rest; } Version; // rest: beta.1, or ""

static bool read_version(const char *s, Version *v) {
  *v = (Version){.rest = ""};
  if (strlen(s) > 60) return false;
  if (*s == 'v') s++;
  for (int i = 0; i < 3; i++) {
    int digits = 0;
    for (; *s >= '0' && *s <= '9'; s++, digits++) v->part[i] = v->part[i] * 10 + (*s - '0');
    if (!digits || digits > 9) return false;
    if (*s != '.') break;
    if (i == 2) return false;
    s++;
  }
  if (!*s) return s[-1] != '.';
  if (*s++ != '-' || !*s) return false;
  v->rest = s;
  for (; *s; s++) if (!((*s >= '0' && *s <= '9') || ((*s | 32) >= 'a' && (*s | 32) <= 'z') || *s == '-' || (*s == '.' && s[1] && s[1] != '.' && s != v->rest))) return false;
  return true;
}

// Below 0: a is older than b.
static int compare_versions(const Version *a, const Version *b) {
  for (int i = 0; i < 3; i++) if (a->part[i] != b->part[i]) return a->part[i] < b->part[i] ? -1 : 1;
  const char *x = a->rest, *y = b->rest;
  if (!*x || !*y) return !*x && !*y ? 0 : !*x ? 1 : -1; // 1.0.0-beta comes before 1.0.0
  for (;;) {
    size_t n = strcspn(x, "."), m = strcspn(y, ".");
    bool numbers = strspn(x, "0123456789") >= n && strspn(y, "0123456789") >= m;
    if (numbers) {
      while (n && *x == '0') x++, n--;
      while (m && *y == '0') y++, m--;
      if (n != m) return n < m ? -1 : 1;
    }
    int c = memcmp(x, y, n < m ? n : m);
    if (c || n != m) return c ? c : n < m ? -1 : 1;
    x += n, y += m;
    if (!*x || !*y) return *x ? 1 : *y ? -1 : 0;
    x++, y++;
  }
}

// ---------- Where packages come from ----------

static bool is_local(const char *from) { return *from == '.' || is_full_path(from); }

// github.com/user/name
static bool read_address(const char *from, const char **user, const char **repo) {
  if (strncmp(from, "github.com/", 11)) return false;
  const char *slash = strchr(from + 11, '/');
  if (!slash) return false;
  *user = text_copy(from + 11, (size_t)(slash - from - 11));
  *repo = slash + 1;
  for (int i = 0; i < 2; i++) {
    const char *part = i ? *repo : *user;
    size_t n = strlen(part);
    if (!n || n > 100 || *part == '.' || strspn(part, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") != n) return false;
  }
  return true;
}

// Makes one form of a path: a/../b is b. Folders of other computers are refused, because Windows would sign in there.
static const char *clean_folder(const char *path) {
  char *s = text_copy(path, strlen(path));
  for (char *c = s; *c; c++) if (*c == '\\') *c = '/';
  if (!strncmp(s, "//", 2)) return wrong("Copy it to this computer first.", "A package cannot come from a folder of another computer: %s", path), NULL;
  Buf out = {0};
  bool full = is_full_path(s);
  size_t root = full ? strcspn(s, "/") + 1 : 0;
  buf_add(&out, s, root);
  for (char *part = s + root; *part;) {
    size_t n = strcspn(part, "/");
    if (n && !(n == 1 && *part == '.')) {
      bool up = n == 2 && !memcmp(part, "..", 2);
      size_t last = out.len;
      while (last > root && out.data[last - 1] != '/') last--;
      if (up && out.len > root && strcmp(out.data + last, "..")) out.len = last > root ? last - 1 : root, out.data[out.len] = 0;
      else if (!up || !full) {
        if (out.len > root) buf_text(&out, "/");
        buf_add(&out, part, n);
      }
    }
    part += n + (part[n] == '/');
  }
  const char *text = out.data && *out.data ? out.data : ".";
  return full || !strncmp(text, "..", 2) || !strcmp(text, ".") ? text : text_format("./%s", text);
}

// In tests, a server on this computer stands for GitHub.
static const char *server_for(const char *host) {
  const char *test = test_server();
  if (test && !strncmp(test, "http://127.0.0.1:", 17) && strspn(test + 17, "0123456789") == strlen(test + 17)) return text_format("%s/%s", test, host);
  return text_format("https://%s", host);
}

static bool ask(const char *from, const char *url, size_t most, unsigned char **data, size_t *len, int *status) {
  const char *problem = download(url, most, data, len, status);
  if (problem) return wrong(NULL, "%s could not be downloaded: %s", from, problem);
  if (*status == 403 || *status == 429) return wrong("Wait an hour, or write the version yourself: " LANG " add github.com/user/shop@v1.2.0", "GitHub does not answer more questions from this internet address now (%d)", *status);
  if (*status != 200 && *status != 404) return wrong("Try again later.", "%s could not be downloaded: the server answers with %d", from, *status);
  return true;
}

// The newest version. `main_number` -1: of all. `other` gets a newer one with another main number.
static bool newest_version(const char *from, long main_number, const char **version, const char **other) {
  const char *user, *repo;
  Version best = {0}, best_other = {0}, v;
  *version = *other = NULL;
  if (!read_address(from, &user, &repo)) return wrong(NULL, "This is not a correct address: %s", from);
  for (int page = 1; page <= 20; page++) {
    unsigned char *data;
    size_t len;
    int status, count = 0;
    bool ok = ask(from, text_format("%s/repos/%s/%s/tags?per_page=100&page=%d", server_for("api.github.com"), user, repo, page), 4u << 20, &data, &len, &status);
    const Json *j = ok && status == 200 ? json_read(text_copy((const char *)data, len), len) : NULL;
    free(data);
    if (!ok) return false;
    if (status == 404) return wrong("Check the address. A private repository cannot be used.", "There is no public repository %s", from);
    if (!j || j->kind != J_LIST) return wrong(NULL, "%s: the server gives an answer that is not a list of versions", from);
    for (const Json *t = j->first; t; t = t->next, count++) {
      const Json *name = json_get_text(t, "name");
      if (!name || strlen(name->text) != name->len || !read_version(name->text, &v) || *v.rest) continue; // a beta must be asked for
      bool same = main_number < 0 || v.part[0] == main_number;
      const char **to = same ? version : other;
      Version *old = same ? &best : &best_other;
      if (!same && v.part[0] < main_number) continue;
      if (!*to || compare_versions(old, &v) < 0) *to = name->text, *old = v;
    }
    if (count < 100) break;
  }
  if (!*version && main_number < 0) return wrong("Its author makes one with a tag such as v1.0.0.", "%s has no versions yet", from);
  return true;
}

static Content *fetch(const char *from, const char **version) {
  const char *user, *repo, *problem = NULL;
  unsigned char *data = NULL, *tar = NULL;
  size_t len = 0, tar_len = 0;
  int status = 0;
  Version v;
  if (!read_address(from, &user, &repo)) return wrong(NULL, "This is not a correct address: %s", from), NULL;
  if (!read_version(*version, &v)) return wrong("A version is a tag with numbers, such as v1.2.0.", "`%s` is not a version", *version), NULL;
  for (int i = 0; i < 2; i++) { // v1.2.0 and 1.2.0 are the same version
    const char *tag = !i ? *version : **version == 'v' ? *version + 1 : text_format("v%s", *version);
    bool ok = ask(from, text_format("%s/%s/%s/tar.gz/refs/tags/%s", server_for("codeload.github.com"), user, repo, tag), MOST_BYTES, &data, &len, &status);
    if (!ok) return free(data), NULL;
    if (status == 200) { *version = tag; break; }
    free(data), data = NULL;
  }
  if (status != 200) return wrong("Check the address and the version. A private repository cannot be used.", "%s has no version %s", from, *version), NULL;
  Content *c = mem(sizeof *c);
  problem = open_gzip(data, len, MOST_OPENED, &tar, &tar_len);
  free(data);
  if (!problem) {
    unsigned char *kept = mem(tar_len + 1); // the files stay until the compiler ends
    memcpy(kept, tar, tar_len);
    problem = read_tar(kept, tar_len, from_archive, c);
  }
  free(tar);
  if (problem) return wrong("Tell its author.", "%s %s cannot be used: %s", from, *version, problem), NULL;
  return finish_content(c) ? c : NULL;
}

// What a package can do, for the person who gets it. It looks at words, so it can say too much, but not too little.
static const char *powers_of(const Content *c) {
  static const char *const words[][2] = {{"file", "files"}, {"image", "files"}, {"zip", "files"}, {"excel", "files"}, {"word", "files"}, {"pdf", "files"}, {"sendZip", "files"}, {"sendFile", "files"}, {"save", "files"}, {"http", "the internet"}, {"email", "email"}, {"env", "settings"}, {"program", "programs"}, {"ai", "the internet"}, {"ai", "files"}, {"video", "files"}, {"video", "programs"}, {"markdown", "files"},
    {"asaan/net", "the internet"}, {"asaan/storage", "the internet"}, {"asaan/storage", "files"}, {"asaan/pictures", "the internet"}, {"asaan/pictures", "files"}, {"asaan/redis", "the internet"}, {"asaan/login", "the internet"}, {"asaan/supabase", "the internet"},
    {"asaan/firebase", "the internet"}, {"asaan/firebase", "files"},
    {"db", "the database"}, {"Database", "the database"}, {"auth", "logins"}, {"cookie", "cookies"}, {"visitor", "data of visitors"}, {"js", "JavaScript"}, {"script", "JavaScript"}, {"raw", "its own HTML"}};
  Buf out = {0};
  for (size_t w = 0; w < sizeof words / sizeof *words; w++) {
    bool found = false;
    size_t n = strlen(words[w][0]);
    for (int i = 0; i < c->count && !found; i++) {
      const char *path = c->files[i].path, *text = (const char *)c->files[i].data, *end = text + c->files[i].len;
      if (strlen(path) < 3 || strcmp(path + strlen(path) - 3, LANG_EXT)) continue;
      for (const char *s = text; s + n < end && !found; s++) {
        if (*s != *words[w][0] || memcmp(s, words[w][0], n) || (s > text && (s[-1] == '_' || ((s[-1] | 32) >= 'a' && (s[-1] | 32) <= 'z') || (s[-1] >= '0' && s[-1] <= '9')))) continue;
        const char *a = s + n;
        while (a < end) { // spaces and comments can come before the point
          if (*a == ' ' || *a == '\t' || *a == '\r' || *a == '\n') a++;
          else if (a + 1 < end && *a == '/' && a[1] == '/') while (a < end && *a != '\n') a++;
          else if (a + 1 < end && *a == '/' && a[1] == '*') {
            for (a += 2; a + 1 < end && !(*a == '*' && a[1] == '/');) a++;
            a = a + 1 < end ? a + 2 : end;
          } else break;
        }
        bool ends = s + n == end || !(((s[n] | 32) >= 'a' && (s[n] | 32) <= 'z') || s[n] == '_' || (s[n] >= '0' && s[n] <= '9'));
        found = !strcmp(words[w][1], "the database") ? ends : // a database can also be given to a function: countOrders(db)
          a < end && (*a == '.' || *a == '(' || *a == '"');
      }
    }
    if (!found || (out.data && strstr(out.data, words[w][1]))) continue;
    buf_format(&out, "%s%s", out.len ? ", " : "", words[w][1]);
  }
  return out.data;
}

// The same as rights, for "may" in asaan.json. The compiler then looks at the real calls, see rights_check.h.
static unsigned rights_in(const Content *c) {
  static const struct { const char *word; unsigned right; } all[] = {{"files", MAY_FILES}, {"the internet", MAY_INTERNET}, {"JavaScript", MAY_INTERNET}, {"its own HTML", MAY_INTERNET},
    {"settings", MAY_SETTINGS}, {"the database", MAY_DATABASE}, {"logins", MAY_DATABASE}, {"programs", MAY_PROGRAMS}, {"email", MAY_EMAIL}};
  const char *powers = powers_of(c);
  unsigned may = 0;
  for (size_t i = 0; powers && i < sizeof all / sizeof *all; i++) if (strstr(powers, all[i].word)) may |= all[i].right;
  return may;
}

// ---------- The packages of this project ----------

typedef struct {
  const char *name, *from, *version, *sha256, *wanted_by; // sha256 "": take what comes
  bool is_auto, seen, done, was_written, was_on_disk, has_may;
  unsigned may;
  Content *content;
} Pack;
static Pack *packs;
static int pack_count, pack_cap;
static Project project;

static Pack *pack_called(const char *name) {
  for (int i = 0; i < pack_count; i++) if (!strcmp(packs[i].name, name)) return &packs[i];
  return NULL;
}

// Reads asaan.json. No such file is an empty project.
static bool open_project(void) {
  const char *path = in_top(PROJECT_FILE), *problem;
  const unsigned char *data;
  size_t len;
  packs = NULL;
  pack_count = pack_cap = 0;
  project = (Project){0};
  if (kind_of(path) == IS_NOTHING) return true;
  if (!load_file(path, 1000000, &data, &len)) return false;
  if ((problem = read_project((const char *)data, (int)len, &project))) return wrong(NULL, PROJECT_FILE " cannot be used: %s", problem);
  for (int i = 0; i < project.need_count; i++) {
    const Need *n = &project.needs[i];
    LIST_ADD(packs, pack_count, pack_cap, ((Pack){.name = n->name, .from = n->from, .version = n->version, .sha256 = n->sha256, .is_auto = n->is_auto, .has_may = n->has_may, .may = n->may, .wanted_by = "this project"}));
  }
  return true;
}

static Content *on_disk(const Pack *p) {
  if (!*p->sha256 || kind_of(in_top("packages")) != IS_FOLDER) return NULL;
  Content *c = read_folder(place_of_package(p->name));
  return c && !strcmp(c->sha256, p->sha256) ? c : NULL;
}

static bool load_content(Pack *p, bool exact) {
  if (p->content) return true;
  if (exact && !*p->sha256) return wrong(text_format("Run: " LANG " update %s", p->name), PROJECT_FILE " has no sha256 for the package `%s`", p->name);
  if ((p->content = on_disk(p))) p->was_on_disk = true;
  else if (is_local(p->from)) {
    const char *folder = clean_folder(p->from);
    if (!folder || !(p->content = read_folder(in_top(folder)))) return false;
    if (*p->sha256 && strcmp(p->sha256, p->content->sha256)) return wrong(text_format("To take the new content: " LANG " update %s", p->name), "The folder %s of the package `%s` has changed", p->from, p->name);
  } else {
    if (!(p->content = fetch(p->from, &p->version))) return false;
    if (*p->sha256 && strcmp(p->sha256, p->content->sha256))
      return wrong("Somebody has changed this version. Ask its author why, before you use it. Nothing was changed here.",
                   "The content of %s %s is not the content that " PROJECT_FILE " expects\n  expected: %s\n  found:    %s", p->from, p->version, p->sha256, p->content->sha256);
  }
  if (!check_content(p->content, p->from)) return false;
  if (strcmp(p->content->name, p->name)) return wrong(NULL, "The package at %s is called `%s`, not `%s`", p->from, p->content->name, p->name);
  if (is_local(p->from)) p->version = p->content->project.version ? p->content->project.version : "0.0.0";
  p->sha256 = p->content->sha256;
  return true;
}

// The package number `i` needs `n`. `raised`: a newer version is taken, so everything must be looked at again.
static bool meet(int i, const Need *n, bool exact, bool *raised) {
  const char *by = packs[i].name, *from = n->from;
  Version have, want;
  if (is_local(from)) {
    if (!is_local(packs[i].from)) return wrong("Tell its author.", "The package `%s` needs `%s` from a folder of another computer: %s", by, n->name, from);
    if (!is_full_path(from)) from = text_format("%s/%s", packs[i].from, from);
    if (!(from = clean_folder(from))) return false;
  }
  Pack *p = pack_called(n->name);
  if (!p) {
    if (exact) return wrong(text_format("Run: " LANG " update %s", by), "The package `%s` needs `%s`, but " PROJECT_FILE " does not have it", by, n->name);
    LIST_ADD(packs, pack_count, pack_cap, ((Pack){.name = n->name, .from = from, .version = n->version, .sha256 = "", .is_auto = true, .seen = true, .has_may = true, .wanted_by = by}));
    return true;
  }
  p->seen = true;
  if (!p->is_auto && is_local(p->from)) return true; // your own copy of a package is used by all
  if (!same_in_windows(p->from, from)) return wrong(NULL, "Two different packages have the name `%s`: %s, and %s for `%s`", n->name, p->from, from, by);
  if (is_local(from)) return true;
  if (!read_version(n->version, &want) || !read_version(p->version, &have)) return wrong(NULL, "The package `%s` needs `%s` with a wrong version: %s", by, n->name, n->version);
  if (have.part[0] != want.part[0])
    return wrong("Only one version of a package can be used. Look for versions of these packages that fit together.",
                 "`%s` needs %s %s, but %s %s uses %s. These do not fit together", by, n->name, n->version, p->wanted_by, strcmp(p->wanted_by, "this project") ? "also" : "itself", p->version);
  if (compare_versions(&have, &want) >= 0) return true;
  if (exact) return wrong(text_format("Run: " LANG " update %s", n->name), "The package `%s` needs %s %s, but " PROJECT_FILE " has %s", by, n->name, n->version, p->version);
  p->version = n->version, p->sha256 = "", p->content = NULL, p->was_on_disk = false, p->wanted_by = by;
  return *raised = true;
}

// Finds every package that is needed, and gets its content. `exact`: only what asaan.json says.
static bool resolve(bool exact) {
  for (int round = 0; round < 1000; round++) {
    bool raised = false;
    for (int i = 0; i < pack_count; i++) packs[i].seen = !packs[i].is_auto, packs[i].done = false;
    for (bool more = true; more && !raised;) {
      more = false;
      for (int i = 0; i < pack_count && !raised; i++) {
        if (!packs[i].seen || packs[i].done) continue;
        packs[i].done = more = true;
        if (pack_count > 500) return wrong(NULL, "This project would need more than 500 packages");
        if (!load_content(&packs[i], exact)) return false;
        const Project *own = &packs[i].content->project;
        for (int k = 0; k < own->need_count && !raised; k++) if (!meet(i, &own->needs[k], exact, &raised)) return false;
      }
    }
    if (raised) continue;
    // A package also says which content it was made with. The same version must not be something else now.
    for (int i = 0; i < pack_count; i++)
      for (int k = 0; packs[i].seen && k < packs[i].content->project.need_count; k++) {
        const Need *n = &packs[i].content->project.needs[k];
        const Pack *p = pack_called(n->name);
        if (!is_local(p->from) && *n->sha256 && !strcmp(n->version, p->version) && strcmp(n->sha256, p->sha256))
          return wrong("Somebody has changed this version. Ask its author why, before you use it.", "The content of %s %s is not the content that the package `%s` expects", p->from, p->version, packs[i].name);
      }
    return true;
  }
  return wrong(NULL, "The packages do not fit together");
}

// ---------- Writing ----------

static void write_json(Buf *b, const Json *j, int depth) {
  static const char *const words[] = {[J_NULL] = "null", [J_FALSE] = "false", [J_TRUE] = "true"};
  if (j->kind <= J_TRUE) buf_text(b, words[j->kind]);
  else if (j->kind == J_NUMBER) buf_text(b, j->text);
  else if (j->kind == J_TEXT) buf_json(b, j->text, j->len);
  else {
    buf_text(b, j->kind == J_LIST ? "[" : "{");
    for (const Json *i = j->first; i; i = i->next) {
      buf_format(b, "\n%*s", depth * 2 + 2, "");
      if (j->kind == J_OBJECT) buf_json(b, i->name, strlen(i->name)), buf_text(b, ": ");
      write_json(b, i, depth + 1);
      if (i->next) buf_text(b, ",");
    }
    if (j->first) buf_format(b, "\n%*s", depth * 2, "");
    buf_text(b, j->kind == J_LIST ? "]" : "}");
  }
}

static Json *json_text(const char *name, const char *text) {
  Json *j = mem(sizeof *j);
  *j = (Json){.kind = J_TEXT, .text = text, .len = strlen(text), .name = name};
  return j;
}

static int by_name(const void *a, const void *b) { return strcmp((*(Pack *const *)a)->name, (*(Pack *const *)b)->name); }

// Everything else in asaan.json stays as it is.
static bool save_project(void) {
  Json *top = mem(sizeof *top), *all = mem(sizeof *all), **last = &all->first;
  const Pack **sorted = mem(sizeof *sorted * (size_t)(pack_count + 1));
  int count = 0;
  *all = (Json){.kind = J_OBJECT, .name = "packages"};
  last = &all->first;
  for (int i = 0; i < pack_count; i++) if (packs[i].seen) sorted[count++] = &packs[i];
  qsort(sorted, (size_t)count, sizeof *sorted, by_name);
  for (int i = 0; i < count; i++) {
    Json *one = mem(sizeof *one);
    *one = (Json){.kind = J_OBJECT, .name = sorted[i]->name, .first = json_text("from", sorted[i]->from)};
    one->first->next = json_text("version", sorted[i]->version);
    one->first->next->next = json_text("sha256", sorted[i]->sha256);
    if (sorted[i]->is_auto) {
      Json *is_auto = one->first->next->next->next = mem(sizeof *is_auto);
      *is_auto = (Json){.kind = J_TRUE, .name = "auto"};
    }
    if (sorted[i]->has_may) {
      Json *may = mem(sizeof *may), **right = &may->first, **end = &one->first;
      *may = (Json){.kind = J_LIST, .name = "may"};
      for (unsigned bit = 1; bit < MAY_ALL; bit <<= 1) if (sorted[i]->may & bit) *right = json_text("", rights_text(bit, "")), right = &(*right)->next;
      while (*end) end = &(*end)->next;
      *end = may;
    }
    *last = one, last = &one->next;
  }
  *top = (Json){.kind = J_OBJECT};
  last = &top->first;
  if (!project.json) {
    const char *folder = name_of_folder();
    char *name = text_copy(folder, strlen(folder));
    for (char *s = name; *s; s++) if (*s >= 'A' && *s <= 'Z') *s = (char)(*s + 32);
    *last = json_text("name", package_name_ok(name, strlen(name)) ? name : "program"), last = &(*last)->next;
    *last = json_text("version", "1.0.0"), last = &(*last)->next;
  }
  bool found = false;
  for (const Json *i = project.json ? project.json->first : NULL; i; i = i->next) {
    bool here = !strcmp(i->name, "packages");
    if (here && found) continue;
    found |= here;
    Json *copy = here ? all : mem(sizeof *copy);
    if (!here) *copy = *i;
    copy->next = NULL;
    *last = copy, last = &copy->next;
  }
  if (!found) *last = all;
  Buf b = {0};
  write_json(&b, top, 0);
  buf_text(&b, "\n");
  const char *path = in_top(PROJECT_FILE);
  bool ok;
  if (project.json) ok = replace_file(path, &b);
  else {
    FILE *f = open_new(path);
    ok = f && fwrite(b.data, 1, b.len, f) == b.len;
    if (f) ok = !fclose(f) && ok;
  }
  return ok || wrong("Is it open in another program, or closed for writing?", "Cannot write the file %s", path);
}

static bool write_package(const Content *c, const char *folder) {
  if (!remove_tree(folder) || !make_folder(folder)) return wrong(NULL, "Cannot make the folder %s", folder);
  for (int i = 0; i < c->count; i++) {
    const Piece *p = &c->files[i];
    for (const char *s = p->path; (s = strchr(s, '/')); s++) make_folder(text_format("%s/%.*s", folder, (int)(s - p->path), p->path));
    const char *path = text_format("%s/%s", folder, p->path);
    FILE *f = open_new(path);
    bool ok = f && fwrite(p->data, 1, p->len, f) == p->len;
    if (f) ok = !fclose(f) && ok;
    if (!ok) return wrong(NULL, "Cannot write the file %s", path);
  }
  return true;
}

// Makes the folder `packages` and asaan.json the same as `packs`. First everything new gets written next to the old.
static bool commit(void) {
  const char *all = in_top("packages");
  int kind = kind_of(all);
  bool ok = true;
  if (kind == IS_LINK || kind == IS_FILE) return wrong(NULL, "%s must be a normal folder", all);
  for (int i = 0; i < pack_count; i++) {
    Pack *p = &packs[i];
    if (!p->seen || p->was_on_disk) continue;
    if (on_disk(p)) { p->was_on_disk = true; continue; }
    if (kind_of(place_of_package(p->name)) != IS_NOTHING && !find_need(&project, p->name))
      return wrong("Move it to another place, or remove it when you do not need it.", "The folder %s is there already, but not from a package", place_of_package(p->name));
  }
  for (int i = 0; i < pack_count && ok; i++) {
    if (!packs[i].seen || packs[i].was_on_disk) continue;
    make_folder(all);
    ok = write_package(packs[i].content, in_top(text_format("packages/.new-%s", packs[i].name)));
  }
  for (int i = 0; i < pack_count; i++) {
    Pack *p = &packs[i];
    if (!p->seen || p->was_on_disk) continue;
    const char *fresh = in_top(text_format("packages/.new-%s", p->name)), *place = place_of_package(p->name);
    if (ok && (!remove_tree(place) || !move_place(fresh, place))) ok = wrong("Is a file in it open in another program? Close it, and run: " LANG " install", "Cannot change the folder %s", place);
    if (!ok) remove_tree(fresh); else p->was_written = true;
  }
  if (!ok || !save_project()) return false;
  for (int i = 0; i < project.need_count; i++) {
    const Pack *p = pack_called(project.needs[i].name);
    if (!p || !p->seen) remove_tree(place_of_package(project.needs[i].name));
  }
  remove_folder(all); // only when it is empty
  return true;
}

// A new package, or new content, asks for what it wants to use. Only a person at the keyboard can say yes.
static bool ask_rights(void) {
  bool person = has_person(0) && has_person(1);
  unsigned *all = mem(sizeof *all * (size_t)(pack_count + 1)); // what a package needs, and the packages that it uses
  for (int i = 0; i < pack_count; i++) all[i] = packs[i].seen ? rights_in(packs[i].content) : 0;
  for (bool more = true; more;) {
    more = false;
    for (int i = 0; i < pack_count; i++)
      for (int k = 0; packs[i].seen && k < packs[i].content->project.need_count; k++) {
        const Pack *used = pack_called(packs[i].content->project.needs[k].name);
        unsigned both = all[i] | (used ? all[used - packs] : 0);
        if (both != all[i]) all[i] = both, more = true;
      }
  }
  for (int i = 0; i < pack_count; i++) {
    Pack *p = &packs[i];
    const Need *old = find_need(&project, p->name);
    if (!p->seen || (old && (!p->has_may || !strcmp(old->sha256, p->sha256)))) continue; // an old project without "may" stays as it is
    if (!old) p->has_may = true;
    else p->may = old->may;
    unsigned wants = all[i] & ~p->may;
    if (!wants) continue;
    printf("%s wants to use: %s%s\n", p->name, old ? "now also " : "", rights_text(wants, ", "));
    if (!person) {
      printf("Nobody is here to allow it. Look at its code, and run: " LANG " allow %s %s\n", p->name, rights_text(wants, " "));
      continue;
    }
    char answer[20] = "";
    printf("Allow it? (yes / no) ");
    fflush(stdout);
    if (!fgets(answer, sizeof answer, stdin)) *answer = 0;
    answer[strcspn(answer, "\r\n")] = 0;
    if (!strcmp(answer, "yes") || !strcmp(answer, "y") || !strcmp(answer, "Yes") || !strcmp(answer, "YES")) p->may |= wants;
    else if (!old) return wrong(NULL, "The package `%s` was not allowed, so nothing was changed", p->name);
  }
  return true;
}

// asaan allow shop files internet. Or: asaan allow shop nothing
static bool allow_package(const char *name, int count, char **words) {
  Pack *p = pack_called(name);
  if (!p) return wrong("See your packages with: " LANG " packages", "There is no package `%s` in this project", name);
  unsigned may = p->may;
  for (int i = 0; i < count; i++) {
    unsigned right = right_called(words[i]);
    if (!strcmp(words[i], "nothing") && count == 1) may = 0;
    else if (!right) return wrong(text_format("There are: %s. To take all rights away: " LANG " allow %s nothing", rights_text(MAY_ALL, ", "), name), "There is no right `%s`", words[i]);
    may |= right;
  }
  p->may = may, p->has_may = true;
  for (int i = 0; i < pack_count; i++) packs[i].seen = true;
  if (!save_project()) return false;
  printf("%s may use: %s\n", name, rights_text(may, ", "));
  return true;
}

// Says what is different now.
static void tell_changes(void) {
  int count = 0;
  for (int i = 0; i < pack_count; i++) {
    const Pack *p = &packs[i];
    if (!p->seen) continue;
    const Need *old = find_need(&project, p->name);
    if (!old) printf("Added %s %s", p->name, p->version);
    else if (strcmp(old->version, p->version)) printf("Changed %s from %s to %s", p->name, old->version, p->version);
    else if (strcmp(old->sha256, p->sha256)) printf("Took the new content of %s %s", p->name, p->version);
    else if (p->was_written) printf("Got %s %s", p->name, p->version);
    else continue;
    count++;
    const char *powers = powers_of(p->content);
    if (strcmp(p->wanted_by, "this project")) printf(", because %s needs it", p->wanted_by);
    puts("");
    if (powers) printf("  It uses: %s\n", powers);
  }
  for (int i = 0; i < project.need_count; i++) {
    const Pack *p = pack_called(project.needs[i].name);
    if (!p || !p->seen) printf("Removed %s\n", project.needs[i].name), count++;
  }
  if (!count) puts("Everything is already right");
}

// ---------- The commands ----------

static bool add_package(const char *what) {
  const char *from = what, *version = NULL, *other, *at;
  Content *c;
  if (!strncmp(from, "https://", 8)) from += 8;
  if (!strncmp(from, "http://", 7)) return wrong("Write it without http://", "Packages only come over a safe connection");
  if (!strncmp(from, "www.github.com/", 15)) from += 4;
  if (!strncmp(from, "github.com/", 11)) {
    if ((at = strchr(from, '@'))) version = at + 1, from = text_copy(from, (size_t)(at - from));
    size_t len = strlen(from);
    if (len && from[len - 1] == '/') len--;
    if (len > 4 && !memcmp(from + len - 4, ".git", 4)) len -= 4;
    from = text_copy(from, len);
    const char *user, *repo;
    if (!read_address(from, &user, &repo)) return wrong("Write it like: " LANG " add github.com/user/shop", "This is not the address of a repository: %s", what);
    if (!version && !newest_version(from, -1, &version, &other)) return false;
    if (!(c = fetch(from, &version))) return false;
  } else {
    if (*from != '.' && !is_full_path(from) && strncmp(from, "\\\\", 2) && strncmp(from, "//", 2))
      return wrong(kind_of(from) == IS_FOLDER ? text_format("For the folder, write: " LANG " add ./%s", from) : "Only github.com is possible for now. For a folder, write: " LANG " add ../shop", "A package comes from github.com/user/name or from a folder, not from: %s", what);
    if (!(from = clean_folder(from)) || !(c = read_folder(in_top(from)))) return false;
  }
  if (!check_content(c, from)) return false;
  if (is_local(from)) version = c->project.version ? c->project.version : "0.0.0";
  Pack *p = pack_called(c->name);
  if (p && !same_in_windows(p->from, from) && !(p->is_auto && is_local(from)))
    return wrong(text_format("Remove that one first: " LANG " remove %s", p->name), "The name `%s` is already used by the package from %s", p->name, p->from);
  if (!p) {
    LIST_ADD(packs, pack_count, pack_cap, ((Pack){0}));
    p = &packs[pack_count - 1];
  }
  *p = (Pack){.name = c->name, .from = from, .version = version, .sha256 = c->sha256, .wanted_by = "this project", .content = c, .has_may = p->has_may, .may = p->may};
  const char *name = p->name;
  if (!resolve(false) || !ask_rights() || !commit()) return false;
  tell_changes();
  printf("\nUse it at the top of your file: import { ... } from \"%s\"\n", name);
  return true;
}

static bool remove_package(const char *name) {
  Pack *p = pack_called(name);
  if (!p) return wrong("See your packages with: " LANG " packages", "There is no package `%s` in this project", name);
  bool was_auto = p->is_auto;
  p->is_auto = true; // it stays only when another package needs it
  if (!resolve(false)) return false;
  p = pack_called(name);
  if (p->seen) {
    const char *by = "";
    for (int i = 0; i < pack_count; i++) if (packs[i].seen && find_need(&packs[i].content->project, name)) by = packs[i].name;
    if (was_auto) return wrong(NULL, "The package `%s` cannot be removed, because `%s` needs it", name, by);
    if (!commit()) return false;
    printf("%s stays, because %s needs it\n", name, by);
    return true;
  }
  if (!commit()) return false;
  tell_changes();
  return true;
}

static bool update_packages(const char *name) {
  if (name && !pack_called(name)) return wrong("See your packages with: " LANG " packages", "There is no package `%s` in this project", name);
  for (int i = 0; i < pack_count; i++) {
    Pack *p = &packs[i];
    const char *version, *other;
    Version now, found;
    if (name && strcmp(p->name, name)) continue;
    if (is_local(p->from)) { p->sha256 = ""; continue; }
    if (!read_version(p->version, &now)) return wrong(NULL, "The package `%s` has a wrong version in " PROJECT_FILE ": %s", p->name, p->version);
    if (!newest_version(p->from, now.part[0], &version, &other)) return false;
    if (version && read_version(version, &found) && compare_versions(&now, &found) < 0) p->version = version, p->sha256 = "";
    if (other) printf("%s %s is there too. It can work in another way, so read about it first. To take it: " LANG " add %s@%s\n", p->name, other, p->from, other);
  }
  if (!resolve(false) || !ask_rights() || !commit()) return false;
  tell_changes();
  return true;
}

static bool list_packages(void) {
  if (!project.json || !pack_count) return puts("This project has no packages. Get one with: " LANG " add github.com/user/shop"), true;
  for (int i = 0; i < pack_count; i++) {
    const Pack *p = &packs[i];
    const char *place = place_of_package(p->name);
    Content *c = kind_of(place) == IS_NOTHING ? NULL : read_folder(place);
    const char *powers = c ? powers_of(c) : NULL;
    printf("%s %s  from %s%s\n", p->name, p->version, p->from, p->is_auto ? "  (another package needs it)" : "");
    if (powers) printf("  It uses: %s\n", powers);
    if (p->has_may) printf("  It may use: %s\n", rights_text(p->may, ", "));
    if (kind_of(place) == IS_NOTHING) puts("  It is not installed. Run: " LANG " install");
    else if (!c || strcmp(c->sha256, p->sha256)) puts("  Its files were changed. To get the right ones, run: " LANG " install");
  }
  return true;
}

static bool install_packages(void) {
  if (!project.json) return wrong("Go to the folder of your program first. A new package comes with: " LANG " add github.com/user/shop", "There is no " PROJECT_FILE " in this folder");
  if (!resolve(true) || !commit()) return false;
  tell_changes();
  return true;
}

static int package_command(const char *command, const char *what, int count, char **words) {
  project_top = "";
  bool ok = open_project() && (!strcmp(command, "allow") ? allow_package(what, count, words) : !strcmp(command, "add") ? add_package(what) : !strcmp(command, "remove") ? remove_package(what) : !strcmp(command, "install") ? install_packages()
                               : !strcmp(command, "update") ? update_packages(what) : list_packages());
  if (ok) return 0;
  fflush(stdout);
  fprintf(stderr, "Error: %s\n", trouble);
  if (trouble_help) fprintf(stderr, "\n  Help: %s\n", trouble_help);
  return 1;
}

// ---------- For run, build, check, test and dev ----------

const char *check_installed(const Need *need, const char **help) {
  project_top = main_folder;
  const char *place = place_of_package(need->name);
  *help = "Get it with: " LANG " install";
  if (kind_of(place) == IS_NOTHING) return text_format("The package `%s` is not installed", need->name);
  if (kind_of(in_top("packages")) == IS_LINK) return "The folder `packages` is a link to another place, so it cannot be used";
  const Content *c = read_folder(place);
  *help = "Get the right files with: " LANG " install. Your own changes in the folder `packages` are lost then.";
  if (!c) return text_format("The package `%s` cannot be used: %s", need->name, trouble);
  if (strcmp(c->sha256, need->sha256)) return text_format("The files of the package `%s` are not the ones that " PROJECT_FILE " expects", need->name);
  return NULL;
}

int local_package_folders(const char ***list) {
  int count = 0, cap = 0;
  *list = NULL;
  project_top = main_folder;
  if (!open_project()) return 0;
  for (int i = 0; i < pack_count; i++) {
    const char *folder = is_local(packs[i].from) ? clean_folder(packs[i].from) : NULL;
    if (folder) LIST_ADD(*list, count, cap, in_top(folder));
  }
  return count;
}

void take_local_packages(void) {
  bool any = false, ok;
  project_top = main_folder;
  if (!(ok = open_project())) any = true;
  for (int i = 0; ok && i < pack_count; i++) {
    const char *folder = is_local(packs[i].from) ? clean_folder(packs[i].from) : NULL;
    Content *c = folder ? read_folder(in_top(folder)) : NULL;
    if (!folder || (c && !strcmp(c->sha256, packs[i].sha256))) continue;
    if (!c) { // the program can still use what it has
      fprintf(stderr, "The package `%s`: %s\n", packs[i].name, trouble);
      continue;
    }
    packs[i].sha256 = "";
    any = true;
  }
  if (ok && any && (ok = resolve(false) && commit())) tell_changes(), fflush(stdout);
  if (!ok) fprintf(stderr, "Error: %s\n", trouble);
}
