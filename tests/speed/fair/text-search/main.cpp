// 400,000 lines of 10 words: looks for "w77 " in each line, then splits the line and looks at each word.
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

// Calls `use` for each part between two marks.
template <class Use> static void split(std::string_view text, char mark, Use use) {
  while (true) {
    const size_t at = text.find(mark);
    use(text.substr(0, at));
    if (at == text.npos) return;
    text.remove_prefix(at + 1);
  }
}

int main() {
  std::string text;
  int64_t x = 42;
  for (int i = 0; i < 4000000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    if (i) text += i % 10 ? ' ' : '\n';
    text += 'w';
    text += std::to_string((x >> 16) % 1000);
  }
  int64_t lines = 0, hits = 0, places = 0, words = 0, letters = 0, starts = 0;
  split(text, '\n', [&](std::string_view line) {
    lines++;
    const size_t at = line.find("w77 ");
    if (at != line.npos) { hits++; places += static_cast<int64_t>(at); }
    split(line, ' ', [&](std::string_view word) {
      words++;
      letters += static_cast<int64_t>(word.size());
      if (word.starts_with("w1")) starts++;
    });
  });
  std::cout << text.size() << ' ' << lines << ' ' << hits << ' ' << places << ' ' << words << ' ' << letters << ' ' << starts << '\n';
}
