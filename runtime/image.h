// Pictures: image.read, image.from, and fit, crop, save and toBytes of a `Picture`.
// GDI+ of Windows does the work, and webp.h reads and writes WebP. Visitors send these files, so everything is checked before GDI+ sees it:
// the kind, the size that the file says it has, and that it is whole.
#ifndef AN_IMAGE_H
#define AN_IMAGE_H
#include "std.h"
#include "webp_write.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_IMAGE_FILE_MOST ((int64_t)50 << 20)   // bytes of a file
#define AN_IMAGE_DOTS_MOST ((int64_t)50000000)   // width x height
#define AN_IMAGE_SIDE_MOST 30000                 // GDI+ cannot make longer sides everywhere
#define AN_IMAGE_BIG ((int64_t)8000000)          // only one picture above this is worked on at a time
#define AN_IMAGE_SCANS_MOST 200                  // a small jpg with very many layers keeps the computer busy

// The file stays as it is until it is saved. fit and crop only change which part is used (in dots of the
// turned picture), and how big it becomes.
typedef struct { // the same as the class that the compiler writes
  an_head head;
  int64_t width, height;
  an_str *data; // the file
  double x, y, w, h;
} an_picture;

#ifdef _WIN32
// ---------- Declarations of GDI+ ----------

typedef struct { UINT32 version; void *debug; BOOL no_thread, no_codecs; } an_gdip_start;
typedef struct { UINT width, height; INT stride, format; void *dots; UINT_PTR reserved; } an_gdip_dots;
typedef struct { ULONG id, length; WORD type; void *value; } an_gdip_property;
typedef struct { GUID what; ULONG count, type; void *value; } an_gdip_option;
typedef struct { UINT count; an_gdip_option one; } an_gdip_options;
typedef struct { INT x, y, w, h; } an_gdip_rect;
typedef struct an_stream_com { // IStream: only what is used here
  const struct {
    void *query, *add;
    ULONG(WINAPI *release)(struct an_stream_com *);
    HRESULT(WINAPI *read)(struct an_stream_com *, void *, ULONG, ULONG *);
    void *write;
    HRESULT(WINAPI *seek)(struct an_stream_com *, LARGE_INTEGER, DWORD, ULARGE_INTEGER *);
  } *calls;
} an_stream_com;

#define AN_GDIP_ARGB 0x26200A // 32 bits, with transparency
#define AN_GDIP_RGB 0x21808   // 24 bits

static struct { // the first ones in the order of `names` below
  int(WINAPI *GdiplusStartup)(ULONG_PTR *, const an_gdip_start *, void *);
  int(WINAPI *GdipCreateBitmapFromStream)(an_stream_com *, void **);
  int(WINAPI *GdipCreateBitmapFromScan0)(INT, INT, INT, INT, void *, void **);
  int(WINAPI *GdipDisposeImage)(void *);
  int(WINAPI *GdipGetImageWidth)(void *, UINT *);
  int(WINAPI *GdipGetImageHeight)(void *, UINT *);
  int(WINAPI *GdipGetImagePixelFormat)(void *, INT *);
  int(WINAPI *GdipGetPropertyItemSize)(void *, ULONG, UINT *);
  int(WINAPI *GdipGetPropertyItem)(void *, ULONG, UINT, an_gdip_property *);
  int(WINAPI *GdipBitmapLockBits)(void *, const an_gdip_rect *, UINT, INT, an_gdip_dots *);
  int(WINAPI *GdipBitmapUnlockBits)(void *, an_gdip_dots *);
  int(WINAPI *GdipImageRotateFlip)(void *, INT);
  int(WINAPI *GdipGetImageGraphicsContext)(void *, void **);
  int(WINAPI *GdipDeleteGraphics)(void *);
  int(WINAPI *GdipGraphicsClear)(void *, DWORD);
  int(WINAPI *GdipSetInterpolationMode)(void *, INT);
  int(WINAPI *GdipSetPixelOffsetMode)(void *, INT);
  int(WINAPI *GdipCreateImageAttributes)(void **);
  int(WINAPI *GdipSetImageAttributesWrapMode)(void *, INT, DWORD, BOOL);
  int(WINAPI *GdipDisposeImageAttributes)(void *);
  int(WINAPI *GdipDrawImageRectRect)(void *, void *, float, float, float, float, float, float, float, float, INT, void *, void *, void *);
  int(WINAPI *GdipSaveImageToStream)(void *, an_stream_com *, const GUID *, const an_gdip_options *);
  an_stream_com *(WINAPI *make_stream)(const BYTE *, UINT);
  int state; // 0: not tried yet, 1: ready, -1: not on this computer
} an_gdip;
static SRWLOCK an_gdip_lock = SRWLOCK_INIT, an_image_big = SRWLOCK_INIT;

static bool an_gdip_ready(void) {
  static const char *const names[] = {"GdiplusStartup", "GdipCreateBitmapFromStream", "GdipCreateBitmapFromScan0", "GdipDisposeImage", "GdipGetImageWidth", "GdipGetImageHeight",
    "GdipGetImagePixelFormat", "GdipGetPropertyItemSize", "GdipGetPropertyItem", "GdipBitmapLockBits", "GdipBitmapUnlockBits", "GdipImageRotateFlip", "GdipGetImageGraphicsContext",
    "GdipDeleteGraphics", "GdipGraphicsClear", "GdipSetInterpolationMode", "GdipSetPixelOffsetMode", "GdipCreateImageAttributes", "GdipSetImageAttributesWrapMode",
    "GdipDisposeImageAttributes", "GdipDrawImageRectRect", "GdipSaveImageToStream"};
  AcquireSRWLockExclusive(&an_gdip_lock);
  if (!an_gdip.state) {
    // 0x800: only from the folder of Windows, never from the folder of the program.
    HMODULE gdip = LoadLibraryExW(L"gdiplus.dll", NULL, 0x800), shell = LoadLibraryExW(L"shlwapi.dll", NULL, 0x800);
    bool ok = gdip && shell;
    for (size_t i = 0; ok && i < sizeof names / sizeof *names; i++) {
      FARPROC f = GetProcAddress(gdip, names[i]);
      memcpy((char *)&an_gdip + i * sizeof f, &f, sizeof f);
      ok = f != NULL;
    }
    if (ok) {
      FARPROC make = GetProcAddress(shell, "SHCreateMemStream");
      memcpy(&an_gdip.make_stream, &make, sizeof make);
      ULONG_PTR token;
      an_gdip_start start = {.version = 1};
      ok = make && !an_gdip.GdiplusStartup(&token, &start, NULL);
    }
    an_gdip.state = ok ? 1 : -1;
  }
  bool ready = an_gdip.state == 1;
  ReleaseSRWLockExclusive(&an_gdip_lock);
  return ready;
}
#endif

// ---------- Looking at the file itself ----------

typedef enum { AN_IMAGE_GOOD, AN_IMAGE_OTHER, AN_IMAGE_BROKEN, AN_IMAGE_BIG_FILE, AN_IMAGE_BIG_SIZE, AN_IMAGE_NO_GDIP, AN_IMAGE_MEMORY } an_image_result;

static uint32_t an_image_number(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static bool an_image_is_png(const unsigned char *p, int64_t len) { return len >= 8 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8); }

static an_image_result an_image_look_png(const unsigned char *p, int64_t len, uint32_t *w, uint32_t *h) {
  bool dots = false;
  for (int64_t at = 8; len - at >= 12;) {
    int64_t size = an_image_number(p + at);
    const unsigned char *name = p + at + 4;
    if (size > len - at - 12) return AN_IMAGE_BROKEN;
    if (at == 8) {
      if (memcmp(name, "IHDR", 4) || size != 13) return AN_IMAGE_BROKEN;
      *w = an_image_number(name + 4), *h = an_image_number(name + 8);
    } else if (!memcmp(name, "IHDR", 4)) return AN_IMAGE_BROKEN;
    if (!memcmp(name, "IDAT", 4)) dots = true;
    if (!memcmp(name, "IEND", 4)) return dots ? AN_IMAGE_GOOD : AN_IMAGE_BROKEN;
    at += size + 12;
  }
  return AN_IMAGE_BROKEN;
}

static an_image_result an_image_look_jpg(const unsigned char *p, int64_t len, uint32_t *w, uint32_t *h) {
  bool sized = false;
  int64_t at = 2;
  int scans = 0;
  for (;;) {
    // Inside a scan, FF is followed by 00 or D0 to D7. Anything else is the next part.
    while (at < len && (p[at] != 0xFF || (scans && at + 1 < len && (!p[at + 1] || (p[at + 1] >= 0xD0 && p[at + 1] <= 0xD7))))) {
      if (!scans) return AN_IMAGE_BROKEN;
      at++;
    }
    while (at < len && p[at] == 0xFF) at++;
    if (at >= len) return AN_IMAGE_BROKEN; // cut off
    int kind = p[at++];
    if (kind == 0xD9) return sized && scans ? AN_IMAGE_GOOD : AN_IMAGE_BROKEN;
    if (kind <= 0x01 || (kind >= 0xD0 && kind <= 0xD7)) continue;
    if (len - at < 2) return AN_IMAGE_BROKEN;
    int64_t size = p[at] << 8 | p[at + 1];
    if (size < 2 || size > len - at) return AN_IMAGE_BROKEN;
    if (kind >= 0xC0 && kind <= 0xCF && kind != 0xC4 && kind != 0xC8 && kind != 0xCC) {
      if (sized || size < 8) return AN_IMAGE_BROKEN;
      *h = (uint32_t)(p[at + 3] << 8 | p[at + 4]), *w = (uint32_t)(p[at + 5] << 8 | p[at + 6]);
      sized = true;
    }
    if (kind == 0xDA && (!sized || ++scans > AN_IMAGE_SCANS_MOST)) return AN_IMAGE_BROKEN;
    at += size;
  }
}

static an_image_result an_image_look_webp(const unsigned char *p, int64_t len, uint32_t *w, uint32_t *h) {
  an_webp file = {0};
  an_wp_result r = an_webp_look(p, len, &file);
  *w = (uint32_t)file.w, *h = (uint32_t)file.h;
  return r == AN_WP_GOOD ? AN_IMAGE_GOOD : r == AN_WP_OTHER ? AN_IMAGE_OTHER : AN_IMAGE_BROKEN;
}

static an_image_result an_image_look_gif(const unsigned char *p, int64_t len, uint32_t *w, uint32_t *h) {
  an_gif file;
  bool ok = an_gif_look(p, len, &file);
  *w = (uint32_t)file.w, *h = (uint32_t)file.h;
  return ok ? AN_IMAGE_GOOD : AN_IMAGE_BROKEN;
}

static an_image_result an_image_look(const unsigned char *p, int64_t len, uint32_t *w, uint32_t *h) {
  bool png = an_image_is_png(p, len), webp = an_webp_is(p, len), gif = an_gif_is(p, len);
  if (!png && !webp && !gif && !(len >= 3 && p[0] == 0xFF && p[1] == 0xD8 && p[2] == 0xFF)) return AN_IMAGE_OTHER;
  if (len > AN_IMAGE_FILE_MOST) return AN_IMAGE_BIG_FILE;
  an_image_result r = png ? an_image_look_png(p, len, w, h) : webp ? an_image_look_webp(p, len, w, h) : gif ? an_image_look_gif(p, len, w, h) : an_image_look_jpg(p, len, w, h);
  // The size is known also when the rest is wrong. Too big is the more useful message.
  if (*w > AN_IMAGE_SIDE_MOST || *h > AN_IMAGE_SIDE_MOST || (int64_t)*w * *h > AN_IMAGE_DOTS_MOST) return AN_IMAGE_BIG_SIZE;
  return r == AN_IMAGE_GOOD && (!*w || !*h) ? AN_IMAGE_BROKEN : r;
}

// ---------- The work, on another thread ----------

typedef enum { AN_IMAGE_JPG, AN_IMAGE_PNG, AN_IMAGE_WEBP } an_image_kind;

typedef struct {
  const unsigned char *data; // of the text that the waiting task holds
  int64_t len;
  uint32_t file_w, file_h;
  double x, y, w, h;
  int64_t width, height; // after opening: the size of the turned picture. For saving: the new size
  bool save;
  an_image_kind kind;    // of the new file
  ULONG quality;
  unsigned char *made;   // the new file, from HeapAlloc
  int64_t made_len;
  an_image_result result;
} an_image_job;

static void an_image_job_free(void *data) {
  an_image_job *j = data;
  if (j->made) HeapFree(GetProcessHeap(), 0, j->made);
  free(j);
}

static bool an_image_keep(an_image_job *j, const void *data, int64_t len) {
  j->made = HeapAlloc(GetProcessHeap(), 0, (size_t)len);
  if (j->made) memcpy(j->made, data, (size_t)len), j->made_len = len;
  return j->made != NULL;
}

// Changes the dots: blue, green, red, and how much each covers.
static bool an_image_write_webp(an_image_job *j, uint32_t *dots) {
  uint8_t *made = NULL;
  int64_t len = 0;
  bool ok = an_webp_write(dots, (int)j->width, (int)j->height, (int)j->quality, &made, &len) && an_image_keep(j, made, len);
  free(made);
  return ok;
}

#ifndef _WIN32
#include "posix_image.h"
#else
#define AN_IMAGE_NOTHING "This Windows cannot work with pictures: gdiplus.dll is missing"
// Of a png only the parts that make the picture. Others can hold packed text that becomes very big.
static an_stream_com *an_image_stream(const unsigned char *p, int64_t len) {
  if (!an_image_is_png(p, len)) return an_gdip.make_stream(p, (UINT)len);
  static const char keep[] = "IHDRPLTEtRNSIDATIEND";
  unsigned char *clean = HeapAlloc(GetProcessHeap(), 0, (size_t)len);
  if (!clean) return NULL;
  int64_t n = 8;
  memcpy(clean, p, 8);
  for (int64_t at = 8; len - at >= 12;) {
    int64_t size = (int64_t)an_image_number(p + at) + 12;
    bool end = !memcmp(p + at + 4, "IEND", 4);
    for (int i = 0; i < 20; i += 4) if (!memcmp(p + at + 4, keep + i, 4)) memcpy(clean + n, p + at, (size_t)size), n += size;
    at += size;
    if (end) break;
  }
  an_stream_com *s = an_gdip.make_stream(clean, (UINT)n);
  HeapFree(GetProcessHeap(), 0, clean);
  return s;
}

// A camera writes in the EXIF part how it was held: 1 to 8.
static int an_image_direction(const unsigned char *p, int64_t len, void *image) {
  UINT size = 0;
  an_webp file;
  if (an_webp_is(p, len)) return an_webp_look(p, len, &file) == AN_WP_GOOD ? file.turn : 1;
  union { an_gdip_property p; char room[64]; } item;
  if (an_gdip.GdipGetPropertyItemSize(image, 0x112, &size) || size < sizeof item.p || size > sizeof item) return 1;
  if (an_gdip.GdipGetPropertyItem(image, 0x112, size, &item.p) || item.p.type != 3 || item.p.length < 2 || !item.p.value) return 1;
  int n = *(const WORD *)item.p.value;
  return n >= 1 && n <= 8 ? n : 1;
}

// Also for GIF
static int an_image_open_webp(const unsigned char *p, int64_t len, void **image) {
  an_webp file = {0};
  an_gif moving = {0};
  bool gif = an_gif_is(p, len);
  if (gif ? !an_gif_look(p, len, &moving) : an_webp_look(p, len, &file) != AN_WP_GOOD) return 1;
  if (gif) file.w = moving.w, file.h = moving.h;
  an_gdip_rect all = {0, 0, (INT)file.w, (INT)file.h};
  an_gdip_dots dots = {0};
  int bad = an_gdip.GdipCreateBitmapFromScan0((INT)file.w, (INT)file.h, 0, AN_GDIP_ARGB, NULL, image);
  if (!bad) bad = an_gdip.GdipBitmapLockBits(*image, &all, 2, AN_GDIP_ARGB, &dots); // its own dots, to write into
  if (bad) return bad;
  an_wp_result r = dots.stride == file.w * 4 ? gif ? an_gif_read(&moving, (uint32_t *)dots.dots) : an_webp_read(&file, dots.dots) : AN_WP_BROKEN;
  an_gdip.GdipBitmapUnlockBits(*image, &dots);
  return r == AN_WP_GOOD ? 0 : r == AN_WP_MEMORY ? 3 : 1;
}

// 0: it is open. 3: no memory. Free the image, and then the stream, also after a mistake.
static int an_image_open(const unsigned char *p, int64_t len, an_stream_com **in, void **image) {
  if (an_webp_is(p, len) || an_gif_is(p, len)) return an_image_open_webp(p, len, image);
  *in = an_image_stream(p, len);
  return *in ? an_gdip.GdipCreateBitmapFromStream(*in, image) : 3;
}
static void an_image_close(an_stream_com *in, void *image) {
  if (image) an_gdip.GdipDisposeImage(image);
  if (in) in->calls->release(in);
}

static bool an_image_collect(an_image_job *j, an_stream_com *s) {
  LARGE_INTEGER zero = {0};
  ULARGE_INTEGER end = {0};
  if (s->calls->seek(s, zero, 2, &end) < 0 || !end.QuadPart || end.QuadPart > INT32_MAX || s->calls->seek(s, zero, 0, NULL) < 0) return false;
  j->made = HeapAlloc(GetProcessHeap(), 0, (size_t)end.QuadPart);
  while (j->made && j->made_len < (int64_t)end.QuadPart) {
    ULONG got = 0;
    if (s->calls->read(s, j->made + j->made_len, (ULONG)((int64_t)end.QuadPart - j->made_len), &got) < 0 || !got) return false;
    j->made_len += got;
  }
  return j->made != NULL;
}

// Everything is drawn into a new picture, so the EXIF part (with the place of the photo) stays behind.
static bool an_image_draw(an_image_job *j, void *image) {
  static const GUID jpg_kind = {0x557CF401, 0x1A04, 0x11D3, {0x9A, 0x73, 0, 0, 0xF8, 0x1E, 0xF3, 0x2E}}, png_kind = {0x557CF406, 0x1A04, 0x11D3, {0x9A, 0x73, 0, 0, 0xF8, 0x1E, 0xF3, 0x2E}};
  bool clear = j->kind && (an_image_is_png(j->data, j->len) || an_webp_is(j->data, j->len) || an_gif_is(j->data, j->len));
  void *made = NULL, *graphics = NULL, *edges = NULL;
  bool ok = !an_gdip.GdipCreateBitmapFromScan0((INT)j->width, (INT)j->height, 0, clear ? AN_GDIP_ARGB : AN_GDIP_RGB, NULL, &made) && !an_gdip.GdipGetImageGraphicsContext(made, &graphics);
  ok = ok && !an_gdip.GdipGraphicsClear(graphics, clear ? 0 : 0xFFFFFFFF); // a jpg has no transparency: white
  ok = ok && !an_gdip.GdipSetInterpolationMode(graphics, 7) && !an_gdip.GdipSetPixelOffsetMode(graphics, 2);
  ok = ok && !an_gdip.GdipCreateImageAttributes(&edges) && !an_gdip.GdipSetImageAttributesWrapMode(edges, 3, 0, FALSE); // no pale lines at the sides
  ok = ok && !an_gdip.GdipDrawImageRectRect(graphics, image, 0, 0, (float)j->width, (float)j->height, (float)j->x, (float)j->y, (float)j->w, (float)j->h, 2, edges, NULL, NULL);
  if (edges) an_gdip.GdipDisposeImageAttributes(edges);
  if (graphics) an_gdip.GdipDeleteGraphics(graphics);
  if (ok && j->kind == AN_IMAGE_WEBP) {
    an_gdip_rect all = {0, 0, (INT)j->width, (INT)j->height};
    an_gdip_dots dots = {.stride = (INT)j->width * 4, .dots = malloc((size_t)j->width * (size_t)j->height * 4)};
    ok = dots.dots && !an_gdip.GdipBitmapLockBits(made, &all, 1 | 4, AN_GDIP_ARGB, &dots) && !an_gdip.GdipBitmapUnlockBits(made, &dots) && an_image_write_webp(j, dots.dots); // 4: into my own memory
    free(dots.dots);
    an_gdip.GdipDisposeImage(made);
    return ok;
  }
  an_stream_com *out = ok ? an_gdip.make_stream(NULL, 0) : NULL;
  if (out) {
    an_gdip_options quality = {1, {{0x1D5BE4B5, 0xFA4A, 0x452D, {0x9C, 0xDD, 0x5D, 0xB3, 0x51, 0x05, 0xE7, 0xEB}}, 1, 4, &j->quality}};
    ok = !an_gdip.GdipSaveImageToStream(made, out, j->kind ? &png_kind : &jpg_kind, j->kind ? NULL : &quality) && an_image_collect(j, out);
    out->calls->release(out);
  }
  if (made) an_gdip.GdipDisposeImage(made);
  return ok && out;
}

static an_image_result an_image_do(an_image_job *j) {
  static const int turns[] = {0, 0, 4, 2, 6, 5, 1, 7, 3};
  if (!an_gdip_ready()) return AN_IMAGE_NO_GDIP;
  an_stream_com *in = NULL;
  void *image = NULL;
  an_image_result r = AN_IMAGE_BROKEN;
  UINT w = 0, h = 0;
  INT format = 0;
  int bad = an_image_open(j->data, j->len, &in, &image);
  if (bad == 3) r = AN_IMAGE_MEMORY;
  // The size must be the one that was allowed.
  if (!bad && !an_gdip.GdipGetImageWidth(image, &w) && !an_gdip.GdipGetImageHeight(image, &h) && w == j->file_w && h == j->file_h && !an_gdip.GdipGetImagePixelFormat(image, &format)) {
    an_gdip_rect all = {0, 0, (INT)w, (INT)h};
    an_gdip_dots dots = {0};
    int turn = turns[an_image_direction(j->data, j->len, image)];
    if (!j->save) {
      // Reads every dot once, so a broken picture is found here and not later.
      bad = an_gdip.GdipBitmapLockBits(image, &all, 1, format, &dots);
      if (!bad) an_gdip.GdipBitmapUnlockBits(image, &dots), r = AN_IMAGE_GOOD;
      else if (bad == 3) r = AN_IMAGE_MEMORY;
      bool side = turn & 1;
      j->width = side ? h : w, j->height = side ? w : h;
    } else if ((!turn || !an_gdip.GdipImageRotateFlip(image, turn)) && an_image_draw(j, image)) r = AN_IMAGE_GOOD;
    else r = AN_IMAGE_MEMORY; // it was read before, so the file is good
  }
  an_image_close(in, image);
  return r;
}

#endif

static bool an_image_can(const char *ending) {
#ifdef _WIN32
  return (void)ending, an_gdip_ready();
#else
  pthread_once(&an_image_once, an_image_load);
  return *ending == 'w' || (*ending == 'j' ? an_jpg_works : an_png_works);
#endif
}

static void an_image_work(void *data) {
  an_image_job *j = data;
  bool big = (int64_t)j->file_w * j->file_h > AN_IMAGE_BIG || (j->save && j->width * j->height > AN_IMAGE_BIG);
  if (big) AcquireSRWLockExclusive(&an_image_big);
  j->result = an_image_do(j);
  if (big) ReleaseSRWLockExclusive(&an_image_big);
}

// ---------- What the program calls ----------

static void an_image_fail(const char *kind, const char *message, int line) { an_fail_as(kind, an_from_c(message), line); }

// Gives false after an error. Else free the job.
static bool an_image_run(an_image_job *j, int line) {
  static const char *const messages[] = {[AN_IMAGE_OTHER] = "This is not a jpg, png, webp or gif picture", [AN_IMAGE_BROKEN] = "This picture is broken or not complete",
    [AN_IMAGE_BIG_FILE] = "This picture is too big. The limit is 50 MB", [AN_IMAGE_BIG_SIZE] = "This picture is too big. The limit is 50 million dots (width x height), and 30000 for one side",
    [AN_IMAGE_NO_GDIP] = AN_IMAGE_NOTHING, [AN_IMAGE_MEMORY] = "There is not enough memory for this picture"};
  j->result = an_image_look(j->data, j->len, &j->file_w, &j->file_h);
  if (j->result == AN_IMAGE_GOOD) {
#ifdef AN_TASK_H
    an_end *end = an_task_now ? an_on_end(an_image_job_free, j) : NULL; // a cancelled task does not come back from the wait
#endif
    AN_OFF_THREAD(an_image_work, j);
#ifdef AN_TASK_H
    if (end) an_end_done(end, false);
#endif
  }
  an_image_result r = j->result;
  if (r == AN_IMAGE_GOOD) return true;
  const char *message = messages[r];
  if (r == AN_IMAGE_OTHER && j->len >= 12 && !memcmp(j->data + 4, "ftyp", 4)) {
    const unsigned char *brand = j->data + 8;
    if (!memcmp(brand, "avi", 3)) message = "This is an AVIF picture. Please save it as jpg, png or webp";
    else if (!memcmp(brand, "he", 2) || !memcmp(brand, "mif1", 4) || !memcmp(brand, "msf1", 4)) message = "This is a HEIC photo, as iPhones make it. Please save it as jpg";
  }
  an_image_job_free(j);
  an_image_fail(r >= AN_IMAGE_NO_GDIP ? "server" : "badInput", message, line);
  return false;
}

static an_image_job *an_image_job_new(const an_str *data) {
  an_image_job *j = AN_SYS(calloc(1, sizeof *j), NULL);
  if (!j) an_no_memory();
  j->data = (const unsigned char *)data->data, j->len = data->len;
  return j;
}

static an_head *an_image_make(const an_type *type, an_str *data, int64_t width, int64_t height, double x, double y, double w, double h) {
  an_picture *p = an_new(type, sizeof *p);
  p->width = width, p->height = height, p->data = an_keep(data);
  p->x = x, p->y = y, p->w = w, p->h = h;
  return &p->head;
}

static an_head *an_image_from(const an_type *type, an_str *data, int line) {
  an_image_job *j = an_image_job_new(data);
  if (!an_image_run(j, line)) return NULL;
  an_head *p = an_image_make(type, data, j->width, j->height, 0, 0, (double)j->width, (double)j->height);
  an_image_job_free(j);
  return p;
}

static an_head *an_image_read(const an_type *type, const an_str *path, int line) {
  an_str *data = an_std_read_bytes(path, line);
  if (!data) return NULL;
  an_head *p = an_image_from(type, data, line);
  an_release(data);
  return p;
}

static void an_image_size_ok(const char *name, int64_t width, int64_t height, int line) {
  bool fit = name[0] == 'f';
  if (width > 0 && height > 0 && width <= AN_IMAGE_SIDE_MOST && height <= AN_IMAGE_SIDE_MOST && (fit || width * height <= AN_IMAGE_DOTS_MOST)) return;
  char message[200];
  snprintf(message, sizeof message, "`%s` got the size %lld x %lld. Each side must be 1 to 30000%s", name, (long long)width, (long long)height, fit ? "" : ", and together at most 50 million dots");
  an_stop(line, message);
}

static an_head *an_image_fit(const an_type *type, const an_head *object, int64_t width, int64_t height, int line) {
  const an_picture *p = (const an_picture *)object;
  an_image_size_ok("fit", width, height, line);
  double by = 1;
  if ((double)width / (double)p->width < by) by = (double)width / (double)p->width;
  if ((double)height / (double)p->height < by) by = (double)height / (double)p->height;
  int64_t w = (int64_t)((double)p->width * by + 0.5), h = (int64_t)((double)p->height * by + 0.5);
  return an_image_make(type, p->data, w < 1 ? 1 : w, h < 1 ? 1 : h, p->x, p->y, p->w, p->h);
}

static an_head *an_image_crop(const an_type *type, const an_head *object, int64_t width, int64_t height, int line) {
  const an_picture *p = (const an_picture *)object;
  an_image_size_ok("crop", width, height, line);
  double by_w = (double)width / (double)p->width, by_h = (double)height / (double)p->height, by = by_w > by_h ? by_w : by_h;
  double w = p->w * by_w / by, h = p->h * by_h / by; // the side that is too long gets shorter, the same on both ends
  return an_image_make(type, p->data, width, height, p->x + (p->w - w) / 2, p->y + (p->h - h) / 2, w, h);
}

// `ending` is after the last dot. `quality` is AN_IMAGE_NO_QUALITY when it is not given.
#define AN_IMAGE_NO_QUALITY INT64_MIN
static an_str *an_image_encode(const an_head *object, const char *ending, int64_t len, int64_t quality, int line) {
  const an_picture *p = (const an_picture *)object;
  bool png = len == 3 && !_strnicmp(ending, "png", 3), jpg = (len == 3 && !_strnicmp(ending, "jpg", 3)) || (len == 4 && !_strnicmp(ending, "jpeg", 4));
  bool webp = len == 4 && !_strnicmp(ending, "webp", 4);
  if (!png && !jpg && !webp) return an_image_fail("badInput", "A picture can only be saved as jpg, png or webp, like: photo.jpg", line), NULL;
  if (webp && (p->width > AN_WEBP_MOST || p->height > AN_WEBP_MOST)) return an_image_fail("badInput", "A webp picture can have at most 16383 dots on each side", line), NULL;
  if (quality != AN_IMAGE_NO_QUALITY && png) return an_image_fail("badInput", "`quality` is only for jpg and webp. A png always keeps every dot", line), NULL;
  if (quality != AN_IMAGE_NO_QUALITY && (quality < 1 || quality > 100)) return an_image_fail("badInput", "`quality` must be 1 to 100", line), NULL;
  an_image_job *j = an_image_job_new(p->data);
  j->save = true, j->kind = png ? AN_IMAGE_PNG : webp ? AN_IMAGE_WEBP : AN_IMAGE_JPG, j->quality = quality == AN_IMAGE_NO_QUALITY ? 85 : (ULONG)quality;
  j->x = p->x, j->y = p->y, j->w = p->w, j->h = p->h, j->width = p->width, j->height = p->height;
  if (!an_image_run(j, line)) return NULL;
  an_str *made = an_new_text(j->made_len);
  memcpy(made->data, j->made, (size_t)j->made_len);
  an_image_job_free(j);
  return made;
}

static an_str *an_image_bytes(const an_head *object, const an_str *kind, int64_t quality, int line) { return an_image_encode(object, kind->data, kind->len, quality, line); }

// For photo.save("uploads", type: "jpg", maxWidth: 1200, quality: 80). 0: not given. NULL after an error.
static an_str *an_image_shrink(const an_str *data, const char *ending, int64_t width, int64_t height, int64_t quality, int line) {
  an_image_job *j = an_image_job_new(data);
  if (!an_image_run(j, line)) return NULL;
  an_picture p = {.width = j->width, .height = j->height, .data = (an_str *)data, .w = (double)j->width, .h = (double)j->height};
  an_image_job_free(j);
  double by = 1;
  if (width && (double)width / (double)p.width < by) by = (double)width / (double)p.width;
  if (height && (double)height / (double)p.height < by) by = (double)height / (double)p.height;
  p.width = (int64_t)((double)p.width * by + 0.5), p.height = (int64_t)((double)p.height * by + 0.5);
  if (p.width < 1) p.width = 1;
  if (p.height < 1) p.height = 1;
  bool png = !strcmp(ending, "png"); // it keeps every dot, so it has no quality
  return an_image_encode(&p.head, ending, (int64_t)strlen(ending), quality && !png ? quality : AN_IMAGE_NO_QUALITY, line);
}

static void an_image_save(const an_head *object, const an_str *path, int64_t quality, int line) {
  int64_t at = path->len;
  while (at && !strchr("./\\", path->data[at - 1])) at--;
  bool dot = at && path->data[at - 1] == '.';
  an_str *made = an_image_encode(object, path->data + at, dot ? path->len - at : 0, quality, line);
  if (!made) return;
  an_std_save(AN_FILE_WRITE, path, made, line);
  an_release(made);
}

#pragma GCC diagnostic pop
#endif
