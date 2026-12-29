// A picture of 1920 x 1080: makes the colours, turns them to gray, and blurs the gray picture 20 times.
const int width = 1920, height = 1080, points = width * height;
var colours = new byte[points * 3];
var gray = new byte[points];
long x = 42;
for (int i = 0; i < points; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  colours[i * 3] = (byte)(i % width & 255);
  colours[i * 3 + 1] = (byte)(i / width & 255);
  colours[i * 3 + 2] = (byte)(x >> 16 & 255);
}
for (int i = 0; i < points; i++) gray[i] = (byte)((colours[i * 3] * 77 + colours[i * 3 + 1] * 150 + colours[i * 3 + 2] * 29) >> 8);
var next = (byte[])gray.Clone();
for (int round = 0; round < 20; round++) {
  Blur(gray, next);
  (gray, next) = (next, gray);
}
long check = 0;
foreach (byte value in gray) check = (check * 31 + value) % 1000000007;
Console.WriteLine(check);

static void Blur(byte[] gray, byte[] next) {
  for (int row = 1; row < height - 1; row++)
    for (int at = row * width + 1; at < (row + 1) * width - 1; at++) {
      int sum = gray[at - width - 1] + gray[at - width] + gray[at - width + 1]
        + gray[at - 1] + gray[at] + gray[at + 1]
        + gray[at + width - 1] + gray[at + width] + gray[at + width + 1];
      next[at] = (byte)(sum / 9);
    }
}
