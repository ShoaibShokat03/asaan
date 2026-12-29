// app.memory(needs: "3 gb", most: "4 gb"): looks at the free memory before the program starts, and keeps it under a limit.
// Only programs with this line have this file. The free memory is a moment, and the need is a guess: so it says "about".
#ifdef _WIN32
#include <windows.h>
#include <io.h>
__declspec(dllimport) int __stdcall K32GetProcessMemoryInfo(void *, void *, unsigned long);
#else
#include <sys/resource.h>
#endif

static const char *an_memory_file; // where `asaan run` keeps the most memory of the last run

// Free now. 0: the system does not say.
static uint64_t an_memory_free(void) {
#ifdef _WIN32
  MEMORYSTATUSEX all = {.dwLength = sizeof all};
  if (!GlobalMemoryStatusEx(&all)) return 0;
  return all.ullAvailPhys < all.ullAvailVirtual ? all.ullAvailPhys : all.ullAvailVirtual;
#else
  uint64_t kb = 0;
  char line[200];
  FILE *f = fopen("/proc/meminfo", "r"); // with what files hold, which the system gives back when it is needed
  while (f && !kb && fgets(line, sizeof line, f)) if (!strncmp(line, "MemAvailable:", 13)) kb = strtoull(line + 13, NULL, 10);
  if (f) fclose(f);
  return kb << 10;
#endif
}

static uint64_t an_memory_peak(void) {
#ifdef _WIN32
  struct { unsigned long size, faults; size_t peak_set, set, a, b, c, d, pages, peak_pages; } all = {.size = sizeof all};
  return K32GetProcessMemoryInfo(GetCurrentProcess(), &all, sizeof all) ? all.peak_pages : 0;
#else
  struct rusage all;
  if (getrusage(RUSAGE_SELF, &all)) return 0;
#ifdef __APPLE__
  return (uint64_t)all.ru_maxrss;
#else
  return (uint64_t)all.ru_maxrss << 10;
#endif
#endif
}

static FILE *an_memory_open(const wchar_t *how_wide, const char *how) {
#ifdef _WIN32
  wchar_t wide[1200];
  (void)how;
  return MultiByteToWideChar(CP_UTF8, 0, an_memory_file, -1, wide, 1200) ? _wfopen(wide, how_wide) : NULL;
#else
  (void)how_wide;
  return fopen(an_memory_file, how);
#endif
}

static void an_memory_keep(void) {
  uint64_t peak = an_memory_peak();
  FILE *f = peak ? an_memory_open(L"wb", "wb") : NULL;
  if (f) fprintf(f, "%llu", (unsigned long long)peak), fclose(f);
}

// 1.2 GB, 3 GB, 512 MB
static void an_memory_words(char out[24], uint64_t bytes) {
  const char *unit = bytes >= 1 << 30 ? "GB" : "MB";
  uint64_t size = bytes >= 1 << 30 ? 1 << 30 : 1 << 20, tenths = (bytes * 10 + size / 2) / size;
  if (tenths % 10 && tenths < 100) snprintf(out, 24, "%d.%d %s", (int)(tenths / 10), (int)(tenths % 10), unit);
  else snprintf(out, 24, "%d %s", (int)((tenths + 5) / 10), unit);
}

// More than this is refused, so the program stops with its own message before the computer gets slow.
static void an_memory_limit(uint64_t most) {
#ifdef _WIN32
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {0};
  HANDLE job = CreateJobObjectW(NULL, NULL); // stays open until the end
  limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK; // not for programs that this one starts
  limit.ProcessMemoryLimit = (SIZE_T)most;
  if (job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof limit)) AssignProcessToJobObject(job, GetCurrentProcess());
#else
  struct rlimit limit;
  if (getrlimit(RLIMIT_DATA, &limit)) return;
  if (limit.rlim_max == RLIM_INFINITY || most < limit.rlim_max) limit.rlim_cur = most, setrlimit(RLIMIT_DATA, &limit);
#endif
}

static bool an_memory_answer(void) { // y or yes
  char text[64];
  if (!fgets(text, sizeof text, stdin)) return false;
  const char *c = text + strspn(text, " \t");
  return *c == 'y' || *c == 'Y';
}

// needs, most: bytes, or 0 when not given
static void an_memory_check(uint64_t needs, uint64_t most, bool has_window) {
  bool guessed = !needs;
#ifndef __ANDROID__ // a phone closes other apps by itself
  an_memory_file = getenv("ASAAN_MEMORY_FILE");
  if (an_memory_file && !*an_memory_file) an_memory_file = NULL;
  if (an_memory_file) {
    FILE *f = guessed ? an_memory_open(L"rb", "rb") : NULL;
    char text[32] = "";
    if (f) needs = fgets(text, sizeof text, f) ? strtoull(text, NULL, 10) : 0, fclose(f);
    atexit(an_memory_keep);
  }
  uint64_t free_now = needs ? an_memory_free() : 0;
  if (free_now && free_now < needs) {
    char need[24], have[24], message[200];
    an_memory_words(need, needs), an_memory_words(have, free_now);
    snprintf(message, sizeof message, guessed ? "The last time, this program used about %s, but only %s is free." : "This program needs about %s, but only %s is free.", need, have);
    const char *how = getenv("LOW_MEMORY");
    if (!(how && !strcmp(how, "run"))) {
      bool terminal = !getenv("ASAAN_CORE") && !getenv("ASAAN_DEV") && isatty(0) && isatty(2);
#ifdef _WIN32
      if (has_window && !terminal) {
        wchar_t wide[260];
        strcat(message, "\n\nRun it anyway?");
        MultiByteToWideChar(CP_UTF8, 0, message, -1, wide, 260);
        if (MessageBoxW(NULL, wide, L"Not much memory is free", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND) != IDYES) exit(1);
        goto run;
      }
#endif
      fprintf(stderr, "%s\n", message);
      if (terminal) {
        fprintf(stderr, "Run it anyway? (y/n) ");
        fflush(stderr);
        if (!an_memory_answer()) exit(1);
      } else {
        fprintf(stderr, "It did not start. To run it anyway, set LOW_MEMORY=run\n");
        exit(1);
      }
    } else fprintf(stderr, "%s It runs anyway, because LOW_MEMORY is \"run\".\n", message);
  }
#ifdef _WIN32
run:
#endif
  if (most) {
    an_memory_words(an_memory_most, most);
    an_memory_limit(most);
  }
#endif
  (void)has_window, (void)guessed;
}
