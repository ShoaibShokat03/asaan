// 40 million small numbers, one byte each: fills them, adds neighbours, and counts how often each value is there.
var data = new byte[40_000_000];
var counts = new long[256];
long x = 42, sum = 0;
for (int i = 0; i < data.Length; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  data[i] = (byte)(x >> 16 & 255);
}
for (int round = 1; round <= 3; round++) {
  for (int i = 1; i < data.Length; i++) data[i] = (byte)(data[i] + data[i - 1] & 255);
  foreach (byte value in data) counts[value] += round;
}
for (int i = 0; i < counts.Length; i++) sum += counts[i] * i;
Console.WriteLine($"{sum} {counts[0]} {counts[255]}");
