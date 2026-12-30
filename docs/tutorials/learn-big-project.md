# The big project: a library

Now everything comes together: classes, enums, errors, files, JSON, dates, more files and tests. You make the program of a small library. It knows its books, lends them, and keeps everything on the disk.

## The plan

| File | Its job |
|---|---|
| `library.an` | the rules: what is a book, who may borrow. It does not print and does not ask |
| `store.an` | saves and reads the data |
| `main.an` | talks with the person |

This order is important. The rules know nothing about the screen or the disk. So you can test them alone, and later use the same rules in a [website](4-first-website.md) or a [window](50-window-with-fields.md).

## Step 1: the rules

A book is free or lent. When it is lent, we know to whom and until when. An [enum with data](learn-enums.md) fits exactly:

```js file library.an
export enum Place {
  free
  lent(reader: string, due: time)
}

export class Book {
  id: int
  title: string
  writer: string
  var place: Place = Place.free
}

export const lendDays = 14
export const mostBooks = 2
const finePerDay = 20

export class Library {
  var books: [Book] = []

  fn add(title: string, writer: string): Book fails {
    if title.trim() == "" { fail "A book needs a title" }
    let id = (this.books.map((book) => book.id).max() ?? 0) + 1
    let book = Book(id, title.trim(), writer.trim())
    this.books.add(book)
    return book
  }

  fn get(id: int): Book fails {
    let book = this.books.find((book) => book.id == id)
    if book == null { fail "There is no book number {id}" }
    return book
  }

  fn booksOf(reader: string): [Book] {
    return this.books.filter((book) => match book.place {
      free => false
      lent(name, _) => name == reader
    })
  }

  fn lend(id: int, reader: string, today: time): Book fails {
    let book = try this.get(id)
    match book.place {
      free => { }
      lent(name, _) => { fail "{name} has this book now" }
    }
    if this.booksOf(reader).length >= mostBooks { fail "{reader} has {mostBooks} books already" }
    book.place = Place.lent(reader, today.addDays(lendDays))
    return book
  }

  // Gives the fine that must be paid. 0 when it is in time.
  fn giveBack(id: int, today: time): int fails {
    let book = try this.get(id)
    let late = match book.place {
      free => -1
      lent(_, due) => math.max(0, due.daysUntil(today))
    }
    if late < 0 { fail "This book is not lent" }
    book.place = Place.free
    return late * finePerDay
  }

  fn search(word: string): [Book] {
    let small = word.lower()
    return this.books.filter((book) => book.title.lower().contains(small) || book.writer.lower().contains(small))
  }
}

fn example(): Library fails {
  let library = Library()
  try library.add("Raja Gidh", "Bano Qudsia")
  try library.add("Aangan", "Khadija Mastoor")
  try library.add("Basti", "Intizar Hussain")
  return library
}

test "a book can be lent only once" {
  let library = try example()
  let day = time.of(2026, 3, 1)
  try library.lend(1, "Ali", day)
  var message = ""
  library.lend(1, "Sara", day) catch err { message = err.message }
  expect(message == "Ali has this book now")
}
test "two books for each reader, and not more" {
  let library = try example()
  let day = time.of(2026, 3, 1)
  try library.lend(1, "Ali", day)
  try library.lend(2, "Ali", day)
  var message = ""
  library.lend(3, "Ali", day) catch err { message = err.message }
  expect(message == "Ali has 2 books already")
}
test "a late book costs money" {
  let library = try example()
  try library.lend(1, "Ali", time.of(2026, 3, 1))
  try library.lend(2, "Ali", time.of(2026, 3, 1))
  expect((try library.giveBack(1, time.of(2026, 3, 15))) == 0)
  expect((try library.giveBack(2, time.of(2026, 3, 18))) == 60)
}
test "search looks at title and writer" {
  let library = try example()
  expect(library.search("BAS").length == 1)
  expect(library.search("qudsia").first()?.title == "Raja Gidh")
}
```

There is nothing to see yet, but the tests can already run, with `asaan test library.an`:

```tests
ok    a book can be lent only once
ok    two books for each reader, and not more
ok    a late book costs money
ok    search looks at title and writer

4 passed, 0 failed
```

## Step 2: keep it on the disk

```js file store.an
import { Library, Book } from "./library.an"

export async fn load(path: string): Library fails {
  if !(await file.exists(path)) { return Library() }
  return Library(try json.parse<[Book]>(try await file.read(path)))
}

export async fn save(library: Library, path: string) fails {
  try await file.write(path, json.text(library.books))
}

test "what is saved comes back" {
  let library = Library()
  try library.add("Aangan", "Khadija Mastoor")
  try library.lend(1, "Sara", time.of(2026, 3, 1))
  try await save(library, "test-library.json")
  let again = try await load("test-library.json")
  try await file.remove("test-library.json")
  expect(again.books.length == 1)
  expect(again.booksOf("Sara").length == 1)
}
```

```tests
ok    what is saved comes back
ok    a book can be lent only once
ok    two books for each reader, and not more
ok    a late book costs money
ok    search looks at title and writer

5 passed, 0 failed
```

Asaan runs the tests of the imported file too.

If the file is broken, `load` fails, and the program stops with a message. It does not begin with an empty library, because then the next `save` would delete all books.

## Step 3: talk with the person

The main file reads a command, calls a rule, shows the answer, and saves:

```js file main.an
import { Library, Book } from "./library.an"
import { load, save } from "./store.an"

const path = "library.json"

fn line(book: Book, today: time): string {
  let place = match book.place {
    free => "free"
    lent(reader, due) => "{reader}, until {due.format("d MMM")}{due < today ? " (LATE)" : ""}"
  }
  return "{"{book.id}".padStart(3)}  {book.title.padEnd(12)} {book.writer.padEnd(16)} {place}"
}

fn number(text: string): int fails {
  return int.parse(text) catch _ { fail "\"{text}\" is not a number of a book" }
}

// Does one command, and gives the text to show.
fn run(library: Library, words: [string], today: time): string fails {
  let rest = words.slice(1).join(" ")
  match words[0] {
    "add" => {
      let parts = rest.split(",")
      if parts.length != 2 { fail "Write it like: add Title, Writer" }
      let book = try library.add(parts[0], parts[1])
      return "Added as number {book.id}"
    }
    "lend" => {
      if words.length < 3 { fail "Write it like: lend 1 Ali" }
      let book = try library.lend(try number(words[1]), words.slice(2).join(" "), today)
      return "{book.title} is lent"
    }
    "back" => {
      let fine = try library.giveBack(try number(rest), today)
      return if fine == 0 { "Thank you" } else { "Late! Please pay {fine}" }
    }
    "find", "list" => {
      let books = if rest == "" { library.books } else { library.search(rest) }
      if books.isEmpty() { return "Nothing found" }
      return books.map((book) => line(book, today)).join("\n")
    }
    else => { fail "I know: add, lend, back, list, find, quit" }
  }
}

let library = try await load(path)
let today = time.of(2026, 3, 14) // in your own program: time.today
print("The library has {library.books.length} books")
while true {
  let words = input("> ").words()
  if words.isEmpty() { continue }
  if words[0] == "quit" { break }
  let answer = run(library, words, today) catch err {
    print("Sorry: {err.message}")
    continue
  }
  print(answer)
  try await save(library, path)
}
```

Try it:

```input
add Raja Gidh, Bano Qudsia
add Aangan, Khadija Mastoor
add nothing
lend 1 Ali Raza
lend 1 Sara
lend seven Sara
list
back 1
find mastoor
quit
```

```output
The library has 0 books
> Added as number 1
> Added as number 2
> Sorry: Write it like: add Title, Writer
> Raja Gidh is lent
> Sorry: Ali Raza has this book now
> Sorry: "seven" is not a number of a book
>   1  Raja Gidh    Bano Qudsia      Ali Raza, until 28 Mar
  2  Aangan       Khadija Mastoor  free
> Thank you
>   2  Aangan       Khadija Mastoor  free
>
```

Start it again. The books are still there:

```input
list
quit
```

```output
The library has 2 books
>   1  Raja Gidh    Bano Qudsia      free
  2  Aangan       Khadija Mastoor  free
>
```

## Look back

| You used | Where |
|---|---|
| a class with functions | `Library`, `Book` |
| an enum with data, and `match` | `Place`: free, or lent to somebody until a day |
| `fails`, `try`, `catch` | each rule says why it refuses, and the main file shows it |
| dates | the last day, and the fine |
| JSON and files | `store.an` |
| `import` and `export` | three files with one job each |
| tests | the rules, before there was a screen |

## Make it better

- `remove 3`, but not when the book is lent.
- `late`, which shows only the late books, with the fine up to today.
- Give each reader a phone number. Where does it belong?

## Where to go now

You know the language. Everything else is made with it:

- [Your first website](4-first-website.md), and then one with a [database](5-notes-website.md)
- [A window with fields and buttons](50-window-with-fields.md)
- [Your first phone screens](18-phone-screens.md)
- [The guide](../guide/README.md), when you want to look something up
