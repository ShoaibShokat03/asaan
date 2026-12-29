// Makes 10 million small objects. A list keeps the last ones, so each new object takes the place of an old one.
var places = new List<Point>();
for (int i = 0; i < 1000; i++) places.Add(new Point(i, 0));
long x = 42, sum = 0;
for (int i = 1; i <= 10_000_000; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  int at = (int)((x >> 16) % 1000);
  var old = places[at];
  sum += old.X - old.Y;
  places[at] = new Point(i, x % 1000);
}
Console.WriteLine(sum);

class Point(long x, long y) { public readonly long X = x, Y = y; }
