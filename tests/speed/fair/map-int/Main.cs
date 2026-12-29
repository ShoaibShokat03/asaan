// Counts 3 million numbers in a map, then asks for 3 million.
const int count = 3_000_000;
var counts = new Dictionary<long, long>();
long x = 42, sum = 0, missing = 0;
for (int i = 0; i < count; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  long key = (x >> 8) % 500000;
  counts[key] = counts.GetValueOrDefault(key) + 1;
}
for (int i = 0; i < count; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  if (counts.TryGetValue((x >> 8) % 1000000, out long n)) sum += n; else missing++;
}
Console.WriteLine($"{counts.Count} {sum} {missing}");
