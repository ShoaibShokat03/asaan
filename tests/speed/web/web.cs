// The same answers as web.an, with ASP.NET Core. SQLite does not come with .NET, so there is no page with rows.
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Unicode;

string head = File.ReadAllText(Environment.GetEnvironmentVariable("HEAD_FILE")!);
var safe = HtmlEncoder.Create(UnicodeRanges.All);
var builder = WebApplication.CreateSlimBuilder(args);
builder.Logging.ClearProviders();
builder.WebHost.UseUrls("http://127.0.0.1:" + Environment.GetEnvironmentVariable("PORT"));
var app = builder.Build();

IResult Page(string title, IEnumerable<string> lines) {
  var body = new StringBuilder(head).Append("<h1 class=\"an-heading\">").Append(safe.Encode(title)).Append("</h1>\n");
  foreach (string line in lines) body.Append("<p class=\"an-text\">").Append(safe.Encode(line)).Append("</p>\n");
  return Results.Content(body.Append("</main>\n</body>\n</html>\n").ToString(), "text/html; charset=utf-8", Encoding.UTF8);
}
app.MapGet("/", () => Page("Hello", Enumerable.Range(1, 5).Select(i => $"Line {i}: 1 < 2 & more")));
app.MapGet("/json", () => Results.Bytes(JsonSerializer.SerializeToUtf8Bytes(new Numbers("Asaan", [1, 2, 3, 4, 5], true)), "application/json; charset=utf-8"));
app.Run();

record Numbers(string name, int[] numbers, bool ok);
