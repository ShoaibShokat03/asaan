// A sorted tree: 300,000 random keys go in, then 600,000 keys are looked for. Half of them are there.
const int size = 300_000;
long x = Next(42), found = 0, steps = 0;
var root = new Node(x);
for (int i = 2; i <= size; i++) { x = Next(x); Insert(root, x); }
x = 42;
for (int i = 1; i <= size * 2; i++) {
  x = Next(x);
  long n = StepsTo(root, x);
  if (n > 0) { found++; steps += n; } else steps -= n;
}
Console.WriteLine($"{found} {steps} {Height(root)}");

static long Next(long x) => (x * 1103515245 + 12345) % 2147483648;

static void Insert(Node at, long key) {
  while (true) {
    ref Node? side = ref at.Right;
    if (key < at.Key) side = ref at.Left;
    if (side == null) { side = new Node(key); return; }
    at = side;
  }
}

static long StepsTo(Node? at, long key) { // below 0 when the key is not there
  long steps = 0;
  while (at != null) {
    steps++;
    if (at.Key == key) return steps;
    at = key < at.Key ? at.Left : at.Right;
  }
  return -steps;
}

static long Height(Node? at) => at == null ? 0 : 1 + Math.Max(Height(at.Left), Height(at.Right));

class Node(long key) {
  public readonly long Key = key;
  public Node? Left, Right;
}
