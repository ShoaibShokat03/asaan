// Makes 10 million small objects. A list keeps the last ones, so each new object takes the place of an old one.
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

struct Point { int64_t x, y; };

int main() {
  constexpr int count = 10000000;
  std::vector<std::unique_ptr<Point>> places;
  for (int i = 0; i < 1000; i++) places.push_back(std::make_unique<Point>(i, 0));
  int64_t x = 42, sum = 0;
  for (int i = 1; i <= count; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    auto &place = places[(x >> 16) % 1000];
    sum += place->x - place->y;
    place = std::make_unique<Point>(i, x % 1000);
  }
  std::cout << sum << '\n';
}
