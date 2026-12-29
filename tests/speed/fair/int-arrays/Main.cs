// The edit distance of two lists: how many changes make one the same as the other?
const int size = 12000;
var a = new long[size];
var b = new long[size];
var before = new long[size + 1];
var now = new long[size + 1];
long x = 42;
for (int i = 0; i < size; i++) {
  x = Next(x); a[i] = (x >> 16) % 4;
  x = Next(x); b[i] = (x >> 16) % 4;
}
for (int j = 0; j <= size; j++) before[j] = now[j] = j;
for (int i = 0; i < size; i++) {
  now[0] = i + 1;
  for (int j = 0; j < size; j++) {
    long change = before[j] + (a[i] == b[j] ? 0 : 1);
    now[j + 1] = Math.Min(change, Math.Min(before[j + 1], now[j]) + 1);
  }
  (before, now) = (now, before);
}
Console.WriteLine(before[size]);

static long Next(long x) => (x * 1103515245 + 12345) % 2147483648;
