# Learn Asaan: from the first variable to a website

One page, from start to end. It is short. For all of it step by step, with a real example in each lesson, begin at [Hello world](docs/tutorials/learn-hello-world.md). Type each example yourself in a file `hello.an`, and run it:

```text
asaan run hello.an
```

The box after an example shows what you see. At the end of each part there is something to try alone.

**Before you start:** install Asaan with `AsaanSetup.exe`, and open a new terminal. Write your code in VS Code or Notepad.

| Part | You learn |
|---|---|
| [A. The basics](#a-the-basics) | variables, text, numbers, `if`, `match`, loops |
| [B. Functions and data](#b-functions-and-data) | functions, lists, maps, `null`, classes, enums |
| [C. Real programs](#c-real-programs) | errors, input, files, JSON, tests, more files |
| [D. Websites](#d-websites) | pages, forms, database, api, live screens, logins |
| [E. Going further](#e-going-further) | newer parts, going online, where to read more |

---

# A. The basics

## 1. The first program

```js
print("Hello")
print("I am learning Asaan")
```

```output
Hello
I am learning Asaan
```

Code runs from top to bottom. There is no `;` at the end of a line. A line that starts with `//` is a comment: Asaan does not read it.

## 2. Variables

```js
let name = "Ali"    // never changes
var age = 30        // can change

age = 31
age += 1
print(name)
print(age)
```

```output
Ali
32
```

- Use `let` first. Use `var` only when the value must change.
- `age += 1` adds 1. `age++` does the same.

## 3. Types

Each value has a type. Asaan finds it by itself, but you can also write it:

```js
let city: string = "Lahore"
let count: int = 5
let price: decimal = 99.50
let speed: float = 12.5
let isOpen: bool = true

print("{city} {count} {price} {speed} {isOpen}")
```

| Type | For |
|---|---|
| `string` | text, always in `"..."` |
| `int` | whole numbers |
| `decimal` | money |
| `float` | measuring, science |
| `bool` | `true` or `false` |

## 4. Text

Put a value into text with `{ }`. Do not join text with `+`.

```js
let name = "Sara"
print("Hello {name}, 2 + 3 is {2 + 3}")
print(name.upper())
print(name.length)
print("  too many spaces  ".trim())
print("red,green,blue".split(","))
```

```output
Hello Sara, 2 + 3 is 5
SARA
4
too many spaces
["red", "green", "blue"]
```

## 5. Numbers

```js
print(7 + 3 * 2)
print(div(7, 2))
print(7 % 2)

let count = 3
let price: decimal = 19.99
print(price * decimal(count))
```

```output
13
3
1
59.97
```

- `div` divides whole numbers, and `%` gives the rest.
- Different kinds of numbers never mix by themselves. Change one: `decimal(count)`.

## 6. Choices: `if`

```js
let age = 20

if age >= 18 {
  print("Adult")
} else if age >= 13 {
  print("Teenager")
} else {
  print("Child")
}

if age > 10 && age < 30 { print("Between 10 and 30") }
```

```output
Adult
Between 10 and 30
```

Compare with `==`, `!=`, `<`, `>`, `<=`, `>=`. Join with `&&` (and), `||` (or), `!` (not).

## 7. Many choices: `match`

This is the `switch` of other languages. You need no `break`.

```js
let day = 6
let kind = match day {
  1..5 => "Work"
  6, 7 => "Weekend"
  else => "No such day"
}
print(kind)
```

```output
Weekend
```

## 8. Loops

```js
for i in 1..3 { print("Line {i}") }

for name in ["Ali", "Sara"] { print("Hello {name}") }

var left = 3
while left > 0 {
  print(left)
  left -= 1
}
```

```output
Line 1
Line 2
Line 3
Hello Ali
Hello Sara
3
2
1
```

`break` leaves the loop. `continue` goes to the next turn.

You can also write `foreach (names as name) { }`, `for (let i = 0; i < 3; i++) { }` or `names.forEach((name) => print(name))`. To choose between two values: `age > 17 ? "adult" : "child"`.

> **Try it:** print the table of 7, from `7 x 1 = 7` to `7 x 10 = 70`.

---

# B. Functions and data

## 9. Functions

```js
fn add(a: int, b: int): int {
  return a + b
}

fn greet(name: string, word: string = "Hello") {
  print("{word} {name}")
}

print(add(2, 3))
greet("Ali")
greet("Sara", word: "Welcome")
```

```output
5
Hello Ali
Welcome Sara
```

- After the `:` at the end stands the type of the result.
- `word` has a default value, so you can leave it out.
- A function does not see the variables outside it. Give it what it needs.

## 10. Lists

```js
var names = ["Ali", "Sara"]
names.add("Omar")
print(names.length)
print(names[0])
print(names)

let numbers = [4, 1, 3]
print(numbers.map((n) => n * 2))
print(numbers.filter((n) => n > 2))
print(numbers.sum())
```

```output
3
Ali
["Ali", "Sara", "Omar"]
[8, 2, 6]
[4, 3]
8
```

The first item has the number 0. `(n) => n * 2` is a short function.

## 11. Maps

A map finds a value by its name:

```js
var stock = {"pen": 5, "book": 2}
stock["bag"] = 1

print(stock["pen"] ?? 0)
print(stock["car"] ?? 0)

for name, count in stock { print("{name}: {count}") }
```

```output
5
0
pen: 5
book: 2
bag: 1
```

## 12. Nothing: `null`

`stock["car"]` is not there, so it is `null`. A type with `?` can be `null`, and Asaan makes you think about it:

```js
fn find(id: int): string? {
  if id == 1 { return "Ali" }
  return null
}

let name = find(1)
if name != null { print("Found {name}") }

print(find(2) ?? "Nobody")
```

```output
Found Ali
Nobody
```

`a ?? b` means: `a`, but `b` when `a` is `null`.

## 13. Classes

A class keeps values together, with functions for them:

```js
class Product {
  name: string
  price: decimal
  var stock: int = 0

  fn total(): decimal { return this.price * decimal(this.stock) }

  fn sell(count: int) { this.stock -= count }
}

let pen = Product("Pen", 2.50, stock: 10)
pen.sell(4)
print("{pen.name}: {pen.stock} left, worth {pen.total()}")
```

```output
Pen: 6 left, worth 15
```

There is no `new`. Inside the class, `this` is the object. Only a field with `var` can change.

## 14. Enums

When a value is one of a few choices:

```js
enum Payment {
  cash
  card(last4: string)
}

fn show(payment: Payment): string {
  return match payment {
    cash => "Paid with cash"
    card(last4) => "Paid with card {last4}"
  }
}

print(show(Payment.cash))
print(show(Payment.card("4242")))
```

```output
Paid with cash
Paid with card 4242
```

When you forget one of the choices in `match`, Asaan tells you.

> **Try it:** make a class `Student` with a name and a list of marks, and a function that gives the sum of the marks.

---

# C. Real programs

## 15. Errors

A function that can go wrong says `fails`. Who calls it must decide what to do:

```js
fn half(n: int): int fails {
  if n % 2 != 0 { fail "{n} is not even" }
  return div(n, 2)
}

print(half(10) catch 0)
print(half(7) catch 0)

let result = half(9) catch err {
  print("Problem: {err.message}")
  return
}
print(result)
```

```output
5
0
Problem: 9 is not even
```

For more lines at once:

```js
fn half(n: int): int fails {
  if n % 2 != 0 { fail "{n} is not even" }
  return div(n, 2)
}

try {
  let a = half(8)
  let b = half(a + 1)
  print(b)
} catch err {
  print("Stopped: {err.message}")
}
```

```output
Stopped: 5 is not even
```

Inside another function that `fails`, write `try half(n)`: the error then goes on to who called it.

## 16. Asking the person: `input`

`input` always gives text. Change it to a number with `int.parse`:

```js keyboard
let name = input("Your name? ")
let age = int.parse(input("Your age? ")) catch 0
print("Hello {name}, next year you are {age + 1}")
```

`catch 0` means: when it is not a number, take 0.

## 17. Files

Work with files takes time, so you write `await`. It can fail, so you also write `try` or `catch`:

```js
try {
  await file.write("notes.txt", "Buy milk")
  await file.append("notes.txt", "\nCall Sara")
  let all = await file.read("notes.txt")
  print(all)
} catch err {
  print(err.message)
}
```

```output
Buy milk
Call Sara
```

## 18. JSON

```js
class User {
  name: string
  age: int
}

let text = json.text(User("Ali", 30))
print(text)

try {
  let user = json.parse<User>("\{\"name\": \"Sara\", \"age\": 25\}")
  print(user.name)
} catch err {
  print(err.message)
}
```

```output
{"name":"Ali","age":30}
Sara
```

In text, `\{` is a real bracket and `\"` is a real quote.

## 19. Tests

A test checks your code. Run this file with `asaan test hello.an`:

```js test
fn add(a: int, b: int): int { return a + b }

test "adding" {
  expect(add(2, 3) == 5)
  expect(add(-1, 1) == 0)
}
```

## 20. More than one file

Put `export` in front of what other files may use. This is `shop.an`:

```js file shop.an
export fn total(prices: [decimal]): decimal { return prices.sum() }
```

This is `main.an`, in the same folder. Run only this one:

```js
import { total } from "./shop.an"

print(total([10.50, 4.50]))
```

```output
15
```

> **Try it:** a program that asks for a note, and adds it to a file. When you start it again, it shows all notes.

---

# D. Websites

Run a website with `dev`. It starts again after every change that you save:

```text
asaan dev site.an
```

Then open http://localhost:8080 in your browser. Stop it with **Ctrl+C**.

## 21. The first page

```js website
page "/" () allow public {
  title("My website")
  heading("Welcome")
  text("This page is made with Asaan.")
  link("Say hello to Ali", to: "/hello/Ali")
}

page "/hello/{name}" (name: string) allow public {
  heading("Hello {name}")
  link("Back", to: "/")
}
```

- `page "/"` is the first page.
- `{name}` takes a part of the address. Try `/hello/Sara`.
- `allow public` means that everybody can see it. Each page must say who may open it.

You can use your own HTML too: `raw(html"<b>Hello</b>")`.

## 22. A form and a database

A full website that saves notes. The database is inside Asaan, so you install nothing:

```js website
class Note {
  id: int
  text: string
}
table notes of Note {
  id: auto
  text: max 200
}

page "/" () allow public {
  heading("My notes")
  form(to: "/add") {
    input(label: "New note", name: "text", required: true)
    button("Add")
  }
  let notes = try await db.all<Note>(sql"select * from notes order by id desc")
  if notes.length == 0 { text("No notes yet.") }
  for note in notes { text(note.text) }
}

api POST "/add" (text: string) fails allow public {
  let clean = text.trim()
  if clean == "" { fail PublicError("Write some text first") }
  try await db.insert<Note>(text: clean)
  goTo("/")
}
```

- `class Note` says what a note is. `table` says that notes are saved.
- The form sends to `/add`. The input with the name `text` becomes the input `text` of the `api`.
- `fail PublicError("...")` shows the message to the visitor.
- The notes are in the file `app.db`. Stop the website and start it again: they are still there.

| To do | Write |
|---|---|
| Get many | `try await db.all<Note>(sql"select * from notes")` |
| Get one, or `null` | `try await db.one<Note>(sql"select * from notes where id = {id}")` |
| Add | `try await db.insert<Note>(text: clean)` |
| Change or delete | `try await db.run(sql"delete from notes where id = {id}")` |

Values in `sql"..."` go in `{ }`, without quotes. Asaan keeps them safe.

## 23. An api that gives JSON

For a phone app, or for JavaScript:

```js website
class Product {
  id: int
  name: string
  price: decimal
}

api GET "/status" (): json allow public {
  return {"status": "ok", "message": "api working"}
}

api GET "/products" (): [Product] allow public {
  return [Product(1, "Pen", 2.50), Product(2, "Book", 12)]
}
```

Open http://localhost:8080/products to see it. Asaan makes JSON from the objects by itself.

## 24. Pages that react

Without JavaScript, and without loading the page again:

```js website
page "/" () allow public {
  state count = 0
  state name = ""

  heading("Count: {count}")
  button("Add", onClick: () => count += 1)
  button("Start again", onClick: () => count = 0)

  input("Your name", bind: name)
  if name != "" { text("Hello {name}") }
}
```

`state` is a value that can change while the page is open. The screen follows by itself.

## 25. Logins

```js website
class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  heading("New here?", level: 2)
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Make an account")
  }
}

api POST "/signup" (email: string email, password: string) fails allow public {
  let clean = email.trim().lower()
  let hash = try await auth.hash(password)
  let old = try await db.one<User>(sql"select * from users where email = {clean}")
  if old != null { fail PublicError("This email already has an account") }
  let user = try await db.insert<User>(email: clean, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>(sql"select * from users where email = {clean}")
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

page "/" () allow user {
  heading("Hello {user.email}")
  text("Only signed-in people see this page.")
}
```

- `allow user` means: only people who are signed in. Others go to `/login`.
- In such a page, `user` is the person who is signed in.
- The password itself is never saved, only a hash of it.

> **Try it:** join lessons 22 and 25, so that each person sees only their own notes. The tutorial "Logins, and private notes" shows how.

---

# E. Going further

## 26. Newer parts of the language

```js
// Any number of inputs
fn sum(...numbers: int): int { return numbers.sum() }

// Several results
fn ends(list: [int]): (int, int) { return (list[0], list[list.length - 1]) }

// Your own function on text
fn string.shout(): string { return "{this.upper()}!" }

// Values one by one
fn count(to: int): each int {
  for i in 1..to { yield i }
}

print(sum(1, 2, 3))

let (first, last) = ends([4, 5, 6])
print("{first} and {last}")

print("hello".shout())

for n in count(3) { print(n) }

// One of several types
let id: int | string = "A7"
match id {
  int => print("number {id}")
  string => print("text {id}")
}
```

```output
6
4 and 6
HELLO!
1
2
3
text A7
```

## 27. A finished program

```text
asaan build site.an
```

This makes `site.exe`. It runs on another Windows PC without Asaan.

## 28. The commands

| Command | What it does |
|---|---|
| `asaan new shop` | makes a folder with a new website |
| `asaan run hello.an` | runs a program |
| `asaan dev site.an` | runs a website, and starts it again after each change |
| `asaan check hello.an` | finds mistakes without running |
| `asaan test hello.an` | runs the tests |
| `asaan build hello.an` | makes a finished program |
| `asaan format hello.an` | writes the code in one clean style |
| `asaan add github.com/user/shop` | gets a package: code of others |

## 29. When you see an error

Read the last line first. It starts with **Help:** and says what to do. Common ones are in [Mistakes](docs/guide/mistakes.md).

## 30. What to read next

| You want | Read |
|---|---|
| Bigger lessons, step by step | [17 tutorials](docs/tutorials/README.md) |
| Every feature, one page for each | [The guide](docs/guide/README.md) |
| PHP and JavaScript words, side by side | [Words](docs/guide/words.md) |
| Design: cards, colours, dark mode | [Design](docs/guide/design.md) |
| Uploads, email, background jobs | [Uploads](docs/guide/uploads.md), [Email](docs/guide/email.md), [Jobs](docs/guide/jobs.md) |
| Put a website online | [Going online](docs/guide/online.md) |
| Ready examples | [samples](samples) |
| Let an AI write Asaan | give it [For AI tools](AI-GUIDE.md) |
