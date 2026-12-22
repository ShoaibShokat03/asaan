# Asaan guide

For version 0.3.0. This guide teaches only what works today. Every example was run, and the
output under it is the real output.

1. [Install](#1-install)
2. [Your first program](#2-your-first-program)
3. [Learn the language](#3-learn-the-language)
4. [Make a website](#4-make-a-website)
5. [Test your code](#5-test-your-code)
6. [Make a finished program](#6-make-a-finished-program)
7. [All commands](#7-all-commands)
8. [Common mistakes](#8-common-mistakes)
9. [Update, repair, uninstall](#9-update-repair-uninstall)
10. [What is ready, and what is not](#10-what-is-ready-and-what-is-not)

## 1. Install

Download `AsaanSetup.exe` from the [latest release](https://github.com/ShoaibShokat03/asaan/releases/latest),
open it and click **Install**. You need nothing else. Then open a **new** terminal
and type:

```text
asaan version
```

## 2. Your first program

1. Make a folder for your programs, for example `C:\my-asaan`.
2. In it, make a text file named `hello.an`. Notepad is fine. The name must end in `.an`.
3. Write this line and save:

```js
print("Hello from Asaan")
```

```output
Hello from Asaan
```

Run it in a terminal:

```text
cd C:\my-asaan
asaan run hello.an
```

You can also right-click the file and choose **Run with Asaan**.

To add more code, change the file, save it, and run it again.

## 3. Learn the language

A program runs from top to bottom. No `;` is needed at the end of a line.

### Names and values

`let` never changes. `var` can change. `{ }` puts a value inside text.

```js
let name = "Ali"
var age = 20
age = age + 1
age += 1
print("{name} is {age}")
// This is a comment. Asaan does not read it.
```

```output
Ali is 22
```

### Types

| Type | For | Example |
|---|---|---|
| `string` | text | `"Ali"` |
| `int` | whole numbers | `25` |
| `decimal` | money, always exact | `19.99` |
| `float` | science, very fast | `0.5` |
| `bool` | yes or no | `true`, `false` |

A number with a point is a `float` unless you write the type. **For money, always write `decimal`:**

```js
let price: decimal = 19.99
let total = price * 3
print("Total: {total}")
print(0.1 + 0.2)
```

```output
Total: 59.97
0.30000000000000004
```

The last line shows why `float` is wrong for money.

### Numbers

Asaan does not mix number types in secret. Change the type yourself:

```js
let people = 3
let bill: decimal = 100
print(bill / decimal(people))
print(div(7, 2))
print(7 % 2)
print(int(9.7))
```

```output
33.333333333333
3
1
9
```

`div` divides whole numbers, and `%` gives what is left over.

### Choices

```js
let marks = 72

if marks >= 80 {
  print("Excellent")
} else if marks >= 50 {
  print("Pass")
} else {
  print("Try again")
}

let result = if marks >= 50 { "passed" } else { "failed" }
print("Ali {result}")

if marks > 60 && marks < 90 {
  print("Between 60 and 90")
}
```

```output
Pass
Ali passed
Between 60 and 90
```

Compare with `==`, `!=`, `<`, `>`, `<=`, `>=`. Join conditions with `&&` (and), `||` (or), `!` (not).

### Loops

```js
for i in 1..3 {
  print("Number {i}")
}

var left = 3
while left > 0 {
  print("{left} left")
  left = left - 1
}

for i in 1..10 {
  if i == 2 { continue }
  if i == 4 { break }
  print(i)
}
```

```output
Number 1
Number 2
Number 3
3 left
2 left
1 left
1
3
```

`continue` goes to the next turn. `break` stops the loop.

### Functions

Write the type of each input, and the type of the answer at the end.

```js
fn total(price: decimal, quantity: int = 1): decimal {
  return price * decimal(quantity)
}

fn welcome(name: string) {
  print("Welcome, {name}")
}

welcome("Sara")
print(total(9.50))
print(total(9.50, quantity: 4))
```

```output
Welcome, Sara
9.5
38
```

`quantity` has a default value, so you can leave it out. A function does not see names made outside
it. Give them to it as inputs.

### Long text

Three quotes hold many lines. Write `\{` for a real bracket, and `\n` for a new line.

```js
let name = "Ali"
print("""
  Dear {name},
  Your order is ready.
  """)
print("A bracket: \{")
```

```output
Dear Ali,
Your order is ready.
A bracket: {
```

### Lists

```js
var fruits = ["apple", "mango"]
fruits.add("banana")
print(fruits.length)
print(fruits[0])

for fruit in fruits {
  print("I like {fruit}")
}

let long = fruits.filter((f) => f.length > 5)
print(long)
print(fruits.get(9) ?? "nothing there")
```

```output
3
apple
I like apple
I like mango
I like banana
["banana"]
nothing there
```

The first item is number 0. `??` gives another value when there is nothing. More for lists:
`map`, `sort`, `contains`, `remove`, `join`.

### Maps

A map finds a value by its name.

```js
var ages = { "Ali": 30, "Sara": 25 }
ages["Omar"] = 41
print(ages["Sara"] ?? 0)

for name, age in ages {
  print("{name} is {age}")
}
```

```output
25
Ali is 30
Sara is 25
Omar is 41
```

### Nothing: `null`

A type with `?` may be empty. Asaan makes you check it first, so a program cannot fail by surprise.

```js
fn findPhone(name: string): string? {
  if name == "Ali" { return "0300 1234567" }
  return null
}

let phone = findPhone("Sara")
if phone == null {
  print("No phone number")
}
print(findPhone("Ali") ?? "none")
```

```output
No phone number
0300 1234567
```

### Classes

```js
class Product {
  name: string
  price: decimal
  var stock: int = 0

  fn sell(count: int) {
    this.stock -= count
  }
}

let book = Product(name: "Book", price: 20, stock: 5)
book.sell(2)
print("{book.name}: {book.stock} left")
```

```output
Book: 3 left
```

### Errors

A function that can fail says `fails`. You must then choose what happens: `catch` handles the
error, and `try` passes it on.

```js
fn readAge(text: string): int fails {
  let age = try int.parse(text)
  if age > 150 { fail "Age {age} is not possible" }
  return age
}

let first = readAge("25") catch 0
print(first)

let second = readAge("900") catch err {
  print("Problem: {err.message}")
  return
}
print(second)
```

```output
25
Problem: Age 900 is not possible
```

### A small program

```js
fn tax(amount: decimal, percent: decimal): decimal {
  return amount * percent / 100
}

let price: decimal = 250
let count = 4
let subtotal = price * decimal(count)
let extra = tax(subtotal, percent: 15)

print("Subtotal: {subtotal}")
print("Tax:      {extra}")
print("Total:    {subtotal + extra}")
if subtotal + extra > 1000 {
  print("Free delivery")
}
```

```output
Subtotal: 1000
Tax:      150
Total:    1150
Free delivery
```

## 4. Make a website

One file is enough. You do not install a web server or a database: SQLite is used by itself, and the
data is saved in the file `app.db`.

### The first page

Save this as `site.an`, and run `asaan run site.an`. Then open http://localhost:8080 in your browser.

```js website
page "/" () allow public {
  heading("Hello from my website")
  text("Made with Asaan.")
  link("About", to: "/about")
}

page "/about" () allow public {
  heading("About")
  text("This is the second page.")
}
```

Press **Ctrl+C** in the terminal to stop it. After you change the file, stop it and run it again.

`allow public` means that everyone may open the page. You must write it, so a page is never public
by accident.

### Values from the address

```js website
page "/hello/{name}" (name: string, times: int = 1) allow public {
  for i in 1..times { text("Hello {name}") }
}
```

Open `/hello/Ali?times=3`. A wrong value, such as `times=abc`, is refused for you.

### Save data

This is a full notes website with a database, a search, forms and tests:

```js website
class Note {
  id: int
  text: string
  done: bool = false
}

table notes of Note {
  id: auto
  text: max 200
}

page "/" (search: string = "") allow public {
  title("My notes")
  heading("My notes")

  raw(html"""
    <form method="get" action="/">
      <input name="search" value="{search}" placeholder="Search">
    </form>
    <form method="post" action="/add">
      <input name="text" placeholder="Write a note" maxlength="200" required>
      <button>Add</button>
    </form>
    """)

  let like = "%{search}%"
  let notes = try await db.all<Note>(sql"select * from notes where text like {like} order by id desc limit 100")
  if notes.length == 0 { text("No notes here yet.") }

  for note in notes {
    let mark = if note.done { "Done" } else { "Mark as done" }
    raw(html"""
      <form method="post" action="/done/{note.id}">
        <p><a href="/notes/{note.id}">{note.text}</a></p>
        <button>{mark}</button>
      </form>
      """)
  }
}

page "/notes/{id}" (id: int) allow public {
  let note = try await db.one<Note>(sql"select * from notes where id = {id}")
  if note == null { fail PublicError("This note does not exist") }
  heading(note.text)
  text(if note.done { "This is done." } else { "This is not done yet." })
  link("Back to all notes", to: "/")
}

api POST "/add" (text: string) fails allow public {
  let clean = text.trim()
  if clean == "" { fail PublicError("Write some text first") }
  if clean.length > 200 { fail PublicError("Use at most 200 letters") }
  try await db.insert<Note>(text: clean)
  goTo("/")
}

api POST "/done/{id}" (id: int) fails allow public {
  try await db.run(sql"update notes set done = {true} where id = {id}")
  goTo("/")
}

// The same notes for other programs, as JSON.
api GET "/api/notes" (): [Note] fails allow public {
  return try await db.all<Note>(sql"select * from notes order by id")
}

test "notes are saved" {
  let saved = try await db.insert<Note>(text: "Buy milk")
  expect(saved.text == "Buy milk")
  let all = try await db.all<Note>(sql"select * from notes")
  expect(all.length == 1)
}
```

What each part does:

| Part | Meaning |
|---|---|
| `table notes of Note { }` | Saves `Note` objects. The table is made for you. |
| `page` | What people see in the browser. |
| `api POST` | Changes data. Forms and other programs call it. |
| `await` | Waits for the database. |
| `db.all` | Many rows. |
| `db.one` | One row, or `null`. |
| `db.insert` | Adds a row, and gives it back with its new `id`. |
| `db.run` | Changes or removes rows. |
| `fail PublicError("...")` | Shows this message to the visitor. Other errors stay private. |
| `goTo("/")` | Sends the visitor to another page. |

**You are protected without extra work.** Values in `sql"..."` and `html"..."` cannot become code, so
never put quotes around a value: write `text = {x}`. Forms on other websites cannot change your data.

### Settings

| Setting | For | Without it |
|---|---|---|
| `PORT` | The port of the website | `8080` |
| `HOST` | `0.0.0.0` lets other computers open it | Only this computer |
| `DATABASE_URL` | Another database file, such as `sqlite:shop.db` | `sqlite:app.db` |

For example: `$env:PORT = 8081`, and then `asaan run site.an`.

If you add a field to a table later, the old `app.db` does not have it, and Asaan tells you. While
you are learning, delete `app.db` and start again.

## 5. Test your code

Put tests in the same file. They run with `asaan test hello.an`, not with `asaan run`.

```js
fn double(n: int): int {
  return n * 2
}

print(double(4))

test "double works" {
  expect(double(4) == 8)
  expect(double(0) == 0)
}
```

```output
8
```

## 6. Make a finished program

```text
asaan build hello.an
```

This makes `hello.exe`. It is fast, and it runs on another Windows PC without Asaan.

**Bigger programs** can put the starting code in `fn main() { }`. Use one way or the other in a file,
not both.

## 7. All commands

| Command | What it does |
|---|---|
| `asaan run hello.an` | Runs the program |
| `asaan check hello.an` | Finds mistakes without running |
| `asaan test hello.an` | Runs the tests in the file |
| `asaan build hello.an` | Makes `hello.exe` |
| `asaan build hello.an -o shop.exe` | Makes it with another name |
| `asaan version` | Shows the version |

## 8. Common mistakes

Asaan shows the line, and usually how to fix it.

| You wrote | Write this |
|---|---|
| `echo "hi"` | `print("hi")` |
| `$name = "Ali"` | `let name = "Ali"` |
| `count = 5` for a new name | `var count = 5` |
| `'hi'` | `"hi"` |
| `"Hi " + name` | `"Hi {name}"` |
| `a === b` | `a == b` |
| `i++` | `i += 1` |

If the terminal says that `asaan` is not recognized, close it and open a new one.

## 9. Update, repair, uninstall

- **Update:** open the newer `AsaanSetup.exe` and click **Update**. Your own files stay.
- **Repair:** open the setup of the same version again.
- **Uninstall:** open Windows **Settings > Apps**, choose Asaan, and click **Uninstall**. Your own
  files stay.

## 10. What is ready, and what is not

| Part | Now |
|---|---|
| Everything in this guide | Ready to learn and try |
| Websites with SQLite, forms and JSON | Ready to learn and try |
| Reading and writing files, more than one file in a program | Being built, comes next |
| Logins, uploads, calling other websites | Being built |
| Screens that change without loading the page again | Being built |
| MySQL and PostgreSQL | Written, but not tested on a real server |

Do not use Asaan for a real business yet: there are no logins, and nobody outside has checked its
security. The planned rules are in [RULES.md](RULES.md). Samples 06 to 10 in [samples](samples) show how
the coming parts will look.

**Do you use an AI tool?** Give it the file [AI-GUIDE.md](AI-GUIDE.md), and it can write Asaan for you.
