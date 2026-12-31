// Linux and macOS: the work on pictures for image.h. libjpeg-turbo reads and writes jpg, libpng does png, and webp.h WebP.
#ifndef AN_POSIX_IMAGE_H
#define AN_POSIX_IMAGE_H

typedef pthread_mutex_t SRWLOCK;
#define SRWLOCK_INIT PTHREAD_MUTEX_INITIALIZER
#define AcquireSRWLockExclusive(lock) pthread_mutex_lock(lock)
#define ReleaseSRWLockExclusive(lock) pthread_mutex_unlock(lock)
static SRWLOCK an_image_big = SRWLOCK_INIT;
#define AN_IMAGE_NOTHING "Pictures need two libraries on this computer: libturbojpeg for jpg, and libpng16 for png"

typedef struct { // png_image, the same in every libpng 1.6
  void *opaque;
  uint32_t version, width, height, format, flags, colors, warning;
  char message[64];
} an_png;

static struct {
  void *(*tjInitDecompress)(void);
  void *(*tjInitCompress)(void);
  int (*tjDecompressHeader3)(void *, const unsigned char *, unsigned long, int *, int *, int *, int *);
  int (*tjDecompress2)(void *, const unsigned char *, unsigned long, unsigned char *, int, int, int, int, int);
  int (*tjCompress2)(void *, const unsigned char *, int, int, int, int, unsigned char **, unsigned long *, int, int, int);
  int (*tjDestroy)(void *);
  void (*tjFree)(unsigned char *);
  int (*tjGetErrorCode)(void *);
} an_jpg;
static struct {
  int (*png_image_begin_read_from_memory)(an_png *, const void *, size_t);
  int (*png_image_finish_read)(an_png *, const void *, void *, int32_t, void *);
  int (*png_image_write_to_memory)(an_png *, void *, size_t *, int, const void *, int32_t, const void *);
  void (*png_image_free)(an_png *);
} an_libpng;
static bool an_jpg_works, an_png_works;
static pthread_once_t an_image_once = PTHREAD_ONCE_INIT;

static bool an_image_library(const char *const *files, void *calls, const char *const *names, size_t count) {
  void *library = an_library_open(files);
  for (size_t i = 0; library && i < count; i++) {
    void *f = dlsym(library, names[i]);
    if (!f) return false;
    memcpy((char *)calls + i * sizeof f, &f, sizeof f);
  }
  return library != NULL;
}

static void an_image_load(void) {
#ifdef __APPLE__
  static const char *const jpg[] = {"/opt/homebrew/opt/jpeg-turbo/lib/libturbojpeg.0.dylib", "/usr/local/opt/jpeg-turbo/lib/libturbojpeg.0.dylib", "/opt/local/lib/libturbojpeg.0.dylib", NULL};
  static const char *const png[] = {"/opt/homebrew/opt/libpng/lib/libpng16.16.dylib", "/usr/local/opt/libpng/lib/libpng16.16.dylib", "/opt/local/lib/libpng16.16.dylib", NULL};
#else
  static const char *const jpg[] = {"libturbojpeg.so.0", NULL}, *const png[] = {"libpng16.so.16", NULL};
#endif
  static const char *const jpg_names[] = {"tjInitDecompress", "tjInitCompress", "tjDecompressHeader3", "tjDecompress2", "tjCompress2", "tjDestroy", "tjFree", "tjGetErrorCode"};
  static const char *const png_names[] = {"png_image_begin_read_from_memory", "png_image_finish_read", "png_image_write_to_memory", "png_image_free"};
  an_jpg_works = an_image_library(jpg, &an_jpg, jpg_names, sizeof jpg_names / sizeof *jpg_names);
  an_png_works = an_image_library(png, &an_libpng, png_names, sizeof png_names / sizeof *png_names);
}

// ---------- Reading: always 4 bytes for a dot, red, green, blue, and how much it covers ----------

// Of a png only the parts that make the picture. Others can hold packed text that becomes very big.
static unsigned char *an_image_clean_png(const unsigned char *p, int64_t len, size_t *clean_len) {
  static const char keep[] = "IHDRPLTEtRNSIDATIEND";
  unsigned char *clean = HeapAlloc(GetProcessHeap(), 0, (size_t)len);
  size_t n = 8;
  if (!clean) return NULL;
  memcpy(clean, p, 8);
  for (int64_t at = 8; len - at >= 12;) {
    int64_t size = (int64_t)an_image_number(p + at) + 12;
    if (size > len - at) break;
    bool end = !memcmp(p + at + 4, "IEND", 4);
    for (int i = 0; i < 20; i += 4) if (!memcmp(p + at + 4, keep + i, 4)) memcpy(clean + n, p + at, (size_t)size), n += (size_t)size;
    at += size;
    if (end) break;
  }
  *clean_len = n;
  return clean;
}

static an_image_result an_image_read_png(const an_image_job *j, unsigned char *dots) {
  size_t len = 0;
  unsigned char *clean = an_image_clean_png(j->data, j->len, &len);
  if (!clean) return AN_IMAGE_MEMORY;
  an_png png = {.version = 1};
  bool ok = an_libpng.png_image_begin_read_from_memory(&png, clean, len) && png.width == j->file_w && png.height == j->file_h;
  if (ok) {
    png.format = 3; // with colours, and with transparency at the end
    png.flags |= 4; // 16 bits for a colour mean the same as 8 bits
    ok = an_libpng.png_image_finish_read(&png, NULL, dots, (int32_t)(j->file_w * 4), NULL);
  }
  an_libpng.png_image_free(&png);
  HeapFree(GetProcessHeap(), 0, clean);
  return ok ? AN_IMAGE_GOOD : AN_IMAGE_BROKEN;
}

static an_image_result an_image_read_jpg(const an_image_job *j, unsigned char *dots) {
  void *tj = an_jpg.tjInitDecompress();
  if (!tj) return AN_IMAGE_MEMORY;
  int w = 0, h = 0, parts = 0, colors = 0;
  bool ok = !an_jpg.tjDecompressHeader3(tj, j->data, (unsigned long)j->len, &w, &h, &parts, &colors) && w == (int)j->file_w && h == (int)j->file_h;
  if (ok) {
    bool ink = colors == 3 || colors == 4; // for printers: cyan, magenta, yellow and black
    // A small mistake in the file is only a warning (0), as in every program that shows pictures.
    ok = !an_jpg.tjDecompress2(tj, j->data, (unsigned long)j->len, dots, w, w * 4, h, ink ? 11 : 7, 0) || !an_jpg.tjGetErrorCode(tj);
    for (int64_t i = 0, all = (int64_t)w * h * 4; ok && ink && i < all; i += 4) { // these files hold 255 for no ink
      for (int c = 0; c < 3; c++) dots[i + c] = (unsigned char)(dots[i + c] * dots[i + 3] / 255);
      dots[i + 3] = 255;
    }
  }
  an_jpg.tjDestroy(tj);
  return ok ? AN_IMAGE_GOOD : AN_IMAGE_BROKEN;
}

static void an_image_swap(unsigned char *dots, int64_t count) { // red and blue
  for (; count--; dots += 4) { unsigned char red = dots[0]; dots[0] = dots[2], dots[2] = red; }
}
static an_image_result an_image_read_webp(const an_image_job *j, unsigned char *dots) {
  an_webp file;
  an_gif moving;
  bool gif = an_gif_is(j->data, j->len);
  an_wp_result r = !gif ? an_webp_look(j->data, j->len, &file) : an_gif_look(j->data, j->len, &moving) ? an_gif_read(&moving, (uint32_t *)dots) : AN_WP_BROKEN;
  if (r == AN_WP_GOOD && !gif) r = an_webp_read(&file, (uint32_t *)dots);
  if (r == AN_WP_GOOD) an_image_swap(dots, (int64_t)j->file_w * j->file_h);
  return r == AN_WP_GOOD ? AN_IMAGE_GOOD : r == AN_WP_MEMORY ? AN_IMAGE_MEMORY : AN_IMAGE_BROKEN;
}

// A camera writes in the EXIF part how it was held: 1 to 8.
static int an_image_direction(const unsigned char *p, int64_t len) {
  an_webp file;
  if (an_image_is_png(p, len) || an_gif_is(p, len)) return 1;
  if (an_webp_is(p, len)) return an_webp_look(p, len, &file) == AN_WP_GOOD ? file.turn : 1;
  for (int64_t at = 2; len - at >= 4 && p[at] == 0xFF;) {
    int kind = p[at + 1];
    if (kind == 0xFF) { at++; continue; }
    if (kind == 0xDA || kind == 0xD9) break;
    int64_t size = p[at + 2] << 8 | p[at + 3];
    if (size < 2 || size > len - at - 2) break;
    const unsigned char *t = p + at + 10; // after FF E1, the size, and "Exif\0\0"
    int64_t room = size - 8;
    at += size + 2;
    if (kind != 0xE1 || room < 14 || memcmp(t - 6, "Exif\0\0", 6)) continue;
    bool big = t[0] == 'M';
#define AN_TWO(i) (big ? t[i] << 8 | t[(i) + 1] : t[(i) + 1] << 8 | t[i])
#define AN_FOUR(i) ((int64_t)(big ? an_image_number(t + (i)) : (uint32_t)AN_TWO((i) + 2) << 16 | (uint32_t)AN_TWO(i)))
    int64_t list = AN_FOUR(4);
    if (list > room - 2) break;
    int count = AN_TWO(list);
    for (int64_t i = list + 2; count-- > 0 && i <= room - 12; i += 12)
      if (AN_TWO(i) == 0x112) {
        int n = AN_TWO(i + 2) == 3 && AN_FOUR(i + 4) == 1 ? AN_TWO(i + 8) : 1;
        return n >= 1 && n <= 8 ? n : 1;
      }
#undef AN_TWO
#undef AN_FOUR
    break;
  }
  return 1;
}

// ---------- Making it bigger or smaller ----------

static float an_image_weight(float x) { // the usual curve for pictures, "bicubic"
  if (x < 0) x = -x;
  return x < 1 ? (1.5f * x - 2.5f) * x * x + 1 : x < 2 ? ((-0.5f * x + 2.5f) * x - 4) * x + 2 : 0;
}

// Which dots of a side of the old picture make each dot of the new one, and how much each counts.
typedef struct { int most; int *first; float *weight; } an_image_side;
static bool an_image_side_make(an_image_side *s, int64_t made, double from, double size) {
  double step = size / (double)made, wide = step > 1 ? step : 1; // smaller: every old dot counts
  s->most = (int)(wide * 4) + 3;
  s->first = an_system_memory((size_t)made * sizeof *s->first);
  s->weight = an_system_memory((size_t)made * (size_t)s->most * sizeof *s->weight);
  if (!s->first || !s->weight) return false;
  for (int64_t i = 0; i < made; i++) {
    double middle = from + ((double)i + 0.5) * step - 0.5;
    int first = (int)floor(middle - 2 * wide);
    float *w = s->weight + i * s->most, sum = 0;
    for (int k = 0; k < s->most; k++) sum += w[k] = an_image_weight((float)((first + k - middle) / wide));
    for (int k = 0; k < s->most; k++) w[k] /= sum;
    s->first[i] = first;
  }
  return true;
}
static int64_t an_image_inside(int64_t i, int64_t all) { return i < 0 ? 0 : i >= all ? all - 1 : i; } // the last dot goes on outside

// One row of the turned picture, already as wide as the new one. Colours are multiplied with how much they cover.
static void an_image_row(const an_image_side *s, const unsigned char *start, int64_t step, int64_t all, int64_t width, float *out) {
  for (int64_t x = 0; x < width; x++, out += 4) {
    const float *w = s->weight + x * s->most;
    float sum[4] = {0};
    for (int k = 0; k < s->most; k++) {
      if (w[k] == 0) continue;
      const unsigned char *dot = start + an_image_inside(s->first[x] + (int64_t)k, all) * step;
      float cover = w[k] * dot[3];
      for (int c = 0; c < 3; c++) sum[c] += cover * dot[c];
      sum[3] += cover;
    }
    memcpy(out, sum, sizeof sum);
  }
}

static unsigned char an_image_byte(float x) { return x <= 0 ? 0 : x >= 255 ? 255 : (unsigned char)(x + 0.5f); }

// `size` is how many bytes a dot of the new picture has: 4, or 3 on white.
static unsigned char *an_image_draw(const an_image_job *j, const unsigned char *dots, int turn, int size) {
  int64_t w = j->file_w, h = j->file_h, right, down;
  const unsigned char *corner = dots; // the first dot of the turned picture, and how far the next ones are
  bool side = turn >= 5;
  if (turn == 2 || turn == 3 || turn == 7 || turn == 8) corner += (w - 1) * 4;
  if (turn == 3 || turn == 4 || turn == 6 || turn == 7) corner += (h - 1) * w * 4;
  int64_t x_step = turn == 2 || turn == 3 || turn == 7 || turn == 8 ? -4 : 4, y_step = turn == 3 || turn == 4 || turn == 6 || turn == 7 ? -w * 4 : w * 4;
  right = side ? y_step : x_step, down = side ? x_step : y_step;
  int64_t all_w = side ? h : w, all_h = side ? w : h;
  an_image_side across = {0}, along = {0};
  bool ok = an_image_side_make(&across, j->width, j->x, j->w) && an_image_side_make(&along, j->height, j->y, j->h);
  size_t row = (size_t)j->width * 4;
  // Only the rows that the next new row needs are kept: row y is at y % most.
  float *rows = ok ? an_system_memory((size_t)along.most * row * sizeof *rows) : NULL, *sum = ok ? an_system_memory(row * sizeof *sum) : NULL;
  int64_t *have = ok ? an_system_memory((size_t)along.most * sizeof *have) : NULL;
  unsigned char *made = ok ? an_system_memory((size_t)j->width * (size_t)j->height * (size_t)size) : NULL, *out = made;
  ok = rows && sum && have && made;
  for (int k = 0; ok && k < along.most; k++) have[k] = -1;
  for (int64_t y = 0; ok && y < j->height; y++) {
    memset(sum, 0, row * sizeof *sum);
    for (int k = 0; k < along.most; k++) {
      float weight = along.weight[y * along.most + k];
      if (weight == 0) continue;
      int64_t from = an_image_inside(along.first[y] + (int64_t)k, all_h), place = from % along.most;
      float *r = rows + (size_t)place * row;
      if (have[place] != from) an_image_row(&across, corner + from * down, right, all_w, j->width, r), have[place] = from;
      for (size_t i = 0; i < row; i++) sum[i] += weight * r[i];
    }
    for (size_t i = 0; i < row; i += 4, out += size) {
      float cover = sum[i + 3] < 0 ? 0 : sum[i + 3] > 255 ? 255 : sum[i + 3];
      for (int c = 0; c < 3; c++)
        out[c] = size == 3 ? an_image_byte(sum[i + (size_t)c] / 255 + 255 - cover) : cover < 0.5f ? 0 : an_image_byte(sum[i + (size_t)c] / sum[i + 3]);
      if (size == 4) out[3] = an_image_byte(cover);
    }
  }
  an_system_free(across.first), an_system_free(across.weight), an_system_free(along.first), an_system_free(along.weight), an_system_free(rows), an_system_free(sum), an_system_free(have);
  if (!ok) an_system_free(made), made = NULL;
  return made;
}

// ---------- Writing ----------

static bool an_image_write(an_image_job *j, unsigned char *dots, int size) {
  if (j->kind == AN_IMAGE_WEBP) return an_image_swap(dots, j->width * j->height), an_image_write_webp(j, (uint32_t *)dots);
  if (j->kind == AN_IMAGE_PNG) {
    int64_t raw = j->height * (j->width * size + 1);
    size_t len = (size_t)(raw + raw / 100 + 4096); // more than a png can ever need
    an_png png = {.version = 1, .width = (uint32_t)j->width, .height = (uint32_t)j->height, .format = size == 4 ? 3 : 2};
    j->made = HeapAlloc(GetProcessHeap(), 0, len);
    bool ok = j->made && an_libpng.png_image_write_to_memory(&png, j->made, &len, 0, dots, (int32_t)(j->width * size), NULL);
    an_libpng.png_image_free(&png);
    if (ok) j->made_len = (int64_t)len;
    return ok;
  }
  void *tj = an_jpg.tjInitCompress();
  unsigned char *made = NULL;
  unsigned long len = 0;
  bool ok = tj && !an_jpg.tjCompress2(tj, dots, (int)j->width, (int)j->width * size, (int)j->height, 0, &made, &len, 2, (int)j->quality, 0);
  if (ok) j->made = HeapAlloc(GetProcessHeap(), 0, len);
  if (ok && j->made) memcpy(j->made, made, len), j->made_len = (int64_t)len;
  if (made) an_jpg.tjFree(made);
  if (tj) an_jpg.tjDestroy(tj);
  return ok && j->made;
}

static an_image_result an_image_do(an_image_job *j) {
  pthread_once(&an_image_once, an_image_load);
  bool png = an_image_is_png(j->data, j->len), webp = an_webp_is(j->data, j->len) || an_gif_is(j->data, j->len);
  if (!(webp || (png ? an_png_works : an_jpg_works)) || (j->save && !(j->kind == AN_IMAGE_WEBP || (j->kind ? an_png_works : an_jpg_works)))) return AN_IMAGE_NO_GDIP;
  unsigned char *dots = an_system_memory((size_t)j->file_w * j->file_h * 4);
  if (!dots) return AN_IMAGE_MEMORY;
  int turn = an_image_direction(j->data, j->len);
  // Reads every dot also when it is only opened, so a broken picture is found here and not later.
  an_image_result r = webp ? an_image_read_webp(j, dots) : png ? an_image_read_png(j, dots) : an_image_read_jpg(j, dots);
  if (r == AN_IMAGE_GOOD && !j->save) j->width = turn >= 5 ? j->file_h : j->file_w, j->height = turn >= 5 ? j->file_w : j->file_h;
  else if (r == AN_IMAGE_GOOD) {
    int size = j->kind == AN_IMAGE_WEBP || (j->kind && (png || webp)) ? 4 : 3;
    unsigned char *made = an_image_draw(j, dots, turn, size);
    if (!made || !an_image_write(j, made, size)) r = AN_IMAGE_MEMORY; // it was read before, so the file is good
    an_system_free(made);
  }
  an_system_free(dots);
  return r;
}
#endif
