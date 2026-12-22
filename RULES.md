# Asaan language rules (draft 3)

Main idea: **one clear way to do each thing.** That makes the language easier to learn,
easier to read, and easier for AI tools to write correctly.

## 1. Basics

- No semicolons. A new line ends a statement, except inside `( )` and `[ ]`, or after an operator like `+`.
- Comments: `// one line` and `/* many lines */`.
- `let` makes a value that cannot change. `var` makes one that can.
- A `let` list cannot be added to. A `let` object can still change its own `var` fields.
- Using a name that was never declared is an error, so typing mistakes are caught.
- A name can only be declared once in the same place, and inner blocks cannot reuse it.
- Code outside functions runs from top to bottom, so `print("Hello")` alone is a full program.
  Bigger programs can start at `fn main()` instead, but not both. Functions do not see names made
  outside them; give them as inputs. Web apps have pages.

```js
let name = "Ali"
var visits = 0
visits += 1
```

## 2. Types

Types are checked before the program runs. Usually the language works them out itself.
You must write them for function inputs, function results and class fields.

| Type | Meaning |
|---|---|
| `int` | Whole number, 64-bit. Going over the limit is an error, never a wrong answer |
| `float` | Number with a decimal point |
| `decimal` | Exact number, for money. Keeps 12 digits after the point |
| `bool` | `true` or `false` |
| `string` | Text (UTF-8) |
| `bytes` | Raw data |
| `[int]` | List of int |
| `{string: int}` | Map from string to int |
| `string?` | Text or `null` |
| `fn(int): string` | A function |

- No hidden conversion. `"5" + 1` is an error. Use `"{5 + 1}"` or `int.parse("5")`.
- To change number types, write it: `decimal(count)`, `float(count)`.
- A number written with a point, like `9.99`, is a `float`, or a `decimal` where one is expected.
  A whole number written in code fits any number type.
- `7 / 2` is `3.5`. For whole numbers use `div(7, 2)`, which is `3`.
- `int(9.7)` drops the part after the point and gives `9`. `%` gives the remainder of two ints.
- Dividing by zero is an error, for every number type.
- `div(-7, 2)` is `-3`, and `-7 % 2` is `-1`.
- A `decimal` holds up to about 170000000000000000000000000. Results round to 12 digits, and an
  exact half goes to the even digit. In JSON a decimal is text, so it stays exact.
- A `float` result that is too big, or not a number, is an error.
- In the browser, an `int` can only be exact up to 9007199254740991. A bigger one is an error
  there, never a wrong number.
- Conditions must be `bool`. Operators are `&&`, `||` and `!`.
- `==` compares text, lists and maps by content. Two class objects are equal only if they
  are the same object.

## 3. Text

- `"Hello {name}"` puts a value inside text. Write `\{` for a real bracket.
- To join text, write `"{first} {last}"`. `+` is only for numbers.
- Special letters: `\n` new line, `\t` tab, `\"` quote, `\\` backslash, `\u{1F600}` any character.
- `"""` starts and ends text with many lines. The spaces before the closing `"""` are removed
  from every line.
- A word before the text gives it a special, safe meaning: `sql"..."`, `html"..."`,
  `css"..."`, `js"..."`. Values put inside are made safe for that language.

## 4. Functions

```js
fn greet(name: string, polite: bool = false): string {
  return if polite { "Good day, {name}" } else { "Hi {name}" }
}

greet("Ali", polite: true)
```

- Inputs can have default values and can be passed by name.
- Short functions: `(x) => x * 2`, or `() => { ... }` for many lines.
- A short function gets its own copy of the `let` names around it. It cannot change a `var`
  outside, except `state` on a page.
- `async` and `fails` are part of a function type: `async fn(int): string fails`.
- `if` and `match` can give a value. There is no `a ? b : c`.

## 5. Lists, maps and loops

- `list[0]` stops with a clear error if it is out of range. `list.get(0)` gives a value or `null`.
- `map["key"]` gives a value or `null`.
- Maps keep the order in which keys were added. Keys are `int`, `string`, `bool` or a simple enum.
- `text.length` counts characters, not bytes, everywhere.
- A loop goes over the list as it was at the start.
- `for x in list`, `for i, x in list`, `for key, value in map`, `for i in 1..10` (includes 10).
- `while condition { }`, `break`, `continue`.
- `break` and `continue` cannot be used in a loop's own condition or range.

## 6. Null

A normal value can never be `null`. Only types with `?` can, and you must check first:

```js
if user != null { print(user.name) }
let name = user?.name ?? "Guest"
```

After `if user == null { return }`, the language knows `user` is safe to use.
This works for names, also through `&&` and `||`, until the name is set again. For a field, copy
it to a `let` first. To see if a map has a key, use `map.has(key)`.

## 7. Errors

- A function that can go wrong says `fails`. It stops with `fail "message"`.
- The caller must choose one:
  - `try f()` passes the error up. The caller must also say `fails`.
  - `f() catch 0` uses another value.
  - `f() catch err { ... }` handles it. If a value was needed, the block must end with
    `return`, `fail`, `break` or `continue`.
- Ignoring a possible error does not compile.
- Every error has a `message` and a `kind`: `public`, `badInput`, `signedOut`, `notAllowed`, `network`
  or `server`. `network` means the work may or may not have happened.
- `catch` covers everything on its left, including `await`.
- Programming mistakes, such as a bad list position, stop only that web request, not the server.

## 8. Classes

```js
class User {
  name: string
  var visits: int = 0

  fn hello(): string { return "Hi {this.name}" }
}

let user = User("Ali")
```

- The inputs of `User(...)` come from its fields, in order. There is no constructor to write.
- Fields cannot change unless marked `var`.
- `private` fields and functions are only for use inside the class.
  A private field without a default is still given when the object is made.
- `secret` is part of the type. Anything made from a secret is also secret. It cannot go into
  normal text, logs, JSON or the browser. Only functions such as `auth.check` accept it, or
  `reveal(x)`, which works only on the server.
- `extends` takes one parent, whose fields come first. `override` is required to replace a
  parent's function, and `super.name()` calls the parent's one.
- `interface` lists functions a class must have. A class can use many: `implements A, B`.

## 9. Choices

`enum` is one of several choices, and a choice can carry data. `match` must handle every
choice, so adding a new one shows you every place to update.

## 10. Memory

- Memory is freed automatically. The language counts who uses each object, as PHP does,
  and also cleans up objects that point to each other.
- There are no raw pointers, and every list position is checked.
- Lists, maps and text act like separate copies when given to someone else. The real copy
  is only made if someone changes it.
- Class objects are shared, not copied.
- Web requests do not share objects, so they cannot damage each other's data. Each request has
  its own memory, and limits on memory, time and depth. When it stops, everything is freed.

## 11. Async

- Anything that waits (files, network, database, password hashing) must be awaited.
- `await` is only allowed inside `async fn`, `server fn`, `page`, `api`, and `test`.
- `let (a, b) = try await all(f(), g())` runs things together. If one fails, the others are
  cancelled.
- One request runs one step at a time, and only switches at `await`. Two calls in one `all` cannot
  be given the same object if it has `var` fields.
- A cancelled task stops at its next `await`, and its open database changes are undone.
- Starting async work and forgetting to await it does not compile.

## 12. Files and modules

- `export` shares something from a file. `import { User } from "./user"` uses it.
- Always available: `print`, `file`, `http`, `json`, `db`, `auth`, `env`, `log`, `time`.
- `test "name" { expect(1 + 1 == 2) }` can be written in any file.

## 13. Web: who can use it

Every `page`, `api` and `server fn` must say who can use it. Leaving it out does not compile.

| Rule | Who |
|---|---|
| `allow public` | Anyone |
| `allow user` | Signed-in people. The code gets `user` |
| `allow role("admin")` | People with that role. The code gets `user` |

- A signed-out visitor to a protected page goes to `/login`.
- The app marks one class as its account type by naming it `User`.
  To use `allow role(...)`, that class needs a `role` field.
- `allow` checks who the person is. The code must still check that the data belongs to them.
- An `api` uses a token in the `Authorization` header, not cookies, unless it says so.

## 14. Web: server and browser

- `page "/notes/{id}" (id: int) allow user { ... }` is a page.
- `api GET "/api/notes" (): [Note] fails allow user { ... }` is for other programs. It sends JSON.
- `server fn` runs on the server, but browser code can call it with `await`. It is always async.
  From the browser the call can always fail, because the internet can drop, so it needs `try` or `catch`.
  Such a call is never repeated by itself.
- Before a `server fn` or `api` runs, the server checks the size, where the request came from,
  `allow`, and every input: missing or extra values, wrong types, numbers out of range, broken
  text, and lists or text that are too long. An object from the browser proves nothing: its `id`
  can be fake.
- Only the fields of the written result type are sent.
- `view Name(...) { ... }` is a reusable piece of screen.
- Clicks and other events run in the browser. Using the database, files or secrets there
  does not compile.
- Only `fail PublicError("message")` shows its message to the visitor. Any other error is
  logged, and the visitor sees "Something went wrong".

## 15. Web: reactive screens

| Word | Meaning |
|---|---|
| `state x = 0` | When it changes, the parts of the screen using it update |
| `computed y = x * 2` | Updates by itself when `x` changes |
| `load z = getData()` | Gets data on the server before the page is sent. Then acts like `state` |
| `watch x { }` | Runs code when `x` changes |

- Changing a list or map in `state`, at any depth, updates the screen. Copies made before keep the
  old values, and changing a copy does not change the state.
- `computed` cannot change state or wait. `load` waits by itself. If it fails, the page shows the
  error page, unless you write `catch`.
- While an async event is running, the same event is ignored, so a double click is safe.
- Screen parts such as `text` and `input` are only special inside `page` and `view`.

- Changing a `var` field of an object held in state also updates the screen.
- `for item in items by item.id { }` tells the screen how to follow each item.
- Built-in screen parts: `column`, `row`, `box`, `heading`, `text`, `button`, `link`,
  `input`, `checkbox`, `image`, `form`.
- `input`, `checkbox` and `image` must have a `label`, for people who use screen readers.
- `bind: x` connects an input to a state both ways.
- Events such as `onClick` take a normal or an async function.
- `goTo("/path")` opens another page.

## 16. Web: styling

```js
theme { primary: "#2456e6", surface: "#ffffff" }

style card {
  padding: 4
  radius: 2
  background: theme.surface
  hover { shadow: 2 }
  when width < 600 { padding: 2 }
}
```

- Use it with `box(style: card)`, or give single values such as `column(gap: 2)`.
- Size numbers are steps of 4 pixels, so `padding: 4` is 16 pixels.
- Plain web code still works: `raw(html"...")`, `stylesheet(css"...")`, `script(js"...")`.
- In `html"..."`, a value can only be normal text or inside a quoted attribute. Links allow only
  `https`, `http`, `mailto` and your own pages. Values inside `<script>`, `<style>` or `onclick` do
  not compile. In `js"..."` a value becomes safe JSON. In `css"..."` it can only be a number, size
  or color.

## 17. Security by default

- `db` accepts only `sql"..."`, never plain text. Values are sent separately from the
  command, which stops SQL injection.
- Text on screen is always escaped. Only `raw(html"...")` adds HTML, and values inside it
  are escaped too.
- Form and server calls have CSRF protection. Cookies are secure by default.
- `auth.hash` and `auth.check` use a strong, slow password method. `auth.check` accepts
  `null` and takes the same time, so sign-in does not reveal which emails exist. Repeated wrong
  sign-ins are slowed down.
- `env.secret("KEY")` gives a value that cannot be printed, logged or sent to the browser.
- Encryption uses a trusted library such as OpenSSL, never our own.
- Packages are locked and checked, and must ask to use files or the network.

## 18. Databases: SQLite, MySQL and PostgreSQL

All three are supported, and the same program works on each. The address picks one:

```text
DATABASE_URL=sqlite:app.db
DATABASE_URL=mysql://user@host/app
DATABASE_URL=postgres://user@host/app
```

- The password comes from `env.secret`, never from the code.
- A `table` says how a class is stored. The compiler writes the right SQL for each database:

```js
table users of User {
  id: auto
  email: unique, max 255
}
```

- Every table has exactly one `auto` field, its id. Text that is `unique` needs a `max` of 768 or less.
- Field `passwordHash` becomes column `password_hash`.
- `db.insert<User>(email: email, ...)` adds a row and returns it, with its new id. A wrong
  field name does not compile.
- `db.one<User>(sql"...")` gives one row or `null`. More than one row is an error. `db.all` gives a list. `db.run` gives nothing back.
- `db.transaction` runs several changes together: all of them happen, or none.
  A transaction cannot start inside another one.
- Add up decimals with `db.sum`, which is exact on all three. SQLite cannot compare decimals that
  are calculated inside SQL, such as `price * qty > 10`, so do that calculation in your program.
- Changes to tables are saved as numbered files that you can read before they run. Nothing
  that deletes data runs without your approval.
- SQL differs a little between databases. Inside `sql"..."`, use the common part. For special
  features, write `sql.postgres"..."`, and the app will refuse to start on another database.
- Every release is tested on all three.

## 19. Left out on purpose

Rust's borrowing rules, multiple inheritance, macros, hidden type conversion, `eval`,
`a ? b : c`, `x++`, and global variables that can change.

## 20. Still to decide

1. How to use existing JavaScript packages from our screens.
2. How requests share data in memory, for things like live chat.
3. Whether `let` / `var` feels easy enough, or PHP's `$name` is better.
