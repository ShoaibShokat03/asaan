// Builds one text of 2 million lines, about 40 MB, and adds up its bytes.
#include <cstdint>
#include <iostream>
#include <string>

int main() {
  std::string text;
  int64_t x = 42, sum = 0;
  for (int i = 1; i <= 2000000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    text += "item ";
    text += std::to_string(i);
    text += ": ";
    text += std::to_string(x % 100000);
    text += '\n';
  }
  for (unsigned char c : text) sum += c;
  std::cout << text.size() << ' ' << sum << '\n';
}
