// Makes 2 million texts and counts them in a map, then asks for 400,000. C has no map, so a small one is here. It grows when half full.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;

typedef struct { char *key; uint64_t hash; i64 count; } Entry; // key NULL: an empty place
typedef struct { Entry *all; size_t size, used; } Map;

static void *need(void *p) { if (!p) exit(1); return p; }
static uint64_t hash_of(const char *s) {
  uint64_t h = 14695981039346656037u;
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
  return h;
}
static Entry *find(const Map *m, const char *key, uint64_t hash) {
  size_t i = hash & (m->size - 1);
  while (m->all[i].key && (m->all[i].hash != hash || strcmp(m->all[i].key, key))) i = (i + 1) & (m->size - 1);
  return &m->all[i];
}
static void add_one(Map *m, const char *key) {
  uint64_t hash = hash_of(key);
  Entry *e = find(m, key, hash);
  if (!e->key) {
    if (++m->used * 2 > m->size) {
      Map more = {need(calloc(m->size * 2, sizeof(Entry))), m->size * 2, m->used};
      for (size_t i = 0; i < m->size; i++) if (m->all[i].key) *find(&more, m->all[i].key, m->all[i].hash) = m->all[i];
      free(m->all);
      *m = more;
      e = find(m, key, hash);
    }
    size_t length = strlen(key) + 1;
    e->key = memcpy(need(malloc(length)), key, length);
    e->hash = hash;
  }
  e->count++;
}
static void write_key(char *to, i64 n) { // "key" and the number. snprintf is slow for this
  char digits[24];
  int count = 0;
  do digits[count++] = (char)('0' + n % 10); while (n /= 10);
  memcpy(to, "key", 3);
  to += 3;
  while (count) *to++ = digits[--count];
  *to = 0;
}

int main(void) {
  Map counts = {need(calloc(16, sizeof(Entry))), 16, 0};
  char key[32];
  i64 x = 42, sum = 0, missing = 0;
  for (int i = 0; i < 2000000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    write_key(key, (x >> 8) % 200000);
    add_one(&counts, key);
  }
  for (int i = 0; i < 400000; i++) {
    write_key(key, i);
    const Entry *e = find(&counts, key, hash_of(key));
    if (e->key) sum += e->count * (i % 7); else missing++;
  }
  printf("%zu %lld %lld\n", counts.used, sum, missing);
  for (size_t i = 0; i < counts.size; i++) free(counts.all[i].key);
  free(counts.all);
}
