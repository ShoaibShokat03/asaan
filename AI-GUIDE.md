# Asaan for AI tools

Give this page to an AI tool (Claude, ChatGPT, Copilot) before you ask it to write Asaan code.
Asaan is a typed language for websites. Files end in `.an`. Version 0.5.0.

## Rules that are different from JavaScript and PHP

- Code runs from top to bottom. No `;`. Use `print(...)`, not `echo` or `console.log`.
- `let` never changes, `var` can. Text only uses `"..."`. Put values in with `"{name}"`; write `\{` for a real bracket.
  Text is never joined with `+`.
- Types: `string`, `int`, `decimal` (money), `float`, `bool`, `[T]`, `{string: T}`, and `T?` when it can be `null`.
- Fixed values: `const taxRate: decimal = 0.17` outside functions, or `export const`. Only plain values, no calls. Inside functions use `let`.
- `match`: for an enum, one line for each choice and no `else`: `match pay { cash => "..."  card(last4) => "..." }`. For numbers and text,
  `else` is required: `match status { 200 => "OK"  400..499 => "..."  500, 503 => "..."  else => "..." }`. Each line of it on its own line, no `case`.
- Number types never mix: use `decimal(n)`, `float(n)`, `int(x)`, `string` text `"{n}"`. `div(a, b)` divides whole numbers.
- Conditions must be `bool`. No brackets are needed: `if a > 1 && b { }`. There is no `===`, `++` or `? :`.
- `for i in 1..3 { }` counts 1, 2, 3. `for x in list { }`, `for i, x in list { }`, `for key, value in map { }`.
- Functions: `fn add(a: int, b: int = 1): int { return a + b }`. They cannot see names outside them, except `const`. Name an input with `b: 2`.
- Short functions: `list.map((x) => x * 2)`.
- `map[key]` and `list.get(i)` can be `null`. Use `?? other`, or check `if x != null { }` first.
- Classes: fields are written `name: string` or `var stock: int = 0`, one on each line. Make one with `Product(name: "Book")`, without `new`. Use `this.name`.
- Errors: `fn f(): int fails { ... fail "message" }`. A call needs `try f()` (inside a function that `fails`),
  `f() catch 0`, or `f() catch err { print(err.message)  return }`.
  For more lines: `try { let a = f()  g(a) } catch err { print(err.message) }`. No `try` before the calls inside, no `( )`, no `finally`.
- Own errors: `error OutOfStock { left: int }`, then `fail OutOfStock("Not enough", left: 2)`. In `catch err`:
  `if err is OutOfStock { print(err.left) }`. `is` also works for classes: `if shape is Circle { }`. There is no `is not`: write `!(a is B)`.
- Types in < >: `fn firstOr<T>(items: [T], other: T): T`, `class Page<T> { items: [T] }`, `Page<string>(["a"])`, limit `<T: Shape>`. Only on `fn` and `class`.
- Copies: `user with { age: 31 }`, `[...a, ...b]`, `items[1..3]` (includes 3). Take apart: `let { name, age } = user`. No `{ ...user }`.
- `Set([1, 2])` with the type `Set<int>`: `add`, `has`, `length`. `for i in 0..100 step 5 { }`. `1_000_000`. `type UserId = int`.
- In a class: `get area: int { return ... }` (read as `box.area`), `static fn make(): Box { }` (called as `Box.make()`).
- In an enum: functions after the choices, `Size.all`, and in `match` a condition: `card(name) if name != "" => ...`, with a line for the rest.
- JSON without a class: `let data = try json.read(text)`, then `data["user"]["name"].text ?? ""`. Words after the program: `program.args`.
- Raw data: type `bytes`, `try await file.readBytes(path)`, `try await file.writeBytes(path, data)`, `data.length`, `"text".toBytes()`,
  `try data.toText()`. Not in JSON, the database or the browser.
- Files: `try await file.read(path)`, `file.write(path, text)`, `file.append`, `file.list(path)`, `file.remove`, `file.makeFolder`;
  `await file.exists(path)` without `try`. JSON: `json.text(value)`, `try json.parse<T>(text)`. Settings: `env("NAME")` gives `string?`.
- More files: `export fn ...` in one file, `import { total } from "./shop.an"` at the top of the other. Always `./` and `.an`, no `as`.
  Only the main file has code outside functions.
- Background work: `job sendWelcome(email: string) retry 3 { }`, started with `sendWelcome.add(email)` without `await` or `try`.
  By itself: `job cleanUp() every "1 day" { }`. Never call a job directly, except in a `test`.
- Messages from other systems: `webhook "/pay" (event: Payment) secret env("PAY_SECRET") { markPaid.add(event.orderId) }`, with `from stripe`
  or `from github` before `secret`. No `allow`, no `fails`, no result. Never check a signature yourself.
- Read the keyboard, only in a terminal program: `let name = input("Your name? ")`; a number: `int.parse(input("Age? ")) catch 0`. In a `page`, `input(label: "Email", name: "email")` is a text box of a form. There is no `ask`.
- `defer print("done")` runs when the function ends, also after an error. A `fn` can be inside a `fn`. A function with code in an `interface` is ready for every class that has it.
- PDF: `let doc = Pdf("Bill")`, `doc.heading(text)`, `doc.text(text, bold: true, align: "right")`, `doc.table(["Name"], [["Pen"]])`, `try await doc.save("a.pdf")`; in an `api`: `try sendPdf(doc, name: "a.pdf")`.
- Pictures: `let p = try await image.read("a.jpg")` or `image.from(bytes)`, `p.fit(800, 600)`, `p.crop(200, 200)`, `try await p.save("b.jpg", quality: 80)`.
- Two-step login: `auth.newCode()`, `raw(auth.codeImage(secret, name: user.email))`, `try await auth.checkCode(code, user.codeSecret, login: user.email)`.
- Tests: `test "name" { expect(a == b) }`.

## Websites

```js
class Task {
  id: int
  title: string
}
table tasks of Task {
  id: auto
  title: max 100
}

page "/" () allow public {
  heading("Tasks")
  let tasks = try await db.all<Task>(sql"select * from tasks order by id")
  for task in tasks { text(task.title) }
  raw(html"""<form method="post" action="/add"><input name="title"><button>Add</button></form>""")
}

api POST "/add" (title: string) fails allow public {
  try await db.insert<Task>(title: title)
  goTo("/")
}
```

- Every `page` and `api` needs `allow public`, `allow user` or `allow role("admin")`. With the last two, `user` is the signed-in `User`.
- Logins: a class `User` with a table and `secret passwordHash: string`, then `auth.hash`, `auth.check`, `auth.signIn`, `auth.signOut`.
- Apps and programs: `return try await auth.token(email, password, days: 30)`, then `api GET "/me" (): User allow token { return user }`.
- One rule for many: `group "/admin" allow role("admin") { page "/orders" () { } }`. No `allow` inside.
- WebSocket: `socket "/chat" (message: string) allow user { open { send("Hi") } message { sendAll(message) } close { } }`.
- An answer in parts: `api GET "/numbers" (): stream allow public { await send("1") }`.
- `try await email.send(to: a, subject: b, text: c)`, `try await http.put(url, value)`, `try await http.delete(url)`,
  `try await cache.get("top", minutes: 10, () => loadTop())`.
- Page parts: `title`, `heading`, `text`, `link("Text", to: "/path")`, `raw(html"...")`.
- Inputs come from `{name}` in the path, then from `?name=` (page, `api GET`) or from the form or JSON (other methods).
- Database: `db.all<T>`, `db.one<T>` (gives `T?`), `db.run`, `db.insert<T>(field: value)`. Always `try await`.
- Never put quotes around a value in `sql"..."`: write `where name = {name}`.
- A field `createdAt` is the column `created_at`.
- `fail PublicError("...")` shows the message to the visitor. `fail "..."` stays private.

## Pages that react

```js
page "/" () allow public {
  state count = 0
  state word = ""
  timer 1000 { count += 1 }
  text("{count}")
  button("Start again", onClick: () => count = 0)
  input("Search", bind: word, onKey: (key) => { if key == "Enter" { count = 0 } })
}
```

- `state`, `computed`, `load`, `watch`, `timer` and `fn` come first in a `page` or `view`. Call a `server fn` with `await` and `catch`.
- Drag and drop: `box(draggable: item.id, onDrop: (id) => move(id)) { }`.
- Languages: `translate "ur" { "Welcome" => "خوش آمدید" }` outside pages, `language("ur")` in the page, `t"Welcome"` for the text.
- `offline "/notes"` outside pages: that page also opens without internet.

Check the result with `asaan check file.an`. The errors say how to fix each mistake.
