// The folder `public` next to the main file: images, styles, scripts and fonts for visitors.
// `asaan run` tells the program where it is. `asaan build` puts all files inside the program.
#include "public.h"
#include "asaan.h"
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
    Item item = {.path = path, .at = total};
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
  if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) return NULL;
  if (!pack) {
    buf_text(code, "\nstatic const char *an_public_folder = ");
    put_text(code, folder);
    buf_text(code, ";\n");
    return NULL;
  }
  HANDLE out = CreateFileW(wide(pack), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  if (out == INVALID_HANDLE_VALUE) return "The files of the folder public could not be copied";
  problem = NULL;
  add_folder(folder, "", out, 0);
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
const char *add_public(const char *main_folder, const char *pack, Buf *code, int *count) {
  (void)main_folder, (void)pack, (void)code;
  *count = 0;
  return NULL;
}
#endif
