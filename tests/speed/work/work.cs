// The work without the web. WORK picks the part and N its size, as in the other languages.
using System.Text;
using System.Text.Json;

long n = long.Parse(Environment.GetEnvironmentVariable("N") ?? "10");
Console.WriteLine((Environment.GetEnvironmentVariable("WORK") ?? "primes") switch {
  "primes" => Work.Primes(n), "words" => Work.Words(n), "sort" => Work.Sorting(n),
  "objects" => Work.Objects(n), "nbody" => Work.Nbody(n), "json" => Work.Json(n), var other => throw new Exception(other)
});

class Node(Node? left, Node? right) { public readonly Node? Left = left, Right = right; }
class Body(double x, double y, double z, double vx, double vy, double vz, double mass) {
  public double X = x, Y = y, Z = z, Vx = vx, Vy = vy, Vz = vz;
  public readonly double Mass = mass;
}
record Item(long id, string name, double price, List<string> tags);

static class Work {
  public static string Primes(long n) {
    long count = 0, sum = 0;
    for (long i = 2; i <= n; i++) {
      bool prime = true;
      for (long d = 2; d * d <= i; d++) if (i % d == 0) { prime = false; break; }
      if (prime) { count++; sum += i; }
    }
    return $"{count} {sum}";
  }

  public static string Words(long n) {
    long x = 42;
    var b = new StringBuilder();
    for (long i = 0; i < n; i++) {
      x = x * 16807 % 2147483647;
      if (i > 0) b.Append(' ');
      b.Append('w').Append(x % 5000);
    }
    string text = b.ToString();
    var counts = new Dictionary<string, long>();
    foreach (string word in text.Split(' ')) counts[word] = counts.GetValueOrDefault(word) + 1;
    return $"{text.Length} {counts.Count} {counts.GetValueOrDefault("w7")}";
  }

  public static string Sorting(long n) {
    long x = 42, sum = 0;
    var list = new List<long>();
    for (long i = 0; i < n; i++) { x = x * 16807 % 2147483647; list.Add(x); }
    list.Sort();
    for (int i = 0; i < list.Count; i++) sum += list[i] % 1000 * (i % 1000);
    return $"{list[0]} {list[^1]} {sum}";
  }

  static Node Tree(int depth) => depth == 0 ? new Node(null, null) : new Node(Tree(depth - 1), Tree(depth - 1));
  static long CountNodes(Node node) => 1 + (node.Left == null ? 0 : CountNodes(node.Left)) + (node.Right == null ? 0 : CountNodes(node.Right));
  public static string Objects(long n) {
    long sum = 0;
    for (long i = 0; i < n; i++) sum += CountNodes(Tree(14));
    return $"{sum}";
  }

  // Not every language here has a square root built in, so all of them use this one.
  static double Root(double x) { double r = x / 2 + 0.5; for (int i = 0; i < 12; i++) r = (r + x / r) / 2; return r; }
  static double Energy(List<Body> bodies) {
    double e = 0;
    for (int i = 0; i < bodies.Count; i++) {
      var a = bodies[i];
      e += 0.5 * a.Mass * (a.Vx * a.Vx + a.Vy * a.Vy + a.Vz * a.Vz);
      for (int j = i + 1; j < bodies.Count; j++) {
        var b = bodies[j];
        double dx = a.X - b.X, dy = a.Y - b.Y, dz = a.Z - b.Z;
        e -= a.Mass * b.Mass / Root(dx * dx + dy * dy + dz * dz);
      }
    }
    return e;
  }
  public static string Nbody(long n) {
    List<Body> bodies = [
      new(0, 0, 0, 0, 0, 0, 39.5),
      new(4.8, -1.2, -0.1, 0.6, 2.8, -0.02, 0.037),
      new(8.3, 4.1, -0.4, -1.0, 1.8, 0.008, 0.011),
      new(12.9, -15.1, -0.2, 1.1, 0.9, -0.01, 0.0017),
      new(15.4, -25.9, 0.2, 0.9, 0.6, -0.03, 0.002)
    ];
    for (long step = 0; step < n; step++) {
      for (int i = 0; i < bodies.Count; i++) {
        var a = bodies[i];
        for (int j = i + 1; j < bodies.Count; j++) {
          var b = bodies[j];
          double dx = a.X - b.X, dy = a.Y - b.Y, dz = a.Z - b.Z;
          double square = dx * dx + dy * dy + dz * dz, force = 0.01 / (square * Root(square));
          a.Vx -= dx * b.Mass * force;
          a.Vy -= dy * b.Mass * force;
          a.Vz -= dz * b.Mass * force;
          b.Vx += dx * a.Mass * force;
          b.Vy += dy * a.Mass * force;
          b.Vz += dz * a.Mass * force;
        }
      }
      foreach (var a in bodies) { a.X += 0.01 * a.Vx; a.Y += 0.01 * a.Vy; a.Z += 0.01 * a.Vz; }
    }
    return $"{(long)(Energy(bodies) * 1000000000.0)}";
  }

  public static string Json(long n) {
    var items = new List<Item>();
    for (long i = 1; i <= n; i++) items.Add(new Item(i, $"item {i}", i + 0.5, [$"a{i % 10}", "b"]));
    string text = JsonSerializer.Serialize(items);
    long ids = 0, tags = 0;
    double price = 0;
    foreach (var item in JsonSerializer.Deserialize<List<Item>>(text)!) { ids += item.id; price += item.price; tags += item.tags.Count + item.name.Length; }
    return $"{text.Length} {ids} {(long)price} {tags}";
  }
}
