// The edit distance of two lists: how many changes make one the same as the other?
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

int main() {
  constexpr int size = 12000;
  std::vector<int64_t> a(size), b(size), before(size + 1), now(size + 1);
  int64_t x = 42;
  for (int i = 0; i < size; i++) {
    x = (x * 1103515245 + 12345) % 2147483648; a[i] = (x >> 16) % 4;
    x = (x * 1103515245 + 12345) % 2147483648; b[i] = (x >> 16) % 4;
  }
  for (int j = 0; j <= size; j++) before[j] = now[j] = j;
  for (int i = 0; i < size; i++) {
    now[0] = i + 1;
    for (int j = 0; j < size; j++) {
      const int64_t change = before[j] + (a[i] == b[j] ? 0 : 1);
      now[j + 1] = std::min(change, std::min(before[j + 1], now[j]) + 1);
    }
    std::swap(before, now);
  }
  std::cout << before[size] << '\n';
}
