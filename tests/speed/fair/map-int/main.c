// Counts 3 million numbers in a map, then asks for 3 million. C has no map, so a small one is here. It grows when half full.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { COUNT = 3000000 };

typedef struct { i64 key, count; } Entry; // count 0: an empty place
typedef struct { Entry *all; size_t size, used; } Map;

static Entry *entries(size_t n) {
  Entry *e = calloc(n, sizeof *e);
  if (!e) exit(1);
  return e;
}
static Entry *find(const Map *m, i64 key) {
  uint64_t hash = (uint64_t)key * 11400714819323198485u;
  size_t i = (hash ^ hash >> 32) & (m->size - 1);
  while (m->all[i].count && m->all[i].key != key) i = (i + 1) & (m->size - 1);
  return &m->all[i];
}
static void add_one(Map *m, i64 key) {
  Entry *e = find(m, key);
  if (!e->count) {
    if (++m->used * 2 > m->size) {
      Map more = {entries(m->size * 2), m->size * 2, m->used};
      for (size_t i = 0; i < m->size; i++) if (m->all[i].count) *find(&more, m->all[i].key) = m->all[i];
      free(m->all);
      *m = more;
      e = find(m, key);
    }
    e->key = key;
  }
  e->count++;
}

int main(void) {
  Map counts = {entries(16), 16, 0};
  i64 x = 42, sum = 0, missing = 0;
  for (int i = 0; i < COUNT; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    add_one(&counts, (x >> 8) % 500000);
  }
  for (int i = 0; i < COUNT; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    i64 count = find(&counts, (x >> 8) % 1000000)->count;
    if (count) sum += count; else missing++;
  }
  printf("%zu %lld %lld\n", counts.used, sum, missing);
  free(counts.all);
}
