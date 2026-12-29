// Collatz: which start up to a million needs the most steps to reach 1?
long best = 0, most = 0;
for (long start = 1; start <= 1_000_000; start++) {
  long n = start, steps = 0;
  while (n != 1) {
    n = n % 2 == 0 ? n / 2 : n * 3 + 1;
    steps++;
  }
  if (steps > most) { most = steps; best = start; }
}
Console.WriteLine($"{best} {most}");
