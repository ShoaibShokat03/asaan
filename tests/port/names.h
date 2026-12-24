// Linux and macOS: the functions of Windows that only the tests call.
#ifndef AN_TEST_NAMES_H
#define AN_TEST_NAMES_H
#include <stdio.h>
#ifndef MAX_PATH
#define MAX_PATH 4096
#endif
#define FIONBIO 0
#define ioctlsocket(s, what, on) an_net_prepare(((void)(what), (void)(on), (s)))
#define SRWLOCK pthread_mutex_t
#define SRWLOCK_INIT PTHREAD_MUTEX_INITIALIZER
#define AcquireSRWLockExclusive(lock) pthread_mutex_lock(lock)
#define ReleaseSRWLockExclusive(lock) pthread_mutex_unlock(lock)
#define _popen(command, how) popen(command, "r")
static int _pclose(FILE *f) { int end = pclose(f); return end >= 0 && !(end & 127) ? end >> 8 & 255 : 1000 + (end & 127); }

static DWORD GetCurrentThreadId(void) {
  static DWORD last;
  static __thread DWORD mine;
  if (!mine) mine = __atomic_add_fetch(&last, 1, __ATOMIC_SEQ_CST);
  return mine;
}
static void GetModuleFileNameA(void *none, char *out, size_t room) {
  (void)none;
#ifdef __APPLE__
  uint32_t size = (uint32_t)room;
  if (_NSGetExecutablePath(out, &size)) out[0] = 0;
#else
  ssize_t n = readlink("/proc/self/exe", out, room - 1);
  out[n > 0 ? n : 0] = 0;
#endif
}
static int GetCurrentProcess(void) { return 0; }
static void GetProcessTimes(int unused, FILETIME *start, FILETIME *end, FILETIME *kernel, FILETIME *user) { // in steps of 100 nanoseconds
  (void)unused, (void)start, (void)end;
  struct rusage used;
  getrusage(RUSAGE_SELF, &used);
  uint64_t k = (uint64_t)used.ru_stime.tv_sec * 10000000 + (uint64_t)used.ru_stime.tv_usec * 10, u = (uint64_t)used.ru_utime.tv_sec * 10000000 + (uint64_t)used.ru_utime.tv_usec * 10;
  *kernel = (FILETIME){(DWORD)k, (DWORD)(k >> 32)}, *user = (FILETIME){(DWORD)u, (DWORD)(u >> 32)};
}
static void GetProcessHandleCount(int unused, DWORD *count) { // files and sockets
  (void)unused;
  *count = 0;
  for (int i = 0; i < 4096; i++) *count += fcntl(i, F_GETFD) != -1;
}
#endif
