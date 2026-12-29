# 56. A cash book, month by month

What came in, what went out, and what is left? You make a program that you can use for your home or a small shop. You learn to add things up by kind, and to move from month to month.

Do [A to-do list that stays](https://asaan.devatstack.com/tutorials/54-to-do-list) first. [Tip and bill](https://asaan.devatstack.com/tutorials/53-tip-and-bill) explains `decimal`.

## Step 1: in and out

```js file cashbook.an
app.zone("+05:00") // the clock of Pakistan

class Entry {
  id: int
  day: string
  kind: string
  note: string
  amount: decimal // more than 0: money came in. Less than 0: it went out
}

table entries of Entry {
  id: auto
  day: index, max 10
  kind: max 30
  note: max 200
}

const kinds = ["Food", "Home", "Travel", "Health", "Other"]

fn money(value: decimal): string { return value.money("Rs ") }

// All entries of a month such as "2026-03", the newest first.
async fn entriesOf(month: string): [Entry] fails {
  return try await db.all<Entry>((one) => one.day.startsWith(month), sort: "-day")
}

window Main() {
  load entries = entriesOf(time.today.format("yyyy-MM"))
  state note = ""
  state typed = ""
  state kind = "Food"
  state income = false
  computed amount = decimal.parse(typed.trim().replace(",", "")) catch null
  computed left = entries.sum((one) => one.amount)

  async fn add() fails {
    if amount == null || amount <= 0 { return }
    try await db.insert<Entry>(day: time.today.format("yyyy-MM-dd"), kind: if income { "Income" } else { kind }, note: note.trim(), amount: if income { amount } else { -amount })
    note = ""
    typed = ""
    entries = try await entriesOf(time.today.format("yyyy-MM"))
  }

  title("Cash book")
  size(560, 540)
  heading("Left: {money(left)}", level: 2)
  row {
    input(label: "What?", bind: note)
    input(label: "Rupees", bind: typed)
    select(label: "Kind", options: kinds, bind: kind)
  }
  checkbox(label: "This money came in", bind: income)
  if typed != "" && amount == null { text("This is not a number", color: "#b42318") }
  button("Add", kind: "main", disabled: amount == null || amount <= 0, onClick: add)
  table(["Day", "Kind", "What", "Rupees"], entries, row: (one) => [one.day, one.kind, one.note, money(one.amount)], label: "Entries")
}
```

- Money that goes out is less than 0. So the sum of all amounts is what is left. With two fields "in" and "out", you would need two sums, and could mix them up.
- The person never writes a minus. The box decides it.
- `replace(",", "")` helps people who write `50,000`.
- The day is a text such as `2026-03-10`. To get a month, look for texts that start with `2026-03`.

## Step 2: where did it go?

```js file cashbook.an
app.zone("+05:00") // the clock of Pakistan

class Entry {
  id: int
  day: string
  kind: string
  note: string
  amount: decimal // more than 0: money came in. Less than 0: it went out
}

table entries of Entry {
  id: auto
  day: index, max 10
  kind: max 30
  note: max 200
}

const kinds = ["Food", "Home", "Travel", "Health", "Other"]

fn money(value: decimal): string { return value.money("Rs ") }

class Total {
  kind: string
  sum: decimal
}

fn totals(entries: [Entry]): [Total] {
  var all: {string: decimal} = {}
  for one in entries { if one.amount < 0 { all[one.kind] = (all[one.kind] ?? 0) - one.amount } }
  return all.keys().map((kind) => Total(kind, all[kind] ?? 0)).sort((total) => -total.sum)
}

test "totals" {
  let day = "2026-03-01"
  let list = totals([Entry(1, day, "Food", "", -50), Entry(2, day, "Home", "", -80), Entry(3, day, "Food", "", -20), Entry(4, day, "Other", "", 500)])
  expect(list.length == 2)
  expect(list[1].sum == 70)
}

// All entries of a month such as "2026-03", the newest first.
async fn entriesOf(month: string): [Entry] fails {
  return try await db.all<Entry>((one) => one.day.startsWith(month), sort: "-day")
}

window Main() {
  load entries = entriesOf(time.today.format("yyyy-MM"))
  state note = ""
  state typed = ""
  state kind = "Food"
  state income = false
  computed amount = decimal.parse(typed.trim().replace(",", "")) catch null
  computed left = entries.sum((one) => one.amount)
  computed parts = totals(entries)

  async fn add() fails {
    if amount == null || amount <= 0 { return }
    try await db.insert<Entry>(day: time.today.format("yyyy-MM-dd"), kind: if income { "Income" } else { kind }, note: note.trim(), amount: if income { amount } else { -amount })
    note = ""
    typed = ""
    entries = try await entriesOf(time.today.format("yyyy-MM"))
  }

  title("Cash book")
  size(560, 540)
  heading("Left: {money(left)}", level: 2)
  tabs {
    tab("Entries") {
      row {
        input(label: "What?", bind: note)
        input(label: "Rupees", bind: typed)
        select(label: "Kind", options: kinds, bind: kind)
      }
      checkbox(label: "This money came in", bind: income)
      if typed != "" && amount == null { text("This is not a number", color: "#b42318") }
      button("Add", kind: "main", disabled: amount == null || amount <= 0, onClick: add)
      table(["Day", "Kind", "What", "Rupees"], entries, row: (one) => [one.day, one.kind, one.note, money(one.amount)], label: "Entries")
    }
    tab("Where it went") {
      if parts.length == 0 { text("Nothing went out in this month") }
      else { table(["Kind", "Rupees"], parts, row: (one) => [one.kind, money(one.sum)], label: "Sums") }
    }
  }
}
```

- `totals` goes through all entries once. For each kind, the map keeps the sum so far. `all[kind] ?? 0` is for the first one of a kind.
- `sort((total) => -total.sum)` puts the largest first.
- Only one tab is made at a time. What you wrote in the fields stays, because it is in `state`.

Look at the test. It has two things that are easy to get wrong: two entries of the same kind, and money that came in. Write tests for the places where you had to think.

## Step 3: other months

```js file cashbook.an
app.zone("+05:00") // the clock of Pakistan

class Entry {
  id: int
  day: string
  kind: string
  note: string
  amount: decimal // more than 0: money came in. Less than 0: it went out
}

table entries of Entry {
  id: auto
  day: index, max 10
  kind: max 30
  note: max 200
}

const kinds = ["Food", "Home", "Travel", "Health", "Other"]

fn money(value: decimal): string { return value.money("Rs ") }

class Total {
  kind: string
  sum: decimal
}

fn totals(entries: [Entry]): [Total] {
  var all: {string: decimal} = {}
  for one in entries { if one.amount < 0 { all[one.kind] = (all[one.kind] ?? 0) - one.amount } }
  return all.keys().map((kind) => Total(kind, all[kind] ?? 0)).sort((total) => -total.sum)
}

test "totals" {
  let day = "2026-03-01"
  let list = totals([Entry(1, day, "Food", "", -50), Entry(2, day, "Home", "", -80), Entry(3, day, "Food", "", -20), Entry(4, day, "Other", "", 500)])
  expect(list.length == 2)
  expect(list[1].sum == 70)
}

// All entries of a month such as "2026-03", the newest first.
async fn entriesOf(month: string): [Entry] fails {
  return try await db.all<Entry>((one) => one.day.startsWith(month), sort: "-day")
}

window Main() {
  load entries = entriesOf(time.today.format("yyyy-MM"))
  state month = time.today
  state note = ""
  state typed = ""
  state kind = "Food"
  state income = false
  computed amount = decimal.parse(typed.trim().replace(",", "")) catch null
  computed left = entries.sum((one) => one.amount)
  computed parts = totals(entries)

  async fn add() fails {
    if amount == null || amount <= 0 { return }
    try await db.insert<Entry>(day: time.today.format("yyyy-MM-dd"), kind: if income { "Income" } else { kind }, note: note.trim(), amount: if income { amount } else { -amount })
    note = ""
    typed = ""
    try await show(time.today)
  }
  async fn show(day: time) fails {
    entries = try await entriesOf(day.format("yyyy-MM"))
    month = day
  }

  title("Cash book")
  size(560, 540)
  row {
    button("Earlier", onClick: async () => { try await show(month.addMonths(-1)) })
    heading(month.format("MMMM yyyy"), level: 2)
    button("Later", disabled: month.addMonths(1) > time.today, onClick: async () => { try await show(month.addMonths(1)) })
  }
  heading("Left: {money(left)}", level: 2)
  tabs {
    tab("Entries") {
      row {
        input(label: "What?", bind: note)
        input(label: "Rupees", bind: typed)
        select(label: "Kind", options: kinds, bind: kind)
      }
      checkbox(label: "This money came in", bind: income)
      if typed != "" && amount == null { text("This is not a number", color: "#b42318") }
      button("Add", kind: "main", disabled: amount == null || amount <= 0, onClick: add)
      table(["Day", "Kind", "What", "Rupees"], entries, row: (one) => [one.day, one.kind, one.note, money(one.amount)], label: "Entries")
    }
    tab("Where it went") {
      if parts.length == 0 { text("Nothing went out in this month") }
      else { table(["Kind", "Rupees"], parts, row: (one) => [one.kind, money(one.sum)], label: "Sums") }
    }
  }
}
```

- `month.addMonths(-1)` knows that before January comes December of the year before.
- "Later" is gray in the current month.
- `show` reads the entries first, and changes `month` after that. So the title and the list never show two different months.

## Common mistakes

| What you see | Why |
|---|---|
| the sum is wrong by a small piece | `float` was used for money. Take `decimal` |
| an entry from the evening is on the next day | `app.zone` is missing, and the program uses the world time |

## Try it yourself

- Delete an entry: choose it in the table, and ask first.
- Save a month as CSV, as in [the address book](https://asaan.devatstack.com/tutorials/55-address-book).

## What you learned

Amounts with a sign, sums by kind with a map, months, and tabs.

Next: [The stock of a shop](https://asaan.devatstack.com/tutorials/57-stock).
