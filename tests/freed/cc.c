// A C compiler for ASAAN_CC: gcc with dead.h in front of every file, and with the names of the functions, for gdb.
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int count, char **given) {
  char **all = calloc((size_t)count + 8, sizeof *all);
  int n = 0;
  all[n++] = "gcc.exe";
  for (int i = 1; i < count; i++) {
    if (!strcmp(given[i], "-s")) continue;
    all[n] = malloc(strlen(given[i]) + 3);
    sprintf(all[n++], strchr(given[i], ' ') ? "\"%s\"" : "%s", given[i]);
  }
  all[n++] = "-g", all[n++] = "-fno-omit-frame-pointer", all[n++] = "-DAN_SYSTEM_MEMORY", all[n++] = "-include", all[n++] = "\"" DEAD "\"";
  return (int)_spawnvp(_P_WAIT, "gcc.exe", (const char *const *)all);
}
