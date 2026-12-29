// Fibonacci with a function that calls itself: only calls and adding.
#include <cstdint>
#include <iostream>

static int64_t fib(int64_t n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

int main() { std::cout << fib(41) << '\n'; }
