// Collatz: which start up to a million needs the most steps to reach 1?
#include <cstdint>
#include <iostream>

int main() {
  int64_t best = 0, most = 0;
  for (int64_t start = 1; start <= 1000000; start++) {
    int64_t n = start, steps = 0;
    while (n != 1) {
      n = n % 2 == 0 ? n / 2 : n * 3 + 1;
      steps++;
    }
    if (steps > most) { most = steps; best = start; }
  }
  std::cout << best << ' ' << most << '\n';
}
