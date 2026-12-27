// asaan install android: gets the tools for phone apps, and puts them where `asaan build apk` finds them. Part of tools.c.
// The packages of Google and Java are big zips, but Asaan needs only some files in them. A zip has its list at the end, so
// first the list is read, and then only the parts with those files. What comes is checked with a SHA-256 that is written here.

typedef struct {
  const char *folder, *what, *url;
  size_t size; // of the whole zip
  const char *sha256; // of the names, sizes and contents of all files that are taken
} AndroidPart;

// To take a newer version: change the address and the size, and run it. It says which sha256 came. Compare it with the one of the maker.
static const AndroidPart android_parts[] = {
  {"sqlite", "SQLite, for tables", "https://sqlite.org/2026/sqlite-amalgamation-3550000.zip", 3076745,
   "a68f9dd324aa0b6f6fc2b3381e30b5699205675ff1c840b86c73d0c1c6b956c7"},
  {"pf/android-34", "the Android platform", "https://dl.google.com/android/repository/platform-34-ext7_r03.zip", 63180081,
   "cc4c2d4544bcfd25e465c887e17f0fd5d08f64ec82069147513113c74bb27a09"},
  {"bt/android-14", "the Android build tools", "https://dl.google.com/android/repository/build-tools_r34-windows.zip", 58253258,
   "3e93555d65b0e68894ae76f4fd064c79d33b94a7514306c80980868ca4b63996"},
  {"ndk", "the C compiler for Android", "https://dl.google.com/android/repository/android-ndk-r28c-windows.zip", 748118221,
   "c8cdb750da9c4f9f09dd5d1d681574f53aa6d6dfa1b8d38a04e7e0c531231727"},
  {"jdk", "Java", "https://github.com/adoptium/temurin17-binaries/releases/download/jdk-17.0.21.1%2B2/OpenJDK17U-jdk_x64_windows_hotspot_17.0.21.1_2.zip", 191150540,
   "40a64c9d646653a8de81443b4ea86a05edba4c6b771dec4514c04f9c3d55f865"},
};

const char *android_folder(void) {
  const char *top = cache_folder();
  return top ? text_format("%s/android", top) : NULL;
}

#ifdef _WIN32

static bool starts(const char *text, const char *with) { return !strncmp(text, with, strlen(with)); }
static bool ends(const char *text, const char *with) { return strlen(text) >= strlen(with) && !strcmp(text + strlen(text) - strlen(with), with); }

static bool is_one_of(const char *name, const char *const *list, size_t count) {
  for (size_t i = 0; i < count; i++) if (!strcmp(name, list[i])) return true;
  return false;
}

// Is this file of the package needed? `name` is without the first folder.
static bool is_needed(const char *folder, const char *name) {
  static const char *const tools[] = {"aapt2.exe", "zipalign.exe", "libwinpthread-1.dll", "lib/apksigner.jar", "lib/d8.jar", "core-lambda-stubs.jar", "NOTICE.txt"};
  static const char *const notes[] = {"NOTICE", "NOTICE.toolchain", "source.properties"};
  static const char *const other_phones[] = {"/arm-linux", "/i686", "/x86_64", "/riscv64", "/c++/"};
  const char *llvm = "toolchains/llvm/prebuilt/windows-x86_64/";
  if (!strcmp(folder, "sqlite")) return !strcmp(name, "sqlite3.c");
  if (starts(folder, "pf")) return !strcmp(name, "android.jar");
  if (starts(folder, "bt")) return is_one_of(name, tools, sizeof tools / sizeof *tools);
  if (!strcmp(folder, "jdk")) return !starts(name, "jmods/") && strcmp(name, "lib/src.zip");
  if (is_one_of(name, notes, sizeof notes / sizeof *notes)) return true;
  if (!starts(name, llvm)) return false;
  name += strlen(llvm);
  if (starts(name, "bin/")) return !strcmp(name, "bin/clang.exe") || !strcmp(name, "bin/ld.lld.exe") || (ends(name, ".dll") && !strstr(name, "lldb"));
  if (starts(name, "lib/clang/")) return strstr(name, "/include/") || ends(name, "builtins-aarch64-android.a") || ends(name, "aarch64/libunwind.a") || ends(name, "aarch64/libatomic.a");
  if (starts(name, "sysroot/usr/include/")) {
    for (size_t i = 0; i < sizeof other_phones / sizeof *other_phones; i++) if (strstr(name, other_phones[i])) return false;
    return true;
  }
  return starts(name, "sysroot/usr/lib/aarch64-linux-android/26/");
}

typedef struct { const char *name; size_t at, end, packed, size; uint32_t crc; int method; bool taken; } ZipFile;

static uint32_t zip_number(const unsigned char *p, int bytes) {
  uint32_t value = 0;
  for (int i = 0; i < bytes; i++) value |= (uint32_t)p[i] << (8 * i);
  return value;
}

static _Noreturn void stop_install(const AndroidPart *part, const char *why) {
  putchar('\n');
  stop(text_format("Could not get %s: %s", part->what, why), "\n  Run the same command again: what is ready stays ready");
}

// One piece of the zip into `into`. A bad connection gets some more chances.
static void get_piece(const AndroidPart *part, size_t from, size_t count, unsigned char *into) {
  const char *test = test_server(), *problem = NULL, *url = part->url;
  if (test && starts(test, "http://127.0.0.1:") && strspn(test + 17, "0123456789") == strlen(test + 17)) url = text_format("%s/%s", test, url + 8);
  download_part = text_format("Range: bytes=%zu-%zu", from, from + count - 1);
  for (int i = 0; i < 5; i++) {
    unsigned char *data;
    size_t len;
    int status;
    if (i) Sleep(2000u * (unsigned)i);
    problem = download(url, count, &data, &len, &status);
    if (!problem && status != 206) problem = text_format("the server answers with %d", status);
    if (!problem && len != count) problem = "the connection stopped in the middle";
    if (!problem) memcpy(into, data, count);
    free(data);
    if (!problem) break;
  }
  download_part = NULL;
  if (problem) stop_install(part, problem);
}

static int by_place(const void *a, const void *b) {
  const ZipFile *x = a, *y = b;
  return x->at < y->at ? -1 : x->at > y->at;
}

static ZipFile *read_zip_list(const AndroidPart *part, int *count) {
  static unsigned char last[66000];
  size_t n = part->size < sizeof last ? part->size : sizeof last, end = n - 22;
  get_piece(part, part->size - n, n, last);
  while (end && zip_number(last + end, 4) != 0x06054B50) end--;
  size_t size = zip_number(last + end + 12, 4), at = zip_number(last + end + 16, 4);
  int cap = *count = 0;
  ZipFile *entries = NULL;
  if (!end || size > 16u << 20 || at > part->size || size > part->size - at) stop_install(part, "its list of files cannot be read");
  unsigned char *list = mem(size + 46);
  get_piece(part, at, size, list);
  for (size_t p = 0; p + 46 <= size && zip_number(list + p, 4) == 0x02014B50;) {
    size_t length = zip_number(list + p + 28, 2), next = p + 46 + length + zip_number(list + p + 30, 2) + zip_number(list + p + 32, 2);
    if (next > size) stop_install(part, "its list of files cannot be read");
    const char *full = text_copy((const char *)list + p + 46, length), *name = strchr(full, '/');
    ZipFile f = {.name = name ? name + 1 : full, .at = zip_number(list + p + 42, 4), .packed = zip_number(list + p + 20, 4), .size = zip_number(list + p + 24, 4),
                 .crc = zip_number(list + p + 16, 4), .method = (int)zip_number(list + p + 10, 2)};
    f.taken = name && *f.name && !ends(f.name, "/") && is_needed(part->folder, f.name);
    // never a name that leads out of the folder
    if (f.taken && (f.at >= at || f.size > 512u << 20 || strstr(f.name, "..") || strpbrk(f.name, "\\:") || strstr(f.name, "//") || *f.name == '/')) stop_install(part, "a file in it has an unusual name or size");
    LIST_ADD(entries, *count, cap, f);
    p = next;
  }
  if (*count) qsort(entries, (size_t)*count, sizeof *entries, by_place);
  for (int i = 0; i < *count; i++) entries[i].end = i + 1 < *count ? entries[i + 1].at : at;
  return entries;
}

// `in` has the file with its own small head before it
static void write_zip_file(const AndroidPart *part, const char *folder, const ZipFile *f, const unsigned char *in, Sha *sha) {
  size_t len = f->end - f->at, head = len < 30 ? len : 30 + zip_number(in + 26, 2) + zip_number(in + 28, 2);
  if (len < 30 || zip_number(in, 4) != 0x04034B50 || head > len || f->packed > len - head) stop_install(part, "a file in it is damaged");
  const unsigned char *data = in + head;
  unsigned char *out = NULL;
  if (f->method == 8 && f->size) {
    Unzip u = {.in = data, .len = f->packed, .most = f->size, .room = f->size, .out = malloc(f->size)};
    if (!u.out) stop_install(part, "the computer is out of memory");
    if (!inflate_all(&u) || u.size != f->size) stop_install(part, u.problem ? u.problem : "a file in it is damaged");
    data = out = u.out;
  } else if (f->method != 8 && (f->method || f->packed != f->size)) stop_install(part, "a file in it is packed in an unknown way");
  if (crc_of(data, f->size) != f->crc) stop_install(part, "a file in it is damaged");
  const char *path = text_format("%s/%s", folder, f->name), *size = text_format("%zu", f->size);
  for (const char *c = path + strlen(folder) + 1; (c = strchr(c, '/')); c++) make_folder(text_copy(path, (size_t)(c - path)));
  FILE *file = open_file(path, "wb");
  bool ok = file && (!f->size || fwrite(data, 1, f->size, file) == f->size);
  if (file) ok = !fclose(file) && ok;
  if (!ok) stop_install(part, text_format("the file %s cannot be written. Is the disk full?", path));
  sha_add(sha, f->name, strlen(f->name) + 1), sha_add(sha, size, strlen(size) + 1), sha_add(sha, data, f->size);
  free(out);
}

enum { PIECE = 4 << 20, RUN = 24 << 20, GAP = 256 << 10 };

static void install_part(const AndroidPart *part, const char *top) {
  const char *folder = text_format("%s/%s", top, part->folder), *mark = text_format("%s/asaan.txt", folder), *fresh = text_format("%s/new", top);
  unsigned char old[65] = {0};
  if (read_start(mark, old, 64) == 64 && !strcmp((const char *)old, part->sha256)) { printf("Ready: %s\n", part->what); return; }
  int count;
  bool screen = _isatty(1);
  Sha sha = {0};
  size_t all = 0, done = 0;
  printf("Getting %s", part->what), fflush(stdout);
  ZipFile *entries = read_zip_list(part, &count);
  for (int i = 0; i < count; i++) if (entries[i].taken) all += entries[i].end - entries[i].at;
  if (!all) stop_install(part, "the files that Asaan needs are not in it");
  if (!screen) printf(" (%zu MB)\n", (all >> 20) + 1), fflush(stdout);
  if (!remove_tree(fresh)) stop("This folder cannot be emptied: ", fresh);
  make_folder(fresh);
  for (int i = 0; i < count;) {
    if (!entries[i].taken) { i++; continue; }
    int last = i; // files that are near each other come together
    for (int k = i + 1; k < count && entries[k].at - entries[last].end <= GAP && entries[k].end - entries[i].at <= RUN; k++) if (entries[k].taken) last = k;
    size_t from = entries[i].at, size = entries[last].end - from;
    unsigned char *data = malloc(size);
    if (!data) stop_install(part, "the computer is out of memory");
    for (size_t at = 0; at < size; at += PIECE) {
      get_piece(part, from + at, size - at < PIECE ? size - at : PIECE, data + at);
      size_t now = done + (at + PIECE < size ? at + PIECE : size);
      if (screen) printf("\rGetting %s: %zu of %zu MB ", part->what, (now < all ? now : all) >> 20, (all >> 20) + 1), fflush(stdout);
    }
    for (int k = i; k <= last; k++) {
      if (!entries[k].taken) continue;
      write_zip_file(part, fresh, &entries[k], data + (entries[k].at - from), &sha);
      done += entries[k].end - entries[k].at;
    }
    free(data);
    i = last + 1;
  }
  const char *found = sha_text(&sha);
  if (strcmp(found, part->sha256)) {
    remove_tree(fresh);
    stop_install(part, text_format("the files are not the right ones, so they were deleted\n  expected: %s\n  found:    %s", part->sha256, found));
  }
  FILE *f = open_file(text_format("%s/asaan.txt", fresh), "wb");
  bool ok = f && fputs(found, f) >= 0;
  if (f) ok = !fclose(f) && ok;
  for (const char *c = folder + strlen(top) + 1; (c = strchr(c, '/')); c++) make_folder(text_copy(folder, (size_t)(c - folder)));
  if (ok) ok = remove_tree(folder);
  for (int i = 0; ok && i < 10; i++) if (move_place(fresh, folder)) { printf("%sReady: %s%s\n", screen ? "\r" : "", part->what, screen ? "                              " : ""); return; }
  stop_install(part, text_format("the folder %s cannot be made. Close the programs that use it", folder));
}

static bool person_agrees(void) {
  char answer[20] = "";
  printf("Do you agree? Write yes or no: "), fflush(stdout);
  if (!fgets(answer, sizeof answer, stdin)) return false;
  answer[strcspn(answer, "\r\n ")] = 0;
  return !_stricmp(answer, "yes") || !_stricmp(answer, "y");
}

static int install_android(bool agreed) {
  const char *top = android_folder(), *other = getenv("ASAAN_ANDROID");
  if (!top) stop("The setting LOCALAPPDATA is missing, so there is no place for the tools", "");
  puts("This gets the tools to make Android apps: about 180 MB to download, and 460 MB on the disk.\n"
       "They come from Google, from Adoptium (Java) and from sqlite.org.\n\n"
       "The tools of Google have a license. Read it here: https://developer.android.com/studio/terms");
  if (!agreed && !person_agrees()) stop("Nothing was changed. The tools can only be used when you agree to the license", "");
  putchar('\n');
  make_folder(cache_folder()), make_folder(top);
  ULARGE_INTEGER room;
  if (GetDiskFreeSpaceExW(wide(top), &room, NULL, NULL) && room.QuadPart < 700ull << 20) stop("The disk is too full. The tools need 700 MB of free space on the disk with this folder: ", top);
  for (size_t i = 0; i < sizeof android_parts / sizeof *android_parts; i++) install_part(&android_parts[i], top);
  printf("\nAll the tools are ready. Now you can write: " LANG " build apk\nThey are in %s\n", top);
  if (other) printf("The setting ASAAN_ANDROID is %s, so Asaan uses the tools there. Remove the setting to use the new ones.\n", other);
  return 0;
}

#else
static int install_android(bool agreed) { (void)agreed; stop("Android apps can only be made on Windows for now", ""); }
#endif
