// Makes 2 million texts and counts them in a map, then asks for 400,000.
var counts = new Dictionary<string, long>();
long x = 42, sum = 0, missing = 0;
for (int i = 0; i < 2_000_000; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  string key = $"key{(x >> 8) % 200000}";
  counts[key] = counts.GetValueOrDefault(key) + 1;
}
for (int i = 0; i < 400_000; i++) {
  if (counts.TryGetValue($"key{i}", out long n)) sum += n * (i % 7); else missing++;
}
Console.WriteLine($"{counts.Count} {sum} {missing}");
