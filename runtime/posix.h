// Linux and macOS: what the shared code needs from the system. runtime.h includes this first, before
// `malloc` gets its new meaning, so every header of the system must be named here and not later.
//
// The shared code calls a few functions of Windows by their own names. Here they are made again, only as far as
// that code uses them. The bigger parts have their own files: posix_*.h.
#ifndef AN_POSIX_H
#define AN_POSIX_H
#if !defined(__linux__) && !defined(__APPLE__)
#error "Asaan works on Windows, Linux and macOS"
#endif
#if __SIZEOF_POINTER__ != 8 || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "Asaan needs a 64-bit computer"
#endif
#include <arpa/inet.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#include <mach-o/dyld.h>
#else
#include <sys/random.h>
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- The names of Windows that the shared code uses ----------

#define __stdcall
#define __cdecl
#define WINAPI
#define AN_SYSTEM "The system" // in messages
#define TRUE 1
#define FALSE 0
#define gnu_printf printf
#define __mingw_vsnprintf vsnprintf
#define _strnicmp strncasecmp
#define _stricmp strcasecmp
#define _write write
typedef int BOOL;
typedef int32_t LONG;
typedef uint32_t DWORD, ULONG;

static unsigned long long GetTickCount64(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (unsigned long long)t.tv_sec * 1000 + (unsigned long long)t.tv_nsec / 1000000;
}

static void Sleep(DWORD ms) {
  struct timespec left = {.tv_sec = (time_t)(ms / 1000), .tv_nsec = (long)(ms % 1000) * 1000000};
  while (nanosleep(&left, &left) && errno == EINTR) {}
}

static LONG InterlockedExchange(volatile LONG *place, LONG value) { return __atomic_exchange_n(place, value, __ATOMIC_SEQ_CST); }

typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
static void GetSystemTimeAsFileTime(FILETIME *t) { // in steps of 100 nanoseconds since the year 1601
  struct timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  uint64_t all = ((uint64_t)now.tv_sec + 11644473600u) * 10000000 + (uint64_t)now.tv_nsec / 100;
  *t = (FILETIME){(DWORD)all, (DWORD)(all >> 32)};
}

typedef struct { int wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond; } SYSTEMTIME;
static void GetSystemTime(SYSTEMTIME *t) { // UTC
  time_t now = time(NULL);
  struct tm d;
  gmtime_r(&now, &d);
  *t = (SYSTEMTIME){d.tm_year + 1900, d.tm_mon + 1, d.tm_wday, d.tm_mday, d.tm_hour, d.tm_min, d.tm_sec};
}

// Open files.
typedef int HANDLE;
#define INVALID_HANDLE_VALUE (-1)
#define FILE_BEGIN SEEK_SET
typedef union { int64_t QuadPart; } LARGE_INTEGER;
static bool CloseHandle(HANDLE file) { return !close(file); }
static bool SetFilePointerEx(HANDLE file, LARGE_INTEGER to, LARGE_INTEGER *now, int from) {
  off_t at = lseek(file, (off_t)to.QuadPart, from);
  if (now) now->QuadPart = at;
  return at >= 0;
}
static bool ReadFile(HANDLE file, void *to, DWORD most, DWORD *got, void *unused) { // less than `most` only at the end
  (void)unused;
  for (*got = 0; *got < most;) {
    ssize_t n = read(file, (char *)to + *got, most - *got);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) return false;
    if (!n) break;
    *got += (DWORD)n;
  }
  return true;
}

// Memory that has no owner, so another thread may ask for it and give it back.
static HANDLE GetProcessHeap(void) { return 0; }
static void *HeapAlloc(HANDLE heap, DWORD flags, size_t size) { return (void)heap, (void)flags, malloc(size ? size : 1); }
static void *HeapReAlloc(HANDLE heap, DWORD flags, void *old, size_t size) { return (void)heap, (void)flags, realloc(old, size ? size : 1); }
static bool HeapFree(HANDLE heap, DWORD flags, void *old) { return (void)heap, (void)flags, free(old), true; }

static void *an_system_memory(size_t size) { return calloc(1, size ? size : 1); }
static void an_system_free(void *p) { free(p); } // also for memory that the system asked for, such as from realpath

// Opens the first library that is there. The names end with NULL.
static void *an_library_open(const char *const *names) {
  void *library = NULL;
  for (int i = 0; !library && names[i]; i++) library = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
  return library;
}

// libssl of OpenSSL 3, which also brings libcrypto. NULL when it is not here.
static void *an_ssl_library(void) {
  static const char *const names[] = {
#ifdef __APPLE__
    "/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib", "/usr/local/opt/openssl@3/lib/libssl.3.dylib", "/opt/local/libexec/openssl3/lib/libssl.3.dylib",
#else
    "libssl.so.3", "libssl.so.4", "libssl.so.1.1",
#endif
    NULL};
  return an_library_open(names);
}

// ---------- Random bytes ----------

static bool an_system_random(void *out, size_t len) {
#if defined(__APPLE__) || defined(__ANDROID__)
  arc4random_buf(out, len);
#else
  for (size_t done = 0; done < len;) {
    ssize_t n = getrandom((char *)out + done, len - done > 256 ? 256 : len - done, 0);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    done += (size_t)n;
  }
#endif
  return true;
}
#define SystemFunction036(out, len) an_system_random(out, len)
static int rand_s(unsigned *out) { return !an_system_random(out, sizeof *out); }

// ---------- The start of a program ----------

static pthread_t an_main_thread;
static bool an_has_main_thread; // false until an_start
static bool an_on_main(void) { return !an_has_main_thread || pthread_equal(pthread_self(), an_main_thread); }

#define AN_MAIN_STACK (64 << 20)
static char *an_main_stack_low, *an_main_stack_high;

// Lets the stack grow as far as on Windows. Linux looks at this limit each time that the stack grows, so it works
// at once. macOS reads it only when a program starts, so there the linker writes the size into the program.
static void an_start_stack(void) {
  char here;
  struct rlimit limit;
#ifdef __APPLE__
  an_main_stack_high = pthread_get_stackaddr_np(pthread_self());
  size_t size = pthread_get_stacksize_np(pthread_self()); // macOS says 8 MB here, also when the linker has asked for more
  an_main_stack_low = an_main_stack_high - (size > AN_MAIN_STACK ? size : AN_MAIN_STACK) - (1 << 20);
  (void)here, (void)limit;
#else
  size_t size = AN_MAIN_STACK;
  if (!getrlimit(RLIMIT_STACK, &limit) && limit.rlim_cur != RLIM_INFINITY && limit.rlim_cur < size) {
    limit.rlim_cur = limit.rlim_max == RLIM_INFINITY || limit.rlim_max >= size ? size : limit.rlim_max;
    setrlimit(RLIMIT_STACK, &limit);
  }
  if (!getrlimit(RLIMIT_STACK, &limit) && limit.rlim_cur != RLIM_INFINITY) size = (size_t)limit.rlim_cur;
  an_main_stack_high = &here;
  an_main_stack_low = &here - size - (1 << 20);
#endif
}

#pragma GCC diagnostic pop

// The words that this program was started with, and its own file.
static char **an_own_words(char path[4096]) {
#ifdef __ANDROID__
  // An app is started by the phone, so a copy of it needs a small program of its own: libcopy.so, beside the app. See build_android.h
  static char *words[2];
  Dl_info own;
  char *end = dladdr((void *)an_own_words, &own) && own.dli_fname && strlen(own.dli_fname) < 4000 ? strrchr(strcpy(path, own.dli_fname), '/') : NULL;
  if (!end) return NULL;
  strcpy(end, "/libcopy.so");
  words[0] = path;
  return words;
#elif defined(__APPLE__)
  uint32_t size = 4096;
  return _NSGetExecutablePath(path, &size) ? NULL : *_NSGetArgv();
#else
  static char *words[1024], *text;
  strcpy(path, "/proc/self/exe");
  if (text) return words;
  FILE *f = fopen("/proc/self/cmdline", "rb");
  size_t len = 0, room = 1 << 20, count = 0;
  if (!f || !(text = malloc(room + 1))) { if (f) fclose(f); return NULL; }
  len = fread(text, 1, room, f);
  text[len] = 0;
  fclose(f);
  for (size_t at = 0; at < len && count < 1023; at += strlen(text + at) + 1) words[count++] = text + at;
  words[count] = NULL;
  return count ? words : NULL;
#endif
}
#endif
