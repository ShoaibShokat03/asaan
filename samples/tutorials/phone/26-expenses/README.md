# Where does my money go?

You make an app for your expenses. It is the tutorial about **saving**: add, change, delete, search, and sums for each month. Everything stays on the phone.

## Step 1: add, and see

Make a file `money.an`:

```js file money.an
app.name("My money")

class Expense {
  id: int
  what: string
  kind: string
  price: int
  day: string
}

table expenses of Expense on phone { id: auto }

screen Main() {
  state all = try await db.all<Expense>(sort: "-id")
  state what = ""
  state price = ""

  title("My money")
  input(label: "What?", bind: what)
  input(label: "Rupees", type: "number", bind: price)
  button("Save", kind: "main", disabled: what.trim() == "", onClick: async () => {
    let rupees = int.parse(price) catch 0
    if rupees <= 0 {
      toast("Write a number, like 250")
      return
    }
    try await db.insert<Expense>(what: what.trim(), kind: "Other", price: rupees, day: time.today.format("yyyy-MM-dd"))
    what = ""
    price = ""
    all = try await db.all<Expense>(sort: "-id")
  })
  list(all, row: (one) => one.what, text: (one) => "{one.price} rupees", label: "All", empty: "Nothing yet")
}
```

```text
asaan dev money.an
```

- The text field gives text, also with `type: "number"`. `int.parse(price) catch 0` makes a number from it, or 0 when it is none.
- `toast` tells the person what to write. Then `return` stops, and nothing is saved.
- After each change, `all` is read again. The list on the screen changes by itself.

On your computer the rows are in the file `phone.db`, beside your program. Close the app and start it again: they are still there.

## Step 2: change, delete, search, and a chart

Now the app gets three tabs and a second screen. This is the complete app. When you have rows from step 1, they stay:

```js file money.an
app.name("My money")
app.color("#7a3e9d")

class Expense {
  id: int
  what: string
  kind: string
  price: int
  day: string
}

table expenses of Expense on phone { id: auto }

const kinds = ["Food", "Home", "Travel", "Other"]

async fn readMonth(month: string): [Expense] fails {
  return try await db.all<Expense>((one) => one.day.startsWith(month), sort: "-day")
}

// What the screens share. When one screen changes it, the other one shows it.
class Book {
  var month: string
  var rows: [Expense]

  async fn read() fails { this.rows = try await readMonth(this.month) }

  async fn go(months: int) fails {
    let first = try time.parse("{this.month}-01")
    this.month = first.addMonths(months).format("yyyy-MM")
    try await this.read()
  }
}

screen Main() {
  state book = Book(time.today.format("yyyy-MM"), try await readMonth(time.today.format("yyyy-MM")))
  state word = ""
  state found: [Expense] = []

  title("My money")
  tabs {
    tab("Month", icon: "calendar") {
      stat(book.month, "{book.rows.map((one) => one.price).sum()} rupees")
      row {
        button("Before", icon: "back", onClick: async () => { try await book.go(-1) })
        button("After", icon: "arrow", onClick: async () => { try await book.go(1) })
      }
      if book.rows.length == 0 { text("Nothing in this month") }
      for one in book.rows {
        item(one.what, text: "{one.price} rupees, {one.kind}, {one.day}", icon: "tag", onClick: () => Edit(one, book).open())
      }
      button("New", icon: "plus", floating: true, onClick: () => Edit(null, book).open())
    }
    tab("Kinds", icon: "home") {
      let sums = kinds.map((kind) => book.rows.filter((one) => one.kind == kind).map((one) => one.price).sum())
      chart(kinds, sums.map((sum) => float(sum)), label: "Rupees in {book.month}")
      for i, kind in kinds { item(kind, text: "{sums[i]} rupees", icon: "tag") }
    }
    tab("Search", icon: "search") {
      input(label: "What?", type: "search", bind: word)
      button("Search", disabled: word.trim() == "", onClick: async () => {
        found = try await db.all<Expense>(search: word, in: ["what", "kind"], sort: "-id", take: 50)
        if found.length == 0 { toast("Nothing found") }
      })
      for one in found { item(one.what, text: "{one.price} rupees, {one.day}", icon: "tag") }
    }
  }
}

// For a new one, `old` is null. Else it changes the old one.
screen Edit(old: Expense?, book: Book) {
  state what = old?.what ?? ""
  state price = if old == null { "" } else { "{old.price}" }
  state kind = old?.kind ?? "Food"
  state day = old?.day ?? time.today.format("yyyy-MM-dd")
  state sure = false

  title(if old == null { "New" } else { "Change" })
  input(label: "What?", bind: what)
  input(label: "Rupees", type: "number", bind: price)
  choice(label: "Kind", options: kinds, bind: kind)
  input(label: "Day", type: "date", bind: day)

  button("Save", kind: "main", disabled: what.trim() == "", onClick: async () => {
    let rupees = int.parse(price) catch 0
    if rupees <= 0 {
      toast("Write a number, like 250")
      return
    }
    if old == null {
      try await db.insert<Expense>(what: what.trim(), kind: kind, price: rupees, day: day)
    } else {
      try await db.update<Expense>(old.id, what: what.trim(), kind: kind, price: rupees, day: day)
    }
    try await book.read()
    close()
  })
  if old != null {
    button("Delete", kind: "danger", icon: "trash", onClick: () => sure = true)
    sheet("Really delete it?", bind: sure) {
      button("Yes, delete it", kind: "danger", onClick: async () => {
        try await db.delete<Expense>(old.id)
        try await book.read()
        close()
      })
    }
  }
}
```

**Adding and changing** use the same screen, `Edit`. For a new one, `old` is `null`. For a change, the fields begin with the old values, for example `old?.what ?? ""`: the text of the old one, or nothing.

| Write | What it does |
|---|---|
| `db.insert<Expense>(what: ..., price: ...)` | adds a row |
| `db.update<Expense>(old.id, price: ...)` | changes the row with this id |
| `db.delete<Expense>(old.id)` | deletes it |
| `db.all<Expense>((one) => one.day.startsWith(month), sort: "-day")` | finds rows. The minus puts the newest first |
| `db.all<Expense>(search: word, in: ["what", "kind"])` | finds a word in these two fields. Large and small letters are the same |

- **`Book`** is an object that both screens share. `Edit` changes the row, calls `book.read()`, and closes. `Main` then shows the new sum.
- **The day is saved as text**, like `2026-12-28`. Such texts are in the right order, and all days of a month begin with `2026-12`.
- **The sums** are worked out from the rows of the month: `filter` takes the rows of one kind, `map` takes their prices, and `sum` adds them up.
- **Ask before you delete.** The red button opens a `sheet`, and only the button in it deletes.

## A new field later

You want to add a note to each expense? Add `note: string?` to the class, and start the app. The table gets the new field by itself, and the old rows have `null` there. More is in [When you change a class](https://asaan.devatstack.com/guide/database#when-you-change-a-class).

The rows are only on this phone. When the person deletes the app, they are gone. How to keep them on a server is the next tutorial.

## What you learned

| | |
|---|---|
| `screen Edit(old: Expense?, book: Book)` | one screen to add and to change |
| `insert`, `update`, `delete`, `all` | the whole life of a row |
| `search: word, in: [...]` | looking for a word |
| `sheet("Really delete it?", bind: sure) { }` | a question first |

More is in the guide: [Saving on the phone](https://asaan.devatstack.com/guide/phone-saving). Next: [A task app with its own server](https://asaan.devatstack.com/tutorials/27-app-backend).
