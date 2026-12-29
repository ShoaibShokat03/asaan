// The Mandelbrot picture: how many steps do all points need together?
long total = 0;
for (int y = 0; y < 1000; y++)
  for (int x = 0; x < 1000; x++) total += StepsOf(x * 0.0025 - 2.0, y * 0.0025 - 1.25);
Console.WriteLine(total);

static long StepsOf(double cr, double ci) {
  double r = 0, i = 0;
  long steps = 0;
  while (steps < 300 && r * r + i * i <= 4.0) {
    double next = r * r - i * i + cr;
    i = 2.0 * r * i + ci;
    r = next;
    steps++;
  }
  return steps;
}
