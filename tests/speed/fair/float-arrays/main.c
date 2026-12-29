// Simple loops over lists of fractions: a[i] = b[i] * 0.5 + c[i], and back.
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { SIZE = 10000, ROUNDS = 20000 };

static double *list(void) {
  double *l = malloc(SIZE * sizeof *l);
  if (!l) exit(1);
  return l;
}

int main(void) {
  double *a = list(), *b = list(), *c = list();
  for (int i = 0; i < SIZE; i++) { a[i] = 0; b[i] = i % 7; c[i] = (i % 100) * 0.25; }
  for (int round = 0; round < ROUNDS; round++) {
    for (int i = 0; i < SIZE; i++) a[i] = b[i] * 0.5 + c[i];
    for (int i = 0; i < SIZE; i++) b[i] = a[i] * 0.5 + c[i];
  }
  double sum = 0;
  for (int i = 0; i < SIZE; i++) sum += a[i] - b[i] * 0.25;
  printf("%lld\n", (i64)(sum * 1000));
  free(a); free(b); free(c);
}
