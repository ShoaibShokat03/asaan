// asaan build counter.an --android: an app for a real phone, as one .apk file. Part of main.c, only on Windows for now.
// The program becomes libapp.so, made by clang of the NDK. The Java part is the same for all apps, so it is kept after the first time.
// `asaan install android` gets the tools: ndk, jdk, bt (build tools), pf (platforms) and sqlite. With the setting ASAAN_ANDROID they can be in another folder.

extern const char android_runtime_text[], android_extra_text[], android_parallel_text[], android_library_text[], android_values_text[], android_task_text[], android_std_text[], android_library_std_text[], android_style_text[], android_gzip_text[], android_expand_text[], android_zip_text[], android_xml_text[], android_excel_text[], android_word_text[], android_window_text[], android_data_text[], android_java_text[], android_more_text[], android_server_text[], android_phone_text[], android_calls_text[];

typedef struct { const char *clang, *java, *javac, *jar, *keytool, *aapt, *align, *signer, *d8, *platform, *stubs, *sqlite; } AndroidTools;

static const char *android_tool(const char *top, const char *path) {
  const char *full = text_format("%s/%s", top, path);
  if (!file_exists(full)) stop(text_format("This file of the Android tools is missing: %s\n  ", full), "Get the tools again with: " LANG " install android");
  return plain_name(full);
}

static const char *android_top(void) {
  const char *top = setting("ASAAN_ANDROID");
  if (!top) top = android_folder();
  if (!top || !is_full_path(top)) stop("The setting ASAAN_ANDROID must be the folder with the Android tools, like: E:/android-tools", "");
  if (!file_exists(text_format("%s/jdk/bin/java.exe", top))) stop("The tools for Android apps are not on this computer yet. Get them once with: " LANG " install android", "");
  return top;
}

static AndroidTools find_android_tools(void) {
  const char *top = android_top();
  return (AndroidTools){
    .clang = android_tool(top, "ndk/toolchains/llvm/prebuilt/windows-x86_64/bin/clang.exe"),
    .java = android_tool(top, "jdk/bin/java.exe"), .javac = android_tool(top, "jdk/bin/javac.exe"),
    .jar = android_tool(top, "jdk/bin/jar.exe"), .keytool = android_tool(top, "jdk/bin/keytool.exe"),
    .aapt = android_tool(top, "bt/android-14/aapt2.exe"), .align = android_tool(top, "bt/android-14/zipalign.exe"),
    .signer = android_tool(top, "bt/android-14/lib/apksigner.jar"), .d8 = android_tool(top, "bt/android-14/lib/d8.jar"),
    .stubs = android_tool(top, "bt/android-14/core-lambda-stubs.jar"), .platform = android_tool(top, "pf/android-34/android.jar"),
    .sqlite = last_program->uses_db ? android_tool(top, "sqlite/sqlite3.c") : NULL,
  };
}

static void android_run(const char *folder, const char *what, const char **args) {
  bool started = false;
  int result = run_gcc(args, folder, &started);
  if (!started) stop("This Android tool could not start: ", args[0]);
  if (result) stop(text_format("Android: %s did not work. The text above says why. The files are in ", what), folder);
}
#define ANDROID(what, ...) android_run(folder, what, (const char *[]){__VA_ARGS__, NULL})

// What a phone cannot do yet. Found in the C code, so nothing is forgotten.
static void check_android(const char *code) {
  static const struct { const char *call, *name; } missing[] = {
    {"an_message(", "`message`"}, {"an_confirm(", "`confirm`"},
    {"an_image_", "Reading and changing pictures"},
  };
  if (uses_ai) stop("`ai` cannot be used in the app itself, because everybody could take your key out of it. Put it in a `server fn`, so that only your server has the key", "");
  for (size_t i = 0; i < sizeof missing / sizeof *missing; i++)
    if (strstr(code, missing[i].call)) stop(missing[i].name, text_format(" does not work on a real phone yet. It works with: " LANG " run. For now a real phone has: text, heading, button, input, textarea, checkbox, switch, select, list, item, card, icon, image, tabs, divider, row, column, timer and more screens"));
  if (uses_calls && !last_program->app_server) stop("This app calls a `server fn`, so it must know the address of your server. Write it at the top of your file, like: app.server(\"https://myshop.com\")", "");
  if ((uses_web && !last_program->uses_db) || uses_http || uses_sock || uses_ask || uses_args || uses_cache || uses_email || uses_pdf || uses_run || uses_c || uses_login)
    stop("This app uses something that does not work on a real phone yet, such as the internet or other programs", "");
}

// counter.apk gives app.asaan.counter
static const char *android_package(const char *name) {
  Buf b = {0};
  buf_text(&b, "app.asaan.");
  if (!isalpha((unsigned char)*name)) buf_text(&b, "a");
  for (const char *c = name; *c; c++) {
    char letter = isalnum((unsigned char)*c) ? (char)tolower((unsigned char)*c) : '_';
    buf_add(&b, &letter, 1);
  }
  return b.data;
}

static const char *xml_text(const char *s) {
  Buf b = {0};
  for (; *s; s++) {
    if (strchr("&<>\"'\\@?", *s)) buf_format(&b, strchr("\\@?", *s) ? "\\%c" : "&#%d;", *s);
    else buf_add(&b, s, 1);
  }
  return b.data ? b.data : "";
}

// The Java part, ready for the phone.
static const char *android_java(const AndroidTools *t, const char *folder) {
  const char *top = cache_folder(), *java = android_java_text, *more = android_more_text, *extra = android_extra_text, *server = android_server_text, *phone = android_phone_text;
  uint64_t hash = 14695981039346656037u;
  for (const char *c = java; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  for (const char *c = more; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  for (const char *c = extra; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  for (const char *c = server; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  for (const char *c = phone; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  const char *kept = top ? text_format("%s/android-%016llx.dex", top, (unsigned long long)hash) : NULL, *made = text_format("%s/classes.dex", folder);
  if (kept && file_exists(kept) && copy_program(kept, made)) return made;
  make_folder(text_format("%s/java", folder));
  if (!write_texts(text_format("%s/Main.java", folder), &java, 1) || !write_texts(text_format("%s/More.java", folder), &more, 1) || !write_texts(text_format("%s/Extra.java", folder), &extra, 1) || !write_texts(text_format("%s/Server.java", folder), &server, 1) || !write_texts(text_format("%s/Phone.java", folder), &phone, 1)) stop("Cannot write into the folder ", folder);
  ANDROID("the Java part", t->javac, "-nowarn", "-XDsuppressNotes", "-Xlint:-options", "-source", "8", "-target", "8", "-encoding", "UTF-8", "-bootclasspath", text_format("%s;%s", t->platform, t->stubs), "-d", "java", "Main.java", "More.java", "Extra.java", "Server.java", "Phone.java");
  ANDROID("packing the Java part", t->jar, "cf", "java.jar", "-C", "java", ".");
  ANDROID("changing the Java part for Android", t->java, "-cp", t->d8, "com.android.tools.r8.D8", "--release", "--min-api", "26", "--lib", t->platform, "--output", ".", "java.jar");
  if (kept) make_folder(top), copy_program(made, kept);
  return made;
}

// SQLite for the phone. It takes half a minute, so it is made once and kept.
static const char *android_sqlite(const AndroidTools *t, const char *folder) {
  FILE *f = open_file(t->sqlite, "rb");
  uint64_t hash = 14695981039346656037u;
  static char part[65536];
  for (size_t n; f && (n = fread(part, 1, sizeof part, f)) > 0;) for (size_t i = 0; i < n; i++) hash = (hash ^ (unsigned char)part[i]) * 1099511628211u;
  if (f) fclose(f);
  const char *top = cache_folder(), *kept = top ? text_format("%s/android-sqlite-%016llx.o", top, (unsigned long long)hash) : NULL, *made = text_format("%s/sqlite.o", folder);
  if (kept && file_exists(kept) && copy_program(kept, made)) return "sqlite.o";
  printf("Making SQLite for Android. This happens only once\n"), fflush(stdout);
  ANDROID("making SQLite", t->clang, "--target=aarch64-linux-android26", "-O2", "-w", "-fPIC", "-fvisibility=hidden", "-DSQLITE_THREADSAFE=1", "-DSQLITE_OMIT_LOAD_EXTENSION", "-DSQLITE_ENABLE_FTS5", "-DSQLITE_ENABLE_MATH_FUNCTIONS",
          "-DHAVE_USLEEP=1", "-c", "-o", "sqlite.o", t->sqlite);
  if (kept) make_folder(top), copy_program(made, kept);
  return "sqlite.o";
}

#include "android_look.h"

// ---------- The Play Store ----------
// An .aab is a zip with the same things as an .apk, but in the forms that Google wants: https://github.com/google/bundletool

// The key of the person who makes the app, and its password beside it. Made once with: asaan key
static const char *store_key_folder(void) {
  const char *home = setting("USERPROFILE");
  if (!home) stop("The setting USERPROFILE is missing, so there is no place for the key", "");
  return text_format("%s/.asaan/play-store", plain_name(home));
}

static int make_store_key(void) {
  const char *top = android_top(), *folder = store_key_folder(), *key = text_format("%s/key.jks", folder), *file = text_format("%s/password.txt", folder);
  if (file_exists(key)) stop("You already have a key. The Play Store knows your apps by it, so Asaan does not replace it: ", key);
  const char *keytool = android_tool(top, "jdk/bin/keytool.exe");
  unsigned char lot[20];
  char word[41];
  const char *text = word;
  HMODULE m = LoadLibraryW(L"advapi32.dll");
  BOOLEAN(WINAPI *random)(void *, ULONG) = m ? (void *)GetProcAddress(m, "SystemFunction036") : NULL;
  if (!random || !random(lot, sizeof lot)) stop("Windows gives no random numbers for a password", "");
  for (int i = 0; i < 20; i++) snprintf(word + 2 * i, 3, "%02x", lot[i]);
  make_folder(text_format("%s/..", folder)), make_folder(folder);
  if (!write_texts(file, &text, 1)) stop("Cannot write the file ", file);
  ANDROID("making a key", keytool, "-genkeypair", "-keystore", "key.jks", "-storetype", "PKCS12", "-storepass:file", "password.txt", "-alias", "upload", "-keyalg", "RSA", "-keysize", "4096", "-validity", "12000", "-dname", "CN=Asaan app");
  printf("Made your key for the Play Store. It is in this folder:\n  %s\n\n"
         "Copy the whole folder to a safe place, like a USB stick. Without it you cannot send new versions of your apps.\n"
         "Do not give it to anyone, and do not put it on the internet.\n\nNow write: " LANG " build aab\n", folder);
  return 0;
}

// All the files below `place`, which is inside `folder`. With `list` NULL they are deleted, with their folders.
static void bundle_files(const char *folder, const char *place, Buf *list) {
  WIN32_FIND_DATAW found;
  HANDLE h = FindFirstFileW(wide(text_format("%s/%s/*", folder, place)), &found);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    const char *name = narrow(found.cFileName), *inside = text_format("%s/%s", place, name);
    if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
    if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) bundle_files(folder, inside, list);
    else if (list) buf_format(list, "%s\n", inside);
    else remove_file(text_format("%s/%s", folder, inside));
  } while (FindNextFileW(h, &found));
  FindClose(h);
  if (!list) remove_folder(text_format("%s/%s", folder, place));
}

static void bundle_move(const char *folder, const char *from, const char *to) {
  if (!move_folder(text_format("%s/%s", folder, from), text_format("%s/%s", folder, to))) stop(text_format("Cannot move %s in the folder ", from), folder);
}

static void bundle_write(const char *path, const void *data, size_t size) {
  FILE *f = open_file(path, "wb");
  bool ok = f && fwrite(data, 1, size, f) == size;
  if (f) ok = !fclose(f) && ok;
  if (!ok) stop("Cannot write the file ", path);
}

static void make_bundle(const AndroidTools *t, const char *folder, const char *output) {
  const char *top = store_key_folder(), *key = text_format("%s/key.jks", top), *signer = android_tool(android_top(), "jdk/bin/jarsigner.exe");
  make_folder(text_format("%s/base", folder));
  ANDROID("reading the manifest", t->aapt, "link", "--proto-format", "-o", "first.apk", "-I", t->platform, "--manifest", "AndroidManifest.xml", "res.zip");
  android_run(text_format("%s/base", folder), "reading the manifest", (const char *[]){t->jar, "xf", "../first.apk", NULL});
  make_folder(text_format("%s/base/manifest", folder)), make_folder(text_format("%s/base/dex", folder));
  bundle_move(folder, "base/AndroidManifest.xml", "base/manifest/AndroidManifest.xml");
  bundle_move(folder, "classes.dex", "base/dex/classes.dex");
  bundle_move(folder, "lib", "base/lib");
  if (last_program->picture_count) bundle_move(folder, "assets", "base/assets");
  // BundleConfig: written for bundletool 1.18.3; the program stays unpacked in the app, at steps of 16 KB
  // The program for the other cores must be a real file on the phone, so then the 1 before 0x10 is 0: do not leave them inside the app
  unsigned char config[] = {0x0A, 8, 0x12, 6, '1', '.', '1', '8', '.', '3', 0x12, 6, 0x12, 4, 0x08, 1, 0x10, 2};
  if (uses_parallel) config[15] = 0;
  // NativeLibraries: the folder lib/arm64-v8a is for phones with a 64-bit ARM processor
  static const unsigned char native[] = {0x0A, 21, 0x0A, 13, 'l', 'i', 'b', '/', 'a', 'r', 'm', '6', '4', '-', 'v', '8', 'a', 0x12, 4, 0x0A, 2, 0x08, 3};
  bundle_write(text_format("%s/BundleConfig.pb", folder), config, sizeof config);
  bundle_write(text_format("%s/base/native.pb", folder), native, sizeof native);
  Buf list = {0}; // names of files only: Google refuses a zip that also names the folders
  buf_text(&list, "BundleConfig.pb\n");
  bundle_files(folder, "base", &list);
  bundle_write(text_format("%s/files.txt", folder), list.data, list.len);
  ANDROID("packing the app", t->jar, "cMf", "app.aab", "@files.txt");
  ANDROID("signing the app", signer, "-sigalg", "SHA256withRSA", "-digestalg", "SHA-256", "-keystore", key, "-storepass:file", text_format("%s/password.txt", top), "app.aab", "upload");
  if (!copy_program(text_format("%s/app.aab", folder), output)) stop("Cannot write the file ", output);
  bundle_files(folder, "base", NULL);
  static const char *const made[] = {"BundleConfig.pb", "files.txt", "app.aab"};
  for (size_t i = 0; i < sizeof made / sizeof *made; i++) remove_file(text_format("%s/%s", folder, made[i]));
}

static void check_store(void) {
  if (!last_program->app_id) stop("An app in the Play Store needs its own id, and it can never change. Write it at the top of your file, like: app.id(\"com.myshop.app\")", "");
  if (uses_calls && last_program->app_server && !strncmp(last_program->app_server, "http:", 5)) stop("An app in the Play Store needs a safe server. Write https:// in app.server: ", last_program->app_server);
  if (!file_exists(text_format("%s/key.jks", store_key_folder()))) stop("You have no key for the Play Store yet. Make it once with: " LANG " key", "");
}

static const char *made_package; // the name of the app that was made

static void build_android(const char *code, const char *output, bool for_store) {
  AndroidTools tools = find_android_tools(), *t = &tools;
  check_android(code);
  if (for_store) check_store();
  if (for_store && last_program->app_update) stop("An app in the Play Store gets its new versions from there. Leave out app.update(...)", "");
  const char *folder = plain_name(new_temp_folder()), *name = output;
  for (const char *c = output; *c; c++) if (*c == '/' || *c == '\\' || *c == ':') name = c + 1;
  const char *title = text_copy(name, strlen(name) - 4), *package = last_program->app_id ? last_program->app_id : android_package(title);
  made_package = package;
  const char *parts[] = {uses_task ? "" : "#define AN_NO_OWNERS\n", android_runtime_text, android_library_text, android_values_text, android_task_text, android_std_text, android_library_std_text, android_parallel_text, android_style_text, android_gzip_text, android_expand_text, android_zip_text, android_xml_text, android_excel_text, android_word_text, android_data_text, android_window_text, android_calls_text,
                         "\n#define main an_app_main\n", code};
  int count = 0;
  for (int i = 0; i < (int)(sizeof parts / sizeof *parts); i++) {
    if ((parts[i] == android_library_text && !uses_library) || (parts[i] == android_std_text && !uses_std) || (parts[i] == android_library_std_text && !(uses_library && uses_std)) || (parts[i] == android_data_text && !last_program->uses_db) || (parts[i] == android_calls_text && !uses_calls) || (parts[i] == android_parallel_text && !uses_parallel)) continue;
    if (((parts[i] == android_gzip_text || parts[i] == android_expand_text) && !needs_expand()) || (parts[i] == android_zip_text && !needs_zip()) || (parts[i] == android_xml_text && !(uses_excel || uses_word)) || (parts[i] == android_excel_text && !uses_excel) || (parts[i] == android_word_text && !uses_word)) continue;
    parts[count++] = parts[i];
  }
  if (!write_texts(text_format("%s/program.c", folder), parts, count)) stop("Cannot write into the folder ", folder);
  make_folder(text_format("%s/lib", folder)), make_folder(text_format("%s/lib/arm64-v8a", folder));
  ANDROID("making the program", t->clang, "--target=aarch64-linux-android26", "-std=gnu11", "-O2", "-w", "-fsigned-char", "-fbracket-depth=100000", "-fPIC", "-shared", "-s",
          "-Wl,-z,max-page-size=16384", "-Wl,--no-undefined", "-o", "lib/arm64-v8a/libapp.so", "program.c", "-llog", "-lm", "-ldl", last_program->uses_db ? android_sqlite(t, folder) : NULL);
  if (uses_parallel) { // the other cores: a program that only opens the app's own code, and does the work it is given
    static const char *copy = "#include <dlfcn.h>\n#include <string.h>\n#include <unistd.h>\nint main(void) {\n  char path[4096];\n  ssize_t n = readlink(\"/proc/self/exe\", path, 4000);\n  char *end;\n  if (n <= 0) return 127;\n"
      "  path[n] = 0;\n  if (!(end = strrchr(path, '/'))) return 127;\n  strcpy(end, \"/libapp.so\");\n  void *app = dlopen(path, RTLD_NOW);\n  int (*work)(void) = app ? (int (*)(void))dlsym(app, \"an_app_main\") : 0;\n  return work ? work() : 127;\n}\n";
    if (!write_texts(text_format("%s/copy.c", folder), &copy, 1)) stop("Cannot write into the folder ", folder);
    ANDROID("making the program for the other cores", t->clang, "--target=aarch64-linux-android26", "-std=gnu11", "-O2", "-w", "-fPIE", "-pie", "-s", "-Wl,-z,max-page-size=16384", "-o", "lib/arm64-v8a/libcopy.so", "copy.c", "-ldl");
  }
  android_java(t, folder);
  // USE_EXACT_ALARM: reminders come at the minute, and nobody is asked. The Play Store allows it only for alarm clocks and calendars. There the person
  // can allow exact times in the settings of the phone, and until then a reminder can come some minutes later.
  bool notifies = strstr(code, "an_notify(") || strstr(code, "an_remind("), reminds = strstr(code, "an_remind(") != NULL;
  // The camera app of the phone writes the photo into a file of this app, so this app needs no permission. The same for chosen photos.
  const char *camera = strstr(code, "an_camera(") ? text_format("<provider android:name=\"asaan.app.Phone$Photos\" android:authorities=\"%s.photo\" android:exported=\"false\" android:grantUriPermissions=\"true\"/>", package) : "";
  const char *speaks = strstr(code, "an_device_speak(") ? "<queries><intent><action android:name=\"android.intent.action.TTS_SERVICE\"/></intent></queries>\n" : "";
  const char *hardware = text_format("%s%s%s%s", strstr(code, "an_device_buzz(") ? "<uses-permission android:name=\"android.permission.VIBRATE\"/>\n" : "",
    strstr(code, "an_device_unlock(") ? "<uses-permission android:name=\"android.permission.USE_BIOMETRIC\"/>\n" : "",
    strstr(code, "an_device_place(") ? "<uses-permission android:name=\"android.permission.ACCESS_COARSE_LOCATION\"/>\n<uses-permission android:name=\"android.permission.ACCESS_FINE_LOCATION\"/>\n<uses-feature android:name=\"android.hardware.location\" android:required=\"false\"/>\n<uses-feature android:name=\"android.hardware.location.gps\" android:required=\"false\"/>\n" : "",
    uses_steps ? "<uses-permission android:name=\"android.permission.ACTIVITY_RECOGNITION\"/>\n" : "");
  const char *may = text_format("%s%s%s%s%s%s", speaks, hardware, strstr(code, "an_record(") ? "<uses-permission android:name=\"android.permission.RECORD_AUDIO\"/>\n<uses-feature android:name=\"android.hardware.microphone\" android:required=\"false\"/>\n" : "", uses_calls || uses_update || uses_parallel ? "<uses-permission android:name=\"android.permission.INTERNET\"/>\n" : "", notifies ? "<uses-permission android:name=\"android.permission.POST_NOTIFICATIONS\"/>\n" : "",
    reminds && for_store ? "<uses-permission android:name=\"android.permission.RECEIVE_BOOT_COMPLETED\"/>\n<uses-permission android:name=\"android.permission.SCHEDULE_EXACT_ALARM\"/>\n" : reminds ? "<uses-permission android:name=\"android.permission.RECEIVE_BOOT_COMPLETED\"/>\n<uses-permission android:name=\"android.permission.SCHEDULE_EXACT_ALARM\" android:maxSdkVersion=\"32\"/>\n<uses-permission android:name=\"android.permission.USE_EXACT_ALARM\"/>\n" : "");
  // Starts again after the phone was off, after an update of the app, and when its owner allows exact times.
  const char *later = reminds ? "<receiver android:name=\"asaan.app.Main$Later\" android:exported=\"false\"><intent-filter><action android:name=\"android.intent.action.BOOT_COMPLETED\"/><action android:name=\"android.intent.action.MY_PACKAGE_REPLACED\"/>"
    "<action android:name=\"android.intent.action.TIME_SET\"/><action android:name=\"android.app.action.SCHEDULE_EXACT_ALARM_PERMISSION_STATE_CHANGED\"/></intent-filter></receiver>" : "";
  if (last_program->phone_job_count) {
    later = text_format("%s<service android:name=\"asaan.app.Main$Work\" android:exported=\"true\" android:permission=\"android.permission.BIND_JOB_SERVICE\"/>", later);
    if (!reminds) may = text_format("%s<uses-permission android:name=\"android.permission.RECEIVE_BOOT_COMPLETED\"/>\n", may);
  }
  const char *manifest = text_format(
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" package=\"%s\" android:versionCode=\"%d\" android:versionName=\"%s\">\n"
    "<uses-sdk android:minSdkVersion=\"26\" android:targetSdkVersion=\"36\"/>\n%s"
    "<application android:label=\"%s\" android:icon=\"@mipmap/icon\" android:theme=\"@style/App\" android:allowBackup=\"false\" android:supportsRtl=\"true\" android:enableOnBackInvokedCallback=\"false\"%s%s>\n"
    "<activity android:name=\"asaan.app.Main\" android:exported=\"true\" android:launchMode=\"singleTask\" android:windowSoftInputMode=\"adjustResize\" android:configChanges=\"orientation|screenSize|smallestScreenSize|screenLayout|uiMode|keyboard|keyboardHidden|navigation\">\n"
    "<intent-filter><action android:name=\"android.intent.action.MAIN\"/><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>%s</activity>%s%s</application></manifest>\n",
    package, android_number(), xml_text(app_number()), may, xml_text(last_program->app_title ? last_program->app_title : title), uses_calls && !strncmp(last_program->app_server, "http:", 5) ? " android:usesCleartextTraffic=\"true\"" : "", uses_parallel ? " android:extractNativeLibs=\"true\"" : "", last_program->takes_shared ? "<intent-filter><action android:name=\"android.intent.action.SEND\"/><category android:name=\"android.intent.category.DEFAULT\"/><data android:mimeType=\"text/plain\"/></intent-filter>" : "", later, camera);
  if (!write_texts(text_format("%s/AndroidManifest.xml", folder), &manifest, 1)) stop("Cannot write into the folder ", folder);
  write_android_look(folder, last_program->app_title ? last_program->app_title : title);
  ANDROID("reading the icon", t->aapt, "compile", "--dir", "res", "-o", "res.zip");
  if (for_store) make_bundle(t, folder, output);
  else {
    ANDROID("reading the manifest", t->aapt, "link", "-o", "first.apk", "-I", t->platform, "--manifest", "AndroidManifest.xml", "res.zip");
    if (last_program->picture_count) ANDROID("packing the pictures and sounds", t->jar, "uf", "first.apk", "assets");
    ANDROID("packing the app", t->jar, "uf", "first.apk", "classes.dex", "lib/arm64-v8a/libapp.so", uses_parallel ? "lib/arm64-v8a/libcopy.so" : NULL);
    ANDROID("packing the app", t->align, "-f", "4", "first.apk", "app.apk");
    // The same key each time, or the phone refuses the next version of the app. It is only for trying apps, not for a shop.
    const char *home = setting("USERPROFILE"), *own = text_format("%s/.asaan", home ? home : folder), *key = text_format("%s/android-test.keystore", own);
    make_folder(own);
    if (!file_exists(key))
      ANDROID("making a key", t->keytool, "-genkeypair", "-keystore", key, "-storepass", "android", "-keypass", "android", "-alias", "asaan", "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=Asaan test");
    ANDROID("signing the app", t->java, "-jar", t->signer, "sign", "--ks", key, "--ks-pass", "pass:android", "--ks-key-alias", "asaan", "app.apk");
    if (!copy_program(text_format("%s/app.apk", folder), output)) stop("Cannot write the file ", output);
  }
  static const char *const made[] = {"program.c", "sqlite.o", "Main.java", "More.java", "Extra.java", "Server.java", "Phone.java", "java.jar", "classes.dex", "AndroidManifest.xml", "first.apk", "app.apk", "app.apk.idsig", "lib/arm64-v8a/libapp.so", "lib/arm64-v8a/libcopy.so", "copy.c"};
  for (size_t i = 0; i < sizeof made / sizeof *made; i++) remove_file(text_format("%s/%s", folder, made[i]));
  remove_android_look(folder);
  remove_folder(text_format("%s/lib/arm64-v8a", folder)), remove_folder(text_format("%s/lib", folder));
  if (for_store) printf("Made %s for the Play Store: %s, version %s. Send it at https://play.google.com/console\nFor the next version, write a higher number in app.version\n", output, package, app_number());
  else printf("Made %s, for phones with Android 8 or newer. Its name on the phone is %s\n", output, package);
}
