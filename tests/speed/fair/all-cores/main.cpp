// Finds the prime numbers up to 2 million on several cores, in 40 parts. The first word says how many cores, 4 without it.
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>

constexpr int64_t parts = 40, part_size = 50000;
struct Found { int64_t count = 0, sum = 0; };

static Found work(int64_t part) {
  Found found;
  for (int64_t n = part * part_size + 1; n <= (part + 1) * part_size; n++) {
    bool is_prime = n > 1;
    for (int64_t d = 2; d * d <= n; d++) if (n % d == 0) { is_prime = false; break; }
    if (is_prime) { found.count++; found.sum += n; }
  }
  return found;
}

int main(int argc, char **argv) {
  const int cores = argc > 1 ? std::atoi(argv[1]) : 4;
  std::vector<Found> results(parts);
  std::atomic<int64_t> next = 0;
  std::vector<std::thread> threads;
  for (int i = 0; i < cores; i++)
    threads.emplace_back([&] { for (int64_t part; (part = next++) < parts;) results[part] = work(part); });
  for (auto &thread : threads) thread.join();
  Found all;
  for (const Found &found : results) { all.count += found.count; all.sum += found.sum; }
  std::cout << all.count << ' ' << all.sum << '\n';
}
