// Finds memory that is used after it was given back, on Windows, where gcc has no -fsanitize=address. Each piece gets pages of its own,
// and they are taken away for good when the piece is given back, so the next use ends the program at once. Used by cc.c in this folder.
#ifndef DEAD_H
#define DEAD_H
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
__declspec(dllimport) void *__stdcall VirtualAlloc(void *, unsigned long long, unsigned long, unsigned long);
__declspec(dllimport) int __stdcall VirtualFree(void *, unsigned long long, unsigned long);
__declspec(dllimport) unsigned short __stdcall RtlCaptureStackBackTrace(unsigned long, unsigned long, void **, unsigned long *);
#define DEAD_SLOTS (1 << 20)
typedef struct { void *at; size_t size; void *who[14]; } dead_one;
extern dead_one *dead_all;
__attribute__((weak)) dead_one *dead_all;
__attribute__((unused, noinline)) static dead_one *dead_find(void *p) {
  if (!dead_all) dead_all = VirtualAlloc(0, sizeof(dead_one) * (unsigned long long)DEAD_SLOTS, 0x3000, 4);
  size_t i = ((size_t)p >> 16) * 2654435761u % DEAD_SLOTS;
  while (dead_all[i].at && dead_all[i].at != p) i = (i + 1) % DEAD_SLOTS;
  return &dead_all[i];
}
__attribute__((unused, noinline)) static void *dead_malloc(size_t size) {
  char *p = VirtualAlloc(0, size ? size : 1, 0x3000, 4);
  if (!p) return 0;
  memset(p, 0xCD, size);
  dead_one *d = dead_find(p); d->at = p; d->size = size;
  return p;
}
__attribute__((unused, noinline)) static void *dead_calloc(size_t a, size_t b) { void *p = dead_malloc(a * b); if (p) memset(p, 0, a * b); return p; }
__attribute__((unused, noinline)) static void dead_free(void *p) {
  if (!p) return;
  if ((size_t)p & 0xFFFF) { (free)(p); return; }
  dead_one *d = dead_find(p);
  if (!d->at) { (free)(p); return; }
  if (d->who[0]) __builtin_trap(); // twice
  RtlCaptureStackBackTrace(1, 14, d->who, 0);
  VirtualFree(p, 0, 0x4000);
}
__attribute__((unused, noinline)) static void *dead_realloc(void *p, size_t size) {
  if (!p) return dead_malloc(size);
  if (((size_t)p & 0xFFFF) || !dead_find(p)->at) return (realloc)(p, size);
  size_t old = dead_find(p)->size; void *n = dead_malloc(size);
  if (n) memcpy(n, p, old < size ? old : size), dead_free(p);
  return n;
}
#define malloc dead_malloc
#define calloc dead_calloc
#define realloc dead_realloc
#define free dead_free
#endif
