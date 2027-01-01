// Large pieces straight from the system, as a Mac takes them with app.memory(most:). Random work on them, compared with a copy.
//   gcc -std=gnu11 -O1 -o maps tests/memory/maps.c -lpthread && ./maps
#define _GNU_SOURCE
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
static uint64_t open_bytes; // that the system gave and did not get back
#ifdef _WIN32
#include <windows.h>
#include <malloc.h>
static uint64_t an_memory_top;
static void *map(size_t n) { __atomic_add_fetch(&open_bytes, n, __ATOMIC_RELAXED); return VirtualAlloc(NULL, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }
static void unmap(void *p, size_t n) { __atomic_sub_fetch(&open_bytes, n, __ATOMIC_RELAXED); if (!VirtualFree(p, 0, MEM_RELEASE)) printf("FAIL maps: not given back\n"), exit(1); }
#define an_malloc_room(p) _msize(p)
#define VirtualAlloc an_other_alloc // blocks.h declares its own
#else
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#ifndef __APPLE__
#include <malloc.h>
static void *map(size_t n) { __atomic_add_fetch(&open_bytes, n, __ATOMIC_RELAXED); return mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); }
static void unmap(void *p, size_t n) { __atomic_sub_fetch(&open_bytes, n, __ATOMIC_RELAXED); if (munmap(p, n)) printf("FAIL maps: not given back\n"), exit(1); }
#define an_malloc_room(p) malloc_usable_size(p)
#endif
#endif
#ifndef __APPLE__
#define AN_TRY_MAPS
#define an_map_new(size) map(size)
#define an_map_none ((void *)-1)
#define an_map_end(p, size) unmap(p, size)
#endif
#define AN_SYSTEM_MEMORY // the small pieces are not part of this test
#include "../../runtime/blocks.h"

enum { MANY = 24, TURNS = 4000 };
static int bad;
static void *work(void *arg) {
  uint64_t seed = (uintptr_t)arg * 7919 + 1;
  struct { unsigned char *p; size_t size; unsigned char with; } all[MANY] = {0};
  for (int t = 0; t < TURNS && !bad; t++) {
    seed = seed * 6364136223846793005u + 1442695040888963407u;
    unsigned r = (unsigned)(seed >> 33);
    int i = (int)(r % MANY);
    size_t size = r >> 8 & 1 ? (r >> 9) % 5000 + 1 : (size_t)AN_MAP_LEAST - 3000 + (r >> 9) % 900000;
    unsigned char with = (unsigned char)(t + 1);
    unsigned char *p = all[i].p;
    size_t had = all[i].size;
    if (p && (p[0] != all[i].with || p[had / 2] != all[i].with || p[had - 1] != all[i].with)) bad = 1;
    if (!p) {
      if (r >> 7 & 1) {
        p = an_system_zero(1, size);
        if (p[0] || p[size / 2] || p[size - 1]) bad = 2;
      } else p = an_system_new(size);
    } else if (r >> 6 & 1) {
      p = an_system_again(p, size);
      size_t both = had < size ? had : size;
      if (p[0] != all[i].with || (had / 2 < both && p[had / 2] != all[i].with) || (had <= both && p[had - 1] != all[i].with)) bad = 3;
    } else an_system_free(p), p = NULL;
    all[i].p = p, all[i].size = p ? size : 0, all[i].with = with;
    if (p) p[0] = p[size / 2] = p[size - 1] = with;
  }
  for (int i = 0; i < MANY; i++) an_system_free(all[i].p);
  return NULL;
}

int main(void) {
  for (int round = 0; round < 2 && !bad; round++) {
    an_memory_top = round ? (uint64_t)1 << 40 : 0; // without a limit, everything comes from malloc
    pthread_t threads[4];
    for (int i = 0; i < 4; i++) pthread_create(&threads[i], NULL, work, (void *)(uintptr_t)(i + 1));
    for (int i = 0; i < 4; i++) pthread_join(threads[i], NULL);
    if (!round && an_map_count) bad = 4;
    if (round && !an_map_count) bad = 5;
  }
  for (int i = 0; i < an_map_count; i++) if (an_maps[i].p) bad = 6;
  if (open_bytes) bad = 7;
  an_system_free(NULL);
  if (bad) printf("FAIL maps: %d\n", bad);
  else printf("maps: good\n");
  return bad != 0;
}
