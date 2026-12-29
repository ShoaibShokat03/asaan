// Writes a file of a million lines such as "17,name42,1234", reads it back, splits it and adds up the numbers.
using System.Text;

WriteFile();
long lines = 0, ids = 0, names = 0, total = 0;
foreach (string line in File.ReadAllText("fair-data.txt").Split('\n')) {
  string[] parts = line.Split(',');
  long id = long.Parse(parts[0]);
  names += parts[1].Length;
  total += long.Parse(parts[2]) * (id % 10);
  ids += id;
  lines++;
}
Console.WriteLine($"{lines} {ids} {names} {total}");

static void WriteFile() {
  var b = new StringBuilder();
  long x = 42;
  for (int i = 1; i <= 1_000_000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    if (i > 1) b.Append('\n');
    b.Append(i).Append(",name").Append(x % 1000).Append(',').Append((x >> 8) % 100000);
  }
  File.WriteAllText("fair-data.txt", b.ToString());
}
