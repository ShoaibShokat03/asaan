// Makes JSON text from 200,000 orders, reads it, keeps the paid ones with tea and a high total, and makes JSON text from those.
using System.Text.Json;

var options = new JsonSerializerOptions { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };
string text = JsonSerializer.Serialize(MakeOrders(), options);
var orders = JsonSerializer.Deserialize<List<Order>>(text, options)!;
var chosen = orders.Where(o => o.Paid && o.Total >= 50000 && o.Items.Contains("tea")).ToList();
long total = chosen.Sum(o => o.Total);
string result = JsonSerializer.Serialize(chosen, options);
Console.WriteLine($"{text.Length} {orders.Count} {chosen.Count} {total} {result.Length}");

static List<Order> MakeOrders() {
  string[] cities = ["Lahore", "Karachi", "Quetta", "Multan", "Peshawar"];
  string[] goods = ["tea", "bread", "milk", "rice", "sugar", "salt", "eggs", "soap"];
  var orders = new List<Order>();
  long x = 42;
  for (int i = 1; i <= 200_000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    long r = x >> 8;
    var items = new List<string>();
    for (long k = 0; k <= r % 4; k++) items.Add(goods[(r / 4 + k * 3) % 8]);
    orders.Add(new Order(i, $"Customer {r % 1000}", cities[r % 5], r % 100000, r % 3 != 0, items));
  }
  return orders;
}

record Order(long Id, string Customer, string City, long Total, bool Paid, List<string> Items);
