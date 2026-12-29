// Makes 3 million numbers and sorts them.
const int size = 3_000_000;
var list = new List<long>(size);
long x = 42, sum = 0;
for (int i = 0; i < size; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  list.Add(x);
}
list.Sort();
for (int i = 0; i < size; i++) sum += list[i] % 1000 * (i % 1000);
Console.WriteLine($"{list[0]} {list[size - 1]} {sum}");
