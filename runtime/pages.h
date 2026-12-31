// What a website needs around its pages: the head of a page, files from css"..." and js"...",
// the folder `public`, sitemap.xml and robots.txt. web.h includes this and calls it.
#ifndef AN_PAGES_H
#define AN_PAGES_H
#include "public.h"
#include "picture_size.h"

// The compiler fills these.
typedef struct { const char *name; int64_t len; const char *text; } an_site_code; // the name is a hash and .css or .js, or a hash and /style.css
static const an_site_code *an_site_codes;
static int an_site_code_count;
static const char *an_site_styles; // the file with all style="..." of the program, or NULL
typedef struct { const char *path; int64_t at, size; const char *hash; } an_public_file; // in the order of strcmp
static const an_public_file *an_public_files; // inside the program, after `asaan build`
static int an_public_count;
static const char *an_public_data;
static const char *an_public_folder; // or on the disk, with `asaan run`
static const char *const *an_public_packages; // names. Their files are in packages/name/public next to that folder. NULL at the end

static char an_site_url[300]; // from the setting SITE_URL, without a / at the end. Can be empty

// ---------- The folder public ----------

#define AN_PUBLIC_MOST ((int64_t)100 << 20) // bytes in one file
#define AN_PUBLIC_PART ((int64_t)4 << 20)   // the most in one answer to a request for a part, such as from a video

typedef struct {
  const char *data; // inside the program, or NULL
  HANDLE handle;    // or on the disk
  int64_t size;
  char tag[60];
} an_site_file;

static const char *an_site_type(an_view path) {
  static const char *const types[][2] = {
    {"html", "text/html; charset=utf-8"}, {"css", "text/css; charset=utf-8"}, {"js", "text/javascript; charset=utf-8"}, {"mjs", "text/javascript; charset=utf-8"},
    {"json", "application/json; charset=utf-8"}, {"txt", "text/plain; charset=utf-8"}, {"xml", "application/xml; charset=utf-8"}, {"svg", "image/svg+xml"},
    {"png", "image/png"}, {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"gif", "image/gif"}, {"webp", "image/webp"}, {"avif", "image/avif"}, {"ico", "image/x-icon"},
    {"woff", "font/woff"}, {"woff2", "font/woff2"}, {"ttf", "font/ttf"}, {"otf", "font/otf"}, {"pdf", "application/pdf"}, {"wasm", "application/wasm"},
    {"mp3", "audio/mpeg"}, {"wav", "audio/wav"}, {"ogg", "audio/ogg"}, {"mp4", "video/mp4"}, {"webm", "video/webm"}, {"webmanifest", "application/manifest+json"}};
  int64_t dot = path.len;
  while (dot && path.data[dot - 1] != '.' && path.data[dot - 1] != '/') dot--;
  an_view end = {path.data + dot, path.len - dot};
  for (size_t i = 0; dot && path.data[dot - 1] == '.' && i < sizeof types / sizeof *types; i++)
    if (an_view_is(end, types[i][0])) return types[i][1];
  return "application/octet-stream"; // browsers then save it, and do not guess
}

// packages/shop/logo.png is logo.png in the folder public of the package `shop`.
static bool an_site_package(const char **path, char *folder, size_t size) {
  if (strncmp(*path, "packages/", 9)) return false;
  for (const char *const *name = an_public_packages; name && *name; name++) {
    size_t n = strlen(*name);
    if (strncmp(*path + 9, *name, n) || (*path)[9 + n] != '/') continue;
    int len = snprintf(folder, size, "%.*spackages/%s/public", (int)(strlen(an_public_folder) - strlen("public")), an_public_folder, *name);
    return len > 0 && (size_t)len < size && (*path += 10 + n, true);
  }
  return false;
}

// Opens a file on the disk. Its real name must be exactly the name that was asked for, so links lead
// nowhere, and the same address works later on Linux and inside a built program.
#ifdef _WIN32
static HANDLE an_site_open(const char *path) {
  enum { ROOM = 4096 };
  wchar_t *w = malloc(3 * ROOM * sizeof *w), *full = w + ROOM, *real = full + ROOM;
  HANDLE file = INVALID_HANDLE_VALUE, folder = INVALID_HANDLE_VALUE;
  const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
  if (!w) return file;
  char own[ROOM];
  const char *top = an_site_package(&path, own, sizeof own) ? own : an_public_folder;
  if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, top, -1, w, ROOM)) folder = CreateFileW(w, FILE_READ_ATTRIBUTES, share, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  DWORD n = folder == INVALID_HANDLE_VALUE ? 0 : GetFinalPathNameByHandleW(folder, full, ROOM, 0);
  int more = n && n < ROOM - 1 ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, full + n + 1, (int)(ROOM - n - 1)) : 0;
  if (more) {
    full[n] = L'\\';
    for (wchar_t *c = full + n; *c; c++) if (*c == L'/') *c = L'\\';
    file = CreateFileW(full, GENERIC_READ, share, NULL, OPEN_EXISTING, 0, NULL);
  }
  BY_HANDLE_FILE_INFORMATION info;
  if (file != INVALID_HANDLE_VALUE) {
    n = GetFinalPathNameByHandleW(file, real, ROOM, 0);
    if (!n || n >= ROOM || wcscmp(real, full) || GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info) || (info.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)))
      CloseHandle(file), file = INVALID_HANDLE_VALUE;
  }
  if (folder != INVALID_HANDLE_VALUE) CloseHandle(folder);
  free(w);
  return file;
}
#endif

// `path` has no / in front. False when there is no such file, or visitors may not have it.
static bool an_site_find(const char *path, an_site_file *f) {
  *f = (an_site_file){.handle = INVALID_HANDLE_VALUE};
  if (!an_public_path_ok(path, strlen(path))) return false;
  for (int low = 0, high = an_public_count; low < high;) {
    int middle = (low + high) / 2, c = strcmp(path, an_public_files[middle].path);
    if (!c) {
      const an_public_file *p = &an_public_files[middle];
      f->data = an_public_data + p->at;
      f->size = p->size;
      snprintf(f->tag, sizeof f->tag, "\"%s\"", p->hash);
      return true;
    }
    if (c < 0) high = middle; else low = middle + 1;
  }
  if (!an_public_folder) return false;
#ifndef _WIN32
  struct stat info;
  char own[4096];
  const char *top = an_site_package(&path, own, sizeof own) ? own : an_public_folder;
  f->handle = an_file_for_visitors(top, path, &info);
  if (f->handle == INVALID_HANDLE_VALUE) return false;
  f->size = info.st_size;
  snprintf(f->tag, sizeof f->tag, "\"%llx-%llx\"", (long long)f->size, (long long)an_file_changed(&info));
#else
  BY_HANDLE_FILE_INFORMATION info;
  f->handle = an_site_open(path);
  if (f->handle == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(f->handle, &info)) return false;
  f->size = (int64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow;
  snprintf(f->tag, sizeof f->tag, "\"%llx-%lx%08lx\"", (long long)f->size, info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime);
#endif
  return true;
}

static void an_site_close(an_site_file *f) {
  if (f->handle != INVALID_HANDLE_VALUE) CloseHandle(f->handle);
}

// The size of a picture in the folder public, so that the browser can keep its place free before it has come.
// `src` is any address. False when it is not such a picture.
static bool an_site_picture(an_view src, int *wide, int *high) {
  char path[300];
  int64_t len = 0;
  if (src.len < 2 || src.data[0] != '/' || src.data[1] == '/') return false;
  while (len + 1 < src.len && src.data[len + 1] != '?' && src.data[len + 1] != '#') len++;
  if (len >= (int64_t)sizeof path || memchr(src.data, '%', (size_t)src.len) || memchr(src.data, 0, (size_t)src.len)) return false;
  memcpy(path, src.data + 1, (size_t)len), path[len] = 0;
  an_site_file f;
  if (!an_site_find(path, &f)) return false;
  bool ok = false;
  if (f.data) ok = an_picture_size((const unsigned char *)f.data, (size_t)f.size, wide, high);
  else for (DWORD most = 4096; !ok && most <= AN_PICTURE_START; most *= 8) { // on the disk, with `asaan run`. Nearly always, the first part is enough
    LARGE_INTEGER start = {.QuadPart = 0};
    unsigned char *part = malloc(most);
    DWORD n = 0;
    ok = part && SetFilePointerEx(f.handle, start, NULL, FILE_BEGIN) && ReadFile(f.handle, part, most, &n, NULL) && an_picture_size(part, n, wide, high);
    free(part);
    if (n < most) break;
  }
  an_site_close(&f);
  return ok;
}

static bool an_site_has(const char *path) {
  an_site_file f;
  bool ok = an_site_find(path, &f);
  an_site_close(&f);
  return ok;
}

// ---------- Not sending the same thing twice ----------

static uint64_t an_site_hash(const char *s, int64_t len) {
  uint64_t h = 14695981039346656037u;
  for (; len >= 8; len -= 8, s += 8) h = an_fold(h ^ an_word(s), 0xa0761d6478bd642fu) + 0xe7037ed1a0b428dbu;
  for (int64_t i = 0; i < len; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211u;
  return h;
}

// Sets the ETag. True when the browser already has this version; then the answer is only 304.
static bool an_site_known(const an_http_request *r, an_http_response *out, const char *tag) {
  an_view list;
  an_http_set_header(out, an_view_of("ETag"), an_view_of(tag));
  if (!an_http_header(r, "if-none-match", &list) || !an_http_same_etag(list, an_view_of(tag))) return false;
  return out->status = 304, true;
}

// Reads `bytes=5-9`, `bytes=5-` or `bytes=-5`. False: send the whole file. from == size: there is no such part.
static bool an_site_range(const an_http_request *r, const char *tag, int64_t size, int64_t *from, int64_t *len) {
  an_view v, a;
  int64_t first, last;
  if (!an_http_header(r, "range", &v) || v.len < 7 || memcmp(v.data, "bytes=", 6)) return false;
  v.data += 6, v.len -= 6;
  an_view only;
  if (an_http_header(r, "if-range", &only) && !(only.len == (int64_t)strlen(tag) && !memcmp(only.data, tag, (size_t)only.len))) return false;
  if (memchr(v.data, ',', (size_t)v.len) || !memchr(v.data, '-', (size_t)v.len) || !an_view_next(&v, '-', &a)) return false;
  if ((a.len && !an_http_length(a, &first)) || (v.len && !an_http_length(v, &last)) || (!a.len && !v.len)) return false;
  if (!a.len) first = last < size ? size - last : 0, last = size - 1;
  else if (!v.len || last >= size) last = size - 1;
  if (a.len && v.len && last < first && first < size) return false;
  *from = first < size ? first : size;
  *len = *from < size ? last - first + 1 : 0;
  if (*len <= 0) *from = size, *len = 0;
  if (*len > AN_PUBLIC_PART) *len = AN_PUBLIC_PART;
  return true;
}

typedef struct { HANDLE handle; int most, got; char buffer[65536]; } an_site_reader;
static void an_site_read(void *data) { // on another thread, so that a slow disk holds up nobody
  an_site_reader *f = data;
  DWORD n = 0;
  f->got = ReadFile(f->handle, f->buffer, (DWORD)f->most, &n, NULL) ? (int)n : -1;
}
static void an_site_read_end(void *data) {
  CloseHandle(((an_site_reader *)data)->handle);
  free(data);
}

// Writes a part of the file into the answer. Big ones go out in pieces, so they need little memory.
static bool an_site_copy(an_site_file *f, an_http_response *out, int64_t from, int64_t len, bool head) {
  bool pieces = head || len > 262144;
  if (pieces) {
    an_time_limit(0); // a slow visitor may need longer. Who takes nothing is still cut off
    if (!an_http_stream(out, len)) return false;
    if (head) return true;
  }
  if (f->data) {
    if (!pieces) return an_http_write(out, (an_view){f->data + from, len});
    for (int64_t n; len; from += n, len -= n)
      if (!an_http_stream_write(out, (an_view){f->data + from, n = len > 65536 ? 65536 : len})) return false;
    return true;
  }
  LARGE_INTEGER at = {.QuadPart = from};
  if (!len) return true;
  an_site_reader *reader = SetFilePointerEx(f->handle, at, NULL, FILE_BEGIN) ? malloc(sizeof *reader) : NULL;
  if (!reader) return false;
  reader->handle = f->handle;
  an_end *end = an_on_end(an_site_read_end, reader);
  if (!end) return free(reader), false;
  f->handle = INVALID_HANDLE_VALUE;
  bool ok = true;
  for (; ok && len; len -= reader->got) {
    reader->most = len > 65536 ? 65536 : (int)len;
    an_off_thread(an_site_read, reader);
    ok = reader->got > 0;
    an_view part = {reader->buffer, reader->got};
    if (ok) ok = pieces ? an_http_stream_write(out, part) : an_http_write(out, part);
    if (!ok) break;
  }
  an_end_done(end, true);
  return ok;
}

// Sends the visitor on, for ever. `to` is a path of this site that is already safe.
static void an_site_moved(const an_http_request *r, an_http_response *out, const char *to, int64_t len) {
  an_buf b = {0};
  const char *query = memchr(r->target.data, '?', (size_t)r->target.len);
  an_put(&b, to, len);
  if (query) an_put(&b, query, r->target.data + r->target.len - query);
  if (an_http_set_header(out, an_view_of("Location"), (an_view){b.data, b.len})) out->status = 301;
  free(b.data);
}

// Files are compressed once, and kept while the program runs. An entry without data: this file does not get smaller.
typedef struct an_site_small { struct an_site_small *next; char *data; int64_t len; char path[1101], tag[96]; } an_site_small;
static an_site_small *an_site_all_small;
static int64_t an_site_small_size;
#define AN_SITE_SMALL_MOST (32 << 20)
#define AN_SITE_UPLOAD "\1" // before the name of an upload: there can be very many, so the oldest makes room

static bool an_site_small_room(void) {
  while (an_site_small_size > AN_SITE_SMALL_MOST - (2 << 20)) {
    an_site_small **last = NULL;
    for (an_site_small **link = &an_site_all_small; *link; link = &(*link)->next) if (*(*link)->path == *AN_SITE_UPLOAD) last = link;
    if (!last) return false;
    an_site_small *s = *last;
    *last = s->next;
    an_site_small_size -= s->len + (int64_t)sizeof *s;
    if (s->data) HeapFree(GetProcessHeap(), 0, s->data);
    HeapFree(GetProcessHeap(), 0, s);
  }
  return true;
}

// Puts the compressed file in the answer. False: send the file as it is. `path` and `tag` name this version of it.
static bool an_site_send_small(an_http_response *out, const char *path, const char *tag, HANDLE *file, const char *data, int64_t len) {
  HANDLE heap = GetProcessHeap();
  for (int turn = 0; turn < 2; turn++) {
    for (an_site_small *s = an_site_all_small; s; s = s->next) {
      if (strcmp(s->path, path) || strcmp(s->tag, tag)) continue;
      if (!s->data || !an_http_set_header(out, an_view_of("Content-Encoding"), an_view_of("gzip"))) return false;
      return an_http_write(out, (an_view){s->data, s->len});
    }
    if (turn) break;
    an_gzip_job *j = malloc(sizeof *j);
    if (!j) return false;
    *j = (an_gzip_job){.file = file ? *file : INVALID_HANDLE_VALUE, .data = data, .len = len};
    an_end *end = an_on_end(an_gzip_job_end, j);
    if (!end) return free(j), false;
    if (file) *file = INVALID_HANDLE_VALUE;
    an_off_thread(an_gzip_work, j);
    if (file) *file = j->file, j->file = INVALID_HANDLE_VALUE;
    for (an_site_small **link = &an_site_all_small, *s; (s = *link);) { // the old version of this file
      if (strcmp(s->path, path)) { link = &s->next; continue; }
      *link = s->next;
      an_site_small_size -= s->len + (int64_t)sizeof *s;
      if (s->data) HeapFree(heap, 0, s->data);
      HeapFree(heap, 0, s);
    }
    an_site_small *s = an_site_small_size + j->out_len > AN_SITE_SMALL_MOST ? NULL : HeapAlloc(heap, 0, sizeof *s);
    if (s) {
      char *less = j->out ? HeapReAlloc(heap, 0, j->out, (size_t)j->out_len) : NULL;
      *s = (an_site_small){.next = an_site_all_small, .data = less ? less : j->out, .len = j->out_len};
      snprintf(s->path, sizeof s->path, "%s", path);
      snprintf(s->tag, sizeof s->tag, "%s", tag);
      j->out = NULL;
      an_site_all_small = s;
      an_site_small_size += s->len + (int64_t)sizeof *s;
    }
    an_end_done(end, true);
  }
  return false;
}

// ---------- Small copies of large pictures: /photo.jpg?w=640 ----------
// Only these widths, so a stranger cannot ask for thousands of copies. Each is made once, one after the other, and kept while the
// program runs. When there is no more room, visitors get the whole picture.

#define AN_SITE_WIDTHS 5
static const int an_site_widths[AN_SITE_WIDTHS] = {320, 640, 960, 1280, 1920};
static an_str *(*an_web_shrink)(const an_str *data, const char *ending, int64_t width, int64_t height, int64_t quality, int line); // set when the program uses pictures
static bool (*an_web_can_shrink)(const char *ending); // is what it needs on this computer?

// Its name must be plain, because it stands in a list of addresses.
static bool an_site_shrinks(const an_str *src) {
  if (!an_web_shrink || src->len < 6 || src->len > 250 || src->data[0] != '/') return false;
  for (int64_t i = 0; i < src->len; i++) {
    char c = src->data[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c && strchr("/._-", c)))) return false;
  }
  const char *end = src->data + src->len - 4; // no 0 comes after it
  if (!strncasecmp(end, ".jpg", 4) || !strncasecmp(end - 1, ".jpeg", 5)) return an_web_can_shrink("jpg");
  return !strncasecmp(end, ".png", 4) ? an_web_can_shrink("png") : !strncasecmp(end - 1, ".webp", 5) && an_web_can_shrink("webp");
}

typedef struct { HANDLE file; char *data; int64_t len; bool ok; } an_site_load;
static bool an_site_shrinking;
static void an_site_load_end(void *data) {
  an_site_load *l = data;
  if (l->file != INVALID_HANDLE_VALUE) CloseHandle(l->file);
  HeapFree(GetProcessHeap(), 0, l->data);
  free(l);
  an_site_shrinking = false;
}
static void an_site_load_all(void *data) {
  an_site_load *l = data;
  DWORD n = 0;
  l->ok = ReadFile(l->file, l->data, (DWORD)l->len, &n, NULL) && n == l->len;
}

// Browsers that know WebP get the copy in this kind, because it is smaller.
// False: send the whole picture. The file is then as it was, or f is opened again.
static bool an_site_send_width(const an_http_request *r, an_http_response *out, const char *path, an_site_file *f, const char *type) {
  const char *query = memchr(r->target.data, '?', (size_t)r->target.len);
  int64_t rest = query ? r->target.data + r->target.len - query : 0;
  int width = 0, i = 0;
  if (rest < 5 || rest > 7 || strncmp(query, "?w=", 3) || !an_web_shrink || !an_view_is(r->method, "GET")) return false;
  for (int64_t k = 3; k < rest; k++) width = query[k] >= '0' && query[k] <= '9' ? width * 10 + query[k] - '0' : -100000;
  while (i < AN_SITE_WIDTHS && an_site_widths[i] != width) i++;
  bool png = !strcmp(type, "image/png"), webp = !strcmp(type, "image/webp");
  if (i == AN_SITE_WIDTHS || (!png && !webp && strcmp(type, "image/jpeg")) || f->size > 12 << 20 || f->size < 1000) return false;
  an_view accept = {0};
  bool to_webp = webp || (an_http_header(r, "accept", &accept) && an_http_find(accept, an_view_of("image/webp")));
  char name[1101], tag[sizeof f->tag + 8];
  snprintf(tag, sizeof tag, "%.*s-%d%s\"", (int)strlen(f->tag) - 1, f->tag, width, to_webp ? "w" : "");
  if (snprintf(name, sizeof name, "%s?%d%s", path, width, to_webp ? "w" : "") >= (int)sizeof name) return false;
  HANDLE heap = GetProcessHeap();
  for (int turn = 0; turn < 2; turn++) {
    for (int64_t until = an_net_ms() + 10000; !turn && an_site_shrinking && an_net_ms() < until;) an_park(an_net_ms() + 20, true);
    for (an_site_small *s = an_site_all_small; s; s = s->next) {
      if (strcmp(s->path, name) || strcmp(s->tag, f->tag)) continue;
      if (!s->data) return false; // it does not get smaller
      if (!webp) an_http_add_header(out, an_view_of("Vary"), an_view_of("Accept"));
      if (an_site_known(r, out, tag)) return true;
      an_http_set_header(out, an_view_of("Content-Type"), an_view_of(to_webp ? "image/webp" : type));
      return an_http_write(out, (an_view){s->data, s->len});
    }
    if (turn || an_site_shrinking || !an_site_small_room()) return false;
    an_site_load *l = malloc(sizeof *l);
    if (!l) return false;
    *l = (an_site_load){.file = f->handle, .len = f->size, .data = f->data ? NULL : HeapAlloc(heap, 0, (size_t)f->size)};
    an_end *end = an_on_end(an_site_load_end, l);
    if (!end) return HeapFree(heap, 0, l->data), free(l), false;
    an_site_shrinking = true;
    f->handle = INVALID_HANDLE_VALUE;
    if (!f->data && l->data) an_off_thread(an_site_load_all, l);
    an_str *made = NULL;
    if (f->data || l->ok) {
      an_str *all = an_new_text(f->size);
      memcpy(all->data, f->data ? f->data : l->data, (size_t)f->size);
      made = an_web_shrink(all, to_webp ? "webp" : png ? "png" : "jpg", width, 0, png ? 100 : 80, 0); // a png is often a drawing, and stays exact
      an_release(all);
      if (!made && an_failure) an_release(an_take_failure());
    }
    for (an_site_small **link = &an_site_all_small, *s; (s = *link);) { // the old version of this file
      if (strcmp(s->path, name)) { link = &s->next; continue; }
      *link = s->next;
      an_site_small_size -= s->len + (int64_t)sizeof *s;
      if (s->data) HeapFree(heap, 0, s->data);
      HeapFree(heap, 0, s);
    }
    an_site_small *s = HeapAlloc(heap, 0, sizeof *s);
    if (s) {
      bool less = made && made->len < f->size;
      *s = (an_site_small){.next = an_site_all_small, .data = less ? HeapAlloc(heap, 0, (size_t)made->len) : NULL};
      if (s->data) memcpy(s->data, made->data, (size_t)made->len), s->len = made->len;
      snprintf(s->path, sizeof s->path, "%s", name);
      snprintf(s->tag, sizeof s->tag, "%s", f->tag);
      an_site_all_small = s;
      an_site_small_size += s->len + (int64_t)sizeof *s;
    }
    if (made) an_release(made);
    f->handle = l->file, l->file = INVALID_HANDLE_VALUE;
    if (f->handle != INVALID_HANDLE_VALUE) {
      LARGE_INTEGER start = {.QuadPart = 0};
      SetFilePointerEx(f->handle, start, NULL, FILE_BEGIN);
    }
    an_end_done(end, true);
  }
  return false;
}

// Would the next function answer? Its path is worked out in the same way.
static bool an_site_is_public(const an_http_request *r) {
  char path[1100];
  int64_t len = r->path->len - 1;
  if (len < 0 || len > 1000 || memchr(r->path->data, 0, (size_t)r->path->len)) return false;
  snprintf(path, sizeof path, "%.*s%s", (int)len, r->path->data + 1, !len || r->path->data[len] == '/' ? "index.html" : "");
  if (an_site_has(path)) return true;
  snprintf(path, sizeof path, "%.*s/index.html", (int)len, r->path->data + 1);
  return len && r->path->data[len] != '/' && an_site_has(path);
}

// Answers with a file of the folder public. False when there is none; then the answer is not changed.
// `guarded`: a `before` decides who may have it, so nobody else may keep it.
static bool an_site_send_public(const an_http_request *r, an_http_response *out, bool guarded) {
  char path[1100];
  int64_t len = r->path->len - 1;
  if ((!an_public_count && !an_public_folder) || len < 0 || len > 1000) return false;
  if (memchr(r->path->data, 0, (size_t)r->path->len)) return false;
  memcpy(path, r->path->data + 1, (size_t)len);
  path[len] = 0;
  if (!len || path[len - 1] == '/') strcpy(path + len, "index.html");
  an_site_file f;
  if (!an_site_find(path, &f)) {
    an_site_close(&f);
    if (!len || path[len - 1] == '/') return false;
    strcpy(path + len, "/index.html"); // /docs is /docs/, so that links inside that page work
    if (!an_site_has(path)) return false;
    an_buf to = {0};
    const char *end = memchr(r->target.data, '?', (size_t)r->target.len);
    an_put(&to, r->target.data, end ? end - r->target.data : r->target.len);
    an_put_c(&to, "/");
    an_site_moved(r, out, to.data, to.len);
    free(to.data);
    return true;
  }
  const char *type = an_site_type(an_view_of(path));
  bool head = an_view_is(r->method, "HEAD"), page = strstr(type, "text/") == type;
  int64_t from = 0, size = f.size;
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of(guarded ? "private, no-cache" : f.data && !page ? "public, max-age=3600" : "no-cache"));
  an_view range;
  bool could = f.size >= AN_GZIP_LEAST && f.size <= AN_GZIP_MOST && an_http_gzip_type(an_view_of(type));
  if (could) an_http_add_header(out, an_view_of("Vary"), an_view_of("Accept-Encoding"));
  if (could && an_http_takes_gzip(r) && !an_http_header(r, "range", &range)) {
    char small[sizeof f.tag + 8];
    snprintf(small, sizeof small, "%.*s-gz\"", (int)strlen(f.tag) - 1, f.tag); // other bytes, so another ETag
    if (an_site_known(r, out, small)) return an_site_close(&f), true;
    if (an_site_send_small(out, path, f.tag, f.data ? NULL : &f.handle, f.data, f.size)) {
      an_http_set_header(out, an_view_of("Content-Type"), an_view_of(type));
      an_http_set_header(out, an_view_of("Accept-Ranges"), an_view_of("bytes"));
      an_site_close(&f);
      return true;
    }
  }
  if (an_site_send_width(r, out, path, &f, type)) return an_site_close(&f), true;
  if (an_site_known(r, out, f.tag)) return an_site_close(&f), true;
  an_http_set_header(out, an_view_of("Content-Type"), an_view_of(type));
  an_http_set_header(out, an_view_of("Accept-Ranges"), an_view_of("bytes"));
  bool part = !head && an_site_range(r, f.tag, f.size, &from, &size), ok = true;
  if (part) {
    char b[80];
    if (size) snprintf(b, sizeof b, "bytes %lld-%lld/%lld", (long long)from, (long long)(from + size - 1), (long long)f.size);
    else snprintf(b, sizeof b, "bytes */%lld", (long long)f.size);
    an_http_set_header(out, an_view_of("Content-Range"), an_view_of(b));
    out->status = size ? 206 : 416;
  }
  if (size > AN_PUBLIC_MOST) {
    fprintf(stderr, "The file public/%s is too big. A file can have at most 100 MB\n", path);
    ok = false;
  }
  if ((!ok || !an_site_copy(&f, out, from, size, head)) && !(out->conn && out->conn->streaming)) {
    an_http_set_header(out, an_view_of("ETag"), (an_view){0});
    an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store"));
    an_http_send(out, 500, "text/plain; charset=utf-8", an_view_of("This file cannot be read"));
  }
  an_site_close(&f);
  return true;
}

// ---------- Files from css"..." and js"..." ----------

// A number with an optional unit, a word such as red, or a color such as #fff and rgb(1 2 3).
static bool an_site_css_ok(const char *s, int64_t len) {
  static const char *const functions[] = {"rgb(", "rgba(", "hsl(", "hsla(", "oklch(", "lab(", "lch(", "oklab("};
  int64_t i = 0;
  if (len < 1 || len > 60) return false;
#define AN_LETTER(c) (an_lower(c) >= 'a' && an_lower(c) <= 'z')
#define AN_DIGIT(c) ((c) >= '0' && (c) <= '9')
  if (*s == '#') {
    for (i = 1; i < len; i++) if (an_hex_digit(s[i]) < 0) return false;
    return len == 4 || len == 5 || len == 7 || len == 9;
  }
  for (size_t k = 0; k < sizeof functions / sizeof *functions; k++) {
    int64_t n = (int64_t)strlen(functions[k]);
    if (len <= n + 1 || memcmp(s, functions[k], (size_t)n) || s[len - 1] != ')') continue;
    for (i = n; i < len - 1; i++) if (!AN_DIGIT(s[i]) && !AN_LETTER(s[i]) && !strchr(" .,%/-", s[i])) return false;
    return true;
  }
  if (AN_LETTER(*s)) {
    for (; i < len; i++) if (!AN_LETTER(s[i]) && s[i] != '-') return false;
    return true;
  }
  if (*s == '-' || *s == '+') i++;
  int64_t digits = 0;
  bool point = false;
  for (; i < len && (AN_DIGIT(s[i]) || (s[i] == '.' && !point)); i++) digits += AN_DIGIT(s[i]), point |= s[i] == '.';
  if (!digits) return false;
  if (i + 1 < len && s[i] == 'e' && (AN_DIGIT(s[i + 1]) || s[i + 1] == '-')) for (i += 2; i < len && AN_DIGIT(s[i]); i++) {}
  if (i == len - 1 && s[i] == '%') return true;
  for (; i < len; i++) if (!AN_LETTER(s[i])) return false;
  return true;
}

// Answers for /_an/... : code of the program, and the values in css"...". The values are
// checked again here, because anyone can write this address.
static bool an_site_send_code(const an_http_request *r, an_http_response *out) {
  const char *path = r->path->data;
  if (r->path->len < 6 || memcmp(path, "/_an/", 5) || !strncmp(path, "/_an/call/", 10)) return false; // call: a `server fn`
  an_view name = {path + 5, r->path->len - 5};
  an_buf b = {0};
  an_view text = {0};
  const char *type = "text/css; charset=utf-8";
  bool found = true;
  if (an_view_is(name, "values.css")) {
    an_put_c(&b, ":root{");
    for (int i = 0; i < r->query->count; i++) {
      const an_str *key = r->query->items[i].name, *value = r->query->items[i].value;
      bool ok = key->len > 1 && key->len < 10 && *key->data == 'x' && an_site_css_ok(value->data, value->len);
      for (int64_t k = 1; k < key->len; k++) ok = ok && AN_DIGIT(key->data[k]);
      if (!ok) continue;
      an_put_c(&b, "--");
      an_put(&b, key->data, key->len);
      an_put_c(&b, ":");
      an_put(&b, value->data, value->len);
      an_put_c(&b, ";");
    }
    an_put_c(&b, "}");
    text = (an_view){b.data, b.len};
  } else {
    found = false;
    for (int i = 0; i < an_site_code_count && !found; i++) {
      const an_site_code *c = &an_site_codes[i];
      if (name.len != (int64_t)strlen(c->name) || memcmp(name.data, c->name, (size_t)name.len)) continue;
      type = an_site_type(name);
      text = (an_view){c->text, c->len};
      found = true;
    }
  }
  if (found) {
    an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("public, max-age=31536000, immutable"));
    an_view plain = {0};
    bool fixed = text.data != b.data && text.len >= AN_GZIP_LEAST && text.len <= AN_GZIP_MOST;
    if (fixed) an_http_add_header(out, an_view_of("Vary"), an_view_of("Accept-Encoding"));
    an_http_send(out, 200, type, plain);
    if (!fixed || !an_http_takes_gzip(r) || !an_site_send_small(out, path, "", NULL, text.data, text.len)) an_http_write(out, text);
  } else an_http_send(out, 404, "text/plain; charset=utf-8", an_view_of("This file does not exist"));
  free(b.data);
  return true;
}

// ---------- app.start(install: "icon.png"): a phone can keep the website like an app ----------

#define AN_INSTALL_ADDRESS "/manifest.webmanifest"
static const char *an_install_icon, *an_install_size = ""; // the size is "" for .svg

static void an_install_text(an_buf *b, an_view s) { // in JSON
  an_put_c(b, "\"");
  for (int64_t i = 0; i < s.len; i++) {
    char code[8];
    if (s.data[i] == '"' || s.data[i] == '\\' || (unsigned char)s.data[i] < 32) snprintf(code, sizeof code, "\\u%04x", (unsigned char)s.data[i]);
    else code[0] = s.data[i], code[1] = 0;
    an_put_c(b, code);
  }
  an_put_c(b, "\"");
}

static bool an_install_answer(const an_http_request *r, an_http_response *out) {
  if (!an_view_is(an_str_view(r->path), AN_INSTALL_ADDRESS) || an_site_has(AN_INSTALL_ADDRESS + 1)) return false;
  an_str *name = an_web_setting("APP_NAME"), *about = an_web_setting("APP_ABOUT");
  an_buf b = {0};
  an_put_c(&b, "{\"id\":\"/\",\"start_url\":\"/\",\"display\":\"standalone\",\"name\":");
  an_install_text(&b, name ? an_str_view(name) : an_view_of("Website"));
  if (about) an_put_c(&b, ",\"description\":"), an_install_text(&b, an_str_view(about));
  an_put_c(&b, ",\"icons\":[{\"src\":\"/"), an_put_c(&b, an_install_icon);
  an_put_c(&b, "\",\"sizes\":\""), an_put_c(&b, *an_install_size ? an_install_size : "any");
  an_put_c(&b, *an_install_size ? "\",\"type\":\"image/png\"}]}" : "\",\"type\":\"image/svg+xml\"}]}");
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-cache"));
  an_http_send(out, 200, "application/manifest+json; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
  if (name) an_release(name);
  if (about) an_release(about);
  return true;
}

// ---------- The head of a page ----------

typedef struct {
  an_str *title, *description, *canonical, *image;
  bool hidden;      // not for search engines
  bool personal;    // it used a login, so browsers must not keep it: Back shows nothing after sign out
  an_buf start;     // the look of the program, and its JavaScript
  an_buf css, code; // links to styles, and what comes after them
  an_buf values;    // of css"...", as a query
  an_buf own, names; // of meta(...) and headLink(...), see head.h. A new line stands around each name
  int64_t page_names; // how much of `names` the page itself gave, before the layout
} an_site_head;

static void an_site_head_free(an_site_head *h) {
  an_str *const texts[] = {h->title, h->description, h->canonical, h->image};
  for (int i = 0; i < 4; i++) an_release(texts[i]);
  free(h->start.data);
  free(h->css.data);
  free(h->code.data);
  free(h->values.data);
  free(h->own.data);
  free(h->names.data);
  *h = (an_site_head){0};
}

static void an_site_set(an_str **place, an_str *s) {
  an_str *old = *place;
  *place = an_keep(s);
  an_release(old);
}

static void an_web_escape(an_buf *b, const char *s, int64_t len);
static void an_web_put_part(an_buf *b, const an_str *s);
static bool an_web_link_ok(const an_str *s);

// Did the program give this one with meta(...) or headLink(...), in the first `len` letters?
static bool an_site_said(const an_site_head *h, const char *name, int64_t len) {
  int64_t n = (int64_t)strlen(name);
  for (int64_t i = 0; i + n + 2 <= len; i++)
    if (h->names.data[i] == '\n' && h->names.data[i + n + 1] == '\n' && !memcmp(h->names.data + i + 1, name, (size_t)n)) return true;
  return false;
}

static void an_site_put_file(an_buf *b, const char *open, const an_str *address, const char *close) {
  an_buf line = {0};
  an_put_c(&line, open);
  an_web_escape(&line, address->data, address->len);
  an_put_c(&line, close);
  // The same style twice is one style. A script with values can run more than once.
  bool known = false;
  for (int64_t i = 0; !known && i + line.len <= b->len; i++) known = !memcmp(b->data + i, line.data, (size_t)line.len);
  if (!known) an_put(b, line.data, line.len);
  free(line.data);
}

static void an_site_put_meta(an_buf *b, const char *open, const char *before, const char *s, int64_t len) {
  an_put_c(b, open);
  an_web_escape(b, before, (int64_t)strlen(before));
  an_web_escape(b, s, len);
  an_put_c(b, "\">\n");
}

static bool an_site_right_to_left(const char *language) {
  static const char *const list[] = {"ur", "ar", "fa", "he", "ps", "sd", "ug", "yi", "dv", "ckb"};
  size_t n = strcspn(language, "-");
  for (size_t i = 0; i < sizeof list / sizeof *list; i++)
    if (strlen(list[i]) == n && !memcmp(list[i], language, n)) return true;
  return false;
}

static void an_site_send_page(const an_http_request *r, an_http_response *out, int status, an_site_head *h, const an_buf *body, const char *language, bool styled) {
  an_buf b = {.cap = body->len + h->own.len + h->start.len + h->css.len + h->code.len + 1500};
  b.data = an_grow(NULL, (size_t)b.cap, 1);
#define SAID(name) an_site_said(h, name, h->names.len) // then the one of the program counts
  an_put_c(&b, "<!doctype html>\n<html lang=\"");
  an_put_c(&b, *language ? language : "en"); // an_part_language checked it
  an_put_c(&b, an_site_right_to_left(language) ? "\" dir=\"rtl\">\n" : "\">\n");
  an_put_c(&b, "<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>");
  if (h->title) an_web_escape(&b, h->title->data, h->title->len);
  an_put_c(&b, "</title>\n");
  if (h->description) an_site_put_meta(&b, "<meta name=\"description\" content=\"", "", h->description->data, h->description->len);
  if (h->hidden || status != 200) an_put_c(&b, "<meta name=\"robots\" content=\"noindex\">\n");
  else {
    // Without the part after ?, unless the program says so. Then /shoes?ref=x is the same page as /shoes.
    const char *end = memchr(r->target.data, '?', (size_t)r->target.len);
    an_view here = {r->target.data, end ? end - r->target.data : r->target.len};
    if (h->canonical && an_web_link_ok(h->canonical)) here = an_str_view(h->canonical);
    bool full = here.len && *here.data != '/'; // another website
    if (full || *an_site_url) {
      const char *site = full ? "" : an_site_url;
      an_site_put_meta(&b, "<link rel=\"canonical\" href=\"", site, here.data, here.len);
      if (!SAID("og:url")) an_site_put_meta(&b, "<meta property=\"og:url\" content=\"", site, here.data, here.len);
    }
    if (h->title && !SAID("og:title")) an_site_put_meta(&b, "<meta property=\"og:title\" content=\"", "", h->title->data, h->title->len);
    if (h->description && !SAID("og:description")) an_site_put_meta(&b, "<meta property=\"og:description\" content=\"", "", h->description->data, h->description->len);
    if (!SAID("og:type")) an_put_c(&b, "<meta property=\"og:type\" content=\"website\">\n");
    if (h->image && an_web_link_ok(h->image)) {
      if (!SAID("og:image")) an_site_put_meta(&b, "<meta property=\"og:image\" content=\"", h->image->len && *h->image->data == '/' ? an_site_url : "", h->image->data, h->image->len);
      if (!SAID("twitter:card")) an_put_c(&b, "<meta name=\"twitter:card\" content=\"summary_large_image\">\n");
    }
  }
  static const char *const icons[] = {"icon.svg", "icon.png", "favicon.ico"};
  static int icon; // 3: there is none
  static int64_t looked; // on the disk, at most once in two seconds
  if (!looked || an_net_ms() - looked > 2000) {
    for (icon = 0; icon < 3 && !an_site_has(icons[icon]);) icon++;
    looked = an_net_ms();
  }
  if (icon < 3 && !SAID("link icon")) an_site_put_meta(&b, "<link rel=\"icon\" href=\"/", "", icons[icon], (int64_t)strlen(icons[icon]));
  if (an_install_icon && !SAID("link manifest")) {
    an_put_c(&b, "<link rel=\"manifest\" href=\"" AN_INSTALL_ADDRESS "\">\n");
    if (*an_install_size && !SAID("link apple-touch-icon")) an_site_put_meta(&b, "<link rel=\"apple-touch-icon\" href=\"/", "", an_install_icon, (int64_t)strlen(an_install_icon));
  }
#undef SAID
  an_put(&b, h->own.data, h->own.len);
  an_put(&b, h->start.data, h->start.len);
  if (an_site_styles) {
    an_put_c(&b, "<link rel=\"stylesheet\" href=\"/_an/");
    an_put_c(&b, an_site_styles);
    an_put_c(&b, "\">\n");
  }
  if (h->values.len) {
    an_put_c(&b, "<link rel=\"stylesheet\" href=\"/_an/values.css?");
    an_web_escape(&b, h->values.data, h->values.len);
    an_put_c(&b, "\">\n");
  }
  an_put(&b, h->css.data, h->css.len);
  an_put(&b, h->code.data, h->code.len);
  an_put_c(&b, "</head>\n<body>\n");
  an_put(&b, body->data, body->len);
#ifdef AN_DEV
  an_dev_put_script(&b);
#endif
  an_put_c(&b, "</body>\n</html>\n");
#define AN_SITE_POLICY(more) "default-src 'none'; script-src 'self'; connect-src 'self'; style-src 'self'" more "; img-src 'self' https: data:; manifest-src 'self'; " \
    "media-src 'self' https:; font-src 'self' https:; frame-src 'self' https:; form-action 'self'; base-uri 'none'; frame-ancestors 'self'"
  an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of(styled ? AN_SITE_POLICY("; style-src-attr 'unsafe-inline'") : AN_SITE_POLICY("")));
  bool known = false;
  if (status == 200 && !h->personal) {
    char tag[19] = "\"0000000000000000\"";
    uint64_t hash = an_site_hash(b.data, b.len);
    for (int i = 16; hash; hash >>= 4) tag[i--] = "0123456789abcdef"[hash & 15];
    an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("private, no-cache")); // the browser asks every time
    known = an_site_known(r, out, tag);
  }
  if (!known) an_http_send(out, status, "text/html; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
}

// ---------- sitemap.xml and robots.txt ----------

static void an_site_put_home(an_buf *b, const an_http_request *r) {
  an_view host;
  if (*an_site_url) an_put_c(b, an_site_url);
  else if (an_http_header(r, "host", &host)) { // only while there is no SITE_URL
    an_put_c(b, r->secure ? "https://" : "http://");
    an_web_escape(b, host.data, host.len);
  }
}

static void an_site_put_address(an_buf *b, const an_http_request *r, an_view path) {
  an_put_c(b, "<url><loc>");
  if (path.len && *path.data == '/') an_site_put_home(b, r);
  for (int64_t i = 0; i < path.len; i++) { // only what an address can have
    unsigned char c = (unsigned char)path.data[i];
    char code[4];
    if (c > 0x20 && c < 0x7F && !strchr("\"<>\\^`{|}", c)) an_web_escape(b, path.data + i, 1);
    else snprintf(code, sizeof code, "%%%02X", c), an_put_c(b, code);
  }
  an_put_c(b, "</loc></url>\n");
}

static bool an_site_for_ai = true; // app.aiAgents(false): ask AI programs to stay away
static const char *const an_site_ai[] = {"GPTBot", "OAI-SearchBot", "ChatGPT-User", "ClaudeBot", "Claude-User", "Claude-SearchBot", "PerplexityBot", "Perplexity-User",
  "Google-Extended", "Applebot-Extended", "meta-externalagent", "Amazonbot", "Bytespider", "CCBot"};

static void an_site_put_line(an_buf *b, const an_str *s) { // in one line
  for (int64_t i = 0; i < s->len; i++) an_put(b, (unsigned char)s->data[i] < 32 ? " " : s->data + i, 1);
}

static void an_site_send_robots(const an_http_request *r, an_http_response *out) {
  an_buf b = {0};
  for (size_t i = 0; !an_site_for_ai && i < sizeof an_site_ai / sizeof *an_site_ai; i++) an_put_c(&b, "User-agent: "), an_put_c(&b, an_site_ai[i]), an_put_c(&b, "\n");
  if (!an_site_for_ai) an_put_c(&b, "Disallow: /\n\n");
  an_put_c(&b, "User-agent: *\nAllow: /\n\nSitemap: ");
  an_site_put_home(&b, r);
  an_put_c(&b, "/sitemap.xml\n");
  an_http_send(out, 200, "text/plain; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
}

// SITE_URL is the address that visitors use, such as https://shop.pk
static void an_site_start(void) {
  an_str *ai = an_web_setting("AI_AGENTS");
  if (ai) an_site_for_ai = !an_view_is(an_str_view(ai), "off") && !an_view_is(an_str_view(ai), "false") && !an_view_is(an_str_view(ai), "0"), an_release(ai);
  an_str *setting = an_web_setting("SITE_URL");
  const char *s = setting ? setting->data : "";
  size_t n = setting ? (size_t)setting->len : 0;
  while (n && s[n - 1] == '/') n--;
  bool ok = !n || (n > 8 && n < sizeof an_site_url && (!strncmp(s, "https://", 8) || !strncmp(s, "http://", 7)));
  for (size_t i = 0; ok && i < n; i++) ok = s[i] > 0x20 && s[i] < 0x7F && !strchr("\"'<>\\?#`", s[i]);
  if (!ok) an_stop(0, "The setting SITE_URL must be the address of your website, such as https://shop.pk");
  memcpy(an_site_url, s, n);
  if (setting) an_release(setting);
}

#endif
