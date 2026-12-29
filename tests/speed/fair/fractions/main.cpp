// The Mandelbrot picture: how many steps do all points need together?
#include <cstdint>
#include <iostream>

static int64_t steps_of(double cr, double ci) {
  double r = 0, i = 0;
  int64_t steps = 0;
  while (steps < 300 && r * r + i * i <= 4.0) {
    const double next = r * r - i * i + cr;
    i = 2.0 * r * i + ci;
    r = next;
    steps++;
  }
  return steps;
}

int main() {
  int64_t total = 0;
  for (int y = 0; y < 1000; y++)
    for (int x = 0; x < 1000; x++) total += steps_of(x * 0.0025 - 2.0, y * 0.0025 - 1.25);
  std::cout << total << '\n';
}
