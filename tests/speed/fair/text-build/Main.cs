// Builds one text of 2 million lines, about 40 MB, and adds up its bytes.
using System.Text;

var b = new StringBuilder();
long x = 42, sum = 0;
for (int i = 1; i <= 2_000_000; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  b.Append("item ").Append(i).Append(": ").Append(x % 100000).Append('\n');
}
string text = b.ToString();
foreach (char c in text) sum += c;
Console.WriteLine($"{text.Length} {sum}");
