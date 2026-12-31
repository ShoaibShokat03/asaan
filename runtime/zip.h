// ZIP files: zip.make, zip.list, zip.open and zip.read. excel.h and word.h use this too, because their files are ZIP files.
// A ZIP file can come from a visitor. So every place and size in it is checked, a name can never lead out of the folder, and
// nothing becomes bigger than the program allows.
#ifndef AN_ZIP_H
#define AN_ZIP_H
#include "std.h"
#include "expand.h"
#include "zip_lock.h"
#include <time.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_ZIP_DEEPEST 32 // folders in each other

typedef struct { an_str *name; int64_t at, packed, size; uint32_t crc; int method, strength; bool folder, locked, no_crc; unsigned char check; } an_zip_file; // at: where its bytes start. strength: see zip_lock.h
typedef struct { const unsigned char *data; an_zip_file *files; int count; const an_str *password; } an_zip;

static bool an_zip_bad(an_std_error *e) { return an_std_fail(e, AN_STD_BAD_INPUT, "This ZIP file is broken or not complete", NULL); }

static void an_zip_free(an_zip *z) {
  for (int i = 0; i < z->count; i++) an_release(z->files[i].name);
  free(z->files);
  *z = (an_zip){0};
}

// ---------- Names ----------

// The same rules on every computer, so a ZIP that opens here opens everywhere.
static bool an_zip_name_ok(const char *s, int64_t len) {
  static const char *const devices[] = {"con", "prn", "aux", "nul", "conin$", "conout$", "com", "lpt"};
  int depth = 0;
  if (!len || len > 4000 || !an_utf8_ok(s, len)) return false;
  for (int64_t at = 0, end; at < len; at = end + 1) {
    int64_t dot = -1;
    for (end = at; end < len && s[end] != '/'; end++) {
      if ((unsigned char)s[end] < 32 || s[end] == 127 || strchr("<>:\"|?*\\", s[end])) return false;
      if (s[end] == '.' && dot < 0) dot = end;
    }
    if (end == at || s[end - 1] == '.' || s[end - 1] == ' ' || end - at > 255 || ++depth > AN_ZIP_DEEPEST) return false; // also . and ..
    int64_t n = (dot < 0 ? end : dot) - at;
    while (n && s[at + n - 1] == ' ') n--;
    for (int i = 0; i < 8; i++) {
      int64_t m = (int64_t)strlen(devices[i]);
      if (n < m || _strnicmp(s + at, devices[i], (size_t)m)) continue;
      const char *rest = s + at + m;
      if (i < 6 ? n == m : (n == m + 1 && *rest >= '0' && *rest <= '9') || (n == m + 2 && rest[0] == '\xC2' && (rest[1] == '\xB9' || rest[1] == '\xB2' || rest[1] == '\xB3'))) return false;
    }
  }
  return true;
}

// Old programs write other letters than those of English in the letters of DOS.
static an_str *an_zip_name(const char *s, int64_t len) {
  static const uint16_t dos[128] = {
    0xC7, 0xFC, 0xE9, 0xE2, 0xE4, 0xE0, 0xE5, 0xE7, 0xEA, 0xEB, 0xE8, 0xEF, 0xEE, 0xEC, 0xC4, 0xC5, 0xC9, 0xE6, 0xC6, 0xF4, 0xF6, 0xF2, 0xFB, 0xF9, 0xFF, 0xD6, 0xDC, 0xA2, 0xA3, 0xA5, 0x20A7, 0x192,
    0xE1, 0xED, 0xF3, 0xFA, 0xF1, 0xD1, 0xAA, 0xBA, 0xBF, 0x2310, 0xAC, 0xBD, 0xBC, 0xA1, 0xAB, 0xBB, 0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567, 0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x3B1, 0xDF, 0x393, 0x3C0, 0x3A3, 0x3C3, 0xB5, 0x3C4, 0x3A6, 0x398, 0x3A9, 0x3B4, 0x221E, 0x3C6, 0x3B5, 0x2229, 0x2261, 0xB1, 0x2265, 0x2264, 0x2320, 0x2321, 0xF7, 0x2248, 0xB0, 0x2219, 0xB7, 0x221A, 0x207F, 0xB2, 0x25A0, 0xA0};
  an_buf b = {0};
  bool utf8 = an_utf8_ok(s, len);
  for (int64_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '\\') c = '/'; // some Windows programs write folders like this
    unsigned u = utf8 || c < 128 ? 0 : dos[c - 128];
    char letter[4] = {(char)c};
    if (u >= 0x800) letter[0] = (char)(0xE0 | u >> 12), letter[1] = (char)(0x80 | (u >> 6 & 63)), letter[2] = (char)(0x80 | (u & 63));
    else if (u) letter[0] = (char)(0xC0 | u >> 6), letter[1] = (char)(0x80 | (u & 63));
    an_put(&b, letter, u >= 0x800 ? 3 : u ? 2 : 1);
  }
  return an_buf_text(&b);
}

// ---------- Looking into it ----------

// A file with AES has method 99, and the real method is in a part after its name.
static bool an_zip_aes_part(an_zip_file *f, const unsigned char *p, int64_t len) {
  for (int64_t n; len >= 4; p += n, len -= n) {
    n = 4 + (int64_t)an_little16(p + 2);
    if (n > len) return false;
    if (an_little16(p) != 0x9901) continue;
    if (n < 11 || p[8] < 1 || p[8] > 3) return false;
    f->strength = p[8], f->method = (int)an_little16(p + 9), f->no_crc = an_little16(p + 4) == 2;
    return true;
  }
  return false;
}

// Reads the list of files at the end. `data` must stay as long as `z`. `may_lock`: a file can have a password.
static bool an_zip_look_in(an_zip *z, const an_str *data, bool may_lock, an_std_error *e) {
  const unsigned char *p = (const unsigned char *)data->data;
  int64_t len = data->len, end = len - 22;
  *z = (an_zip){.data = p};
  if (len < 4 || p[0] != 'P' || p[1] != 'K') return an_std_fail(e, AN_STD_BAD_INPUT, "This is not a ZIP file", NULL);
  while (end >= 0 && end >= len - 22 - 65535 && !(an_little32(p + end) == 0x06054B50 && an_little16(p + end + 20) == len - end - 22)) end--;
  if (end < 0 || end < len - 22 - 65535) return an_zip_bad(e);
  int count = (int)an_little16(p + end + 10);
  int64_t size = an_little32(p + end + 12), at = an_little32(p + end + 16);
  if (count == 0xFFFF || size == 0xFFFFFFFF || at == 0xFFFFFFFF) return an_std_fail(e, AN_STD_BAD_INPUT, "This ZIP file is of the kind for more than 4 GB. Asaan cannot open that", NULL);
  if (an_little32(p + end + 4) || (int)an_little16(p + end + 8) != count || at + size > end || count > size / 46) return an_zip_bad(e);
  z->files = an_get((size_t)(count + 1) * sizeof *z->files);
  int64_t list = at, stop = at + size;
  bool ok = true;
  for (int i = 0; ok && i < count; i++) {
    const unsigned char *h = p + at;
    if (stop - at < 46 || an_little32(h) != 0x02014B50) { ok = an_zip_bad(e); break; }
    int64_t n = an_little16(h + 28), all = 46 + n + an_little16(h + 30) + an_little16(h + 32), place = an_little32(h + 42);
    int flags = (int)an_little16(h + 8), kind = h[5] == 3 ? (int)(an_little32(h + 38) >> 28) : 0; // 3: made on Linux or a Mac
    an_zip_file f = {.packed = an_little32(h + 20), .size = an_little32(h + 24), .crc = an_little32(h + 16), .method = (int)an_little16(h + 10)};
    if (all > stop - at || list - place < 30 || an_little32(p + place) != 0x04034B50) { ok = an_zip_bad(e); break; }
    f.at = place + 30 + an_little16(p + place + 26) + an_little16(p + place + 28);
    if (f.at > list || f.packed > list - f.at) { ok = an_zip_bad(e); break; }
    f.name = an_zip_name((const char *)h + 46, n);
    at += all;
    const char *name = f.name->data;
    bool mac = (f.name->len >= 9 && !memcmp(name, "__MACOSX/", 9)) || (f.name->len >= 9 && !memcmp(name + f.name->len - 9, ".DS_Store", 9)); // only for Macs
    f.folder = f.name->len && name[f.name->len - 1] == '/';
    if (!an_zip_name_ok(name, f.name->len - f.folder)) ok = an_std_fail(e, AN_STD_BAD_INPUT, "This ZIP file has a name in it that is not safe: `%`", f.name);
    else if (!mac && flags & 1 && !may_lock) ok = an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` in this ZIP file has a password. Asaan cannot open that", f.name);
    else if (!mac && kind && kind != 8 && kind != 4) ok = an_std_fail(e, AN_STD_BAD_INPUT, "`%` in this ZIP file is not a normal file, but a link", f.name);
    else if (!mac && flags & 1 && f.method == 99 && !an_zip_aes_part(&f, h + 46 + n, an_little16(h + 30))) ok = an_zip_bad(e);
    else if (!mac && f.method && f.method != 8) ok = an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` in this ZIP file is compressed in a way that Asaan does not know", f.name);
    f.locked = flags & 1, f.check = flags & 8 ? h[13] : h[19];
    int64_t inside = f.packed - (!f.locked ? 0 : f.strength ? 16 + f.strength * 4 : 12); // without salt and check
    if (ok && !mac && (inside < 0 || (!f.method && inside != f.size) || f.size > inside * 1032 + 1032)) ok = an_zip_bad(e); // deflate cannot make it that much smaller
    if (ok && !mac) z->files[z->count++] = f;
    else an_release(f.name);
  }
  if (!ok) an_zip_free(z);
  return ok;
}

static bool an_zip_look(an_zip *z, const an_str *data, an_std_error *e) { return an_zip_look_in(z, data, false, e); }

static an_zip_file *an_zip_find(const an_zip *z, const char *name, int64_t len) {
  for (int i = 0; i < z->count; i++) if (z->files[i].name->len == len && !memcmp(z->files[i].name->data, name, (size_t)len)) return &z->files[i];
  return NULL;
}

typedef struct { an_expand z; bool ok, no_crc; uint32_t crc; } an_zip_job;
static void an_zip_work(void *data) {
  an_zip_job *j = data;
  j->ok = an_expand_run(&j->z) && j->z.made == j->z.room && (j->no_crc || an_crc32(j->z.out, j->z.made) == j->crc);
}

// Without `out`, it only looks at the password.
static bool an_zip_unlock_file(const an_zip *z, const an_zip_file *f, unsigned char *out, an_std_error *e) {
  if (!z->password) return an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` in this ZIP file has a password. Write it too, like: password: word", f->name);
  an_zip_lock_job *j = an_get(sizeof *j);
  *j = (an_zip_lock_job){.password = z->password, .in = z->data + f->at, .out = out, .len = f->packed, .strength = f->strength, .check = f->check};
  AN_OFF_THREAD(an_zip_unlock_work, j);
  an_zip_answer answer = j->answer;
  free(j);
  if (answer == AN_ZIP_WRONG_PASSWORD) return an_std_fail(e, AN_STD_BAD_INPUT, "This password does not open the file `%` in the ZIP file", f->name);
  return answer == AN_ZIP_OPEN || an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` in this ZIP file is broken, or somebody changed it", f->name);
}

// The bytes of one file. NULL after an error. `left` gets smaller by its size.
static an_str *an_zip_unpack(const an_zip *z, const an_zip_file *f, int64_t *left, an_std_error *e) {
  if (f->size > *left) return an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` in this ZIP file is bigger than `max` allows", f->name), NULL;
  *left -= f->size;
  const unsigned char *in = z->data + f->at;
  int64_t in_len = f->packed;
  unsigned char *plain = NULL;
  if (f->locked) {
    in_len -= f->strength ? 16 + f->strength * 4 : 12;
    plain = an_get((size_t)in_len + 1);
    if (!an_zip_unlock_file(z, f, plain, e)) return free(plain), NULL;
    in = plain;
  }
  an_str *out = an_new_text(f->size);
  an_zip_job *j = an_get(sizeof *j);
  j->crc = f->crc, j->no_crc = f->no_crc;
  j->z.in = in, j->z.len = in_len, j->z.out = (unsigned char *)out->data, j->z.room = f->size;
  if (f->method) AN_OFF_THREAD(an_zip_work, j);
  else if (f->size) memcpy(out->data, j->z.in, (size_t)f->size);
  bool ok = f->method ? j->ok : f->no_crc || an_crc32(out->data, f->size) == f->crc;
  free(j);
  free(plain);
  if (ok) return out;
  an_release(out);
  an_std_fail(e, AN_STD_BAD_INPUT, "The file `%` in this ZIP file is broken", f->name);
  return NULL;
}

// ---------- Making one ----------

typedef struct { an_bytes body, list; int count; uint32_t now; const an_str *password; } an_zip_out;
typedef struct { an_gzip *z; const char *in; unsigned char *out; int64_t len, room, made; } an_zip_pack;
static void an_zip_pack_work(void *data) {
  an_zip_pack *j = data;
  j->made = an_gzip_run(j->z, j->in, j->len, j->out, j->room);
}

static void an_zip_put(an_bytes *b, uint32_t v, int size) {
  char s[4] = {(char)v, (char)(v >> 8), (char)(v >> 16), (char)(v >> 24)};
  an_grow_add(b, s, size);
}

static void an_zip_add_packed(an_zip_out *o, const an_str *name, int method, uint32_t crc, const void *packed, int64_t packed_len, int64_t size) {
  int64_t place = o->body.len;
  bool lock = o->password && name->data[name->len - 1] != '/';
  unsigned char *hidden = NULL;
  uint32_t version = lock ? 51 : 20;
  if (lock) {
    hidden = malloc((size_t)packed_len + AN_ZIP_LOCK_MORE);
    if (!hidden) an_no_memory();
    if (!an_random(hidden, 16)) an_stop(0, "There are no random numbers, so the ZIP file cannot get a password");
    an_zip_lock_job j = {.password = o->password, .in = packed, .out = hidden, .len = packed_len};
    AN_OFF_THREAD(an_zip_lock_work, &j);
    packed = hidden, packed_len += AN_ZIP_LOCK_MORE, crc = 0;
  }
  if (!o->now) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    o->now = !t || t->tm_year < 80 ? 0x00210000 : (uint32_t)(t->tm_year - 80) << 25 | (uint32_t)(t->tm_mon + 1) << 21 | (uint32_t)t->tm_mday << 16 | (uint32_t)t->tm_hour << 11 | (uint32_t)t->tm_min << 5 | (uint32_t)t->tm_sec / 2;
  }
  for (int again = 0; again < 2; again++) { // in front of the bytes, and in the list at the end
    an_bytes *b = again ? &o->list : &o->body;
    an_zip_put(b, again ? 0x02014B50 : 0x04034B50, 4);
    if (again) an_zip_put(b, version, 2);
    an_zip_put(b, version, 2), an_zip_put(b, lock ? 0x801 : 0x800, 2), an_zip_put(b, lock ? 99 : (uint32_t)method, 2), an_zip_put(b, o->now, 4); // 0x800: the name is UTF-8
    an_zip_put(b, crc, 4), an_zip_put(b, (uint32_t)packed_len, 4), an_zip_put(b, (uint32_t)size, 4), an_zip_put(b, (uint32_t)name->len, 2), an_zip_put(b, lock ? 11 : 0, 2);
    if (again) an_zip_put(b, 0, 4), an_zip_put(b, 0, 2), an_zip_put(b, name->data[name->len - 1] == '/' ? 16 : 0, 4), an_zip_put(b, (uint32_t)place, 4);
    an_grow_add(b, name->data, name->len);
    if (lock) an_zip_put(b, 0x00079901, 4), an_zip_put(b, 0x45410002, 4), an_zip_put(b, 3, 1), an_zip_put(b, (uint32_t)method, 2); // AE-2, AES-256
    if (!again) an_grow_add(b, packed, packed_len);
  }
  free(hidden);
  o->count++;
}

// `wait`: another thread does the work.
static void an_zip_add(an_zip_out *o, const an_str *name, const char *data, int64_t len, bool wait) {
  an_zip_pack j = {.in = data, .len = len, .room = an_compress_room(len)};
  j.z = malloc(sizeof *j.z), j.out = malloc((size_t)j.room);
  if (!j.z || !j.out) an_no_memory();
  if (!len) j.made = 0;
  else if (wait) AN_OFF_THREAD(an_zip_pack_work, &j);
  else an_zip_pack_work(&j);
  bool smaller = j.made > 18 && j.made - 18 < len; // 10 bytes in front and 8 at the end are of gzip
  if (smaller) an_zip_add_packed(o, name, 8, an_little32(j.out + j.made - 8), j.out + 10, j.made - 18, len);
  else an_zip_add_packed(o, name, 0, an_crc32(data, len), data, len, len);
  free(j.z);
  free(j.out);
}

static void an_zip_drop(an_zip_out *o) {
  an_grow_free(&o->body);
  an_grow_free(&o->list);
}

static an_str *an_zip_end(an_zip_out *o) {
  int64_t at = o->body.len, size = o->list.len;
  an_grow_add(&o->body, o->list.data, size);
  an_zip_put(&o->body, 0x06054B50, 4), an_zip_put(&o->body, 0, 4), an_zip_put(&o->body, (uint32_t)o->count, 2), an_zip_put(&o->body, (uint32_t)o->count, 2);
  an_zip_put(&o->body, (uint32_t)size, 4), an_zip_put(&o->body, (uint32_t)at, 4), an_zip_put(&o->body, 0, 2);
  if (o->body.failed || o->list.failed) an_no_memory();
  an_str *made = an_new_text(o->body.len);
  memcpy(made->data, o->body.data, (size_t)made->len);
  an_zip_drop(o);
  return made;
}

// ---------- zip.make, zip.list, zip.open and zip.read ----------

// "\n" is written by the compiler when the program gives no password. An empty one must never quietly make a file without a lock.
static bool an_zip_password(const an_str *given, const an_str **password, an_std_error *e) {
  *password = given->len == 1 && given->data[0] == '\n' ? NULL : given;
  return given->len || an_std_fail(e, AN_STD_BAD_INPUT, "The password for the ZIP file is empty", NULL);
}

static an_str *an_zip_join(const char *folder, int64_t len, const an_str *name) {
  an_buf b = {0};
  if (len) an_put(&b, folder, len);
  if (len && folder[len - 1] != '/') an_put_c(&b, "/");
  an_put(&b, name->data, name->len);
  return an_buf_text(&b);
}

// Adds a file, or a folder with everything in it. `own`: the ZIP file itself, which can be in that folder.
static bool an_zip_collect(an_zip_out *o, const an_str *path, const an_str *name, const an_str *own, int depth, an_std_error *e) {
  an_names names;
  if (an_same(path, own)) return true;
  if (depth > AN_ZIP_DEEPEST) return an_std_fail(e, AN_STD_BAD_INPUT, "`%` has too many folders in each other. The limit is 32", path);
  if (!an_path_ok(path, e)) return false;
  if (an_file_list(path, an_base(), &names, e)) {
    bool ok = true, here = !name->len;
    for (int64_t i = 0; ok && i < names.count; i++) {
      an_str *next = an_zip_join(path->len == 1 && path->data[0] == '.' ? "" : path->data, path->len == 1 && path->data[0] == '.' ? 0 : path->len, names.items[i]), *next_name = an_zip_join(name->data, name->len, names.items[i]);
      ok = an_zip_collect(o, next, next_name, own, depth + 1, e);
      an_release(next);
      an_release(next_name);
    }
    if (ok && !names.count && !here) { // an empty folder
      an_str *folder = an_zip_join(name->data, name->len, &(an_str){-1, 0});
      an_zip_add_packed(o, folder, 0, 0, NULL, 0, 0);
      an_release(folder);
    }
    an_names_free(&names);
    return ok;
  }
  an_str *data = NULL;
  if (!an_file_read(path, an_base(), false, &data, e)) return false;
  bool ok = an_zip_name_ok(name->data, name->len) || an_std_fail(e, AN_STD_BAD_INPUT, "The file name `%` cannot be used in a ZIP file", name);
  if (ok && (o->count >= 65534 || o->body.len + data->len > ((int64_t)1 << 31))) ok = an_std_fail(e, AN_STD_BAD_INPUT, "These files are too many or too big for one ZIP file", NULL);
  if (ok) an_zip_add(o, name, data->data, data->len, true);
  if (ok && o->body.len > AN_FILE_MOST) ok = an_std_fail(e, AN_STD_BAD_INPUT, "This ZIP file becomes too big. The limit is 256 MB", NULL);
  an_release(data);
  return ok;
}

// The name in the ZIP: the path as it is written. Of a path from outside this folder, only the last part.
static an_str *an_zip_name_of(const an_str *path) {
  an_str *s = an_zip_name(path->data, path->len), *made;
  int64_t start = 0, end = s->len;
  while (end && s->data[end - 1] == '/') end--;
  while (end - start > 1 && s->data[start] == '.' && s->data[start + 1] == '/') start += 2;
  bool outside = s->len && (s->data[0] == '/' || memchr(s->data, ':', (size_t)s->len));
  for (int64_t i = start; i + 1 < end; i++) outside |= s->data[i] == '.' && s->data[i + 1] == '.' && (i == start || s->data[i - 1] == '/') && (i + 2 == end || s->data[i + 2] == '/');
  if (outside) for (int64_t i = start; i < end; i++) if (s->data[i] == '/' || s->data[i] == ':') start = i + 1;
  if ((end - start == 1 && s->data[start] == '.') || (end - start == 2 && !memcmp(s->data + start, "..", 2))) start = end; // the folder itself: its files have no folder in front
  made = an_new_text(end > start ? end - start : 0);
  if (made->len) memcpy(made->data, s->data + start, (size_t)made->len);
  an_release(s);
  return made;
}

static int an_zip_by_name(const void *a, const void *b) {
  const an_str *x = *(an_str *const *)a, *y = *(an_str *const *)b;
  int64_t n = x->len < y->len ? x->len : y->len;
  int c = _strnicmp(x->data, y->data, (size_t)n);
  return c ? c : x->len < y->len ? -1 : x->len > y->len;
}

static int an_zip_in_order(const void *a, const void *b) { // the same on every computer, also for A.txt and a.txt
  const an_str *x = *(an_str *const *)a, *y = *(an_str *const *)b;
  int c = an_zip_by_name(a, b);
  return c ? c : memcmp(x->data, y->data, (size_t)x->len);
}

// Two files with one name: the second would quietly take the place of the first. On Windows, A.txt and a.txt are one file too.
static const an_str *an_zip_twice(an_str *const *names, int count) {
  an_str **sorted = an_get((size_t)(count + 1) * sizeof *sorted), *twice = NULL;
  if (count) memcpy(sorted, names, (size_t)count * sizeof *sorted);
  qsort(sorted, (size_t)count, sizeof *sorted, an_zip_in_order);
  for (int i = 1; !twice && i < count; i++) if (!an_zip_by_name(&sorted[i - 1], &sorted[i])) twice = sorted[i];
  free(sorted);
  return twice;
}

static void an_zip_make(const an_str *path, const an_list *files, const an_str *password, int line) {
  an_std_error e;
  an_zip_out o = {0};
  an_str *const *items = (an_str *const *)files->data, **names = an_get((size_t)(files->len + 1) * sizeof *names);
  bool ok = files->len && files->len < 65535, open = an_zip_password(password, &o.password, &e);
  if (!ok) an_std_fail(&e, AN_STD_BAD_INPUT, files->len ? "These files are too many for one ZIP file" : "The list of files for the ZIP file is empty", NULL);
  ok &= open;
  for (int64_t i = 0; i < files->len; i++) names[i] = an_zip_name_of(items[i]);
  const an_str *twice = ok ? an_zip_twice(names, (int)files->len) : NULL;
  if (twice) ok = an_std_fail(&e, AN_STD_BAD_INPUT, "Two files would have the same name in the ZIP file: `%`", twice);
  for (int64_t i = 0; ok && i < files->len; i++) ok = an_zip_collect(&o, items[i], names[i], path, 0, &e);
  for (int64_t i = 0; i < files->len; i++) an_release(names[i]);
  free(names);
  if (!ok) {
    an_zip_drop(&o);
    an_std_failed(&e, line);
    return;
  }
  an_str *made = an_zip_end(&o);
  an_std_save(AN_FILE_WRITE, path, made, line);
  an_release(made);
}

// Reads the file and looks into it. NULL after an error.
static an_str *an_zip_file_of(const an_str *path, an_zip *z, int line) {
  an_std_error e;
  an_str *data = an_std_read_bytes(path, line);
  if (!data || an_zip_look_in(z, data, true, &e)) return data;
  an_release(data);
  an_std_failed(&e, line);
  return NULL;
}

static an_list *an_zip_list(const an_type *type, const an_str *path, int line) {
  an_zip z;
  an_str *data = an_zip_file_of(path, &z, line);
  if (!data) return NULL;
  an_list *names = an_new_list(type, z.count);
  for (int i = 0; i < z.count; i++) if (!z.files[i].folder) ((an_str **)names->data)[names->len++] = an_keep(z.files[i].name);
  an_zip_free(&z);
  an_release(data);
  return names;
}

static an_str *an_zip_read(const an_str *path, const an_str *name, const an_str *max, const an_str *password, int line) {
  an_std_error e;
  an_zip z;
  int64_t left = an_size_of_text(max, line);
  an_str *data = an_zip_file_of(path, &z, line), *out = NULL;
  if (!data) return NULL;
  const an_zip_file *f = an_zip_find(&z, name->data, name->len);
  if (!an_zip_password(password, &z.password, &e)) {}
  else if (!f || f->folder) an_std_fail(&e, AN_STD_BAD_INPUT, "The ZIP file has no file called `%`. zip.list gives all names", name);
  else out = an_zip_unpack(&z, f, &left, &e);
  if (!out) an_std_failed(&e, line);
  an_zip_free(&z);
  an_release(data);
  return out;
}

// Makes the folders in front of the last part of `name`, in the folder `to`. Those of the name before this one are there already.
static bool an_zip_folders(const an_str *to, const an_str *name, const an_str *before, an_std_error *e) {
  int64_t same = 0;
  bool ok = true;
  if (before) while (same < name->len && same < before->len && name->data[same] == before->data[same]) same++;
  for (int64_t i = 1; ok && i < name->len; i++) {
    if (name->data[i] != '/' || i < same) continue;
    an_str *folder = an_new_text(i);
    memcpy(folder->data, name->data, (size_t)i);
    ok = an_file_save(AN_FILE_MAKE, folder, to, NULL, e);
    an_release(folder);
  }
  return ok;
}

static void an_zip_open(const an_str *path, const an_str *to, const an_str *max, int64_t most_files, const an_str *password, int line) {
  an_std_error e;
  an_zip z;
  int64_t left = an_size_of_text(max, line), all = 0;
  an_str *data = an_zip_file_of(path, &z, line);
  if (!data) return;
  bool given = an_zip_password(password, &z.password, &e);
  // First everything is checked, so a wrong ZIP file leaves nothing behind.
  bool ok = given && (z.count <= most_files || an_std_fail(&e, AN_STD_BAD_INPUT, "This ZIP file has more files than `maxFiles` allows", NULL));
  an_str **names = an_get((size_t)(z.count + 1) * sizeof *names);
  for (int i = 0; i < z.count; i++) names[i] = z.files[i].name, all += z.files[i].size;
  if (ok && all > left) ok = an_std_fail(&e, AN_STD_BAD_INPUT, "The files in this ZIP file are together bigger than %. When you trust it, write a bigger size for `max`", max);
  const an_str *twice = ok ? an_zip_twice(names, z.count) : NULL;
  if (twice) ok = an_std_fail(&e, AN_STD_BAD_INPUT, "This ZIP file has two files with the same name: `%`", twice);
  free(names);
  for (int i = 0; ok && i < z.count; i++) {
    an_str *full = an_zip_join(to->data, to->len, z.files[i].name);
    ok = an_path_ok(full, &e);
    an_release(full);
  }
  for (int i = 0; ok && i < z.count; i++) if (z.files[i].locked) { ok = an_zip_unlock_file(&z, &z.files[i], NULL, &e); break; } // a wrong password leaves nothing behind
  if (ok && !(to->len == 1 && to->data[0] == '.')) {
    an_std_make_folder(to, line);
    if (an_failure) return an_zip_free(&z), an_release(data);
  }
  for (int i = 0; ok && i < z.count; i++) {
    const an_zip_file *f = &z.files[i];
    ok = an_zip_folders(to, f->name, i ? z.files[i - 1].name : NULL, &e);
    if (!ok || f->folder) continue;
    an_str *out = an_zip_unpack(&z, f, &left, &e);
    ok = out && an_file_write(f->name, to, out, &e); // with `to` as its base, it cannot leave that folder
    if (out) an_release(out);
  }
  an_zip_free(&z);
  an_release(data);
  if (!ok) an_std_failed(&e, line);
}

#pragma GCC diagnostic pop
#endif
