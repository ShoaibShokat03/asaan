// Writes a log of 800,000 lines, reads it back, finds the errors and one address, and says which services had the most errors.
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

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
    for (int i = 1; i <= 800000; i++) {
      x = (x * 1103515245 + 12345) % 2147483648;
      const int64_t r = x >> 8;
      if (i > 1) text += '\n';
      text += std::to_string(i);
      text += r % 100 < 3 ? " ERROR service" : r % 100 < 10 ? " WARN service" : " INFO service";
      text += std::to_string((r >> 3) % 20);
      text += " GET /items/";
      text += std::to_string(r % 5000);
      text += " took ";
      text += std::to_string((r >> 5) % 900);
      text += " ms";
    }
    std::ofstream file("fair-data.txt", std::ios::binary);
    if (!file.write(text.data(), static_cast<std::streamsize>(text.size()))) return 1;
  }
  std::ifstream file("fair-data.txt", std::ios::binary | std::ios::ate);
  std::string data(static_cast<size_t>(file.tellg()), '\0');
  file.seekg(0);
  if (!file.read(data.data(), static_cast<std::streamsize>(data.size()))) return 1;

  int64_t lines = 0, found = 0, errors = 0, time = 0;
  std::unordered_map<std::string_view, int64_t> counts;
  for (std::string_view rest = data; !rest.empty();) {
    const auto line = cut(rest, '\n');
    lines++;
    if (line.find("/items/777 ") != line.npos) found++;
    if (line.find(" ERROR ") != line.npos) {
      std::vector<std::string_view> parts;
      for (auto left = line; !left.empty();) parts.push_back(cut(left, ' '));
      errors++;
      time += number(parts.at(6));
      counts[parts.at(2)]++;
    }
  }
  std::vector<std::pair<std::string_view, int64_t>> services(counts.begin(), counts.end());
  std::sort(services.begin(), services.end(), [](const auto &a, const auto &b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
  std::cout << lines << ' ' << found << ' ' << errors << ' ' << time;
  for (int i = 0; i < 3; i++) std::cout << ' ' << services.at(i).first << ':' << services.at(i).second;
  std::cout << '\n';
}
