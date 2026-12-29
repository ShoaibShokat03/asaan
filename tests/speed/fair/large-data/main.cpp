// 40 million small numbers, one byte each: fills them, adds neighbours, and counts how often each value is there.
#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
  constexpr size_t size = 40000000;
  std::vector<uint8_t> data(size);
  std::array<int64_t, 256> counts{};
  int64_t x = 42, sum = 0;
  for (size_t i = 0; i < size; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    data[i] = static_cast<uint8_t>(x >> 16 & 255);
  }
  for (int round = 1; round <= 3; round++) {
    for (size_t i = 1; i < size; i++) data[i] = static_cast<uint8_t>((data[i] + data[i - 1]) & 255);
    for (uint8_t value : data) counts[value] += round;
  }
  for (size_t i = 0; i < 256; i++) sum += counts[i] * static_cast<int64_t>(i);
  std::cout << sum << ' ' << counts[0] << ' ' << counts[255] << '\n';
}
