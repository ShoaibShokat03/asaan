// Two tables of 800 x 800 fractions, multiplied. The values are whole, so the sum is exact.
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { SIZE = 800 };

static double *table(void) {
  double *t = calloc((size_t)SIZE * SIZE, sizeof *t);
  if (!t) exit(1);
  return t;
}

int main(void) {
  double *a = table(), *b = table(), *c = table();
  for (int i = 0; i < SIZE; i++)
    for (int j = 0; j < SIZE; j++) {
      a[i * SIZE + j] = (i * 3 + j * 7) % 100;
      b[i * SIZE + j] = (i * 5 + j * 11) % 100;
    }
  for (int i = 0; i < SIZE; i++)
    for (int k = 0; k < SIZE; k++) {
      double value = a[i * SIZE + k];
      for (int j = 0; j < SIZE; j++) c[i * SIZE + j] += value * b[k * SIZE + j];
    }
  double sum = 0, corner = 0;
  for (int i = 0; i < SIZE * SIZE; i++) sum += c[i];
  for (int i = 0; i < SIZE; i++) corner += c[i * SIZE + i];
  printf("%lld %lld\n", (i64)sum, (i64)corner);
  free(a); free(b); free(c);
}
