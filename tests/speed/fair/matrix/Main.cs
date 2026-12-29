// Two tables of 800 x 800 fractions, multiplied. The values are whole, so the sum is exact.
const int size = 800;
var a = new double[size * size];
var b = new double[size * size];
var c = new double[size * size];
for (int i = 0; i < size; i++)
  for (int j = 0; j < size; j++) {
    a[i * size + j] = (i * 3 + j * 7) % 100;
    b[i * size + j] = (i * 5 + j * 11) % 100;
  }
for (int i = 0; i < size; i++) {
  var to = c.AsSpan(i * size, size);
  for (int k = 0; k < size; k++) {
    double value = a[i * size + k];
    var source = b.AsSpan(k * size, size);
    for (int j = 0; j < to.Length && j < source.Length; j++) to[j] += value * source[j];
  }
}
double sum = 0, corner = 0;
foreach (double value in c) sum += value;
for (int i = 0; i < size; i++) corner += c[i * size + i];
Console.WriteLine($"{(long)sum} {(long)corner}");
