// The right size of an uploaded picture for each screen. A part of web.h.
//
//   image("/photos/{photo.file}", label: "Tea", from: "uploads")
//
// The page then knows the size of the file, and offers the widths of pages.h. The `api` behind the address answers with sendFile,
// and that gives a small copy for /photos/a.jpg?w=640. The copies are kept with those of the folder public.
#ifndef AN_PICTURE_SIZES_H
#define AN_PICTURE_SIZES_H

typedef struct { uint64_t name; int64_t until; int wide, high; } an_upload_size;
static an_upload_size an_upload_sizes[1024];

// The file is at the end of the address, and in the folder `from`. Its size is remembered for a minute.
static bool an_upload_picture(const an_str *from, an_view src, int *wide, int *high) {
  for (int64_t i = 0; i < src.len; i++) if (src.data[i] == '?' || src.data[i] == '#') src.len = i;
  int64_t at = src.len;
  while (at && src.data[at - 1] != '/') at--;
  an_view name = {src.data + at, src.len - at};
  if (!name.len || !from->len || memchr(from->data, 0, (size_t)from->len) || memchr(name.data, '%', (size_t)name.len)) return false;
  uint64_t key = an_site_hash(from->data, from->len) * 31 + an_site_hash(name.data, name.len);
  an_upload_size *s = &an_upload_sizes[key % 1024];
  if (s->name != key || s->until < an_net_ms()) {
    an_str *folder = an_web_ended(an_str_view(from));
    an_http_open_file *f = an_http_open_in(folder->data, name);
    *s = (an_upload_size){.name = key, .until = an_net_ms() + 60000};
    if (f) {
      an_http_file_read(f);
      if (f->got > 0) an_picture_size((const unsigned char *)f->buffer, (size_t)f->got, &s->wide, &s->high);
      an_http_file_close(f);
    }
    an_release(folder);
  }
  return *wide = s->wide, *high = s->high, s->wide > 0 && s->high > 0;
}

typedef struct { an_site_file file; const char *folder; an_view name; } an_small_file;
static void an_small_file_end(void *data) {
  an_site_close(&((an_small_file *)data)->file);
  free(data);
}
static void an_small_file_open(void *data) {
  an_small_file *s = data;
  an_http_open_file *f = an_http_open_in(s->folder, s->name);
  if (!f) return;
  s->file.handle = f->file, s->file.size = f->size;
  snprintf(s->file.tag, sizeof s->file.tag, "\"%llx-%llx\"", (unsigned long long)f->size, (unsigned long long)f->changed);
  f->file = INVALID_HANDLE_VALUE;
  an_http_file_close(f);
}

// sendFile for an address that ends with ?w=640. False: send the file as it is.
static bool an_web_answer_small(an_web_call *c) {
  const an_http_request *q = c->request;
  const char *type = an_http_type_of(an_str_view(c->file)), *query = memchr(q->target.data, '?', (size_t)q->target.len);
  char path[1100];
  if (!query || !an_web_shrink || strncmp(type, "image/", 6) || q->target.data + q->target.len - query > 7 || memchr(c->file->data, 0, (size_t)c->file->len)) return false;
  if (snprintf(path, sizeof path, AN_SITE_UPLOAD "%s/%.*s", c->folder->data, (int)c->file->len, c->file->data) >= (int)sizeof path) return false;
  an_small_file *s = malloc(sizeof *s);
  if (!s) return false;
  *s = (an_small_file){.file = {.handle = INVALID_HANDLE_VALUE}, .folder = c->folder->data, .name = an_str_view(c->file)};
  an_end *end = an_on_end(an_small_file_end, s);
  if (!end) return free(s), false;
  an_off_thread(an_small_file_open, s);
  bool sent = s->file.handle != INVALID_HANDLE_VALUE && an_site_send_width(q, c->response, path, &s->file, type);
  if (sent) { // as with the whole file
    an_http_set_header(c->response, an_view_of("Cache-Control"), an_view_of("no-cache"));
    an_http_set_header(c->response, an_view_of("Content-Security-Policy"), an_view_of("default-src 'none'; sandbox"));
  }
  an_end_done(end, true);
  return sent;
}
#endif
