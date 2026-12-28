# 81. Beads, and days in a row

Prayer beads, a glass of water, ten pages in a book: something small that you do each day. You make an app that counts it, and shows how many days in a row you did it. You learn to calculate with days.

Do [A counter that you can feel](https://asaan.devatstack.com/tutorials/78-counter-with-buzz) first.

## Step 1: one row for each day

```js file beads.an
class Day {
  id: int
  day: string
  count: int
}

table days of Day on phone {
  id: auto
  day: unique, max 10
}

fn nameOf(day: time): string { return day.format("yyyy-MM-dd") }

async fn allDays(): {string: int} fails {
  var all: {string: int} = {}
  for one in try await db.all<Day>(sort: "-day", take: 400) { all[one.day] = one.count }
  return all
}

screen Main() {
  state days = try await allDays()
  computed today = days[nameOf(time.today)] ?? 0

  async fn add() fails {
    try await db.save<Day>(by: "day", day: nameOf(time.today), count: today + 1)
    days = try await allDays()
    phone.buzz()
  }

  title("Beads")
  counter(today, label: "Today")
  button("Count", kind: "main", onClick: add)
}
```

- The day is saved as a text, such as `2026-03-10`. The same day always gives the same text, and texts in this form are in the right order.
- `db.save(by: "day", ...)` changes the row of today, or makes a new one tomorrow. The app needs no "new day" button.
- `allDays` makes a map from the rows: the day, and its count. A map is the quick way to ask "how many on this day?".

## Step 2: days in a row

```js file beads.an
class Day {
  id: int
  day: string
  count: int
}

table days of Day on phone {
  id: auto
  day: unique, max 10
}

fn nameOf(day: time): string { return day.format("yyyy-MM-dd") }

// How many days in a row until today. A day that is not over yet does not break the row.
fn inARow(days: {string: int}, today: time): int {
  var at = if (days[nameOf(today)] ?? 0) > 0 { today } else { today.addDays(-1) }
  var found = 0
  while (days[nameOf(at)] ?? 0) > 0 {
    found += 1
    at = at.addDays(-1)
  }
  return found
}

test "inARow" {
  let today = try time.parse("2026-03-10")
  expect(inARow({ "2026-03-09": 1, "2026-03-08": 2 }, today) == 2)
  expect(inARow({ "2026-03-08": 2 }, today) == 0)
}

async fn allDays(): {string: int} fails {
  var all: {string: int} = {}
  for one in try await db.all<Day>(sort: "-day", take: 400) { all[one.day] = one.count }
  return all
}

screen Main() {
  state days = try await allDays()
  computed today = days[nameOf(time.today)] ?? 0

  async fn add() fails {
    try await db.save<Day>(by: "day", day: nameOf(time.today), count: today + 1)
    days = try await allDays()
    phone.buzz()
  }

  title("Beads")
  counter(today, label: "Today")
  button("Count", kind: "main", onClick: add)
  ring(float(math.min(today, 33)), max: 33, label: "Goal: 33")
  let row = inARow(days, time.today)
  if row > 0 { badge(if row == 1 { "1 day" } else { "{row} days in a row" }, kind: "good") }
}
```

`inARow` goes back day by day, until it finds a day with nothing.

- In the morning, today has no count yet. That must not break the row. So it begins with yesterday when today is empty.
- `addDays(-1)` knows how long each month is, and leap years.
- The function gets `today` as an input. So the test can say "today is the 10th of March", and it works on every day of the year:

```text
asaan test beads.an
```

## Step 3: the last weeks

```js file beads.an
class Day {
  id: int
  day: string
  count: int
}

table days of Day on phone {
  id: auto
  day: unique, max 10
}

fn nameOf(day: time): string { return day.format("yyyy-MM-dd") }

// How many days in a row until today. A day that is not over yet does not break the row.
fn inARow(days: {string: int}, today: time): int {
  var at = if (days[nameOf(today)] ?? 0) > 0 { today } else { today.addDays(-1) }
  var found = 0
  while (days[nameOf(at)] ?? 0) > 0 {
    found += 1
    at = at.addDays(-1)
  }
  return found
}

test "inARow" {
  let today = try time.parse("2026-03-10")
  expect(inARow({ "2026-03-09": 1, "2026-03-08": 2 }, today) == 2)
  expect(inARow({ "2026-03-08": 2 }, today) == 0)
}

async fn allDays(): {string: int} fails {
  var all: {string: int} = {}
  for one in try await db.all<Day>(sort: "-day", take: 400) { all[one.day] = one.count }
  return all
}

screen Main() {
  state days = try await allDays()
  computed today = days[nameOf(time.today)] ?? 0

  async fn add() fails {
    try await db.save<Day>(by: "day", day: nameOf(time.today), count: today + 1)
    days = try await allDays()
    phone.buzz()
  }

  title("Beads")
  counter(today, label: "Today")
  button("Count", kind: "main", onClick: add)
  ring(float(math.min(today, 33)), max: 33, label: "Goal: 33")
  let row = inARow(days, time.today)
  if row > 0 { badge(if row == 1 { "1 day" } else { "{row} days in a row" }, kind: "good") }
  heading("The last weeks", level: 2)
  heat(lastDays(days, time.today), label: "Darker is more")
}

// The counts of the last 84 days, the oldest first.
fn lastDays(days: {string: int}, today: time): [float] {
  var list: [float] = []
  for i in 0..83 { list.add(float(days[nameOf(today.addDays(i - 83))] ?? 0)) }
  return list
}
```

`heat` draws a square for each day on a real phone, darker when there is more. On your computer you see the numbers.

A row of 40 days is nice. But one bad day makes it 0, and many people stop then. The squares show that it was only one day.

## Common mistakes

| What you see | Why |
|---|---|
| the count starts again at five in the morning | somebody used the world time. `time.today` is the day of the phone |
| the row is 0 each morning | today was counted as a missed day |

## Try it yourself

- Let the person choose the goal: 33, 99 or 100.
- Add a reminder in the evening, as in [An app that reminds you](https://asaan.devatstack.com/tutorials/21-reminder-app).

## What you learned

One row for each day, a map from rows, calculating with days, a test for it, `ring` and `heat`.

Next: [A shopping list](https://asaan.devatstack.com/tutorials/82-shopping-list).
