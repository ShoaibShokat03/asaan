// Simple loops over lists of fractions: a[i] = b[i] * 0.5 + c[i], and back.
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
  constexpr int size = 10000, rounds = 20000;
  std::vector<double> a(size), b(size), c(size);
  for (int i = 0; i < size; i++) { b[i] = i % 7; c[i] = (i % 100) * 0.25; }
  for (int round = 0; round < rounds; round++) {
    for (int i = 0; i < size; i++) a[i] = b[i] * 0.5 + c[i];
    for (int i = 0; i < size; i++) b[i] = a[i] * 0.5 + c[i];
  }
  double sum = 0;
  for (int i = 0; i < size; i++) sum += a[i] - b[i] * 0.25;
  std::cout << static_cast<int64_t>(sum * 1000) << '\n';
}
