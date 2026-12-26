// The work without the web. WORK picks the part and N its size, as in the other languages. C++ has no JSON built in, so it has none here.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
using std::cout;

static void primes(int64_t n) {
  int64_t count = 0, sum = 0;
  for (int64_t i = 2; i <= n; i++) {
    bool prime = true;
    for (int64_t d = 2; d * d <= i; d++) if (i % d == 0) { prime = false; break; }
    if (prime) { count++; sum += i; }
  }
  cout << count << ' ' << sum << '\n';
}

static void words(int64_t n) {
  int64_t x = 42;
  std::string text;
  for (int64_t i = 0; i < n; i++) {
    x = x * 16807 % 2147483647;
    if (i) text += ' ';
    text += 'w';
    text += std::to_string(x % 5000);
  }
  std::unordered_map<std::string_view, int64_t> counts;
  std::string_view rest = text;
  while (true) {
    const size_t space = rest.find(' ');
    counts[rest.substr(0, space)]++;
    if (space == rest.npos) break;
    rest.remove_prefix(space + 1);
  }
  cout << text.size() << ' ' << counts.size() << ' ' << counts["w7"] << '\n';
}

static void sorting(int64_t n) {
  int64_t x = 42, sum = 0;
  std::vector<int64_t> list;
  for (int64_t i = 0; i < n; i++) { x = x * 16807 % 2147483647; list.push_back(x); }
  std::sort(list.begin(), list.end());
  for (int64_t i = 0; i < n; i++) sum += list[i] % 1000 * (i % 1000);
  cout << list.front() << ' ' << list.back() << ' ' << sum << '\n';
}

struct Node { std::unique_ptr<Node> left, right; };
static std::unique_ptr<Node> tree(int depth) {
  auto node = std::make_unique<Node>();
  if (depth) { node->left = tree(depth - 1); node->right = tree(depth - 1); }
  return node;
}
static int64_t count_nodes(const Node &node) { return 1 + (node.left ? count_nodes(*node.left) : 0) + (node.right ? count_nodes(*node.right) : 0); }
static void objects(int64_t n) {
  int64_t sum = 0;
  for (int64_t i = 0; i < n; i++) sum += count_nodes(*tree(14));
  cout << sum << '\n';
}

// Not every language here has a square root built in, so all of them use this one.
static double root(double x) { double r = x / 2 + 0.5; for (int i = 0; i < 12; i++) r = (r + x / r) / 2; return r; }
struct Body { double x, y, z, vx, vy, vz, mass; };
static void nbody(int64_t n) {
  std::vector<Body> bodies = {{0, 0, 0, 0, 0, 0, 39.5}, {4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037}, {8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011},
    {12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017}, {15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002}};
  for (int64_t step = 0; step < n; step++) {
    for (size_t i = 0; i < bodies.size(); i++) for (size_t j = i + 1; j < bodies.size(); j++) {
      Body &a = bodies[i], &b = bodies[j];
      const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z, square = dx * dx + dy * dy + dz * dz, force = 0.01 / (square * root(square));
      a.vx -= dx * b.mass * force; a.vy -= dy * b.mass * force; a.vz -= dz * b.mass * force;
      b.vx += dx * a.mass * force; b.vy += dy * a.mass * force; b.vz += dz * a.mass * force;
    }
    for (Body &a : bodies) { a.x += 0.01 * a.vx; a.y += 0.01 * a.vy; a.z += 0.01 * a.vz; }
  }
  double e = 0;
  for (size_t i = 0; i < bodies.size(); i++) {
    const Body &a = bodies[i];
    e += 0.5 * a.mass * (a.vx * a.vx + a.vy * a.vy + a.vz * a.vz);
    for (size_t j = i + 1; j < bodies.size(); j++) { const Body &b = bodies[j]; const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z; e -= a.mass * b.mass / root(dx * dx + dy * dy + dz * dz); }
  }
  cout << static_cast<int64_t>(e * 1000000000.0) << '\n';
}

int main() {
  const char *name = std::getenv("WORK"), *size = std::getenv("N");
  const std::string work = name ? name : "primes";
  const int64_t n = size ? std::atoll(size) : 10;
  if (work == "primes") primes(n);
  else if (work == "words") words(n);
  else if (work == "sort") sorting(n);
  else if (work == "objects") objects(n);
  else if (work == "nbody") nbody(n);
  else return 1;
}
