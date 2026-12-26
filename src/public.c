// The folder `public` next to the main file: images, styles, scripts and fonts for visitors.
// `asaan run` tells the program where it is. `asaan build` puts all files inside the program.
#include "public.h"
#include "packages.h"
#include "../runtime/public.h"
#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

typedef struct { const char *path; uint64_t at, size, hash; } Item;

static const char *problem;
static Item *items;
static int item_count, item_cap;
static uint64_t total;
static const char *inside = ""; // packages/shop/ for the files of a package

static wchar_t *wide(const char *s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  wchar_t *w = mem(sizeof *w * (size_t)(n + 1));
  MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}

static bool copy_file(const char *from, HANDLE out, Item *item) {
  static char part[65536];
  HANDLE in = CreateFileW(wide(from), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  DWORD got = 0, put = 0;
  bool ok = in != INVALID_HANDLE_VALUE;
  item->hash = 14695981039346656037u;
  while (ok && (ok = ReadFile(in, part, sizeof part, &got, NULL)) && got) {
    for (DWORD i = 0; i < got; i++) item->hash = (item->hash ^ (unsigned char)part[i]) * 1099511628211u;
    item->size += got;
    ok = WriteFile(out, part, got, &put, NULL) && put == got;
  }
  if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
  return ok;
}

// `name` is empty, or a path with a / at the end. Links are left out: they can lead to any file of this computer.
static void add_folder(const char *folder, const char *name, HANDLE out, int depth) {
  WIN32_FIND_DATAW found;
  HANDLE h = FindFirstFileW(wide(text_format("%s/%s*", folder, name)), &found);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    char one[1000];
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, found.cFileName, -1, one, sizeof one, NULL, NULL)) continue;
    if (!an_public_name_ok(one, strlen(one)) || (found.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT))) continue;
    const char *path = text_format("%s%s", name, one);
    if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (depth < 20) add_folder(folder, text_format("%s/", path), out, depth + 1);
      else problem = text_format("The folder public/%s is too deep", path);
      continue;
    }
    Item item = {.path = text_format("%s%s", inside, path), .at = total};
    if (!copy_file(text_format("%s/%s", folder, path), out, &item)) problem = text_format("The file public/%s cannot be read", path);
    else if (item.size > 100u << 20) problem = text_format("The file public/%s is too big. A file can have at most 100 MB", path);
    total += item.size;
    if (total > 1000u << 20) problem = "The folder public is too big to put in a program. It can have at most 1000 MB";
    LIST_ADD(items, item_count, item_cap, item);
  } while (!problem && FindNextFileW(h, &found));
  FindClose(h);
}

static int compare(const void *a, const void *b) { return strcmp(((const Item *)a)->path, ((const Item *)b)->path); }

static void put_text(Buf *b, const char *s) {
  buf_text(b, "\"");
  for (; *s; s++) buf_format(b, "\\%03o", (unsigned char)*s);
  buf_text(b, "\"");
}

const char *add_public(const char *main_folder, const char *pack, Buf *code, int *count) {
  wchar_t full[4096];
  char folder[12300];
  *count = 0;
  DWORD n = GetFullPathNameW(wide(text_format("%spublic", main_folder)), 4096, full, NULL);
  if (!n || n >= 4096 || !WideCharToMultiByte(CP_UTF8, 0, full, -1, folder, sizeof folder, NULL, NULL)) return NULL;
  DWORD attributes = GetFileAttributesW(full);
  bool is_there = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
  if (!is_there && !used_package_count) return NULL;
  if (!pack) {
    // Set when the program starts: the variables belong to the runtime, which can be made already. See split.c.
    buf_text(code, "\n__attribute__((constructor)) static void an_public_start(void) {\n  an_public_folder = ");
    put_text(code, folder);
    buf_format(code, ";\n}\nstatic const char *const an_public_package_list[] = {");
    for (int i = 0; i < used_package_count; i++) buf_format(code, "\"%s\", ", used_packages[i]);
    buf_format(code, "0};\n__attribute__((constructor)) static void an_public_start_packages(void) { an_public_packages = an_public_package_list; }\n");
    return NULL;
  }
  HANDLE out = CreateFileW(wide(pack), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  if (out == INVALID_HANDLE_VALUE) return "The files of the folder public could not be copied";
  problem = NULL;
  if (is_there) add_folder(folder, "", out, 0);
  for (int i = 0; i < used_package_count && !problem; i++) { // a folder public in a package: /packages/shop/logo.png
    inside = text_format("packages/%s/", used_packages[i]);
    add_folder(text_format("%.*spackages/%s/public", (int)(strlen(folder) - strlen("public")), folder, used_packages[i]), "", out, 0);
  }
  inside = "";
  if (!CloseHandle(out) && !problem) problem = "The files of the folder public could not be copied";
  if (problem || !item_count) return problem;
  qsort(items, (size_t)item_count, sizeof *items, compare);
  buf_text(code, "\n__asm__(\".section .rdata,\\\"dr\\\"\\n.globl an_public_pack\\nan_public_pack:\\n.incbin \\\"public.pack\\\"\\n.byte 0\\n.text\\n\");\n"
                 "extern const char an_public_pack[];\nstatic const an_public_file an_public_list[] = {");
  for (int i = 0; i < item_count; i++) {
    buf_text(code, "\n  {");
    put_text(code, items[i].path);
    buf_format(code, ", %llu, %llu, \"%016llx\"},", (unsigned long long)items[i].at, (unsigned long long)items[i].size, (unsigned long long)items[i].hash);
  }
  buf_format(code, "\n};\nstatic const an_public_file *an_public_files = an_public_list;\nstatic int an_public_count = %d;\nstatic const char *an_public_data = an_public_pack;\n", item_count);
  *count = item_count;
  return NULL;
}
#else
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct { const char *path; uint64_t at, size, hash; } Item;

static const char *problem;
static Item *items;
static int item_count, item_cap;
static uint64_t total;
static const char *inside = ""; // packages/shop/ for the files of a package

static bool copy_file(int in, FILE *out, Item *item) {
  static char part[65536];
  ssize_t got;
  item->hash = 14695981039346656037u;
  while ((got = read(in, part, sizeof part)) > 0) {
    for (ssize_t i = 0; i < got; i++) item->hash = (item->hash ^ (unsigned char)part[i]) * 1099511628211u;
    item->size += (uint64_t)got;
    if (fwrite(part, 1, (size_t)got, out) != (size_t)got) return false;
  }
  return !got;
}

// `name` is empty, or a path with a / at the end. Links are left out: they can lead to any file of this computer.
static void add_folder(int folder, const char *name, FILE *out, int depth) {
  DIR *all = fdopendir(folder);
  if (!all) { close(folder); return; }
  for (struct dirent *d; !problem && (d = readdir(all));) {
    if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, "..") || !an_public_name_ok(d->d_name, strlen(d->d_name))) continue;
    const char *path = text_format("%s%s", name, d->d_name);
    int file = openat(dirfd(all), d->d_name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    struct stat info = {0};
    if (file < 0 && (fstatat(dirfd(all), d->d_name, &info, AT_SYMLINK_NOFOLLOW) || S_ISLNK(info.st_mode))) continue;
    if (file >= 0 && !fstat(file, &info) && S_ISDIR(info.st_mode)) {
      if (depth < 20) add_folder(file, text_format("%s/", path), out, depth + 1); // closes it
      else close(file), problem = text_format("The folder public/%s is too deep", path);
      continue;
    }
    if (file >= 0 && !S_ISREG(info.st_mode)) { close(file); continue; }
    Item item = {.path = text_format("%s%s", inside, path), .at = total};
    if (file < 0 || !copy_file(file, out, &item)) problem = text_format("The file public/%s cannot be read", path);
    else if (item.size > 100u << 20) problem = text_format("The file public/%s is too big. A file can have at most 100 MB", path);
    if (file >= 0) close(file);
    total += item.size;
    if (total > 1000u << 20) problem = "The folder public is too big to put in a program. It can have at most 1000 MB";
    LIST_ADD(items, item_count, item_cap, item);
  }
  closedir(all);
}

static int compare(const void *a, const void *b) { return strcmp(((const Item *)a)->path, ((const Item *)b)->path); }

static void put_text(Buf *b, const char *s) {
  buf_text(b, "\"");
  for (; *s; s++) buf_format(b, "\\%03o", (unsigned char)*s);
  buf_text(b, "\"");
}

const char *add_public(const char *main_folder, const char *pack, Buf *code, int *count) {
  *count = 0;
  char *top = realpath(*main_folder ? main_folder : ".", NULL);
  if (!top) return NULL;
  const char *folder = text_format("%s/public", strcmp(top, "/") ? top : "");
  free(top);
  int all = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (all < 0 && !used_package_count) return NULL;
  if (!pack) {
    // Set when the program starts: the variables belong to the runtime, which can be made already. See split.c.
    buf_text(code, "\n__attribute__((constructor)) static void an_public_start(void) {\n  an_public_folder = ");
    put_text(code, folder);
    buf_format(code, ";\n}\nstatic const char *const an_public_package_list[] = {");
    for (int i = 0; i < used_package_count; i++) buf_format(code, "\"%s\", ", used_packages[i]);
    buf_format(code, "0};\n__attribute__((constructor)) static void an_public_start_packages(void) { an_public_packages = an_public_package_list; }\n");
    if (all >= 0) close(all);
    return NULL;
  }
  FILE *out = fopen(pack, "wb");
  if (!out) {
    if (all >= 0) close(all);
    return "The files of the folder public could not be copied";
  }
  problem = NULL;
  if (all >= 0) add_folder(all, "", out, 0); // closes it
  for (int i = 0; i < used_package_count && !problem; i++) { // a folder public in a package: /packages/shop/logo.png
    inside = text_format("packages/%s/", used_packages[i]);
    int own = open(text_format("%.*spackages/%s/public", (int)(strlen(folder) - strlen("public")), folder, used_packages[i]), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (own >= 0) add_folder(own, "", out, 0);
  }
  inside = "";
  if (fclose(out) && !problem) problem = "The files of the folder public could not be copied";
  if (problem || !item_count) return problem;
  qsort(items, (size_t)item_count, sizeof *items, compare);
#ifdef __APPLE__
  buf_text(code, "\n__asm__(\".section __TEXT,__const\\n");
#else
  buf_text(code, "\n__asm__(\".section .rodata,\\\"a\\\"\\n");
#endif
  buf_text(code, ".globl an_public_pack\\nan_public_pack:\\n.incbin \\\"public.pack\\\"\\n.byte 0\\n.text\\n\");\n"
                 "extern const char an_public_pack[] __asm__(\"an_public_pack\");\nstatic const an_public_file an_public_list[] = {");
  for (int i = 0; i < item_count; i++) {
    buf_text(code, "\n  {");
    put_text(code, items[i].path);
    buf_format(code, ", %llu, %llu, \"%016llx\"},", (unsigned long long)items[i].at, (unsigned long long)items[i].size, (unsigned long long)items[i].hash);
  }
  buf_format(code, "\n};\nstatic const an_public_file *an_public_files = an_public_list;\nstatic int an_public_count = %d;\nstatic const char *an_public_data = an_public_pack;\n", item_count);
  *count = item_count;
  return NULL;
}
#endif
