// Makes 2 million texts and counts them in a map, then asks for 400,000.
#include <cstdint>
#include <iostream>
#include <string>
#include <unordered_map>

int main() {
  std::unordered_map<std::string, int64_t> counts;
  int64_t x = 42, sum = 0, missing = 0;
  for (int i = 0; i < 2000000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    counts["key" + std::to_string((x >> 8) % 200000)]++;
  }
  for (int i = 0; i < 400000; i++) {
    const auto found = counts.find("key" + std::to_string(i));
    if (found != counts.end()) sum += found->second * (i % 7); else missing++;
  }
  std::cout << counts.size() << ' ' << sum << ' ' << missing << '\n';
}
