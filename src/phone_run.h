// asaan phone app.an: makes the app, puts it on the phone at the USB cable, starts it, and shows what it prints. Part of main.c, only on Windows.
// asaan phone check: says what is there and what to do next. Everything goes through adb, a tool of Google.

static const char *phone_adb; // full path, or NULL when it is not here

typedef struct { const char *serial, *state, *model; } PhoneAt;

static void find_adb(void) {
  const char *top = setting("ASAAN_ANDROID"), *own = setting("ASAAN_ADB"), *sdk = setting("ANDROID_HOME"), *home = setting("LOCALAPPDATA");
  if (!top) top = android_folder();
  const char *places[] = {own, top ? text_format("%s/platform-tools/adb.exe", top) : NULL, sdk ? text_format("%s/platform-tools/adb.exe", sdk) : NULL, home ? text_format("%s/Android/Sdk/platform-tools/adb.exe", home) : NULL};
  for (int i = 0; i < 4 && !phone_adb; i++) if (places[i] && is_full_path(places[i]) && file_exists(places[i])) phone_adb = plain_name(places[i]);
}

// Runs adb. With `out` its text goes there, at most 60 seconds long. Without `out` it goes to the terminal until it ends.
static int run_adb(const char **args, Buf *out) {
  Buf line = {0};
  buf_format(&line, "\"%s\"", phone_adb);
  for (int i = 0; args[i]; i++) buf_format(&line, " \"%s\"", args[i]); // no argument has a quote, see phone_word
  SECURITY_ATTRIBUTES shared = {sizeof shared, NULL, TRUE};
  HANDLE from = NULL, to = NULL;
  STARTUPINFOW info = {.cb = sizeof info};
  PROCESS_INFORMATION made;
  if (out) {
    if (!CreatePipe(&from, &to, &shared, 0)) return -1;
    SetHandleInformation(from, HANDLE_FLAG_INHERIT, 0);
    info.dwFlags = STARTF_USESTDHANDLES, info.hStdOutput = info.hStdError = to, info.hStdInput = NULL;
  }
  bool ok = CreateProcessW(wide(phone_adb), wide(line.data), NULL, NULL, TRUE, out ? CREATE_NO_WINDOW : 0, NULL, NULL, &info, &made);
  if (to) CloseHandle(to);
  if (!ok) return from ? CloseHandle(from), -1 : -1;
  DWORD code = 1, n;
  if (out) { // adb leaves a helper running that keeps the pipe open, so the end of adb itself counts
    char piece[4096];
    for (int waits = 0;;) {
      DWORD ready = 0;
      bool over = WaitForSingleObject(made.hProcess, 0) == WAIT_OBJECT_0;
      if (PeekNamedPipe(from, NULL, 0, NULL, &ready, NULL) && ready) {
        if (!ReadFile(from, piece, ready < sizeof piece ? ready : sizeof piece, &n, NULL) || !n) break;
        buf_format(out, "%.*s", (int)n, piece);
      } else if (over) break;
      else if (Sleep(20), ++waits > 9000) { TerminateProcess(made.hProcess, 1); break; } // 3 minutes: a large app over a slow cable
    }
    CloseHandle(from);
  } else WaitForSingleObject(made.hProcess, INFINITE);
  GetExitCodeProcess(made.hProcess, &code);
  CloseHandle(made.hThread), CloseHandle(made.hProcess);
  return (int)code;
}
#define ADB(out, ...) run_adb((const char *[]){__VA_ARGS__, NULL}, out)

static const char *phone_word(const char *text, size_t len) { // the name of a phone, only with harmless letters
  char *word = text_copy(text, len);
  for (char *c = word; *c; c++) if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr("._:-", *c))) *c = '_';
  return word;
}

static int list_phones(PhoneAt *all, int most) {
  Buf out = {0};
  int count = 0;
  if (ADB(&out, "devices", "-l") || !out.data) return -1;
  for (char *line = strtok(out.data, "\r\n"); line; line = strtok(NULL, "\r\n")) {
    size_t name = strcspn(line, " \t"), gap = strspn(line + name, " \t"), state = strcspn(line + name + gap, " \t");
    const char *model = strstr(line, "model:");
    if (*line == '*' || !strncmp(line, "List of", 7) || !name || !gap || !state || count == most) continue;
    const char *is = phone_word(line + name + gap, state);
    if (strcmp(is, "device") && strcmp(is, "unauthorized") && strcmp(is, "offline") && strcmp(is, "no")) continue;
    all[count++] = (PhoneAt){phone_word(line, name), is, model ? phone_word(model + 6, strcspn(model + 6, " \t")) : "phone"};
  }
  return count;
}

#define PHONE_USB "On the phone: Settings, About phone, tap 7 times on \"Build number\". Then Settings, Developer options, turn on \"USB debugging\".\n  Take a USB cable that also carries data. Some phones need the USB driver of their maker on Windows."

static const char *ask_phone(const PhoneAt *at, const char *what) {
  Buf out = {0};
  ADB(&out, "-s", at->serial, "shell", "getprop", what);
  return out.data ? phone_word(out.data, strcspn(out.data, "\r\n")) : "";
}

// The one phone that is ready, or a clear word about what is missing. `says`: only print it, for `asaan phone check`.
static const PhoneAt *ready_phone(bool says) {
  static PhoneAt all[16];
  const PhoneAt *ready = NULL;
  const char *problem = NULL, *wanted = setting("ANDROID_SERIAL");
  int count = list_phones(all, 16), good = 0;
  for (int i = 0; i < count; i++) {
    if (wanted && *wanted && strcmp(wanted, all[i].serial)) continue;
    if (!strcmp(all[i].state, "device")) good++, ready = &all[i];
    else problem = !strcmp(all[i].state, "unauthorized") ? "The phone does not trust this computer yet. Look at the phone, and tap \"Allow\"" : "The phone does not answer. Take the cable out and put it in again";
  }
  if (count < 0) problem = "The tool `adb` does not answer. Another program may use another version of it";
  else if (good > 1) problem = "There is more than one phone. Take the others off, or write the name of one into the setting ANDROID_SERIAL, see: " LANG " phone check", ready = NULL;
  else if (!good && !problem) problem = "No phone was found.\n  " PHONE_USB;
  if (good == 1) {
    int version = atoi(ask_phone(ready, "ro.build.version.sdk"));
    const char *kind = ask_phone(ready, "ro.product.cpu.abilist"), *name = ask_phone(ready, "ro.build.version.release");
    if (says) printf("Phone:          %s, Android %s\n", ready->model, name);
    problem = version && version < 26 ? "This phone is too old. An app needs Android 8 or newer" : *kind && !strstr(kind, "arm64-v8a") ? "This phone or emulator has another processor. An app needs a 64-bit ARM processor" : NULL;
  } else for (int i = 0; says && i < count; i++) printf("Phone:          %s, %s (%s)\n", all[i].model, all[i].serial, all[i].state);
  if (!problem) return ready;
  if (says) return printf("\nWhat to do: %s\n", problem), NULL;
  stop(problem, "");
}

#define NO_ADB "The tool `adb` is missing. It is in the \"SDK Platform-Tools for Windows\" of Google: https://developer.android.com/tools/releases/platform-tools\n  Put its folder `platform-tools` into "

static int phone_check(void) {
  const char *top = setting("ASAAN_ANDROID");
  if (!top) top = android_folder();
  bool tools = top && file_exists(text_format("%s/jdk/bin/java.exe", top)) && file_exists(text_format("%s/ndk/toolchains/llvm/prebuilt/windows-x86_64/bin/clang.exe", top));
  find_adb();
  printf("Android tools:  %s\n", tools ? top : "missing");
  printf("adb:            %s\n", phone_adb ? phone_adb : "missing");
  if (!tools) return puts("\nWhat to do: get the tools, once, with: " LANG " install android"), 1;
  if (!phone_adb) return printf("\nWhat to do: " NO_ADB "%s\n", top), 1;
  if (!ready_phone(true)) return 1;
  puts("\nEverything is ready. Put your app on the phone with: " LANG " phone main" LANG_EXT);
  return 0;
}

static void phone_before(void) { // before the app is made, because that takes a while
  android_top();
  find_adb();
  if (!phone_adb) stop(NO_ADB, setting("ASAAN_ANDROID") ? setting("ASAAN_ANDROID") : android_folder());
  ready_phone(false);
}

static int phone_start(const char *file, const char *package) {
  const PhoneAt *at = ready_phone(false);
  Buf out = {0};
  printf("Putting it on the phone ...\n"), fflush(stdout);
  int code = ADB(&out, "-s", at->serial, "install", "-r", file);
  const char *text = out.data ? out.data : "";
  if (code || strstr(text, "Failure") || strstr(text, "INSTALL_FAILED")) {
    if (strstr(text, "UPDATE_INCOMPATIBLE") || strstr(text, "signatures do not match")) stop("The phone has this app with another key, for example from the Play Store or from another computer. Delete that app on the phone first. Its data is deleted too", "");
    if (strstr(text, "VERSION_DOWNGRADE")) stop("The phone has a newer version of this app. Write a higher number in app.version, or delete the app on the phone. Its data is deleted too", "");
    if (strstr(text, "USER_RESTRICTED") || strstr(text, "CANCELED") || strstr(text, "VERIFICATION")) stop("The phone did not allow it. Look at the phone, and allow apps over USB", "");
    if (strstr(text, "INSUFFICIENT_STORAGE")) stop("The phone is full. Delete something on it first", "");
    stop("The phone did not take the app. It says: ", text);
  }
  Buf started = {0}, clock = {0}; // only what the app prints from now on
  ADB(&clock, "-s", at->serial, "shell", "date '+%m-%d %H:%M:%S.000'");
  const char *since = clock.data && strspn(clock.data, "0123456789-:. ") >= 18 ? text_copy(clock.data, 18) : "1";
  if (ADB(&started, "-s", at->serial, "shell", "am", "start", "-n", text_format("%s/asaan.app.Main", package)) || (started.data && strstr(started.data, "Error"))) stop("The app is on the phone, but it did not start. Open it there. The phone says: ", started.data ? started.data : "nothing");
  printf("%s is open on %s. Here is what it prints. Press Ctrl+C to stop looking; the app stays open.\n\n", package, at->model), fflush(stdout);
  return ADB(NULL, "-s", at->serial, "logcat", "-v", "raw", "-T", since, "-s", "asaan", "AndroidRuntime:E");
}
