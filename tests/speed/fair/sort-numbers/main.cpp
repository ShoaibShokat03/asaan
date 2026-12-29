// Makes 3 million numbers and sorts them.
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
  constexpr int size = 3000000;
  std::vector<int64_t> list;
  list.reserve(size);
  int64_t x = 42, sum = 0;
  for (int i = 0; i < size; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    list.push_back(x);
  }
  std::sort(list.begin(), list.end());
  for (int i = 0; i < size; i++) sum += list[i] % 1000 * (i % 1000);
  std::cout << list.front() << ' ' << list.back() << ' ' << sum << '\n';
}
