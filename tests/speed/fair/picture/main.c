// A picture of 1920 x 1080: makes the colours, turns them to gray, and blurs the gray picture 20 times.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;
enum { WIDTH = 1920, HEIGHT = 1080, POINTS = WIDTH * HEIGHT };
typedef unsigned char byte;

static byte *bytes(size_t n) {
  byte *b = malloc(n);
  if (!b) exit(1);
  return b;
}

int main(void) {
  byte *colours = bytes(POINTS * 3), *gray = bytes(POINTS), *next = bytes(POINTS);
  i64 x = 42;
  for (int i = 0; i < POINTS; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    colours[i * 3] = (byte)(i % WIDTH & 255);
    colours[i * 3 + 1] = (byte)(i / WIDTH & 255);
    colours[i * 3 + 2] = (byte)(x >> 16 & 255);
  }
  for (int i = 0; i < POINTS; i++) gray[i] = (byte)((colours[i * 3] * 77 + colours[i * 3 + 1] * 150 + colours[i * 3 + 2] * 29) >> 8);
  memcpy(next, gray, POINTS);
  for (int round = 0; round < 20; round++) {
    for (int row = 1; row < HEIGHT - 1; row++)
      for (int at = row * WIDTH + 1; at < (row + 1) * WIDTH - 1; at++) {
        int sum = gray[at - WIDTH - 1] + gray[at - WIDTH] + gray[at - WIDTH + 1]
          + gray[at - 1] + gray[at] + gray[at + 1]
          + gray[at + WIDTH - 1] + gray[at + WIDTH] + gray[at + WIDTH + 1];
        next[at] = (byte)(sum / 9);
      }
    byte *swap = gray; gray = next; next = swap;
  }
  i64 check = 0;
  for (int i = 0; i < POINTS; i++) check = (check * 31 + gray[i]) % 1000000007;
  printf("%lld\n", check);
  free(colours); free(gray); free(next);
}
