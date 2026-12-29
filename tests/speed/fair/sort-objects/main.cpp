// Sorts 400,000 people by a number, and then the first list again by a text.
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

struct Person { int64_t id, score; std::string name; };

static int64_t check(const std::vector<Person> &list) {
  int64_t sum = 0;
  for (size_t i = 0; i < list.size(); i++) sum += list[i].id % 1000 * static_cast<int64_t>(i % 1000);
  return sum;
}

int main() {
  constexpr int size = 400000;
  std::vector<Person> people;
  people.reserve(size);
  int64_t x = 42;
  for (int i = 0; i < size; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    people.push_back({i, x, "n" + std::to_string(x)});
  }
  auto by_score = people, by_name = people;
  std::sort(by_score.begin(), by_score.end(), [](const Person &a, const Person &b) { return a.score < b.score; });
  std::sort(by_name.begin(), by_name.end(), [](const Person &a, const Person &b) { return a.name < b.name; });
  std::cout << check(by_score) << ' ' << by_score[0].name << ' ' << check(by_name) << ' ' << by_name[0].name << '\n';
}
