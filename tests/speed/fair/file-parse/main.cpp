// Writes a file of a million lines such as "17,name42,1234", reads it back, splits it and adds up the numbers.
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

static int64_t number(std::string_view text) { // stops the program when it is not a number
  int64_t n = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), n);
  if (error != std::errc() || end != text.data() + text.size()) std::exit(1);
  return n;
}
static std::string_view cut(std::string_view &text, char mark) { // the part before the mark. `text` keeps the rest
  const size_t at = text.find(mark);
  const auto part = text.substr(0, at);
  text = at == text.npos ? std::string_view() : text.substr(at + 1);
  return part;
}

int main() {
  {
    std::string text;
    int64_t x = 42;
    for (int i = 1; i <= 1000000; i++) {
      x = (x * 1103515245 + 12345) % 2147483648;
      if (i > 1) text += '\n';
      text += std::to_string(i);
      text += ",name";
      text += std::to_string(x % 1000);
      text += ',';
      text += std::to_string((x >> 8) % 100000);
    }
    std::ofstream file("fair-data.txt", std::ios::binary);
    if (!file.write(text.data(), static_cast<std::streamsize>(text.size()))) return 1;
  }
  std::ifstream file("fair-data.txt", std::ios::binary | std::ios::ate);
  std::string data(static_cast<size_t>(file.tellg()), '\0');
  file.seekg(0);
  if (!file.read(data.data(), static_cast<std::streamsize>(data.size()))) return 1;

  int64_t lines = 0, ids = 0, names = 0, total = 0;
  for (std::string_view rest = data; !rest.empty();) {
    auto line = cut(rest, '\n');
    const int64_t id = number(cut(line, ','));
    names += static_cast<int64_t>(cut(line, ',').size());
    total += number(line) * (id % 10);
    ids += id;
    lines++;
  }
  std::cout << lines << ' ' << ids << ' ' << names << ' ' << total << '\n';
}
