// What Windows shows about an app with windows: its icon, name and version. Also its setup. Used by main.c, only on Windows.

static const char *app_title(const char *exe_name) { // the name for people
  if (last_program->app_title) return last_program->app_title;
  size_t n = strlen(exe_name);
  return n > 4 && !strcasecmp(exe_name + n - 4, ".exe") ? text_copy(exe_name, n - 4) : exe_name;
}

static const char *app_number(void) {
  return last_program->app_version ? last_program->app_version : "1.0.0";
}

static bool put_data(HANDLE file, int type, int number, const void *data, size_t len) {
  return len && UpdateResourceW(file, (LPCWSTR)MAKEINTRESOURCEW(type), MAKEINTRESOURCEW(number), 0, (void *)data, (DWORD)len);
}

static bool put_file(HANDLE file, int number, const char *name) {
  FILE *f = open_file(name, "rb");
  if (!f) return false;
  Buf data = {0};
  char some[8192];
  for (size_t n; (n = fread(some, 1, sizeof some, f)) > 0;) buf_add(&data, some, n);
  fclose(f);
  return put_data(file, 10, number, data.data, data.len);
}

static void put_16(Buf *b, int n) {
  buf_add(b, (char[]){(char)n, (char)(n >> 8)}, 2);
}

static void put_32(Buf *b, unsigned n) {
  put_16(b, (int)(n & 0xFFFF)), put_16(b, (int)(n >> 16));
}

// One entry of the list of sizes, and its picture.
static bool put_icon_part(HANDLE file, Buf *list, int number, int width, int height, int bits, const char *data, size_t len) {
  buf_add(list, (char[]){(char)width, (char)height, 0, 0}, 4); // 256 is written as 0
  put_16(list, 1), put_16(list, bits), put_32(list, (unsigned)len), put_16(list, number);
  return put_data(file, 3, number, data, len);
}

typedef struct { UINT width, height; INT stride, format; void *pixels; UINT_PTR unused; } GdipData;

// Makes the sizes that Windows uses from one picture, with GDI+ of Windows.
static bool icon_from_picture(HANDLE file, const char *path, Buf *list, int *count) {
  static const int sizes[] = {16, 20, 24, 32, 40, 48, 64, 256};
  HMODULE m = LoadLibraryW(L"gdiplus.dll");
  if (!m) return false;
#define GDIP(name, ...) int (WINAPI *name)(__VA_ARGS__) = (void *)GetProcAddress(m, #name); if (!name) return false
  GDIP(GdiplusStartup, ULONG_PTR *, const void *, void *);
  GDIP(GdipCreateBitmapFromFile, const wchar_t *, void **);
  GDIP(GdipGetImageWidth, void *, UINT *);
  GDIP(GdipGetImageHeight, void *, UINT *);
  GDIP(GdipCreateBitmapFromScan0, INT, INT, INT, INT, BYTE *, void **);
  GDIP(GdipGetImageGraphicsContext, void *, void **);
  GDIP(GdipSetInterpolationMode, void *, int);
  GDIP(GdipSetPixelOffsetMode, void *, int);
  GDIP(GdipDrawImageRectI, void *, void *, INT, INT, INT, INT);
  GDIP(GdipBitmapLockBits, void *, const INT *, UINT, INT, GdipData *);
  GDIP(GdipBitmapUnlockBits, void *, GdipData *);
  GDIP(GdipDeleteGraphics, void *);
  GDIP(GdipDisposeImage, void *);
#undef GDIP
  static ULONG_PTR token;
  struct { UINT32 version; void *debug; BOOL no_thread, no_codecs; } start = {1, NULL, FALSE, FALSE};
  if (!token && GdiplusStartup(&token, &start, NULL)) return false;
  void *picture = NULL;
  UINT w = 0, h = 0;
  if (GdipCreateBitmapFromFile(wide(path), &picture)) return false;
  GdipGetImageWidth(picture, &w), GdipGetImageHeight(picture, &h);
  bool ok = w && h;
  for (size_t i = 0; ok && i < sizeof sizes / sizeof *sizes; i++) {
    int size = sizes[i], large = (int)(w > h ? w : h), pw = (int)((long long)w * size / large), ph = (int)((long long)h * size / large);
    if (size == 256 && large < 128) break; // it would only be unsharp
    if (!pw) pw = 1;
    if (!ph) ph = 1;
    void *small = NULL, *pen = NULL;
    GdipData bits = {0};
    ok = !GdipCreateBitmapFromScan0(size, size, 0, 0x26200A, NULL, &small) && !GdipGetImageGraphicsContext(small, &pen);
    if (!ok) break;
    GdipSetInterpolationMode(pen, 7), GdipSetPixelOffsetMode(pen, 2);
    ok = !GdipDrawImageRectI(pen, picture, (size - pw) / 2, (size - ph) / 2, pw, ph);
    GdipDeleteGraphics(pen);
    if (ok && !GdipBitmapLockBits(small, (INT[]){0, 0, size, size}, 1, 0x26200A, &bits)) {
      Buf b = {0};
      size_t mask = (size_t)((size + 31) / 32 * 4 * size);
      put_32(&b, 40), put_32(&b, (unsigned)size), put_32(&b, (unsigned)size * 2), put_16(&b, 1), put_16(&b, 32);
      for (int k = 0; k < 6; k++) put_32(&b, 0);
      for (int y = size - 1; y >= 0; y--) buf_add(&b, (char *)bits.pixels + (ptrdiff_t)bits.stride * y, (size_t)size * 4);
      buf_add(&b, memset(mem(mask), 0, mask), mask);
      GdipBitmapUnlockBits(small, &bits);
      ok = put_icon_part(file, list, ++*count, size, size, 32, b.data, b.len);
    } else ok = false;
    GdipDisposeImage(small);
  }
  GdipDisposeImage(picture);
  return ok;
}

// An .ico file has the sizes already.
static bool icon_from_ico(HANDLE file, const char *path, Buf *list, int *count) {
  int len;
  const unsigned char *d = (const unsigned char *)read_file(path, &len);
  if (len < 6 || d[0] || d[1] || d[2] != 1 || d[3]) return false;
  int all = d[4] | d[5] << 8;
  if (!all || all > 64 || len < 6 + all * 16) return false;
  for (int i = 0; i < all; i++) {
    const unsigned char *e = d + 6 + i * 16;
    unsigned size = e[8] | e[9] << 8 | e[10] << 16 | (unsigned)e[11] << 24, at = e[12] | e[13] << 8 | e[14] << 16 | (unsigned)e[15] << 24;
    if (!size || at > (unsigned)len || size > (unsigned)len - at) return false;
    if (!put_icon_part(file, list, ++*count, e[0], e[1], e[6] | e[7] << 8, (const char *)d + at, size)) return false;
  }
  return true;
}

static bool put_icon(HANDLE file, bool *unreadable) {
  const char *name = last_program->app_icon;
  if (!name) return true;
  const char *path = text_format("%s%s", main_folder, name);
  size_t n = strlen(name);
  Buf list = {0}, all = {0};
  int count = 0;
  if (!(!strcasecmp(name + n - 4, ".ico") ? icon_from_ico : icon_from_picture)(file, path, &list, &count)) return *unreadable = true, false;
  put_16(&all, 0), put_16(&all, 1), put_16(&all, count);
  buf_add(&all, list.data, list.len);
  return put_data(file, 14, 1, all.data, all.len);
}

// A block of the version data: its length, the length of its value, 1 for text, its name, and then its value.
static size_t open_block(Buf *b, const char *name, int value_len, bool text) {
  while (b->len % 4) buf_add(b, "", 1);
  size_t at = b->len;
  const wchar_t *w = wide(name);
  put_16(b, 0), put_16(b, value_len), put_16(b, text);
  buf_add(b, (const char *)w, (wcslen(w) + 1) * 2);
  while (b->len % 4) buf_add(b, "", 1);
  return at;
}

static void close_block(Buf *b, size_t at) {
  size_t len = b->len - at;
  b->data[at] = (char)len, b->data[at + 1] = (char)(len >> 8);
}

static void text_block(Buf *b, const char *name, const char *value) {
  const wchar_t *w = wide(value);
  size_t len = wcslen(w) + 1, at = open_block(b, name, (int)len, true);
  buf_add(b, (const char *)w, len * 2);
  close_block(b, at);
}

static bool put_version(HANDLE file, const char *exe_name, const char *about) {
  const char *text = app_number();
  int v[4] = {0};
  sscanf(text, "%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3]);
  Buf b = {0};
  size_t all = open_block(&b, "VS_VERSION_INFO", 52, false);
  unsigned high = (unsigned)v[0] << 16 | (unsigned)v[1], low = (unsigned)v[2] << 16 | (unsigned)v[3];
  const unsigned fixed[] = {0xFEEF04BD, 0x10000, high, low, high, low, 0x3F, 0, 0x40004, 1, 0, 0, 0};
  for (int i = 0; i < 13; i++) put_32(&b, fixed[i]);
  size_t strings = open_block(&b, "StringFileInfo", 0, true), table = open_block(&b, "040904B0", 0, true);
  text_block(&b, "FileDescription", about); // the name in the task manager
  text_block(&b, "ProductName", app_title(exe_name));
  if (last_program->app_maker) text_block(&b, "CompanyName", last_program->app_maker);
  text_block(&b, "FileVersion", text);
  text_block(&b, "ProductVersion", text);
  text_block(&b, "OriginalFilename", exe_name);
  close_block(&b, table), close_block(&b, strings);
  size_t info = open_block(&b, "VarFileInfo", 0, true), words = open_block(&b, "Translation", 4, false);
  put_16(&b, 0x409), put_16(&b, 1200);
  close_block(&b, words), close_block(&b, info), close_block(&b, all);
  return put_data(file, 16, 1, b.data, b.len);
}

static void wide_constant(Buf *b, const char *name, const char *text) {
  buf_text(b, text_format("static const wchar_t %s[] = {", name));
  for (const wchar_t *w = wide(text); *w; w++) buf_text(b, text_format("%d, ", *w));
  buf_text(b, "0};\n");
}

static bool finish_program(const char *exe, const char *exe_name, const char *about, bool pictures, const char *app, const char *remover);

// Makes the setup of the finished program `exe`. See runtime/setup.h.
static void make_setup(const char *compiler, const char *exe, const char *exe_name, const char *output) {
  const char *folder = new_temp_folder(), *c_path = text_format("%s/program.c", folder), *made = text_format("%s/program.exe", folder), *plain = text_format("%s/plain.exe", folder);
  char *file_name = text_copy(app_title(exe_name), strlen(app_title(exe_name)));
  for (char *c = file_name; *c; c++) if (strchr("\\/:*?\"<>|", *c)) *c = '-';
  for (size_t n = strlen(file_name); n && (file_name[n - 1] == '.' || file_name[n - 1] == ' ');) file_name[--n] = 0;
  Buf code = {0};
  wide_constant(&code, "app_name", app_title(exe_name));
  wide_constant(&code, "app_file", *file_name ? file_name : "App");
  wide_constant(&code, "app_version", app_number());
  wide_constant(&code, "app_maker", last_program->app_maker ? last_program->app_maker : "");
  wide_constant(&code, "app_exe", exe_name);
  const char *texts[] = {"#include <stddef.h>\n", code.data, setup_text};
  if (!write_texts(c_path, texts, 3)) stop("Cannot write the file ", c_path);
  const char *args[] = {compiler, "-std=gnu11", "-Os", "-w", "-o", "program.exe", "program.c", "-s", "-Wl,--subsystem,windows", "-luser32", "-ladvapi32", NULL};
  bool started;
  if (run_gcc(args, folder, &started) || !started) stop("This is a mistake in the " LANG " compiler, not in your program. The C code is kept in ", c_path);
  const char *about = text_format("%s setup", app_title(exe_name));
  bool ok = finish_program(made, exe_name, about, false, NULL, NULL) && copy_program(made, plain) && finish_program(made, exe_name, about, false, exe, plain) && copy_program(made, output);
  remove_file(c_path), remove_file(made), remove_file(plain);
  remove_folder(folder);
  if (!ok) stop("Cannot write the file ", output);
}
