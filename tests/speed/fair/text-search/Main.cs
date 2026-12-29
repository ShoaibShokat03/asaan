// 400,000 lines of 10 words: looks for "w77 " in each line, then splits the line and looks at each word.
using System.Text;

var b = new StringBuilder();
long x = 42;
for (int i = 0; i < 4_000_000; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  if (i > 0) b.Append(i % 10 == 0 ? '\n' : ' ');
  b.Append('w').Append((x >> 16) % 1000);
}
string text = b.ToString();
long lines = 0, hits = 0, places = 0, words = 0, letters = 0, starts = 0;
foreach (string line in text.Split('\n')) {
  lines++;
  int at = line.IndexOf("w77 ", StringComparison.Ordinal);
  if (at >= 0) { hits++; places += at; }
  foreach (string word in line.Split(' ')) {
    words++;
    letters += word.Length;
    if (word.StartsWith("w1", StringComparison.Ordinal)) starts++;
  }
}
Console.WriteLine($"{text.Length} {lines} {hits} {places} {words} {letters} {starts}");
