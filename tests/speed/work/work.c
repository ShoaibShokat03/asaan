// The work without the web. WORK picks the part and N its size, as in the other languages. C has no map and no JSON, so there is a small map here, and no JSON.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *need(void *p) { if (!p) { fputs("no memory\n", stderr); exit(1); } return p; }

static void primes(int64_t n) {
  int64_t count = 0, sum = 0;
  for (int64_t i = 2; i <= n; i++) {
    int prime = 1;
    for (int64_t d = 2; d * d <= i; d++) if (i % d == 0) { prime = 0; break; }
    if (prime) { count++; sum += i; }
  }
  printf("%lld %lld\n", (long long)count, (long long)sum);
}

// A word points into the text. The map grows when it is half full.
typedef struct { const char *text; size_t length; int64_t count; } Entry;
static uint64_t hash_of(const char *s, size_t n) { uint64_t h = 1469598103934665603u; for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211u; return h; }
static Entry *place(Entry *map, size_t size, const char *s, size_t n) {
  size_t i = hash_of(s, n) & (size - 1);
  while (map[i].text && (map[i].length != n || memcmp(map[i].text, s, n))) i = (i + 1) & (size - 1);
  return &map[i];
}
static void words(int64_t n) {
  int64_t x = 42;
  size_t length = 0, room = 64;
  char *text = need(malloc(room));
  for (int64_t i = 0; i < n; i++) {
    x = x * 16807 % 2147483647;
    if (room - length < 32) text = need(realloc(text, room *= 2));
    length += (size_t)snprintf(text + length, 32, i ? " w%d" : "w%d", (int)(x % 5000));
  }
  size_t size = 16, used = 0;
  Entry *map = need(calloc(size, sizeof *map));
  for (const char *s = text, *end = text + length; s < end;) {
    const char *space = memchr(s, ' ', (size_t)(end - s));
    size_t l = (size_t)((space ? space : end) - s);
    Entry *e = place(map, size, s, l);
    if (!e->text) {
      if (++used * 2 > size) {
        Entry *more = need(calloc(size * 2, sizeof *more));
        for (size_t i = 0; i < size; i++) if (map[i].text) *place(more, size * 2, map[i].text, map[i].length) = map[i];
        free(map); map = more; size *= 2; e = place(map, size, s, l);
      }
      e->text = s; e->length = l;
    }
    e->count++;
    s += l + 1;
  }
  printf("%zu %zu %lld\n", length, used, (long long)place(map, size, "w7", 2)->count);
  free(map); free(text);
}

static int compare(const void *a, const void *b) { int64_t x = *(const int64_t *)a, y = *(const int64_t *)b; return (x > y) - (x < y); }
static void sorting(int64_t n) {
  int64_t x = 42, sum = 0;
  int64_t *list = need(malloc((size_t)n * sizeof *list));
  for (int64_t i = 0; i < n; i++) list[i] = x = x * 16807 % 2147483647;
  qsort(list, (size_t)n, sizeof *list, compare);
  for (int64_t i = 0; i < n; i++) sum += list[i] % 1000 * (i % 1000);
  printf("%lld %lld %lld\n", (long long)list[0], (long long)list[n - 1], (long long)sum);
  free(list);
}

typedef struct Node { struct Node *left, *right; } Node;
static Node *tree(int depth) {
  Node *node = need(malloc(sizeof *node));
  if (depth == 0) *node = (Node){0};
  else { node->left = tree(depth - 1); node->right = tree(depth - 1); }
  return node;
}
static int64_t count_nodes(const Node *node) { return 1 + (node->left ? count_nodes(node->left) : 0) + (node->right ? count_nodes(node->right) : 0); }
static void free_tree(Node *node) { if (!node) return; free_tree(node->left); free_tree(node->right); free(node); }
static void objects(int64_t n) {
  int64_t sum = 0;
  for (int64_t i = 0; i < n; i++) { Node *t = tree(14); sum += count_nodes(t); free_tree(t); }
  printf("%lld\n", (long long)sum);
}

// Not every language here has a square root built in, so all of them use this one.
static double root(double x) { double r = x / 2 + 0.5; for (int i = 0; i < 12; i++) r = (r + x / r) / 2; return r; }
typedef struct { double x, y, z, vx, vy, vz, mass; } Body;
static void nbody(int64_t n) {
  Body b[5] = {{0, 0, 0, 0, 0, 0, 39.5}, {4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037}, {8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011},
    {12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017}, {15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002}};
  for (int64_t step = 0; step < n; step++) {
    for (int i = 0; i < 5; i++) for (int j = i + 1; j < 5; j++) {
      double dx = b[i].x - b[j].x, dy = b[i].y - b[j].y, dz = b[i].z - b[j].z, square = dx * dx + dy * dy + dz * dz, force = 0.01 / (square * root(square));
      b[i].vx -= dx * b[j].mass * force; b[i].vy -= dy * b[j].mass * force; b[i].vz -= dz * b[j].mass * force;
      b[j].vx += dx * b[i].mass * force; b[j].vy += dy * b[i].mass * force; b[j].vz += dz * b[i].mass * force;
    }
    for (int i = 0; i < 5; i++) { b[i].x += 0.01 * b[i].vx; b[i].y += 0.01 * b[i].vy; b[i].z += 0.01 * b[i].vz; }
  }
  double e = 0;
  for (int i = 0; i < 5; i++) {
    e += 0.5 * b[i].mass * (b[i].vx * b[i].vx + b[i].vy * b[i].vy + b[i].vz * b[i].vz);
    for (int j = i + 1; j < 5; j++) { double dx = b[i].x - b[j].x, dy = b[i].y - b[j].y, dz = b[i].z - b[j].z; e -= b[i].mass * b[j].mass / root(dx * dx + dy * dy + dz * dz); }
  }
  printf("%lld\n", (long long)(e * 1000000000.0));
}

int main(void) {
  const char *work = getenv("WORK"), *size = getenv("N");
  int64_t n = size ? atoll(size) : 10;
  if (!work || !strcmp(work, "primes")) primes(n);
  else if (!strcmp(work, "words")) words(n);
  else if (!strcmp(work, "sort")) sorting(n);
  else if (!strcmp(work, "objects")) objects(n);
  else if (!strcmp(work, "nbody")) nbody(n);
  else return 1;
}
