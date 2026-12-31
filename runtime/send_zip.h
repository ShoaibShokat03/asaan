// sendZip("uploads", files, name: "photos.zip"): a ZIP file that is made while it is sent. A part of web.h.
//
// Only one piece of one file is in the memory at a time, so it does not matter how big the files are together. The first bytes
// go out at once. Therefore the size of the whole and of each packed file is not known before: they stand behind each file, and
// in the list at the end. Files and lists of more than 4 GB get the longer numbers of ZIP64.
#ifndef AN_SEND_ZIP_H
#define AN_SEND_ZIP_H

#define AN_SEND_ZIP_PIECE 262144
#define AN_SEND_ZIP_BIG 0xF0000000LL // packed, a file can become a little bigger
#define AN_SEND_ZIP_DEEPEST 32

typedef struct { an_str *name; int64_t at, size, packed; uint32_t crc; bool big; } an_send_file;
typedef struct an_send_zip {
  an_send_file *files;
  int64_t count, room, skipped;
  const char *folder;
  an_http_open_file *open;
  int64_t left; // of the file that is open now
  uint32_t crc, now, table[256];
  bool plain, wrong, all; // all: the whole folder, so a file that nobody may have, such as a hidden one, just stays out
  int64_t made;
  an_gzip pack;
  unsigned char in[AN_SEND_ZIP_PIECE], out[AN_SEND_ZIP_PIECE + AN_SEND_ZIP_PIECE / 1000 + 400];
} an_send_zip;

static void an_send_zip_free(void *data) {
  an_send_zip *z = data;
  for (int64_t i = 0; i < z->count + z->skipped; i++) an_release(z->files[i].name);
  if (z->open) an_http_file_close(z->open);
  free(z->files);
  free(z);
}

static void an_send_zip_add(an_send_zip *z, const char *name, int64_t len) {
  if (z->count == z->room) {
    z->room = z->room ? z->room * 2 : 16;
    z->files = realloc(z->files, (size_t)z->room * sizeof *z->files);
    if (!z->files) an_stop(0, "There is not enough memory");
  }
  z->files[z->count++] = (an_send_file){.name = an_web_ended((an_view){name, len})};
}

// Everything in the folder, also in the folders in it. Names that start with a dot stay out, as with sendFile.
static bool an_send_zip_look(an_send_zip *z, const an_str *folder, const an_str *inside, int depth, an_std_error *e) {
  an_names names;
  an_str *path = inside->len ? an_web_path_in(folder, inside->data, inside->len) : an_keep((an_str *)folder);
  bool is_folder = depth <= AN_SEND_ZIP_DEEPEST && an_file_list(path, an_base(), &names, e);
  an_release(path);
  if (!is_folder) return false;
  for (int64_t i = 0; i < names.count; i++) {
    if (*names.items[i]->data == '.') continue;
    an_buf b = {0};
    if (inside->len) an_put(&b, inside->data, inside->len), an_put_c(&b, "/");
    an_put(&b, names.items[i]->data, names.items[i]->len);
    an_str *next = an_buf_text(&b);
    an_std_error no;
    if (!an_send_zip_look(z, folder, next, depth + 1, &no)) an_send_zip_add(z, next->data, next->len); // a file
    an_release(next);
  }
  an_names_free(&names);
  return true;
}

static int an_send_zip_order(const void *a, const void *b) {
  const an_str *x = ((const an_send_file *)a)->name, *y = ((const an_send_file *)b)->name;
  int c = _stricmp(x->data, y->data);
  return c ? c : strcmp(x->data, y->data);
}

// ---------- On another thread ----------

static void an_send_zip_next(an_send_zip *z, const an_str *name) { // opens it. z->open stays NULL when it cannot be opened
  an_http_open_file *f = malloc(sizeof *f);
  if (!f) return;
  f->file = INVALID_HANDLE_VALUE;
  bool ok = name->len && name->len < 1000 && an_http_file_path_ok(an_str_view(name));
#ifdef _WIN32
  int n = ok ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name->data, (int)name->len, f->path, AN_FILE_ROOM - 1) : 0;
  ok = n > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, z->folder, -1, f->folder, AN_FILE_ROOM);
  if (ok) f->path[n] = 0;
  for (wchar_t *c = f->path; ok && *c; c++) if (*c == L'/') *c = L'\\';
#else
  if (ok) memcpy(f->path, name->data, (size_t)name->len), f->path[name->len] = 0, f->folder = z->folder;
#endif
  if (ok) an_http_file_open(f);
  if (f->file == INVALID_HANDLE_VALUE) free(f);
  else z->open = f;
}

// Are all files there? Asked before the first byte is sent, because after that nobody can be told.
static void an_send_zip_check(void *data) {
  an_send_zip *z = data;
  int64_t kept = 0;
  for (int64_t i = 0; i < z->count; i++) {
    an_send_file f = z->files[i];
    an_send_zip_next(z, f.name);
    if (z->open) f.size = z->open->size, an_http_file_close(z->open), z->open = NULL;
    else if (z->all) f.size = -1;
    else z->wrong = true;
    if (f.size >= 0) z->files[i] = z->files[kept], z->files[kept++] = f;
  }
  z->skipped = z->count - kept; // they stand at the end now, so that they are given back later
  z->count = kept;
}

static void an_send_zip_work(void *data) { // the next piece of the open file, packed into z->out
  an_send_zip *z = data;
  int64_t len = 0;
  while (len + (int64_t)sizeof z->open->buffer <= AN_SEND_ZIP_PIECE && len < z->left) {
    an_http_file_read(z->open);
    if (z->open->got <= 0) { z->wrong = true; return; } // it is shorter than before
    int64_t n = z->open->got < z->left - len ? z->open->got : z->left - len;
    memcpy(z->in + len, z->open->buffer, (size_t)n);
    len += n;
  }
  uint32_t crc = ~z->crc;
  for (int64_t i = 0; i < len; i++) crc = crc >> 8 ^ z->table[(crc ^ z->in[i]) & 255];
  z->crc = ~crc;
  z->left -= len;
  z->made = 0;
  if (!z->plain) z->made = an_gzip_part(&z->pack, z->in, len, z->out, sizeof z->out);
  else for (int64_t at = 0, n; at < len; at += n) { // it is packed already, like a photo
    n = len - at < 65535 ? len - at : 65535;
    unsigned char *o = z->out + z->made;
    o[0] = 0, o[1] = (unsigned char)n, o[2] = (unsigned char)(n >> 8), o[3] = (unsigned char)~n, o[4] = (unsigned char)(~n >> 8);
    memcpy(o + 5, z->in + at, (size_t)n);
    z->made += n + 5;
  }
  if (!z->left) z->out[z->made++] = 3, z->out[z->made++] = 0; // the last block, with nothing in it
}

typedef struct { an_send_zip *z; const an_str *name; } an_send_zip_opening;
static void an_send_zip_open(void *data) { an_send_zip_next(((an_send_zip_opening *)data)->z, ((an_send_zip_opening *)data)->name); }

// ---------- Sending ----------

static void an_send_number(an_buf *b, uint64_t v, int size) {
  char s[8];
  for (int i = 0; i < size; i++) s[i] = (char)(v >> 8 * i);
  an_put(b, s, size);
}

static bool an_send_bytes(an_web_call *c, const void *data, int64_t len, int64_t *at) {
  *at += len;
  if (!c->response->conn) return an_http_write(c->response, (an_view){data, len}); // `visit` in a test
  an_stop_if_cancelled();
  an_time_limit(an_web_server->limits.work.time_ms); // each piece gets new time
  return an_http_stream_write(c->response, (an_view){data, len});
}

static bool an_send_buffer(an_web_call *c, an_buf *b, int64_t *at) {
  bool ok = an_send_bytes(c, b->data, b->len, at);
  free(b->data);
  *b = (an_buf){0};
  return ok;
}

static bool an_send_zip_one(an_web_call *c, an_send_zip *z, an_send_file *f, int64_t *at) {
  static const char *const packed[] = {"jpg", "jpeg", "png", "gif", "webp", "avif", "heic", "zip", "gz", "7z", "rar", "mp3", "mp4", "webm", "ogg", "m4a", "mov", "docx", "xlsx", "pptx", "woff2", "apk", "exe"};
  an_view end = an_web_name_end(an_str_view(f->name));
  an_send_zip_opening job = {z, f->name};
  an_off_thread(an_send_zip_open, &job);
  if (!z->open || z->open->size != f->size) return false;
  z->plain = false, z->crc = 0, z->left = f->size;
  for (size_t i = 0; i < sizeof packed / sizeof *packed; i++) z->plain |= an_view_is(end, packed[i]);
  f->at = *at, f->big = f->size >= AN_SEND_ZIP_BIG;
  an_buf b = {0};
  an_send_number(&b, 0x04034B50, 4), an_send_number(&b, f->big ? 45 : 20, 2), an_send_number(&b, 0x808, 2), an_send_number(&b, 8, 2), an_send_number(&b, z->now, 4); // 8: the sizes come later, 0x800: the name is UTF-8
  an_send_number(&b, 0, 4), an_send_number(&b, f->big ? 0xFFFFFFFF : 0, 4), an_send_number(&b, f->big ? 0xFFFFFFFF : 0, 4);
  an_send_number(&b, (uint64_t)f->name->len, 2), an_send_number(&b, f->big ? 20 : 0, 2);
  an_put(&b, f->name->data, f->name->len);
  if (f->big) an_send_number(&b, 0x00100001, 4), an_send_number(&b, 0, 8), an_send_number(&b, 0, 8);
  if (!an_send_buffer(c, &b, at)) return false;
  int64_t start = *at;
  do {
    an_off_thread(an_send_zip_work, z);
    if (z->wrong || !z->made || !an_send_bytes(c, z->out, z->made, at)) return false;
  } while (z->left);
  an_http_file_close(z->open), z->open = NULL;
  f->packed = *at - start, f->crc = z->crc;
  an_send_number(&b, 0x08074B50, 4), an_send_number(&b, f->crc, 4), an_send_number(&b, (uint64_t)f->packed, f->big ? 8 : 4), an_send_number(&b, (uint64_t)f->size, f->big ? 8 : 4);
  return an_send_buffer(c, &b, at);
}

static bool an_send_zip_list(an_web_call *c, const an_send_zip *z, int64_t *at) {
  int64_t start = *at;
  an_buf b = {0};
  for (int64_t i = 0; i < z->count; i++) {
    const an_send_file *f = &z->files[i];
    bool big = f->big || f->at >= 0xFFFFFFFFLL;
    an_send_number(&b, 0x02014B50, 4), an_send_number(&b, big ? 45 : 20, 2), an_send_number(&b, big ? 45 : 20, 2), an_send_number(&b, 0x808, 2), an_send_number(&b, 8, 2), an_send_number(&b, z->now, 4), an_send_number(&b, f->crc, 4);
    an_send_number(&b, big ? 0xFFFFFFFF : (uint64_t)f->packed, 4), an_send_number(&b, big ? 0xFFFFFFFF : (uint64_t)f->size, 4), an_send_number(&b, (uint64_t)f->name->len, 2), an_send_number(&b, big ? 28 : 0, 2);
    an_send_number(&b, 0, 8), an_send_number(&b, 0, 2), an_send_number(&b, big ? 0xFFFFFFFF : (uint64_t)f->at, 4);
    an_put(&b, f->name->data, f->name->len);
    if (big) an_send_number(&b, 0x00180001, 4), an_send_number(&b, (uint64_t)f->size, 8), an_send_number(&b, (uint64_t)f->packed, 8), an_send_number(&b, (uint64_t)f->at, 8);
    if (b.len > 60000 && !an_send_buffer(c, &b, at)) return false;
  }
  int64_t size = *at + b.len - start, place = start + size;
  bool big = z->count >= 0xFFFF || start >= 0xFFFFFFFFLL || size >= 0xFFFFFFFFLL;
  if (big) {
    an_send_number(&b, 0x06064B50, 4), an_send_number(&b, 44, 8), an_send_number(&b, 45, 2), an_send_number(&b, 45, 2), an_send_number(&b, 0, 8);
    an_send_number(&b, (uint64_t)z->count, 8), an_send_number(&b, (uint64_t)z->count, 8), an_send_number(&b, (uint64_t)size, 8), an_send_number(&b, (uint64_t)start, 8);
    an_send_number(&b, 0x07064B50, 4), an_send_number(&b, 0, 4), an_send_number(&b, (uint64_t)place, 8), an_send_number(&b, 1, 4);
  }
  an_send_number(&b, 0x06054B50, 4), an_send_number(&b, 0, 4), an_send_number(&b, big ? 0xFFFF : (uint64_t)z->count, 2), an_send_number(&b, big ? 0xFFFF : (uint64_t)z->count, 2);
  an_send_number(&b, big ? 0xFFFFFFFF : (uint64_t)size, 4), an_send_number(&b, big ? 0xFFFFFFFF : (uint64_t)start, 4), an_send_number(&b, 0, 2);
  return an_send_buffer(c, &b, at);
}

static void an_send_zip_answer(an_web_call *c) {
  an_send_zip *z = c->zip;
  an_http_response *out = c->response;
  z->folder = c->folder->data;
  an_off_thread(an_send_zip_check, z);
  if (z->wrong || !z->count) {
    static const char text[] = "One of these files does not exist";
    an_http_pairs_free(&out->headers);
    an_web_send_problem(c, out, 404, text, sizeof text - 1);
    return;
  }
  for (uint32_t k = 0; k < 256; k++) {
    uint32_t v = k;
    for (int b = 0; b < 8; b++) v = v >> 1 ^ (v & 1 ? 0xEDB88320u : 0);
    z->table[k] = v;
  }
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  z->now = !t || t->tm_year < 80 ? 0x00210000 : (uint32_t)(t->tm_year - 80) << 25 | (uint32_t)(t->tm_mon + 1) << 21 | (uint32_t)t->tm_mday << 16 | (uint32_t)t->tm_hour << 11 | (uint32_t)t->tm_min << 5 | (uint32_t)t->tm_sec / 2;
  out->status = 200;
  out->as_is = true;
  an_http_set_header(out, an_view_of("Content-Type"), an_view_of("application/zip"));
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store"));
  an_http_set_header(out, an_view_of("X-Accel-Buffering"), an_view_of("no")); // for a proxy that collects answers
  if (out->conn && !an_http_stream(out, -1)) return;
  if (out->conn && out->conn->only_headers) return;
  int64_t at = 0;
  bool ok = true;
  for (int64_t i = 0; ok && i < z->count; i++) ok = an_send_zip_one(c, z, &z->files[i], &at);
  ok = ok && an_send_zip_list(c, z, &at);
  if (ok) return;
  if (!out->conn) an_stop(0, "sendZip could not read one of its files");
  if (!out->conn->dead) { // the visitor must see that the file is not complete, so the connection breaks
    static const char text[] = "sendZip stopped, because one of its files changed or could not be read";
    an_web_log_mistake(c->request, 0, text, sizeof text - 1);
    out->conn->dead = true;
  }
}

static void an_send_zip_end(an_web_call *c) { // after a mistake, the program can still answer something else
  an_send_zip_free(c->zip);
  c->zip = NULL;
  an_release(c->folder), an_release(c->file);
  c->folder = c->file = NULL;
}

// `files` can be NULL: then all that is in the folder.
static void an_server_send_zip(const an_str *folder, const an_list *files, const an_str *name, int line) {
  an_web_call *c = an_web_now;
  if (!folder->len) an_stop(line, "Write the folder first, like: sendZip(\"uploads\", files)");
  if (memchr(folder->data, 0, (size_t)folder->len)) an_stop(line, "The name of this folder is not correct");
  an_view own = an_str_view(folder);
  while (own.len > 1 && strchr("/\\", own.data[own.len - 1])) own.len--; // files/ is files
  an_send_zip *z = calloc(1, sizeof *z);
  if (!z) an_stop(line, "There is not enough memory");
  if (c->zip) an_send_zip_free(c->zip);
  c->zip = z, c->zip_free = an_send_zip_free, c->zip_answer = an_send_zip_answer;
  if (c->folder) an_release(c->folder), an_release(c->file);
  c->folder = an_web_ended(own), c->file = an_from_c("");
  an_std_error e;
  z->all = !files;
  if (files) for (int64_t i = 0; i < files->len; i++) {
    const an_str *one = ((an_str *const *)files->data)[i];
    an_send_zip_add(z, one->data, one->len);
  } else if (!an_send_zip_look(z, c->folder, &(an_str){-1, 0}, 0, &e)) return an_send_zip_end(c), an_std_failed(&e, line);
  if (!z->count) return an_send_zip_end(c), an_fail(an_from_c(files ? "There are no files for the ZIP file" : "This folder has no files for the ZIP file"), false, line);
  qsort(z->files, (size_t)z->count, sizeof *z->files, an_send_zip_order);
  int64_t kept = 1;
  bool twice = false; // A.txt and a.txt: on Windows, the second would take the place of the first
  for (int64_t i = 1; i < z->count; i++) {
    const char *name = z->files[i].name->data, *before = z->files[kept - 1].name->data;
    if (!strcmp(name, before)) { an_release(z->files[i].name); continue; } // each file once
    twice |= !_stricmp(name, before);
    z->files[kept++] = z->files[i];
  }
  z->count = kept;
  if (twice) return an_send_zip_end(c), an_fail(an_from_c("Two files would have the same name in the ZIP file"), false, line);
  int64_t from = own.len;
  while (from && !strchr("/\\", own.data[from - 1])) from--;
  an_buf b = {0};
  an_put(&b, own.data + from, own.len - from), an_put_c(&b, ".zip");
  an_str *normal = an_buf_text(&b);
  an_web_download_name(name ? name : normal);
  an_release(normal);
}
#endif
