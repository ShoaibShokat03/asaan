// The edit distance of two lists: how many changes make one the same as the other?
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { SIZE = 12000 };

static i64 *list(void) {
  i64 *l = malloc((SIZE + 1) * sizeof *l);
  if (!l) exit(1);
  return l;
}
static i64 min(i64 a, i64 b) { return a < b ? a : b; }

int main(void) {
  i64 *a = list(), *b = list(), *before = list(), *now = list(), x = 42;
  for (int i = 0; i < SIZE; i++) {
    x = (x * 1103515245 + 12345) % 2147483648; a[i] = (x >> 16) % 4;
    x = (x * 1103515245 + 12345) % 2147483648; b[i] = (x >> 16) % 4;
  }
  for (int j = 0; j <= SIZE; j++) before[j] = now[j] = j;
  for (int i = 0; i < SIZE; i++) {
    now[0] = i + 1;
    for (int j = 0; j < SIZE; j++) {
      i64 change = before[j] + (a[i] == b[j] ? 0 : 1);
      now[j + 1] = min(change, min(before[j + 1], now[j]) + 1);
    }
    i64 *swap = before; before = now; now = swap;
  }
  printf("%lld\n", before[SIZE]);
  free(a); free(b); free(before); free(now);
}
