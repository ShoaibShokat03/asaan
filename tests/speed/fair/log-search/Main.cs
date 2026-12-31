// Writes a log of 800,000 lines, reads it back, finds the errors and one address, and says which services had the most errors.
using System.Text;

WriteLog();
long lines = 0, found = 0, errors = 0, time = 0;
var counts = new Dictionary<string, long>();
foreach (string line in File.ReadAllText("fair-data.txt").Split('\n')) {
  lines++;
  if (line.Contains("/items/777 ", StringComparison.Ordinal)) found++;
  if (line.Contains(" ERROR ", StringComparison.Ordinal)) {
    string[] parts = line.Split(' ');
    errors++;
    time += long.Parse(parts[6]);
    counts[parts[2]] = counts.GetValueOrDefault(parts[2]) + 1;
  }
}
var services = counts.ToList();
services.Sort((a, b) => a.Value != b.Value ? b.Value.CompareTo(a.Value) : string.CompareOrdinal(a.Key, b.Key));
Console.WriteLine($"{lines} {found} {errors} {time} {string.Join(' ', services.Take(3).Select(s => $"{s.Key}:{s.Value}"))}");

static void WriteLog() {
  var b = new StringBuilder();
  long x = 42;
  for (int i = 1; i <= 800_000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    long r = x >> 8;
    if (i > 1) b.Append('\n');
    b.Append(i).Append(r % 100 < 3 ? " ERROR service" : r % 100 < 10 ? " WARN service" : " INFO service").Append((r >> 3) % 20);
    b.Append(" GET /items/").Append(r % 5000).Append(" took ").Append((r >> 5) % 900).Append(" ms");
  }
  File.WriteAllText("fair-data.txt", b.ToString());
}
