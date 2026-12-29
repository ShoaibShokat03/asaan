// Finds the prime numbers up to 2 million on several cores, in 40 parts. The first word says how many cores, 4 without it.
const int parts = 40, partSize = 50000;
int cores = args.Length > 0 ? int.Parse(args[0]) : 4;
var results = new (long Count, long Sum)[parts];
int next = -1;
var threads = new Thread[cores];
for (int i = 0; i < cores; i++) {
  threads[i] = new Thread(() => { for (int part; (part = Interlocked.Increment(ref next)) < parts;) results[part] = Work(part); });
  threads[i].Start();
}
foreach (var thread in threads) thread.Join();
long count = 0, sum = 0;
foreach (var found in results) { count += found.Count; sum += found.Sum; }
Console.WriteLine($"{count} {sum}");

static (long, long) Work(long part) {
  long count = 0, sum = 0;
  for (long n = part * partSize + 1; n <= (part + 1) * partSize; n++) {
    bool isPrime = n > 1;
    for (long d = 2; d * d <= n; d++) if (n % d == 0) { isPrime = false; break; }
    if (isPrime) { count++; sum += n; }
  }
  return (count, sum);
}
