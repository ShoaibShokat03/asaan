// Fibonacci with a function that calls itself: only calls and adding.
Console.WriteLine(Fib(41));

static long Fib(long n) => n < 2 ? n : Fib(n - 1) + Fib(n - 2);
