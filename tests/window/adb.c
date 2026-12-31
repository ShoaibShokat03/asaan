// Stands in for adb, the tool of Google, in the tests of `asaan phone`. FAKE_PHONE says what is at the cable.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
  const char *is = getenv("FAKE_PHONE"), *log = getenv("FAKE_LOG");
  FILE *f = log ? fopen(log, "a") : NULL;
  char all[2000] = "";
  if (!is) is = "none";
  for (int i = 1; i < argc; i++) strcat(all, argv[i]), strcat(all, " ");
  if (f) fprintf(f, "%s\n", all), fclose(f);
  if (!strcmp(argv[1], "devices")) {
    puts("* daemon not running; starting now at tcp:5037\n* daemon started successfully\nList of devices attached");
    if (!strcmp(is, "unauthorized")) puts("R58N12ABCDE            unauthorized transport_id:1");
    else if (strcmp(is, "none")) puts("R58N12ABCDE            device product:a05s model:SM_A057F device:a05s transport_id:1");
    if (!strcmp(is, "two")) puts("emulator-5554          device product:sdk model:sdk_phone device:x transport_id:2");
    puts("");
  } else if (strstr(all, "ro.build.version.sdk")) puts(!strcmp(is, "old") ? "24" : "34");
  else if (strstr(all, "ro.build.version.release")) puts("14");
  else if (strstr(all, "abilist")) puts(!strcmp(is, "intel") ? "x86_64,x86" : "arm64-v8a,armeabi-v7a,armeabi");
  else if (strstr(all, " install ")) {
    if (!strcmp(is, "key")) return puts("Performing Streamed Install\nadb: failed to install app.apk: Failure [INSTALL_FAILED_UPDATE_INCOMPATIBLE: Existing package signatures do not match]"), 1;
    puts("Performing Streamed Install\nSuccess");
  } else if (strstr(all, "shell date")) puts("01-01 12:30:05.000");
  else if (strstr(all, "am start")) puts("Starting: Intent { cmp=app.asaan.counter/asaan.app.Main }");
  else if (strstr(all, "logcat")) puts("hello from the phone");
  return 0;
}
