// Counts 3 million numbers in a map, then asks for 3 million.
#include <cstdint>
#include <iostream>
#include <unordered_map>

int main() {
  constexpr int count = 3000000;
  std::unordered_map<int64_t, int64_t> counts;
  int64_t x = 42, sum = 0, missing = 0;
  for (int i = 0; i < count; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    counts[(x >> 8) % 500000]++;
  }
  for (int i = 0; i < count; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    const auto found = counts.find((x >> 8) % 1000000);
    if (found != counts.end()) sum += found->second; else missing++;
  }
  std::cout << counts.size() << ' ' << sum << ' ' << missing << '\n';
}
