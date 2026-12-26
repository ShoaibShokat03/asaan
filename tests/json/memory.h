// Counts memory, finds writes past the end, and can say "no memory" on purpose.
// Include this before anything else. Used by the JSON and HTTP tests.
#define AN_SYSTEM_MEMORY // see runtime/blocks.h
#ifndef __APPLE__
#include <malloc.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long live_blocks /* threads count here together */, fail_in = -1; // the number of requests until one fails
#define MARK "0123456789ABCDEF"

static void *test_realloc(void *old, size_t size, const char *who) {
  // an_new_text stops the whole program when memory runs out, so it is left alone.
  if (fail_in >= 0 && strcmp(who, "an_new_text") && strcmp(who, "an_text_memory") && fail_in-- == 0) return NULL;
  size_t before = 0;
  char *p = old ? (char *)old - 16 : NULL;
  if (p) memcpy(&before, p, sizeof before);
  if (p && memcmp(p + 16 + before, MARK, 16)) printf("FAIL: wrote past the end of a block\n"), fflush(stdout), abort();
  // Always moves, so that an old pointer that is still in use shows up.
  char *q = malloc(size + 32);
  if (!q) abort();
  memset(q + 16, 0xA5, size);
  memcpy(q, &size, sizeof size);
  memcpy(q + 16 + size, MARK, 16);
  if (p) {
    memcpy(q + 16, p + 16, before < size ? before : size);
    memset(p, 0xDD, before + 32);
    free(p);
  } else __atomic_add_fetch(&live_blocks, 1, __ATOMIC_SEQ_CST);
  return q + 16;
}

static void test_free(void *old) {
  if (!old) return;
  char *p = (char *)old - 16;
  size_t size;
  memcpy(&size, p, sizeof size);
  if (memcmp(p + 16 + size, MARK, 16)) printf("FAIL: wrote past the end of a block\n"), fflush(stdout), abort();
  memset(p, 0xDD, size + 32);
  free(p);
  __atomic_sub_fetch(&live_blocks, 1, __ATOMIC_SEQ_CST);
}

static void *test_calloc(size_t count, size_t size, const char *who) {
  void *p = test_realloc(NULL, count * size, who);
  return p ? memset(p, 0, count * size) : NULL;
}

#define calloc(count, size) test_calloc(count, size, __func__)
#define malloc(size) test_realloc(NULL, size, __func__)
#define realloc(old, size) test_realloc(old, size, __func__)
#define free(old) test_free(old)

static int checks, failures;
#define CHECK(ok) (checks++, (ok) ? (void)0 : (void)(failures++, printf("FAIL line %d: %s\n", __LINE__, #ok)))

static uint64_t random_state = 1;
static unsigned pick(unsigned n) {
  random_state = random_state * 6364136223846793005u + 1442695040888963407u;
  return (unsigned)((random_state >> 33) % n);
}

// Makes 1 to 4 small changes. `room` is the size of `text`.
static int change(char *text, int len, int room, const char *const *pieces, int count) {
  for (unsigned k = 1 + pick(4); k; k--) {
    int at = (int)pick((unsigned)len + 1), size = (int)pick(10);
    unsigned what = pick(4);
    if (what == 0 && at + size <= len) {
      memmove(text + at, text + at + size, (size_t)(len - at - size));
      len -= size;
    } else if (what == 1 && at < len) {
      text[at] = (char)pick(256);
    } else {
      const char *p = pieces[pick((unsigned)count)];
      int add = (int)strlen(p);
      if (what == 2 && at + size <= len) p = text + at, add = size; // say something twice
      char copy[256];
      if (len + add > room || add > (int)sizeof copy) continue;
      memcpy(copy, p, (size_t)add);
      memmove(text + at + add, text + at, (size_t)(len - at));
      memcpy(text + at, copy, (size_t)add);
      len += add;
    }
  }
  return len;
}

// Memory whose end touches a forbidden page, so that reading one byte too far crashes.
#define EDGE 1048576
#ifndef _WIN32
#include <sys/mman.h>
static char *edge_end(void) {
  static char *end;
  if (end) return end;
  char *p = mmap(NULL, EDGE + 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED || mprotect(p + EDGE, 65536, PROT_NONE)) abort();
  return end = p + EDGE;
}
#else
__declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);
static char *edge_end(void) {
  static char *end;
  if (end) return end;
  char *p = VirtualAlloc(NULL, EDGE + 65536, 0x2000, 1);
  if (!p || !VirtualAlloc(p, EDGE, 0x1000, 4)) abort();
  return end = p + EDGE;
}
#endif
