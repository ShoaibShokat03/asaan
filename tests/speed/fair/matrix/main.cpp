// Two tables of 800 x 800 fractions, multiplied. The values are whole, so the sum is exact.
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
  constexpr size_t size = 800;
  std::vector<double> a(size * size), b(size * size), c(size * size);
  for (size_t i = 0; i < size; i++)
    for (size_t j = 0; j < size; j++) {
      a[i * size + j] = static_cast<double>((i * 3 + j * 7) % 100);
      b[i * size + j] = static_cast<double>((i * 5 + j * 11) % 100);
    }
  for (size_t i = 0; i < size; i++)
    for (size_t k = 0; k < size; k++) {
      const double value = a[i * size + k];
      for (size_t j = 0; j < size; j++) c[i * size + j] += value * b[k * size + j];
    }
  double sum = 0, corner = 0;
  for (double value : c) sum += value;
  for (size_t i = 0; i < size; i++) corner += c[i * size + i];
  std::cout << static_cast<int64_t>(sum) << ' ' << static_cast<int64_t>(corner) << '\n';
}
