// Fibonacci with a function that calls itself: only calls and adding.
#include <stdio.h>
typedef long long i64;

static i64 fib(i64 n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

int main(void) { printf("%lld\n", fib(41)); }
