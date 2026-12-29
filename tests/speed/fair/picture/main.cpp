// A picture of 1920 x 1080: makes the colours, turns them to gray, and blurs the gray picture 20 times.
#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

int main() {
  constexpr int width = 1920, height = 1080, points = width * height;
  std::vector<uint8_t> colours(points * 3), gray(points);
  int64_t x = 42;
  for (int i = 0; i < points; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    colours[i * 3] = static_cast<uint8_t>(i % width & 255);
    colours[i * 3 + 1] = static_cast<uint8_t>(i / width & 255);
    colours[i * 3 + 2] = static_cast<uint8_t>(x >> 16 & 255);
  }
  for (int i = 0; i < points; i++) gray[i] = static_cast<uint8_t>((colours[i * 3] * 77 + colours[i * 3 + 1] * 150 + colours[i * 3 + 2] * 29) >> 8);
  auto next = gray;
  for (int round = 0; round < 20; round++) {
    for (int row = 1; row < height - 1; row++)
      for (int at = row * width + 1; at < (row + 1) * width - 1; at++) {
        const int sum = gray[at - width - 1] + gray[at - width] + gray[at - width + 1]
          + gray[at - 1] + gray[at] + gray[at + 1]
          + gray[at + width - 1] + gray[at + width] + gray[at + width + 1];
        next[at] = static_cast<uint8_t>(sum / 9);
      }
    std::swap(gray, next);
  }
  int64_t check = 0;
  for (uint8_t value : gray) check = (check * 31 + value) % 1000000007;
  std::cout << check << '\n';
}
