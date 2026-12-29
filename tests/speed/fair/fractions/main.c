// The Mandelbrot picture: how many steps do all points need together?
#include <stdio.h>
typedef long long i64;

static i64 steps_of(double cr, double ci) {
  double r = 0, i = 0;
  i64 steps = 0;
  while (steps < 300 && r * r + i * i <= 4.0) {
    double next = r * r - i * i + cr;
    i = 2.0 * r * i + ci;
    r = next;
    steps++;
  }
  return steps;
}

int main(void) {
  i64 total = 0;
  for (int y = 0; y < 1000; y++)
    for (int x = 0; x < 1000; x++) total += steps_of(x * 0.0025 - 2.0, y * 0.0025 - 1.25);
  printf("%lld\n", total);
}
