// Makes 3 million numbers and sorts them. qsort of C calls a function for each step, so a small quicksort is here.
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { SIZE = 3000000 };

static void sort(i64 *a, i64 n) {
  while (n > 20) {
    i64 x = a[0], y = a[n / 2], z = a[n - 1];
    i64 middle = x < y ? (y < z ? y : x < z ? z : x) : (x < z ? x : y < z ? z : y);
    i64 i = -1, j = n;
    while (1) {
      do i++; while (a[i] < middle);
      do j--; while (middle < a[j]);
      if (i >= j) break;
      i64 swap = a[i]; a[i] = a[j]; a[j] = swap;
    }
    i64 left = j + 1; // the short part is sorted by a call, the long one by the loop
    if (left < n - left) { sort(a, left); a += left; n -= left; }
    else { sort(a + left, n - left); n = left; }
  }
  for (i64 i = 1; i < n; i++) {
    i64 item = a[i], at = i;
    for (; at > 0 && item < a[at - 1]; at--) a[at] = a[at - 1];
    a[at] = item;
  }
}

int main(void) {
  i64 *list = malloc(SIZE * sizeof *list), x = 42, sum = 0;
  if (!list) return 1;
  for (int i = 0; i < SIZE; i++) list[i] = x = (x * 1103515245 + 12345) % 2147483648;
  sort(list, SIZE);
  for (int i = 0; i < SIZE; i++) sum += list[i] % 1000 * (i % 1000);
  printf("%lld %lld %lld\n", list[0], list[SIZE - 1], sum);
  free(list);
}
