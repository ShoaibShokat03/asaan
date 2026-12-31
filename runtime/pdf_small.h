// pdf.shrink("scan.pdf", to: "small.pdf"): the same pages in a smaller file. Big pictures get fewer dots and become jpg, things that no page
// uses are left out, and small things are packed together. Text, links and forms stay as they are.
// The file can come from a visitor. pdf_read.h checks what is in it, and what it cannot read never comes out.
#ifndef AN_PDF_SMALL_H
#define AN_PDF_SMALL_H
#include "pdf_read.h"
#include "image.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_PS_TOGETHER 200 // small things in one packed stream

typedef struct { char *data; int64_t len, room; bool bad; } an_ps_bytes;
typedef struct { int64_t at; int index; uint8_t kind; } an_ps_place; // kind 1: at this byte. 2: in the packed stream `at`

typedef struct {
  an_pr *p;
  an_ps_bytes out, body, pack, heads; // body: one thing. pack: things that go into one stream, heads: their numbers and places
  int pack_count, *pack_numbers;
  int *numbers, number_count;         // old number: new number, or 0
  int *order, next, room;             // new number: old number, or 0 for a packed stream
  an_ps_place *places;
  int place_room;
  an_gzip *z;
  int64_t side, quality;
  bool is_signed, no_pictures, kept;
} an_ps;

static bool an_ps_no_memory(an_ps *s) { return an_pr_stop(s->p, AN_PR_NO_MEMORY); }

static void an_ps_put(an_ps_bytes *b, const void *data, int64_t len) {
  if (b->bad || !len) return;
  if (b->len + len > b->room) {
    int64_t room = (b->len + len) * 2 + 256;
    char *more = realloc(b->data, (size_t)room);
    if (!more) { b->bad = true; return; }
    b->data = more, b->room = room;
  }
  memcpy(b->data + b->len, data, (size_t)len);
  b->len += len;
}
static void an_ps_text(an_ps_bytes *b, const char *text) { an_ps_put(b, text, (int64_t)strlen(text)); }
static void an_ps_int(an_ps_bytes *b, const char *before, int64_t n) {
  char s[80];
  an_ps_put(b, s, snprintf(s, sizeof s, "%s%lld", before, (long long)n));
}

// ---------- Numbers ----------

static int an_ps_new(an_ps *s, int old) {
  if (s->next + 1 >= s->room) {
    int room = s->room * 2 + 256;
    int *more = realloc(s->order, (size_t)room * sizeof *more);
    if (!more) return an_ps_no_memory(s), 0;
    s->order = more, s->room = room;
  }
  s->order[++s->next] = old;
  return s->next;
}

static int an_ps_number(an_ps *s, int old) { // 0: there is no such thing
  if (old <= 0 || old >= s->p->entry_count) return 0;
  if (old >= s->number_count) { // the list can grow while the file is read
    int count = s->p->entry_count;
    int *more = realloc(s->numbers, (size_t)count * sizeof *more);
    if (!more) return an_ps_no_memory(s), 0;
    memset(more + s->number_count, 0, (size_t)(count - s->number_count) * sizeof *more);
    s->numbers = more, s->number_count = count;
  }
  if (!s->numbers[old]) s->numbers[old] = an_ps_new(s, old);
  return s->numbers[old];
}

static bool an_ps_place_of(an_ps *s, int number, an_ps_place place) {
  if (number >= s->place_room) {
    int room = number * 2 + 256;
    an_ps_place *more = realloc(s->places, (size_t)room * sizeof *more);
    if (!more) return an_ps_no_memory(s);
    memset(more + s->place_room, 0, (size_t)(room - s->place_room) * sizeof *more);
    s->places = more, s->place_room = room;
  }
  s->places[number] = place;
  return true;
}

// ---------- Writing things ----------

static void an_ps_name(an_ps_bytes *b, const char *s, int len) {
  an_ps_text(b, "/");
  for (int i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    char code[8];
    if (c > 32 && c < 127 && c != '#' && !an_pr_mark(c)) an_ps_put(b, s + i, 1);
    else an_ps_put(b, code, snprintf(code, sizeof code, "#%02X", c));
  }
}

static void an_ps_write(an_ps *s, an_ps_bytes *b, const an_pr_obj *o) {
  char text[400];
  switch (o->kind) {
    case AN_PR_BOOL: an_ps_text(b, o->count ? " true" : " false"); break;
    case AN_PR_NUMBER: {
      double v = o->v.number;
      if (!(fabs(v) < 1e15)) v = 0;
      if (v == floor(v)) { an_ps_int(b, " ", (int64_t)v); break; }
      int n = snprintf(text, sizeof text, " %.6f", v);
      while (text[n - 1] == '0') n--;
      if (text[n - 1] == '.') n--;
      an_ps_put(b, text, n);
      break;
    }
    case AN_PR_NAME: an_ps_name(b, o->v.s, o->count); break;
    case AN_PR_TEXT:
      an_ps_text(b, "(");
      for (int i = 0; i < o->count; i++) {
        char c = o->v.s[i];
        if (c == '\r') { an_ps_text(b, "\\r"); continue; }
        if (c == '(' || c == ')' || c == '\\') an_ps_text(b, "\\");
        an_ps_put(b, &c, 1);
      }
      an_ps_text(b, ")");
      break;
    case AN_PR_LIST:
      an_ps_text(b, "[");
      for (int i = 0; i < o->count; i++) an_ps_write(s, b, &o->v.items[i]);
      an_ps_text(b, "]");
      break;
    case AN_PR_DICT:
      an_ps_text(b, "<<");
      for (int i = 0; i < o->count; i++) an_ps_write(s, b, &o->v.items[2 * i]), an_ps_write(s, b, &o->v.items[2 * i + 1]);
      an_ps_text(b, ">>");
      break;
    case AN_PR_REF: {
      int n = an_ps_number(s, o->count);
      if (n) an_ps_int(b, " ", n), an_ps_text(b, " 0 R");
      else an_ps_text(b, " null");
      break;
    }
    default: an_ps_text(b, " null");
  }
}

// The bytes as FlateDecode wants them. False: not smaller. Free `made`.
static bool an_ps_flate(an_ps *s, const char *in, int64_t len, unsigned char **made, int64_t *made_len, unsigned char **memory) {
  *memory = NULL;
  if (len < 60 || len > (int64_t)1 << 30) return false;
  if (!s->z && !(s->z = malloc(sizeof *s->z))) return an_ps_no_memory(s);
  unsigned char *out = malloc((size_t)len + 64);
  if (!out) return an_ps_no_memory(s);
  int64_t n = an_gzip_run(s->z, in, len, out, len + 64); // 10 bytes in front and 8 at the end are of gzip. PDF has 2 and 4
  if (n < 20 || n - 12 + 24 >= len) return free(out), false;
  uint32_t one = 1, two = 0;
  for (int64_t i = 0; i < len; i++) one = (one + (unsigned char)in[i]) % 65521, two = (two + one) % 65521;
  out[8] = 0x78, out[9] = 0x9C;
  out[n - 8] = (unsigned char)(two >> 8), out[n - 7] = (unsigned char)two, out[n - 6] = (unsigned char)(one >> 8), out[n - 5] = (unsigned char)one;
  *made = out + 8, *made_len = n - 12, *memory = out;
  return true;
}

// `more` stands in the dict already, which is still open.
static void an_ps_stream(an_ps *s, an_ps_bytes *b, const char *data, int64_t len, bool pack) {
  unsigned char *small = NULL, *memory = NULL;
  int64_t small_len = 0;
  if (pack && an_ps_flate(s, data, len, &small, &small_len, &memory)) an_ps_text(b, "/Filter/FlateDecode"), data = (const char *)small, len = small_len;
  an_ps_int(b, "/Length ", len), an_ps_text(b, ">>\nstream\n"), an_ps_put(b, data, len), an_ps_text(b, "\nendstream");
  free(memory);
}

static bool an_ps_start_thing(an_ps *s, int number) {
  if (!an_ps_place_of(s, number, (an_ps_place){.at = s->out.len, .kind = 1})) return false;
  an_ps_int(&s->out, "", number), an_ps_text(&s->out, " 0 obj\n");
  return true;
}

static bool an_ps_flush(an_ps *s) {
  if (!s->pack_count) return true;
  int number = an_ps_new(s, 0);
  if (!number) return false;
  for (int i = 0; i < s->pack_count; i++) if (!an_ps_place_of(s, s->pack_numbers[i], (an_ps_place){.at = number, .index = i, .kind = 2})) return false;
  if (!an_ps_start_thing(s, number)) return false;
  an_ps_int(&s->out, "<</Type/ObjStm/N ", s->pack_count), an_ps_int(&s->out, "/First ", s->heads.len);
  an_ps_put(&s->heads, s->pack.data, s->pack.len);
  an_ps_stream(s, &s->out, s->heads.data, s->heads.len, true);
  an_ps_text(&s->out, "\nendobj\n");
  s->pack_count = 0, s->pack.len = s->heads.len = 0;
  return s->p->result == AN_PR_GOOD;
}

// ---------- Pictures ----------

static int an_ps_colors(an_ps *s, const an_pr_obj *space) { // 1 gray, 3 red green blue, 0 something else
  if (space->kind == AN_PR_NAME) return an_pr_is(space, AN_PR_NAME, "DeviceRGB") ? 3 : an_pr_is(space, AN_PR_NAME, "DeviceGray") ? 1 : 0;
  if (space->kind != AN_PR_LIST || !space->count) return 0;
  const an_pr_obj *kind = an_pr_real(s->p, &space->v.items[0]);
  if (an_pr_is(kind, AN_PR_NAME, "CalRGB")) return 3;
  if (an_pr_is(kind, AN_PR_NAME, "CalGray")) return 1;
  if (!an_pr_is(kind, AN_PR_NAME, "ICCBased") || space->count < 2) return 0;
  double n = an_pr_find_number(s->p, an_pr_real(s->p, &space->v.items[1]), "N", 0);
  return n == 3 ? 3 : n == 1 ? 1 : 0;
}

// How many colors a jpg has, and where each part of its head is. With `out`: a copy without the notes of a camera, because
// readers of PDF files do not turn a picture. 0: broken
static int an_ps_jpg(const unsigned char *p, int64_t len, unsigned char *out, int64_t *out_len) {
  int colors = 0;
  int64_t at = 2, n = 2;
  if (len < 4 || p[0] != 0xFF || p[1] != 0xD8) return 0;
  if (out) memcpy(out, p, 2);
  while (at + 4 <= len) {
    if (p[at] != 0xFF) return 0;
    if (p[at + 1] == 0xFF) { at++; continue; }
    int kind = p[at + 1];
    int64_t size = 2 + (p[at + 2] << 8 | p[at + 3]);
    if (size < 4 || at + size > len) return 0;
    if (kind >= 0xC0 && kind <= 0xCF && kind != 0xC4 && kind != 0xC8 && kind != 0xCC && size >= 10) colors = p[at + 9];
    if (kind == 0xDA) {
      if (out) memcpy(out + n, p + at, (size_t)(len - at));
      *out_len = n + len - at;
      return colors;
    }
    if (out && kind != 0xE1) memcpy(out + n, p + at, (size_t)size);
    if (kind != 0xE1) n += size;
    at += size;
  }
  return 0;
}

static void an_ps_png_part(an_ps_bytes *b, const char *name, int64_t from) { // the part began at `from` with 8 free bytes
  if (b->bad) return;
  uint32_t len = (uint32_t)(b->len - from - 8);
  unsigned char *p = (unsigned char *)b->data + from;
  p[0] = (unsigned char)(len >> 24), p[1] = (unsigned char)(len >> 16), p[2] = (unsigned char)(len >> 8), p[3] = (unsigned char)len;
  memcpy(p + 4, name, 4);
  uint32_t crc = an_crc32(p + 4, (int64_t)len + 4);
  unsigned char end[4] = {(unsigned char)(crc >> 24), (unsigned char)(crc >> 16), (unsigned char)(crc >> 8), (unsigned char)crc};
  an_ps_put(b, end, 4);
}

static void an_ps_png(an_ps_bytes *b, const char *dots, int64_t w, int64_t h, int colors) { // not packed: only image.h reads it
  static const char zeros[8] = {0};
  unsigned char head[13] = {(unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w,
    (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, colors == 3 ? 2 : 0};
  an_ps_put(b, "\x89PNG\r\n\x1A\n", 8);
  int64_t at = b->len;
  an_ps_put(b, zeros, 8), an_ps_put(b, head, 13), an_ps_png_part(b, "IHDR", at);
  at = b->len;
  an_ps_put(b, zeros, 8), an_ps_put(b, "\x78\x01", 2);
  int64_t row = w * colors, left = (row + 1) * h, block = 0;
  uint32_t one = 1, two = 0;
  for (int64_t y = 0; y < h && !b->bad; y++) for (int64_t x = -1; x < row;) {
    if (!block) {
      block = left > 65535 ? 65535 : left, left -= block;
      unsigned char s[5] = {!left, (unsigned char)block, (unsigned char)(block >> 8), (unsigned char)~block, (unsigned char)(~block >> 8)};
      an_ps_put(b, s, 5);
    }
    const char *from = x < 0 ? zeros : dots + y * row + x;
    int64_t n = x < 0 ? 1 : row - x < block ? row - x : block;
    an_ps_put(b, from, n);
    for (int64_t i = 0; i < n; i++) one = (one + (unsigned char)from[i]) % 65521, two = (two + one) % 65521;
    x += n, block -= n;
  }
  unsigned char sum[4] = {(unsigned char)(two >> 8), (unsigned char)two, (unsigned char)(one >> 8), (unsigned char)one};
  an_ps_put(b, sum, 4), an_ps_png_part(b, "IDAT", at);
  at = b->len;
  an_ps_put(b, zeros, 8), an_ps_png_part(b, "IEND", at);
}

static bool an_ps_plain(an_ps *s, const an_pr_obj *decode) { // the numbers say nothing new
  for (int i = 0; decode->kind == AN_PR_LIST && i < decode->count; i++) if (an_pr_item(s->p, decode, i, -1) != (i & 1)) return false;
  return true;
}

// Writes the picture as a smaller jpg. False: it stays as it is.
static bool an_ps_picture(an_ps *s, const an_pr_obj *o) {
  an_pr *p = s->p;
  const an_pr_obj *filter = an_pr_find(p, o, "Filter"), *space = an_pr_find(p, o, "ColorSpace"), *mask = an_pr_find(p, o, "ImageMask"), *how = an_pr_find(p, o, "DecodeParms");
  if (!an_pr_is(an_pr_find(p, o, "Subtype"), AN_PR_NAME, "Image") || (mask->kind == AN_PR_BOOL && mask->count) || an_pr_find(p, o, "Mask")->kind == AN_PR_LIST) return false;
  if (!an_ps_plain(s, an_pr_find(p, o, "Decode")) || an_pr_find(p, an_pr_find(p, o, "SMask"), "Matte")->kind == AN_PR_LIST || an_pr_find_number(p, o, "BitsPerComponent", 8) != 8) return false;
  if (filter->kind == AN_PR_LIST && filter->count == 1) filter = an_pr_real(p, &filter->v.items[0]);
  int colors = an_ps_colors(s, space);
  int64_t w = an_pr_whole(an_pr_find_number(p, o, "Width", -1), AN_IMAGE_SIDE_MOST), h = an_pr_whole(an_pr_find_number(p, o, "Height", -1), AN_IMAGE_SIDE_MOST);
  if (!colors || w < 1 || h < 1 || w * h < 10000 || w * h > AN_IMAGE_DOTS_MOST || o->stream->len < 4000) return false;
  bool jpg = an_pr_is(filter, AN_PR_NAME, "DCTDecode"), again = false;
  an_ps_bytes file = {0};
  uint32_t file_w = (uint32_t)w, file_h = (uint32_t)h;
  if (jpg) {
    const unsigned char *in = (const unsigned char *)p->data + o->stream->at;
    int64_t len = 0;
    if ((how->kind != AN_PR_NULL && !(how->kind == AN_PR_DICT && !how->count)) || an_ps_jpg(in, o->stream->len, NULL, &len) != colors) return false;
    if (!(file.data = malloc((size_t)len))) return an_ps_no_memory(s);
    an_ps_jpg(in, o->stream->len, (unsigned char *)file.data, &len);
    file.len = len;
    if (an_image_look((unsigned char *)file.data, len, &file_w, &file_h) != AN_IMAGE_GOOD) return free(file.data), false;
  } else {
    if (filter->kind != AN_PR_NULL && !an_pr_is(filter, AN_PR_NAME, "FlateDecode") && !an_pr_is(filter, AN_PR_NAME, "LZWDecode")) return false;
    if (o->stream->len < w * h / 2) return false; // a drawing, or a picture of a screen. As a jpg it would be blurred
    int64_t before = p->unpacked;
    int opened = p->opened_count;
    const an_pr_stream *dots = an_pr_open(p, o);
    if (dots->data_len >= w * h * colors) an_ps_png(&file, dots->data, w, h, colors);
    if (p->opened_count == opened + 1) free(p->opened[--p->opened_count]), o->stream->done = false, p->unpacked = before; // it is big: do not keep it
    if (!file.len || file.bad) return free(file.data), file.bad ? an_ps_no_memory(s) : false;
  }
  an_image_job *j = calloc(1, sizeof *j);
  if (!j) return free(file.data), an_ps_no_memory(s);
  int64_t most = file_w > file_h ? file_w : file_h;
  double by = most > s->side ? (double)s->side / (double)most : 1;
  *j = (an_image_job){.data = (unsigned char *)file.data, .len = file.len, .file_w = file_w, .file_h = file_h, .w = file_w, .h = file_h, .save = true, .kind = AN_IMAGE_JPG, .quality = (ULONG)s->quality};
  j->width = (int64_t)(file_w * by + 0.5), j->height = (int64_t)(file_h * by + 0.5);
  if (j->width < 1) j->width = 1;
  if (j->height < 1) j->height = 1;
  an_image_work(j);
  if (j->result == AN_IMAGE_NO_GDIP) s->no_pictures = true;
  if (j->result == AN_IMAGE_GOOD && j->made_len < o->stream->len / 10 * 9) { // each new jpg loses a little, so it must be worth it
    int64_t len;
    int now = an_ps_jpg(j->made, j->made_len, NULL, &len);
    again = now == 3 || now == 1;
    if (again) {
      an_ps_text(&s->out, "<<");
      for (int i = 0; i < o->count; i++) {
        static const char *const gone[] = {"Width", "Height", "Filter", "DecodeParms", "Length", "Decode", "BitsPerComponent", "DL"};
        const an_pr_obj *key = &o->v.items[2 * i];
        bool skip = now != colors && an_pr_is(key, AN_PR_NAME, "ColorSpace");
        for (int k = 0; k < (int)(sizeof gone / sizeof *gone); k++) if (an_pr_is(key, AN_PR_NAME, gone[k])) skip = true;
        if (!skip) an_ps_write(s, &s->out, key), an_ps_write(s, &s->out, key + 1);
      }
      if (now != colors) an_ps_text(&s->out, now == 3 ? "/ColorSpace/DeviceRGB" : "/ColorSpace/DeviceGray");
      an_ps_int(&s->out, "/Width ", j->width), an_ps_int(&s->out, "/Height ", j->height), an_ps_text(&s->out, "/BitsPerComponent 8/Filter/DCTDecode");
      an_ps_stream(s, &s->out, (const char *)j->made, j->made_len, false);
    }
  }
  free(file.data);
  an_image_job_free(j);
  return again;
}

// ---------- The whole file ----------

static bool an_ps_thing(an_ps *s, int number) {
  an_pr *p = s->p;
  const an_pr_obj *o = an_pr_load(p, s->order[number]);
  if (p->result != AN_PR_GOOD) return false;
  if (!o->stream) {
    an_ps_int(&s->heads, "", number), an_ps_int(&s->heads, " ", s->pack.len), an_ps_text(&s->heads, " ");
    an_ps_write(s, &s->pack, o), an_ps_text(&s->pack, "\n");
    s->pack_numbers[s->pack_count++] = number;
    return s->pack_count < AN_PS_TOGETHER || an_ps_flush(s);
  }
  if (!an_ps_start_thing(s, number)) return false;
  if (!an_ps_picture(s, o)) {
    if (p->result != AN_PR_GOOD) return false;
    bool plain = an_pr_find(p, o, "Filter")->kind == AN_PR_NULL && an_pr_find(p, o, "DecodeParms")->kind == AN_PR_NULL && an_pr_find(p, o, "F")->kind == AN_PR_NULL;
    an_ps_text(&s->out, "<<");
    for (int i = 0; i < o->count; i++) {
      const an_pr_obj *key = &o->v.items[2 * i];
      if (!an_pr_is(key, AN_PR_NAME, "Length") && !(plain && (an_pr_is(key, AN_PR_NAME, "Filter") || an_pr_is(key, AN_PR_NAME, "DecodeParms")))) an_ps_write(s, &s->out, key), an_ps_write(s, &s->out, key + 1);
    }
    an_ps_stream(s, &s->out, p->data + o->stream->at, o->stream->len, plain);
  }
  an_ps_text(&s->out, "\nendobj\n");
  return p->result == AN_PR_GOOD;
}

static void an_ps_work(void *data) {
  an_ps *s = data;
  an_pr *p = s->p;
  if (!an_pr_begin(p)) return;
  const an_pr_obj *root = p->root ? an_pr_real(p, p->root) : &an_pr_nothing;
  if (an_pr_find(p, an_pr_find(p, root, "Pages"), "Kids")->kind != AN_PR_LIST && !p->rebuilt && p->result == AN_PR_GOOD) an_pr_rebuild(p), root = p->root ? an_pr_real(p, p->root) : &an_pr_nothing;
  if (p->locked) an_pr_stop(p, AN_PR_LOCKED);
  if (p->result == AN_PR_GOOD && an_pr_find(p, an_pr_find(p, root, "Pages"), "Kids")->kind != AN_PR_LIST) an_pr_stop(p, AN_PR_BROKEN);
  if (p->result != AN_PR_GOOD) return;
  if ((int64_t)an_pr_find_number(p, an_pr_find(p, root, "AcroForm"), "SigFlags", 0) & 1) { s->is_signed = true; return; }
  if (!(s->pack_numbers = malloc(AN_PS_TOGETHER * sizeof *s->pack_numbers))) { an_ps_no_memory(s); return; }
  char head[] = "%PDF-1.5\n%\xE2\xE3\xCF\xD3\n";
  if (p->len > 8 && p->data[6] == '.' && ((p->data[5] == '1' && p->data[7] > '5' && p->data[7] <= '9') || p->data[5] == '2')) memcpy(head, p->data, 8);
  an_ps_text(&s->out, head);
  int first = an_ps_number(s, p->root->count), info = p->info.kind == AN_PR_REF ? an_ps_number(s, p->info.count) : 0;
  for (int i = 1; i <= s->next && p->result == AN_PR_GOOD; i++) if (s->order[i] && !an_ps_thing(s, i)) break; // each one can bring more
  if (p->result != AN_PR_GOOD || !an_ps_flush(s)) return;
  int last = an_ps_new(s, 0);
  int64_t start = s->out.len;
  if (!last || !an_ps_start_thing(s, last)) return;
  s->body.len = 0;
  for (int i = 0; i <= last; i++) {
    an_ps_place t = i ? s->places[i] : (an_ps_place){0};
    unsigned char row[7] = {t.kind, (unsigned char)(t.at >> 24), (unsigned char)(t.at >> 16), (unsigned char)(t.at >> 8), (unsigned char)t.at, (unsigned char)(t.index >> 8), (unsigned char)t.index};
    an_ps_put(&s->body, row, 7);
  }
  an_ps_int(&s->out, "<</Type/XRef/W[1 4 2]/Size ", last + 1), an_ps_int(&s->out, "/Root ", first), an_ps_text(&s->out, " 0 R");
  if (info) an_ps_int(&s->out, "/Info ", info), an_ps_text(&s->out, " 0 R");
  an_ps_stream(s, &s->out, s->body.data, s->body.len, true);
  an_ps_int(&s->out, "\nendobj\nstartxref\n", start), an_ps_text(&s->out, "\n%%EOF\n");
  if (s->out.bad || s->body.bad || s->pack.bad || s->heads.bad) an_ps_no_memory(s);
  s->kept = s->out.len >= p->len; // it was small already
}

static void an_ps_free(void *data) {
  an_ps *s = data;
  if (!s) return;
  an_pr_free(s->p);
  free(s->out.data), free(s->body.data), free(s->pack.data), free(s->heads.data), free(s->pack_numbers), free(s->numbers), free(s->order), free(s->places), free(s->z), free(s);
}

static void an_pdf_shrink(const an_str *path, const an_str *to, int64_t side, int64_t quality, const an_str *max, int line) {
  int64_t most = an_size_of_text(max, line);
  if (side < 100 || side > AN_IMAGE_SIDE_MOST) { an_fail_as("badInput", an_from_c("`maxSide` must be 100 to 30000"), line); return; }
  if (quality < 1 || quality > 100) { an_fail_as("badInput", an_from_c("`quality` must be 1 to 100"), line); return; }
  an_str *data = an_std_read_bytes(path, line);
  if (!data) return;
  if (data->len > most) {
    an_std_error e;
    an_release(data);
    an_std_fail(&e, AN_STD_BAD_INPUT, "This PDF file is bigger than the limit. The limit is %", max);
    an_std_failed(&e, line);
    return;
  }
  an_ps *s = AN_SYS(calloc(1, sizeof *s), NULL);
  if (!s || !(s->p = AN_SYS(calloc(1, sizeof *s->p), NULL))) an_no_memory();
  *s->p = (an_pr){.data = data->data, .len = data->len, .most = (int64_t)400 << 20, .work = 1000000000 + data->len * 40};
  s->side = side, s->quality = quality;
#ifdef AN_TASK_H
  an_end *end = an_task_now ? an_on_end(an_ps_free, s) : NULL;
#endif
  AN_OFF_THREAD(an_ps_work, s);
#ifdef AN_TASK_H
  if (end) an_end_done(end, false);
#endif
  an_pr_result r = s->p->result;
  if (r == AN_PR_NO_MEMORY) an_no_memory();
  if (r != AN_PR_GOOD) an_pr_fail(r, line);
  else if (s->is_signed) an_fail_as("badInput", an_from_c("This PDF file is signed. A smaller copy would lose the signature"), line);
  else if (s->no_pictures) an_fail_as("server", an_from_c(AN_IMAGE_NOTHING), line);
  else if (s->kept) an_std_write(to, data, line);
  else {
    an_str *made = an_new_text(s->out.len);
    memcpy(made->data, s->out.data, (size_t)s->out.len);
    an_std_write(to, made, line);
    an_release(made);
  }
  an_ps_free(s);
  an_release(data);
}

#pragma GCC diagnostic pop
#endif
