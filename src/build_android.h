// asaan build counter.an --android: an app for a real phone, as one .apk file. Part of main.c, only on Windows for now.
// The program becomes libapp.so, made by clang of the NDK. The Java part is the same for all apps, so it is kept after the first time.
// The tools are in the folder of the setting ASAAN_ANDROID: ndk, jdk, bt (build tools) and pf (platforms).

extern const char android_runtime_text[], android_library_text[], android_values_text[], android_task_text[], android_std_text[], android_library_std_text[], android_style_text[], android_window_text[], android_data_text[], android_java_text[];

typedef struct { const char *clang, *java, *javac, *jar, *keytool, *aapt, *align, *signer, *d8, *platform, *stubs, *sqlite; } AndroidTools;

static const char *android_tool(const char *top, const char *path) {
  const char *full = text_format("%s/%s", top, path);
  if (!file_exists(full)) stop("This file of the Android tools is missing: ", full);
  return plain_name(full);
}

static AndroidTools find_android_tools(void) {
  const char *top = setting("ASAAN_ANDROID");
  if (!top || !is_full_path(top)) stop("To make an Android app, the setting ASAAN_ANDROID must be the folder with the Android tools, like: E:/android-tools", "");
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
  for (size_t i = 0; i < sizeof missing / sizeof *missing; i++)
    if (strstr(code, missing[i].call)) stop(missing[i].name, text_format(" does not work on a real phone yet. It works with: " LANG " run. For now a real phone has: text, heading, button, input, textarea, checkbox, switch, select, list, item, card, icon, image, tabs, divider, row, column, timer and more screens"));
  if ((uses_web && !last_program->uses_db) || uses_http || uses_sock || uses_ask || uses_args || uses_cache || uses_email || uses_pdf || uses_run || uses_parallel || uses_c || uses_login)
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
  const char *top = cache_folder(), *java = android_java_text;
  uint64_t hash = 14695981039346656037u;
  for (const char *c = java; *c; c++) hash = (hash ^ (unsigned char)*c) * 1099511628211u;
  const char *kept = top ? text_format("%s/android-%016llx.dex", top, (unsigned long long)hash) : NULL, *made = text_format("%s/classes.dex", folder);
  if (kept && file_exists(kept) && copy_program(kept, made)) return made;
  make_folder(text_format("%s/java", folder));
  if (!write_texts(text_format("%s/Main.java", folder), &java, 1)) stop("Cannot write into the folder ", folder);
  ANDROID("the Java part", t->javac, "-nowarn", "-XDsuppressNotes", "-Xlint:-options", "-source", "8", "-target", "8", "-encoding", "UTF-8", "-bootclasspath", text_format("%s;%s", t->platform, t->stubs), "-d", "java", "Main.java");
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

static void build_android(const char *code, const char *output) {
  AndroidTools tools = find_android_tools(), *t = &tools;
  check_android(code);
  const char *folder = plain_name(new_temp_folder()), *name = output;
  for (const char *c = output; *c; c++) if (*c == '/' || *c == '\\' || *c == ':') name = c + 1;
  const char *title = text_copy(name, strlen(name) - 4), *package = android_package(title);
  const char *parts[] = {uses_task ? "" : "#define AN_NO_OWNERS\n", android_runtime_text, android_library_text, android_values_text, android_task_text, android_std_text, android_library_std_text, android_style_text, android_data_text, android_window_text,
                         "\n#define main an_app_main\n", code};
  int count = 0;
  for (int i = 0; i < (int)(sizeof parts / sizeof *parts); i++) {
    if ((parts[i] == android_library_text && !uses_library) || (parts[i] == android_std_text && !uses_std) || (parts[i] == android_library_std_text && !(uses_library && uses_std)) || (parts[i] == android_data_text && !last_program->uses_db)) continue;
    parts[count++] = parts[i];
  }
  if (!write_texts(text_format("%s/program.c", folder), parts, count)) stop("Cannot write into the folder ", folder);
  make_folder(text_format("%s/lib", folder)), make_folder(text_format("%s/lib/arm64-v8a", folder));
  ANDROID("making the program", t->clang, "--target=aarch64-linux-android26", "-std=gnu11", "-O2", "-w", "-fsigned-char", "-fbracket-depth=100000", "-fPIC", "-shared", "-s",
          "-Wl,-z,max-page-size=16384", "-Wl,--no-undefined", "-o", "lib/arm64-v8a/libapp.so", "program.c", "-llog", "-lm", "-ldl", last_program->uses_db ? android_sqlite(t, folder) : NULL);
  android_java(t, folder);
  // USE_EXACT_ALARM: reminders come at the minute, and nobody is asked. The Play shop of Google allows it only for apps whose main work is reminders.
  bool notifies = strstr(code, "an_notify(") || strstr(code, "an_remind("), reminds = strstr(code, "an_remind(") != NULL;
  const char *may = text_format("%s%s", notifies ? "<uses-permission android:name=\"android.permission.POST_NOTIFICATIONS\"/>\n" : "",
    reminds ? "<uses-permission android:name=\"android.permission.RECEIVE_BOOT_COMPLETED\"/>\n<uses-permission android:name=\"android.permission.SCHEDULE_EXACT_ALARM\" android:maxSdkVersion=\"32\"/>\n<uses-permission android:name=\"android.permission.USE_EXACT_ALARM\"/>\n" : "");
  // Starts again after the phone was off, after an update of the app, and when its owner allows exact times.
  const char *later = reminds ? "<receiver android:name=\"asaan.app.Main$Later\" android:exported=\"false\"><intent-filter><action android:name=\"android.intent.action.BOOT_COMPLETED\"/><action android:name=\"android.intent.action.MY_PACKAGE_REPLACED\"/>"
    "<action android:name=\"android.intent.action.TIME_SET\"/><action android:name=\"android.app.action.SCHEDULE_EXACT_ALARM_PERMISSION_STATE_CHANGED\"/></intent-filter></receiver>" : "";
  const char *manifest = text_format(
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" package=\"%s\" android:versionCode=\"%d\" android:versionName=\"%s\">\n"
    "<uses-sdk android:minSdkVersion=\"26\" android:targetSdkVersion=\"34\"/>\n%s"
    "<application android:label=\"%s\" android:icon=\"@mipmap/icon\" android:theme=\"@style/App\" android:allowBackup=\"false\" android:supportsRtl=\"true\">\n"
    "<activity android:name=\"asaan.app.Main\" android:exported=\"true\" android:launchMode=\"singleTask\" android:windowSoftInputMode=\"adjustResize\" android:configChanges=\"orientation|screenSize|smallestScreenSize|screenLayout|uiMode|keyboard|keyboardHidden|navigation\">\n"
    "<intent-filter><action android:name=\"android.intent.action.MAIN\"/><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter></activity>%s</application></manifest>\n",
    package, android_number(), xml_text(app_number()), may, xml_text(last_program->app_title ? last_program->app_title : title), later);
  if (!write_texts(text_format("%s/AndroidManifest.xml", folder), &manifest, 1)) stop("Cannot write into the folder ", folder);
  write_android_look(folder, last_program->app_title ? last_program->app_title : title);
  ANDROID("reading the icon", t->aapt, "compile", "--dir", "res", "-o", "res.zip");
  ANDROID("reading the manifest", t->aapt, "link", "-o", "first.apk", "-I", t->platform, "--manifest", "AndroidManifest.xml", "res.zip");
  if (last_program->picture_count) ANDROID("packing the pictures", t->jar, "uf", "first.apk", "assets");
  ANDROID("packing the app", t->jar, "uf", "first.apk", "classes.dex", "lib/arm64-v8a/libapp.so");
  ANDROID("packing the app", t->align, "-f", "4", "first.apk", "app.apk");
  // The same key each time, or the phone refuses the next version of the app. It is only for trying apps, not for a shop.
  const char *home = setting("USERPROFILE"), *own = text_format("%s/.asaan", home ? home : folder), *key = text_format("%s/android-test.keystore", own);
  make_folder(own);
  if (!file_exists(key))
    ANDROID("making a key", t->keytool, "-genkeypair", "-keystore", key, "-storepass", "android", "-keypass", "android", "-alias", "asaan", "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=Asaan test");
  ANDROID("signing the app", t->java, "-jar", t->signer, "sign", "--ks", key, "--ks-pass", "pass:android", "--ks-key-alias", "asaan", "app.apk");
  if (!copy_program(text_format("%s/app.apk", folder), output)) stop("Cannot write the file ", output);
  static const char *const made[] = {"program.c", "sqlite.o", "Main.java", "java.jar", "classes.dex", "AndroidManifest.xml", "first.apk", "app.apk", "app.apk.idsig", "lib/arm64-v8a/libapp.so"};
  for (size_t i = 0; i < sizeof made / sizeof *made; i++) remove_file(text_format("%s/%s", folder, made[i]));
  remove_android_look(folder);
  remove_folder(text_format("%s/lib/arm64-v8a", folder)), remove_folder(text_format("%s/lib", folder));
  printf("Made %s, for phones with Android 8 or newer. Its name on the phone is %s\n", output, package);
}
