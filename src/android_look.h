// The icon and the first picture of an app for Android, with app.icon("logo.png") and app.color("#0a5c4c"). Part of main.c.
// Android cuts each icon into the shape of the phone. So there is a layer behind it, and the logo stands in the middle of 108
// by 108, of which the inner 72 can be seen.

#define LOOK_SIZE 432 // 108 at four times the size

static bool draw_android_icon(const char *picture, const char *letter, int brand, const char *output, int *behind) {
  HMODULE m = LoadLibraryW(L"gdiplus.dll");
  if (!m) return false;
#define GDIP(name, ...) int (WINAPI *name)(__VA_ARGS__) = (void *)GetProcAddress(m, #name); if (!name) return false
  GDIP(GdiplusStartup, ULONG_PTR *, const void *, void *);
  GDIP(GdipCreateBitmapFromFile, const wchar_t *, void **);
  GDIP(GdipCreateBitmapFromScan0, INT, INT, INT, INT, BYTE *, void **);
  GDIP(GdipGetImageWidth, void *, UINT *);
  GDIP(GdipGetImageHeight, void *, UINT *);
  GDIP(GdipGetImageGraphicsContext, void *, void **);
  GDIP(GdipSetInterpolationMode, void *, int);
  GDIP(GdipSetPixelOffsetMode, void *, int);
  GDIP(GdipSetTextRenderingHint, void *, int);
  GDIP(GdipDrawImageRectI, void *, void *, INT, INT, INT, INT);
  GDIP(GdipBitmapGetPixel, void *, INT, INT, UINT *);
  GDIP(GdipCreateFontFamilyFromName, const wchar_t *, void *, void **);
  GDIP(GdipCreateFont, void *, float, INT, INT, void **);
  GDIP(GdipCreateSolidFill, UINT, void **);
  GDIP(GdipCreateStringFormat, INT, WORD, void **);
  GDIP(GdipSetStringFormatAlign, void *, INT);
  GDIP(GdipSetStringFormatLineAlign, void *, INT);
  GDIP(GdipDrawString, void *, const wchar_t *, INT, void *, const float *, void *, void *);
  GDIP(GdipDeleteGraphics, void *);
  GDIP(GdipDisposeImage, void *);
  GDIP(GdipSaveImageToFile, void *, const wchar_t *, const GUID *, void *);
#undef GDIP
  static ULONG_PTR token;
  static const GUID png = {0x557CF406, 0x1A04, 0x11D3, {0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E}};
  struct { UINT32 version; void *debug; BOOL no_thread, no_codecs; } start = {1, NULL, FALSE, FALSE};
  if (!token && GdiplusStartup(&token, &start, NULL)) return false;
  void *made = NULL, *pen = NULL;
  if (GdipCreateBitmapFromScan0(LOOK_SIZE, LOOK_SIZE, 0, 0x26200A, NULL, &made) || GdipGetImageGraphicsContext(made, &pen)) return false;
  GdipSetInterpolationMode(pen, 7), GdipSetPixelOffsetMode(pen, 2), GdipSetTextRenderingHint(pen, 4);
  bool ok = true;
  if (picture) {
    void *logo = NULL;
    UINT w = 0, h = 0;
    if (GdipCreateBitmapFromFile(wide(picture), &logo) || GdipGetImageWidth(logo, &w) || GdipGetImageHeight(logo, &h) || !w || !h) return false;
    // A logo with something in all its corners is a finished square: it fills the icon, and its color goes on behind it.
    UINT corner[4] = {0}, sum = 0, seen = 0;
    GdipBitmapGetPixel(logo, 0, 0, &corner[0]), GdipBitmapGetPixel(logo, (INT)w - 1, 0, &corner[1]), GdipBitmapGetPixel(logo, 0, (INT)h - 1, &corner[2]), GdipBitmapGetPixel(logo, (INT)w - 1, (INT)h - 1, &corner[3]);
    bool full = true;
    for (int i = 0; i < 4; i++) full &= corner[i] >> 24 > 250;
    for (int y = 0; y < 32 && !full; y++)
      for (int x = 0; x < 32; x++) {
        UINT c = 0;
        GdipBitmapGetPixel(logo, (INT)((x * 2 + 1) * w / 64), (INT)((y * 2 + 1) * h / 64), &c);
        if (c >> 24 > 128) sum += ((c >> 16 & 255) * 2 + (c >> 8 & 255) * 5 + (c & 255)) / 8, seen++;
      }
    *behind = full ? (int)(corner[0] & 0xFFFFFF) : seen && sum / seen > 200 ? brand : 0xFFFFFF; // a white logo needs a color
    int most = full ? LOOK_SIZE * 72 / 108 : LOOK_SIZE * 62 / 108, large = (int)(w > h ? w : h), pw = (int)((long long)w * most / large), ph = (int)((long long)h * most / large);
    ok = !GdipDrawImageRectI(pen, logo, (LOOK_SIZE - pw) / 2, (LOOK_SIZE - ph) / 2, pw, ph);
    GdipDisposeImage(logo);
  } else { // without a logo: the first letter of the name
    void *family = NULL, *font = NULL, *brush = NULL, *format = NULL;
    const float box[] = {0, 0, LOOK_SIZE, LOOK_SIZE * 1.02f};
    const wchar_t *w = wide(letter);
    wchar_t one[3] = {w[0], w[0] >= 0xD800 && w[0] < 0xDC00 ? w[1] : 0};
    CharUpperW(one);
    *behind = brand;
    bool light = (brand >> 16 & 255) * 2 + (brand >> 8 & 255) * 5 + (brand & 255) > 8 * 150;
    ok = !GdipCreateFontFamilyFromName(L"Segoe UI Semibold", NULL, &family) && !GdipCreateFont(family, LOOK_SIZE * 0.42f, 0, 2, &font) && !GdipCreateSolidFill(light ? 0xFF14191A : 0xFFFFFFFF, &brush)
      && !GdipCreateStringFormat(0, 0, &format) && !GdipSetStringFormatAlign(format, 1) && !GdipSetStringFormatLineAlign(format, 1) && !GdipDrawString(pen, one, -1, font, box, format, brush);
  }
  GdipDeleteGraphics(pen);
  ok = ok && !GdipSaveImageToFile(made, wide(output), &png, NULL);
  GdipDisposeImage(made);
  return ok;
}

static const char *const look_folders[] = {"res/drawable-nodpi", "res/drawable", "res/mipmap-anydpi-v26", "res/values", "res/values-night", "res/values-v31", "res/values-night-v31", "res", "assets"};
static const char *const look_files[] = {"res/drawable-nodpi/logo.png", "res/drawable/splash.xml", "res/mipmap-anydpi-v26/icon.xml", "res/values/app.xml", "res/values-night/app.xml", "res/values-v31/app.xml", "res/values-night-v31/app.xml", "res/drawable/bell.xml", "res.zip"};

static void android_text(const char *folder, const char *name, const char *text) {
  if (!write_texts(text_format("%s/%s", folder, name), &text, 1)) stop("Cannot write into the folder ", folder);
}

// The files of the icon, the first picture and the pictures of the program.
static void write_android_look(const char *folder, const char *title) {
  const Program *p = last_program;
  int brand = p->app_color ? color_number(p->app_color) : 0x0A5C4C, behind = brand;
  for (int i = (int)(sizeof look_folders / sizeof *look_folders) - 1; i >= 0; i--) make_folder(text_format("%s/%s", folder, look_folders[i]));
  if (!draw_android_icon(p->app_icon ? text_format("%s%s", main_folder, p->app_icon) : NULL, title, brand, text_format("%s/res/drawable-nodpi/logo.png", folder), &behind))
    stop("Windows cannot read this picture for the icon: ", p->app_icon ? p->app_icon : "the first letter");
  android_text(folder, "res/mipmap-anydpi-v26/icon.xml", "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\"><background android:drawable=\"@color/behind\"/><foreground android:drawable=\"@drawable/logo\"/></adaptive-icon>\n");
  // Android 12 and newer show the icon while the app starts. For older ones: the same as a picture.
  android_text(folder, "res/drawable/splash.xml", "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<layer-list xmlns:android=\"http://schemas.android.com/apk/res/android\"><item android:drawable=\"@color/brand\"/>"
    "<item android:width=\"192dp\" android:height=\"192dp\" android:gravity=\"center\"><shape android:shape=\"oval\"><solid android:color=\"@color/behind\"/><size android:width=\"128dp\" android:height=\"128dp\"/></shape></item>"
    "<item android:width=\"192dp\" android:height=\"192dp\" android:gravity=\"center\" android:drawable=\"@drawable/logo\"/></layer-list>\n");
  // The small sign of a notification. Android uses only its shape.
  android_text(folder, "res/drawable/bell.xml", "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<vector xmlns:android=\"http://schemas.android.com/apk/res/android\" android:width=\"24dp\" android:height=\"24dp\" android:viewportWidth=\"24\" android:viewportHeight=\"24\">"
    "<path android:pathData=\"M6,16V11a6,6 0,0 1,12 0v5l2,2H4zM10,21h4\" android:strokeColor=\"#ffffff\" android:strokeWidth=\"2\" android:strokeLineCap=\"round\" android:strokeLineJoin=\"round\"/></vector>\n");
  for (int i = 0; i < 4; i++) {
    bool night = i % 2, new_one = i > 1;
    android_text(folder, look_files[3 + i], text_format("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<resources>%s<style name=\"App\" parent=\"@android:style/Theme.DeviceDefault%s.NoActionBar\"><item name=\"android:windowBackground\">@drawable/splash</item>%s</style></resources>\n",
      i ? "" : text_format("<color name=\"brand\">#%06x</color><color name=\"behind\">#%06x</color>", brand, behind), night ? "" : ".Light",
      new_one ? "<item name=\"android:windowSplashScreenBackground\">@color/brand</item><item name=\"android:windowSplashScreenIconBackgroundColor\">@color/behind</item><item name=\"android:windowSplashScreenAnimatedIcon\">@drawable/logo</item>" : ""));
  }
  for (int i = 0; i < p->picture_count; i++)
    if (!copy_program(text_format("%s%s", main_folder, p->pictures[i]), text_format("%s/assets/%d", folder, i))) stop("Cannot read this file for the app: ", p->pictures[i]);
}

static void remove_android_look(const char *folder) {
  for (size_t i = 0; i < sizeof look_files / sizeof *look_files; i++) remove_file(text_format("%s/%s", folder, look_files[i]));
  for (int i = 0; i < last_program->picture_count; i++) remove_file(text_format("%s/assets/%d", folder, i));
  for (size_t i = 0; i < sizeof look_folders / sizeof *look_folders; i++) remove_folder(text_format("%s/%s", folder, look_folders[i]));
}

// 1.2.3 is 10203: a phone installs only a number that is not lower than before.
static int android_number(void) {
  int v[4] = {0};
  sscanf(app_number(), "%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3]);
  int n = (v[0] > 20000 ? 20000 : v[0]) * 10000 + (v[1] > 99 ? 99 : v[1]) * 100 + (v[2] > 99 ? 99 : v[2]);
  return n < 1 ? 1 : n;
}
