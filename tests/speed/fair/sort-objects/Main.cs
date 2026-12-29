// Sorts 400,000 people by a number, and then the first list again by a text.
const int size = 400_000;
var people = new List<Person>(size);
long x = 42;
for (int i = 0; i < size; i++) {
  x = (x * 1103515245 + 12345) % 2147483648;
  people.Add(new Person(i, x, $"n{x}"));
}
var byScore = new List<Person>(people);
var byName = new List<Person>(people);
byScore.Sort((a, b) => a.Score.CompareTo(b.Score));
byName.Sort((a, b) => string.CompareOrdinal(a.Name, b.Name));
Console.WriteLine($"{Check(byScore)} {byScore[0].Name} {Check(byName)} {byName[0].Name}");

static long Check(List<Person> list) {
  long sum = 0;
  for (int i = 0; i < list.Count; i++) sum += list[i].Id % 1000 * (i % 1000);
  return sum;
}

class Person(long id, long score, string name) {
  public readonly long Id = id, Score = score;
  public readonly string Name = name;
}
