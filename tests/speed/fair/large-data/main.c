// 40 million small numbers, one byte each: fills them, adds neighbours, and counts how often each value is there.
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { SIZE = 40000000 };

int main(void) {
  unsigned char *data = malloc(SIZE);
  if (!data) return 1;
  i64 x = 42, counts[256] = {0}, sum = 0;
  for (int i = 0; i < SIZE; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    data[i] = (unsigned char)(x >> 16 & 255);
  }
  for (int round = 1; round <= 3; round++) {
    for (int i = 1; i < SIZE; i++) data[i] = (unsigned char)((data[i] + data[i - 1]) & 255);
    for (int i = 0; i < SIZE; i++) counts[data[i]] += round;
  }
  for (int i = 0; i < 256; i++) sum += counts[i] * i;
  printf("%lld %lld %lld\n", sum, counts[0], counts[255]);
  free(data);
}
