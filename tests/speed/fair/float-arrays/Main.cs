// Simple loops over lists of fractions: a[i] = b[i] * 0.5 + c[i], and back.
const int size = 10000, rounds = 20000;
var a = new double[size];
var b = new double[size];
var c = new double[size];
for (int i = 0; i < size; i++) { b[i] = i % 7; c[i] = (i % 100) * 0.25; }
for (int round = 0; round < rounds; round++) {
  Step(a, b, c);
  Step(b, a, c);
}
double sum = 0;
for (int i = 0; i < size; i++) sum += a[i] - b[i] * 0.25;
Console.WriteLine((long)(sum * 1000));

static void Step(double[] to, double[] source, double[] more) {
  for (int i = 0; i < to.Length && i < source.Length && i < more.Length; i++) to[i] = source[i] * 0.5 + more[i];
}
