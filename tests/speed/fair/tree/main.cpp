// A sorted tree: 300,000 random keys go in, then 600,000 keys are looked for. Half of them are there.
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <memory>

struct Node {
  int64_t key;
  std::unique_ptr<Node> left = nullptr, right = nullptr;
};
static void insert(Node *at, int64_t key) {
  while (true) {
    auto &side = key < at->key ? at->left : at->right;
    if (!side) { side = std::make_unique<Node>(key); return; }
    at = side.get();
  }
}
static int64_t steps_to(const Node *at, int64_t key) { // below 0 when the key is not there
  int64_t steps = 0;
  while (at) {
    steps++;
    if (at->key == key) return steps;
    at = key < at->key ? at->left.get() : at->right.get();
  }
  return -steps;
}
static int64_t height(const Node *at) { return at ? 1 + std::max(height(at->left.get()), height(at->right.get())) : 0; }
static int64_t next(int64_t x) { return (x * 1103515245 + 12345) % 2147483648; }

int main() {
  constexpr int size = 300000;
  int64_t x = next(42), found = 0, steps = 0;
  auto root = std::make_unique<Node>(x);
  for (int i = 2; i <= size; i++) { x = next(x); insert(root.get(), x); }
  x = 42;
  for (int i = 1; i <= size * 2; i++) {
    x = next(x);
    const int64_t n = steps_to(root.get(), x);
    if (n > 0) { found++; steps += n; } else steps -= n;
  }
  std::cout << found << ' ' << steps << ' ' << height(root.get()) << '\n';
}
