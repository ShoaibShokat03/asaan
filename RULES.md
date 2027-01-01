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
  `try` works there too: an error that nobody handles stops the program with its message and line.
  Bigger programs can start at `fn main()` instead, but not both. Functions do not see names made
  outside them, except constants; give them as inputs. Web apps have pages.
- `const maxItems = 50` outside functions is a fixed value that every function in the file can use. Write `export const` to use
  it in other files. It holds only plain values: numbers, text, lists, maps, choices of an `enum`, sums of these, and other
  constants. It cannot call a function.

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
| `time` | One moment, such as `time.now()` |
| `bytes` | Raw data, such as a photo |
| `[int]` | List of int |
| `Set<int>` | Set of int: each value is in it once |
| `{string: int}` | Map from string to int |
| `string?` | Text or `null` |
| `fn(int): string` | A function |
| `Page<string>` | A class made for one type, see 8 |

- No hidden conversion. `"5" + 1` is an error. Use `"{5 + 1}"` or `int.parse("5")`.
- To change number types, write it: `decimal(count)`, `float(count)`.
- A number written with a point, like `9.99`, is a `float`, or a `decimal` where one is expected.
  A whole number written in code fits any number type.
- `7 / 2` is `3.5`. For whole numbers use `div(7, 2)`, which is `3`.
- `int(9.7)` drops the part after the point and gives `9`. `%` gives the remainder of two ints.
- Dividing by zero is an error, for every number type.
- `1_000_000` is the same number as `1000000`.
- `type UserId = int` outside functions gives a type another name. It is not a new type: a `UserId` is still an `int`.
- `type Percent = int min 0 max 100` is a type of its own (also `float`, `decimal`, and `string` with `min`, `max`, `email`). A `Percent` fits where an `int` is wanted, not the other way round. A number or text in the code is checked by the compiler. Other values need `try Percent.from(value)`. After a calculation it is an `int` again. Values from forms, JSON, the database, Excel and an AI are checked. Not in `string | int` types.
- `bytes` is not text. `data.length` counts bytes, `"Salam".toBytes()` makes bytes from text, and `try data.toText()` makes text
  and fails when it is not real text. Read and save them with `file.readBytes` and `file.writeBytes`. They cannot be shown,
  and they cannot go into JSON, the database or the browser.
- `0xFF` and `0b1010` are other ways to write an `int`.
- `&`, `|`, `^`, `~`, `<<` and `>>` work on the 64 bits of an `int`, and on nothing else. They go before `==`, so `a & b == 0` means `(a & b) == 0`.
  `<<` is an error when the result does not fit. `>>` keeps the minus. The browser gives the same answers.
- `div(-7, 2)` is `-3`, and `-7 % 2` is `-1`.
- A `decimal` holds up to about 170000000000000000000000000. Results round to 12 digits, and an
  exact half goes to the even digit. In JSON a decimal is text, so it stays exact.
- A `float` result that is too big, or not a number, is an error.
- In the browser, an `int` can only be exact up to 9007199254740991. A bigger one is an error
  there, never a wrong number.
- `math.round`, `format` and `money` round an exact half away from zero: `2.5` gives `3`, as people expect.
- A `time` is the same moment everywhere. Its year, day and hour are in UTC, unless you give a `zone`.
  Times can be compared. To change one, use functions such as `start.addDays(7)`.
- Conditions must be `bool`. Operators are `&&`, `||` and `!`.
- `==` compares text, lists and maps by content. Two class objects are equal only if they
  are the same object, unless their class has its own `==`.

## 3. Text

- `"Hello {name}"` puts a value inside text. Write `\{` for a real bracket.
- To join text, write `"{first} {last}"`. `+` is only for numbers.
- Special letters: `\n` new line, `\t` tab, `\"` quote, `\\` backslash, `\u{1F600}` any character.
- `"""` starts and ends text with many lines. The spaces before the closing `"""` are removed
  from every line.
- A word before the text gives it a special, safe meaning: `sql"..."`, `html"..."`,
  `css"..."`, `js"..."`. Values put inside are made safe for that language. `t"..."` gives the text in the language of the page, see 15.

## 4. Functions

```js
fn greet(name: string, polite: bool = false): string {
  return if polite { "Good day, {name}" } else { "Hi {name}" }
}

greet("Ali", polite: true)
```

- Inputs can have default values and can be passed by name.
- The last input can take any number of values: `fn sum(...numbers: int): int`. In the function, `numbers` is a list. Call it
  with `sum(1, 2)`, `sum()`, `sum(...list)` or `sum(1, ...list)`. This is only for `fn`.
- A function can give 2 to 5 values: `fn minMax(list: [int]): (int, int) { return (1, 9) }`, then
  `let (low, high) = minMax(list)`. `_` skips a value. Such a result can only be returned or taken apart like this. It is not a
  type for fields, lists or inputs: make a class for that.
- Short functions: `(x) => x * 2`, or `() => { ... }` for many lines.
- A short function gets its own copy of the `let` names around it. It cannot change a `var`
  outside, except `state` on a page.
- `async` and `fails` are part of a function type: `async fn(int): string fails`. A normal function
  can be used where an async or failing one is wanted, but not the other way round.
- Functions are values: keep them in a name, a field or a list, and give them to other functions. A
  short function that waits starts with `async`, like `async () => { ... }`. One that is kept in a
  name fails when it uses `try`. The values that it uses stay alive as long as it does.
- To remember something that changes, use a `var` field of an object, which is shared.
- `if` and `match` can give a value. There is no `a ? b : c`.
- A function can work for many types: `fn firstOr<T>(items: [T], other: T): T { ... }`. `T` is worked out from the inputs, or
  written: `firstOr<int>([], 0)`. The name starts with a capital letter, and there can be more: `<K, V>`.
- `<T: Shape>` allows only types that have the interface or class `Shape`, so its functions can be used.

- A ready type can get functions of your own: `fn string.shout(): string { return "{this.upper()}!" }`, then `name.shout()`.
  It works for text, numbers, lists such as `[int]`, maps, enums, and classes from another file. `this` is the value, and it cannot
  be set. A name that the type already has is refused. Other files need `export` and `import { shout }`.

## 5. Lists, maps and loops

- `list[0]` stops with a clear error if it is out of range. `list.get(0)` gives a value or `null`.
- `map["key"]` gives a value or `null`.
- Maps keep the order in which keys were added. Keys are `int`, `string`, `bool` or a simple enum.
- `text.length` counts characters, not bytes, everywhere.
- A loop goes over the list as it was at the start.
- `for x in list`, `for i, x in list`, `for key, value in map`, `for i in 1..10` (includes 10).
- `for i in 0..100 step 5` takes bigger steps, and `for i in 3..1 step -1` counts down.
- The same loops can be written as `foreach (list as x)`, `foreach (map as key => value)`, `for (const x of list)`,
  `list.forEach((x) => ...)` and `for (let i = 0; i < 3; i++)`.
- `a ? b : c` is short for `if a { b } else { c }`. `x++` and `x--` are statements, not values.
- `items[1..3]` is a new list with the items at positions 1, 2 and 3.
- `[...first, ...second]` makes a new list from others. Single items can stand between them: `[...first, 5]`.
- `Set([1, 2, 2])` keeps each value once. It has `add`, `has` and `length`, and it works in a loop.
- `while condition { }`, `break`, `continue`. `do { } while condition` runs at least once. Its condition cannot see names made inside the `{ }`.
- Ready functions such as `sort`, `find`, `groupBy`, `slug` and `format` are in docs/library.md. There is
  one name for one thing. A name from PHP or JavaScript that is not used here gives an error with the right one.
- `sort`, `reverse`, `slice`, `unique` give a new list. `add`, `insert`, `addAll`, `remove` change it.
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
- An own error can carry values: `error OutOfStock { product: string  left: int }`, one field on each line. It is made with
  `fail OutOfStock("Not enough pens", product: "Pen", left: 2)`. The message always comes first.
- `if err is OutOfStock { ... }` asks which error it is. Inside the `{ }`, `err.product` and `err.left` can be used.
- Visitors never see the message of an own error. Only `PublicError` is shown to them.
- `try { ... } catch err { ... }` handles every error of the lines inside, also of `fail`. These lines need no `try` of
  their own. There is no `finally`: write that code after the block. Parts of a page cannot be inside it.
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
- `user with { name: "Ali" }` is a new object with the same fields, except the ones that you write.
- `let { name, age } = user` takes fields out of an object. The names must be names of fields.
- `get area: int { return this.width * this.height }` is a field that is worked out when it is read: `box.area`, without `( )`.
  It cannot be set, and it is not an input of the class.
- `static fn square(size: int): Box { ... }` is called on the class: `Box.square(3)`. It has no `this`.
- Fields cannot change unless marked `var`.
- `private` fields and functions are only for use inside the class.
  A private field without a default is still given when the object is made.
- A `secret` field can only go to `auth.check` and to the database. It cannot be copied, compared or
  shown, and JSON leaves it out.
- `extends` takes one parent, whose fields come first. `override` is required to replace a
  parent's function, and `super.name()` calls the parent's one.
- `interface` lists functions a class must have. One with code `{ }` is given to every class that does not write its own. A class can use many: `implements A, B`.
- `if shape is Circle { ... }` asks if an object is of this class. Inside the `{ }`, the fields of `Circle` can be used.
- A class can hold any type: `class Page<T> { ... }` with a field `items: [T]`. Then `Page<string>` and `Page<int>` are two different
  types. Interfaces, enums, errors and parents cannot have types in `< >`.

- A class can have signs: `fn +(other: Money): Money { ... }`. The signs are `+ - * / %`, `==`, `<`, and `fn -(): Money` for `-a`.
  `!=` follows `==`, and `>`, `<=` and `>=` follow `<`. `a += b` follows `+`. Only the class on the left side decides.
  `contains`, `indexOf` and `unique` use the `==` of the class. `sort` does not use `<`.

## 9. Choices

`enum` is one of several choices, and a choice can carry data. For an enum, `match` must handle every
choice and has no `else`, so adding a new one shows you every place to update.

A choice can have a condition: `card(name) if name != "" => ...`. The choice still needs a line without a condition after it,
for all other values. An enum can have functions after its choices, with `match this { ... }` inside, and `Size.all` is the
list of its choices when none of them carries data.

`match` also works with numbers, text and other plain values:

```js
let message = match status {
  200 => "OK"
  400..499 => "Your mistake"
  500, 503 => "Server problem"
  else => "Unknown"
}
```

- `else` is required here, and it is the last line.
- `400..499` includes both ends. A line can have more values, with `,` between them, and names of constants.
- The same value in two lines is an error.

`int | string` is one of several types. A value of one of them goes in by itself. To take it out, use `if id is int { }` or `match`
with one line for each type, and `null` when it can be missing:

```js
fn show(id: int | string): string {
  return match id {
    int => "number {id + 1}"
    string => "text {id.upper()}"
  }
}
```

- The types can be numbers, `bool`, `string`, enums, classes and one list. A class and its parent cannot be in one.
- Without asking first, only `==` and `"{id}"` work. The second one needs types that can be shown.
- It can only be used in JSON when the types look different there: `int | string`, but not `int | float` or two classes.
- It cannot be a column of a table.

## 9b. Values one by one

`fn count(to: int): each int { ... yield i ... }` gives values one by one, for `for n in count(5) { }`.

- A value is only made when the loop asks for it, so `while true` is fine. `count(100).take(5)` gives at most 5.
- `break`, `return` or an error in the loop ends the function at its `yield`. Its `defer` lines run, and its memory is freed.
- `return` without a value ends it. An error of a `fails` function comes out at the loop: `for n in try lines() { }`.
- It is not a value: it can only be used in a `for`. A `server fn`, `api`, `page` and short function cannot use `yield`.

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
- `try await first(f(), g())` gives the first good answer and cancels the others. All must give the same
  type. It fails only when all fail. Only for reading: Asaan warns when a call saves something.
- `try await within("2 seconds", f())` fails when the time is over, and cancels the call. The time is fixed text.
  Your own function with the name `first` or `within` wins.
- One request runs one step at a time, and only switches at `await`. Two calls in one `all` cannot
  be given the same object if it has `var` fields.
- A cancelled task stops at its next `await`, and its open database changes are undone.
- Starting async work and forgetting to await it does not compile.
- `sleep(ms)`, `http.get`, `http.post`, `http.put` and `http.delete` wait without holding up other visitors.
- While serving a visitor, `http` refuses this computer and private networks, unless the code itself
  names the server.
- `map`, `filter` and `sort` do not wait. Use a loop for work that needs `await`.

## 12. Files and modules

- `export` shares something from a file. `import { User } from "./user.an"` uses it.
- `import { total as shopTotal } from "./shop.an"` gives it another name in this file. A `table` keeps its name.
- `export { Star, Badge as Tag } from "./parts/star.an"` passes names on: others can import them from this file, and this file can use them.
  In a package, it lets each component have its own file. There is no `export *`.
- `import "./orders.an"` brings in a file that has only pages, apis or tests. It gives no names.
- The ending `.an` may be left out: `"./shop"` is the same file as `"./shop.an"`. Another ending is a mistake.
- A path starts with `./` (the folder of this file) or `../` (the folder above it). It can never
  leave the folder of the main file, also not through a link.
- `import { total } from "shop"`, without `./`, uses the package `shop`. `asaan add github.com/user/shop` gets it into the folder
  `packages`, and `asaan.json` says the exact version and the SHA-256 of its content. Other content is refused.
- A package has functions, classes, enums, constants, styles and views, but never pages, apis, jobs or tables. Nothing in it runs
  while it is installed. Its imports stay in its own folder. See docs/guide/packages.md.
- A package may only use what `"may"` in `asaan.json` says: files, internet, settings, database, programs, email. `asaan add` asks a person,
  `asaan allow shop files` adds one. The compiler looks at the real calls. What the program gives to a package runs with the rights of the program.
- Always available: `print`, `input`, `file`, `http`, `json`, `db`, `auth`, `env`, `log`, `time`, `math`,
  `random`, `hash`, `base64`, `url`, `csv`, `zip`, `excel`, `word`, `cache`, `email`, `program`.
- `program.args` is the list of words after the name of the program when it was started.
- `program.run("git", ["log"])` starts another program on the server, without a shell. Its name must be text in the code, and `.bat` and `.cmd` are
  refused. A code that is not 0 is a normal answer. It fails when it cannot start, takes too long, or writes more than 10 MB. Windows only.
- `saveFile` and `readFile` of `asaan/storage` send and read a file in parts of 8 MB. A part that fails is tried four times in all. A failure
  leaves no half file, on the disk or in the storage.
- `unsafe library "./lib/shapes.dll" { }` names functions of C. Each call says `unsafe`. A pointer is only a closed `handle`: it cannot be read, shown,
  exported, saved or sent. Numbers are checked, and text is copied. Not in the browser or in a package. Windows only.
- `try json.parse<Settings>(text)` reads JSON into a class. `try json.read(text)` reads JSON of any shape:
  `data["user"]["name"].text` is the text, or `null` when it is not there.
- `Pdf("Title")` makes a PDF file. Text in Urdu, Arabic or Hebrew starts at the right, and its letters join. A letter that
  no font has makes `save`, `toBytes` and `sendPdf` fail. `try await doc.font("fonts/My.ttf")` sets the font for the text after it.
- `input("Your name? ")` shows a question and gives one line from the keyboard, a file or another
  program, as text. When the input has ended, the program stops with an error. Not for a `page`, an
  `api` or a test.
- `test "name" { expect(1 + 1 == 2) }` can be written in any file.
- `test "name" (orders: random [Order]) { }` runs 100 times with random values that follow the rules of their types, and shows the smallest failing values; `asaan test shop.an --again 48213` repeats them. `use fake clock, fake files, fake network, fake email, fake random` inside a test: `clock.forward("31 days")`, `clock.set(time)`, `network.answer(url, text, status: 200, after: "3 seconds")`, `network.stop(url)`, `network.asked(url)`, `email.sent(address)`, `email.last()`. All of this only works in a `test`.

- `asaan check` and `asaan build` also show warnings: names that are never used, and code that never
  runs. A name that starts with `_` gives no warning.

## 13. Web: who can use it

Every `page`, `api` and `server fn` must say who can use it. Leaving it out does not compile.

| Rule | Who |
|---|---|
| `allow public` | Anyone |
| `allow user` | Signed-in people. The code gets `user` |
| `allow role("admin")` | People with that role. The code gets `user` |
| `allow member`, `allow member("admin")` | People in the company that they have chosen, or only those with that role in it. The code gets `user` |
| `allow token` | Programs that send a login token. The code gets `user`. Only for an `api` |

- A signed-out visitor to a protected page goes to `/login`.
- The app marks one class as its account type by naming it `User`.
  To use `allow role(...)`, that class needs a `role` field.
- After signing in, the visitor comes back to the page they wanted. An `api` answers 401, and 403 for a wrong role.
- `allow` checks who the person is. A table can say who owns each row: `userId: owner`. Then every SQL
  command on that table must have `user_id = {user.id}` after `where`, or say `anyUser: true`, and
  `db.insert` fills in the owner. Otherwise it does not compile.
- An `api` with `allow user` uses the login cookie. Calls that change something must come from a page of
  this site.
- Mobile apps and other programs use a token. `try await auth.token(email, password, days: 30)` checks the password and gives one,
  and the program sends it as `Authorization: Bearer ...` to an `api` with `allow token`.
- `group "/admin" allow role("admin") { ... }` gives one rule to every page and api inside it. Their addresses start with `/admin`,
  and they leave out `allow`. An inner group can have its own `allow`, but only a stricter one. `limit` and `from` can stand on a group.
- `export group admin "/admin" allow role("admin")` gives a group a name, and `group admin { ... }` adds to it, in the same file or after an
  `import`. The rules stand once, where the group is made. A group inside another group has no name.
- `before "/admin/*" (request) { ... }` runs before a page, and `after` when the answer is ready. The shorter address and the outer
  group come first. `before` can only stop a visit. It never opens a page: `allow` always counts too. A mistake in it closes the page.

## 14. Web: server and browser

- `page "/notes/{id}" (id: int) allow user { ... }` is a page.
- `api GET "/api/notes" (): [Note] fails allow user { ... }` is for other programs. It sends JSON.
- Decided by the user: for a small object that is written at once, the result type is `json`:
  `api GET "/test" (): json allow public { return { "text": "hello", "count": 5 } }`. This is the only form:
  there is no `json(...)` function, and the `:` is always needed. The values may have different types, but `json`
  is not a type for variables or functions. Private fields stay out. Named classes stay the recommended way.
- `form(save) { }` goes to the `server fn` `save`, always with POST. The names of its fields are the inputs of `save`: an unknown name, a needed input without a field, or a part or `type` that does not fit does not compile. Rules, `type`, `required` and enum choices come from `save`. The server checks everything again. Passwords never come back into a page.
- Inside `form(save) { }`: `rows("items") { }` for an input `items: [Item]` of a class (names like `items.0.name`; not on a page with browser code), `showWhen("kind", is: "company") { }` (its inputs need `?` or a normal value), `step("Title") { }`. `form(save, draft: true, askToLeave: true)`. `rating`, `stepper`, `tags`, and `input(type: "phone" | "money" | "code")`. `form.isValid`, `isSending`, `isChanged`, `mistakes` are values of the page. A `check` of an input can be asked by every visitor who may use the function.
- The rules of an input: `min`, `max`, `length`, `step` (`int`, `decimal`), and for `string` one of `email`, `url`, `phone`, `letters`, `digits`, `like "AAA-0000"`, `date`, `time` (both with `from` and `until`), `one of [...]`. `same as other` and `check myRule` are only for an input. `check` needs `fails`, and a function with one input that gives `string?`: what is wrong, or `null`. It runs when all other rules are right.
- Inputs of an `api` can have rules after the type: `name: string min 2 max 50`, `email: string email`. The visitor
  gets all mistakes at once, and a form can show them with `mistake("name")` and `sent("name")`.
- After `allow public`: `limit 10 per minute`, and `from "https://shop.example.com"` for scripts of another website.
- A list input, such as `tags: [string] max 5`, gets all values with this name from a form or an address. Nothing sent is an empty
  list, and one wrong value is a 400. It can hold simple values and enums without data. `sentAll("tags")` gives them back after a mistake.
- A file from a visitor is an input of type `Upload`. It must say which kinds are allowed: `photo: Upload max 5 mb only ".jpg .png"`.
  `try await photo.save("uploads")` picks a random name. `sendFile("uploads", file)` can only reach files inside that folder.
  `try sendZip("uploads", files, name: "photos.zip")` sends many files as one ZIP file, made while it is sent. Without `files`: the whole folder.
- `messages.listen("room")` keeps the connection open, and `messages.send("room", text)` sends to all who listen.
- `socket "/chat" (message: string) allow user { open { } message { } close { } }` is a WebSocket: messages go both ways while the
  page is open. `send(text)` answers this visitor, and `sendAll(text)` goes to everybody on this address.
- `api GET "/numbers" (): stream allow public { await send("1") }` sends its answer in parts, while it is still working.
- `try await email.send(to: ..., subject: ..., text: ...)` sends an email through your own mail server.
- `try await cache.get("top", minutes: 10, () => loadTop())` works something out once, and gives the same answer for 10 minutes. With `SHARED_REDIS`, all servers share it.
  The cache is in memory and all visitors share it: never keep the data of one person under a name that others use too.
- `job name(inputs) retry 3 { }` is work for the background. `name.add(...)` puts it in the queue, a table in the database.
  It needs a website. A job can run twice when the program stops in the middle. `job name() every "1 day" { }` starts by itself.
- `task name "What it does" (inputs) allow ... { step "Name" { } }` is work with steps in the queue. What a step makes with `let` is saved
  for the later ones, so the work goes on after a restart, and each step checks `allow` again. A step has at most one `ask`, which waits
  for a person. After a yes, a step that was cut off is never repeated by itself. `every`, `when row X` and `when file "folder"` start it, and need `as "email"` in a program with logins.
- `ai.agent("Name", goal:, use:, steps:, limit:, allow:)` is a `task` where the AI finds the steps. `use`, `steps`, `limit` and `allow` are
  needed. Its tools only read. An action always asks a person, except up to `askAbove`, counted over the whole day, when the action says `ask "..." amount sum`.
- `voice`, `first` and `mood` in `ai.config` are off without the word. The browser listens and speaks (runtime/voice.js, only in programs with `voice`); a spoken yes never
  presses a button. "Hands free" with a spoken yes belongs to modes. `first` is kept in the talk as `{"first": "2026-12-31 text"}`, and the server allows 3 a day.
- `ai.team("Name", members: ["A", "B"], ...)` is an `ai.agent` with one more tool, `give_work`. Each piece of work is a row of its own with
  `parent`, and belongs to the same person. The lead waits in the state `team` and costs nothing. Members cannot be teams and cannot give work.
- `approve by role("x") above N` in an `action` or `task` needs an `ask ... amount sum`. Above N, another person with that role says yes too,
  never the one who asked, and only of the same company. The sum is checked again when the work is done.
- `knows: [folder("x", allow: ...)]` gives the AI a tool that only reads. Nobody else can call it, and a folder is searched only with the rights of the person.
- `companyLimit` and `departmentLimit` are taken before the AI is asked, and what is left is given back.
- `ai-log` is a chain: each line has a check value made from the one before. `ai.stop` stops all AI, the rest of the program goes on.
- `ai.computer(...)` is a program of its own, without pages. It calls the server with `computers: true`, and does only what stands in its own file. An order begins only
  after the server knows that it has arrived, so nothing is done twice. A yes has a ticket for each computer, and the work stops at the first problem.
- `ai.log(keep:)` removes whole days, and writes a line with the check value of the last one, so the chain stays whole.
- `ai-log/rules` has the source of all `ai.*` settings, tools, actions and tasks, with a number and a line in the log.
- `ai.work()` is the one list of all this work. A person sees their own, or all of a role that they have, and only of their company.
- `event Name(inputs)` and `on Name { ... }`: `Name(...)` puts each `on` in the queue as a job. `on Name now { ... }` runs at once.
  An event that can start itself again is refused.
- `webhook "/path" (event: Payment) secret env("NAME") { }` gets messages from other systems. The signature is checked first, and a
  message that comes twice runs once. `from stripe`, `from github` or `from "X-Header"` says how it is signed. It has no `allow` and no result.
- `every "1 hour" on phone { }` runs in a phone app, also while it is closed: 15 minutes or more, at most 5. `app.lock`, `app.shortcut` and `app.takeShared` are only for phone apps.
- `every 1 hour { }` runs in the website itself. It cannot answer a visitor, and its errors go to the window.
- `status(...)`, `header(...)`, `sendText(...)`, `sendCsv(...)`, `cookie` and `visitor` work only inside a visit.
- `server fn` runs on the server, but browser code can call it with `await`. It is always async.
  From the browser the call can always fail, because the internet can drop, so it needs `catch`.
  Such a call is never repeated by itself. `err.kind` is `PublicError`, `Error`, `network`, `signedOut`,
  `notAllowed`, `badInput` or `oldPage`.
- Code on the server can only call a `server fn` with `allow user` from a page or api with the same rule.
- Only pages of this website can call a `server fn`. Each call carries a header that other websites cannot send.
- A page sends the browser only the values that its code there uses, and never `private` or `secret` fields.
- Before a `server fn` or `api` runs, the server checks the size, where the request came from,
  `allow`, and every input: missing or extra values, wrong types, numbers out of range, broken
  text, and lists or text that are too long. An object from the browser proves nothing: its `id`
  can be fake.
- Only the fields of the written result type are sent.
- `view Name(...) { ... }` is a reusable piece of screen.
- An input `content: parts` takes parts: `Panel("Orders") { text("x")  buttons { button("All") } }`. The first place takes what
  is directly in the `{ }`, the others are written with their name. `parts?` may be left out, and is then `null`.
- A place is only used as `content()` in the `view`, and never kept in a value.
- Every `view` with one outer part takes `style:` and `class:`. They win over its own look.
- `size: "small" | "big" = "small"` is an input that only takes these fixed words. Only in a `view`.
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
| `live z = try await db.all<Order>()` | As `load`, and the open page follows each change of the tables that it reads. It can use a `state` |
| `watch x { }` | Runs code when `x` changes |
| `computed p = await getPrice(x)` | Asks a `server fn` in the browser, again when `x` changes. `null` until the answer |
| `onMount { }`, `onDestroy { }` | Runs when the page or view comes on the screen, and when it goes |

- Changing a list or map in `state`, at any depth, updates the screen. Copies made before keep the
  old values, and changing a copy does not change the state.
- They come at the top of a `page` or `view`, before the first part of the screen.
- A page without `state` and events has no JavaScript at all.
- An `int` in the browser goes up to 9007199254740991. A larger one is an error, never a wrong number.
- `isLoading(p)`, `errorOf(p)` and `reload(p)` are for a `computed` with `await`. Only its newest answer counts.
- `optimistic { } catch err { }` puts the changes before its first `await` back when something fails.
- `app.singlePage()` at the top level gives every page the JavaScript that changes pages without loading them again.
- Every part takes `class:`, `attributes:` and a `style:` that chooses between names, or a list of them. The later one wins.
- A `style` can have pieces (`title { }`), moments (`hover`, `press`, `focus`, `disabled`, `first`, `last`, `even`, `dark`,
  `when width < 600`) and another style to start from (`style sale from card { }`).
- `animate` and `appear` move a part when it comes. People who switched off movement see none.
- `toast("Saved")` shows a short message, only in an event.
- `live` runs the lines before the first part again for each open page, with `allow`, `owner` and `company`. So these lines cannot save, email or ask an AI.
  A `state` that it uses comes from the browser: never use it for what somebody may see. Only at the top of a `page`, 16 at most.
- `computed` cannot change state, and waits only for one `server fn`. `load` waits by itself. If it fails, the page shows the
  error page, unless you write `catch`.
- While an async event is running, the same event is ignored, so a double click is safe.
- Screen parts such as `text` and `input` are only special inside `page` and `view`.
- Changing a `var` field of an object held in state also updates the screen.
- `for item in items by item.id { }` tells the screen how to follow each item.
- Built-in screen parts: `column`, `row`, `box`, `heading`, `text`, `button`, `link`,
  `input`, `checkbox`, `checkboxes`, `dateRange`, `image`, `form`, `dropdown`, `tooltip`, `empty`.
- In `dataTable`, `filter` is for string, int, bool and enum fields, `between` for int, float, decimal and time. `show: (p) => card { }` makes parts in place of the table, so `columns` can be left out, and `titles`, `cells`, `hideable` and `choose` cannot be used.
- `dataTable<Product>(columns: ["name"])` stands directly in a `page` without browser code. Only fields that are named there can be
  shown, sorted, searched, filtered or saved. A `secret` field does not compile. Rows with `owner` or `company` need `allow user`,
  or `anyUser: true` and `anyCompany: true`.
- `input`, `checkbox`, `checkboxes` and `image` must have a `label`, for people who use screen readers.
- `bind: x` connects an input to a state both ways. `checkboxes` binds to a `[string]`.
- Events such as `onClick` take the name of a function, or `() => ...`. `onClick: add()` does not compile.
- A `layout` can have `state`, `live` and events. These parts stay when the visitor goes to another page, and `title` and `path` get their new value.
  The website then works as with `app.start(spa: true)`. Between such parts, show the page with `raw(content)` alone.
- `goTo("/path")` opens another page.
- `onKey: (key) => { ... }` runs for each key in an input, with names such as `"Enter"` and `"Escape"`.
- Every part of a page can have events, see `src/events.h`. The function takes the first values, or none. `onChange` needs `bind`, and the `state` has the new value already. `wait` and `most` are milliseconds, for `onChange`, `onMove`, `onScroll` and `onKey`. `only: true` keeps the events of this part from the parts around it.
- `window.width` and others (see `src/browser_words.h`) follow the window. The server uses fixed first values.
- `address state name = value` stands at the top of a `page`. It is also an input of the page, so `goTo("/", name: value)` works. The first value is not in the address.
- Words such as `copy`, `share`, `camera` and `phone.place` have the same names on phones and websites. A function of your own with this name comes first.
- `use browser library "./a.js" { fn name(place: Part): int }`: the module must export each name. Its functions run only in the browser, cannot be exported or used as values, and their answers are checked. `Part` exists only there.
- `app.start(ownJavaScript: false)`: `script(...)`, and `<script>` in `html"..."`, are errors in this program.
- `shortcut "Ctrl+Shift+P" { }` stands at the top of a page, layout or view.
- `as: name` gives a part a name in its page or view. `name.focus()` and others are for events only. It cannot stand in a loop.
- `box(draggable: item.id, onDrop: (id) => move(id))` can be dragged, and gets the `id` of what is dropped on it.
- `timer 1000 { ... }` in a page or view runs every 1000 milliseconds while the page is open.
- `translate "ur" { "Welcome" => "خوش آمدید" }` holds the words of one language, and `t"Welcome"` shows the one for the language of the
  page. A text without a translation is shown as it is written.
- `await inLanguage(user.id, t"Welcome")` is the text in the language of that user, and `inLanguage("ur", t"Welcome")` in that language. The
  `t"..."` stands inside it. `notify(id, title: t"...")` of `asaan/notify` uses the language of the user who gets it. Asaan keeps the last
  language of each signed-in user in its table `asaan_languages`; what was chosen with `setLanguage` counts more than what a browser asks for.
- `offline "/notes"` keeps that page in the browser, so it also opens without internet.
- `offline fn` is a `server fn` that needs `fails`, a table, and no result. The browser keeps the change until the server has it. The server does each change once, in one transaction. When an input is a row of a table, the server first compares it with the row that the visitor saw.

## 15b. Windows apps

- `window Main() { ... }` opens a real window of Windows, without HTML. The program starts with `Main`, and ends when its last window is closed.
- A program has pages and apis, or windows, never both.
- Its parts are `column`, `row`, `text`, `heading`, `button`, `input`, `textarea`, `checkbox`, `select`, `list`, `table`, `tabs`, `image` and `menu`. Only the open `tab` is made. `view` works too, without its own `state`.
- `list(items, row: ...)` and `table(columns, items, row: ...)` show objects or text. `row` runs only for rows that can be seen. `bind` holds the chosen item, or null.
- `image` with a name in the code puts the png or jpg into the program. Another name is read from the disk.
- `menu` has `button`, `checkbox`, `divider` and `menu`. `key: "Ctrl+S"` is a shortcut.
- `await chooseFile("txt")` and `await chooseSaveFile("a.txt")` only give a path, or null.
- Each opened window has its own `state`, `computed` and `load`, and its functions share them. `Details(note).open()` opens one, `close()` closes the one it is in.
- The code of the window runs again after each change. So `let` cannot make an object there.
- `state` changes only in events. After `await`, a `state` that can be null must be checked again.
- `app.name`, `app.version`, `app.icon` and `app.maker` are fixed texts that go into the finished program. Other settings of `app` are only for websites.
- `asaan build shop.an --installer` also makes a setup. It installs for one user, without an administrator, and removes only what it installed.
- Clicks run in the same thread as all Asaan code. While one waits, the window and other clicks go on.
- An error that nobody catches in an event is shown to the person. A mistake, such as a wrong position in a list, ends the program with a message.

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
- A theme belongs to the whole program, so it is not exported or imported. The files of a program share their styles, and so do the files
  of each package. So two packages can have a style with the same name. `export style big` in a package lets a program import it.
- Colors are written for light mode, and the dark ones are made from them. Letters that are hard to
  read on their background do not compile.
- Every page uses the same ready parts, such as `card`, `grid`, `menu`, `tabs`, `dialog`, `table` and
  `chart`. They need no JavaScript. The list is in `docs/look.md`.
- `language("ur")` sets the language of the page, and with it the direction. `darkMode()` is a switch.
- Plain web code still works: `raw(html"...")`, `stylesheet(css"...")`, `script(js"...")`.
- In `html"..."`, a value can only be normal text or inside a quoted attribute. Links allow only
  `https`, `http`, `mailto` and your own pages. Values inside `<script>`, `<style>` or `onclick` do
  not compile. Without quotes, `disabled={busy}` leaves the attribute out for `null` and `false`.
- Fixed code in `<script>`, `<style>` and `style="..."` works as it was pasted: `{ }` is normal there, and
  Asaan moves it to a file. `onclick="..."` does not compile: use an `id` and `.onclick = `.
- In `css` and `js`, `{ }` and `\` are normal, so code can be pasted. A value is `{{x}}`.
  In `js"..."` a value becomes safe JSON. In `css"..."` it can only be a number, size
  or color.

## 16b. Web: around the pages

- `layout (content: html, title: string, path: string) { }` goes around every page. Only `content` is needed.
- Files in the folder `public` are sent to visitors, never `.env`, `.an` or a database. `asaan build` puts them
  inside the program. A page with exactly that address comes first, then a file, then a page with `{inputs}`.
- In a page or layout: `description`, `canonical`, `shareImage`, `language`, `noIndex()`, `jsonLd(object)`.
- Other lines for `<head>`: `meta("og:type", "article")` and `headLink("alternate", to: "/ur", language: "ur")`. The name is plain text
  in the code, the values are always escaped. `http-equiv` and names or kinds that change the safety or run code do not compile.
- `sitemap { return ["/notes/1"] }` adds addresses to the automatic `/sitemap.xml`.
- `goTo("/new", permanent: true)` sends 301. `page 404 () allow public { }` is an own error page (400, 403, 404, 500, 503).
- `testData { add 50 User (city: "Lahore") }`, once and in the main file, makes up rows. Only `asaan testdata site.an` and a `test`, with
  `try await testData()`, can use it: no other program has this code. It never deletes, and asks when a table has rows.
- `asaan pause site.an "Back at 9"` closes a website without a restart: visitors get `page 503`, jobs wait, and the owner looks with a
  secret address. `asaan resume site.an` opens it.
- `markdown.read("posts/{name}.md")` makes HTML from a text file, and `markdown.toHtml(text)` from any text. Tags in the text are only
  shown, addresses are checked, and a name cannot leave the folder.

## 17. Security by default

- `db` accepts only `sql"..."`, never plain text. Values are sent separately from the
  command, which stops SQL injection.
- Text on screen is always escaped. Only `raw(html"...")` adds HTML, and values inside it
  are escaped too.
- Form and server calls have CSRF protection. Cookies are secure by default.
- `auth.hash` and `auth.check` use a strong, slow password method. `auth.check` accepts
  `null` and takes the same time, so sign-in does not reveal which emails exist. Repeated wrong
  sign-ins are slowed down.
- The saved password must be a `secret` field. When it changes, all older sessions of that user end.
- `auth.signIn` and `auth.signOut` work only in a `server fn`, or in an `api` that is not GET.
- Planned: `env.secret("KEY")` gives a value that cannot be printed, logged or sent to the browser. Until then, use `env("KEY")`.
- Encryption uses a trusted library such as OpenSSL, never our own.
- Packages are locked and checked: a version with other content than in `asaan.json` does not compile. They must be allowed to use files or the internet.

- `asaan mcp` gives an AI tool only what the commands `check`, `check --fix`, `test`, `format`, `guide` and `map` give, only for `.an` files in its folder,
  and without values from `.env`. What it is asked can come from a text of a stranger, so nothing in it is an order or an option.

## 18. Databases: SQLite, MySQL and PostgreSQL

All three are supported, and the same program works on each. The address picks one:

```text
DATABASE_URL=sqlite:app.db
DATABASE_URL=mysql://user@host/app
DATABASE_URL=postgres://user@host/app
```

- The password comes from `env`, never from the code.
- `let oldShop = Database("mysql", host: ...)`, outside of functions, is another database with the same calls. `Database` is a type, and
  `db` is a value of it. `table orders of Order in oldShop { }` is a table that exists there: Asaan never makes or changes it.
- `await db.status()` gives a `DatabaseStatus`: isConnected, error, kind, version, host, port, name, user, ping and connections.
- `db.connect("mysql", host: env("DB_HOST"), user: ..., password: ..., name: ...)`, once, outside of functions, does the
  same in the code and comes before `DATABASE_URL`. A password as plain text in the code is refused.
- `DATABASE_URL`, `DATABASE_PASSWORD`, `PORT` and `HOST` may also be in the file `.env`. A value of the
  system wins.
- `HTTPS_CERT` and `HTTPS_KEY` are the files of a certificate. With them the website uses HTTPS and HTTP/2, only with
  TLS 1.2 and 1.3. No code changes. `asaan dev --https` makes a certificate for this computer, for trying.
- A `table` says how a class is stored. The compiler writes the right SQL for each database:

```js
table users of User {
  id: auto
  email: unique, max 255
}
```

- Every table has exactly one `auto` field, its id. Text that is `unique` needs a `max` of 768 or less. When an insert breaks the `max` or `unique`,
  the visitor gets 400 with the name of the input; in a visit without inputs it is a mistake of the program (500).
- Field `passwordHash` becomes column `password_hash`.
- `db.insert<User>(email: email, ...)` adds a row and returns it, with its new id. A wrong
  field name does not compile.
- `db.one<User>(sql"...")` gives one row or `null`. More than one row is an error. `db.all` gives a list. `db.run` gives nothing back.
- `trash: "30 days"` in a table: `db.delete` puts the row in the table `asaan_trash`, with the rows of `delete together`. `db.restore`,
  `db.trash` and `db.deleteForever` use it.
- `history: true` in a table, or a time such as `"365 days"`: each change is a row in `asaan_history`, saved together with the change.
  `db.history<Product>(id)` reads it. Secret fields are never in it.
- `db.one<User>(id)` finds a row by its id. `db.update<User>(id, name: name)` and `db.delete<User>(id)`
  give the number of rows. Instead of the id, a condition is possible: `sql"done = {true}"`. One of
  them is always needed, so nobody changes every row by mistake. `db.run` refuses `update` and
  `delete` without `where`.
- `db.count<User>()` and `db.sum<Order>("price", sql"user_id = {id}")` give one number.
- Tables as models: `db.users.all(...)` is `db.all<User>(...)` (`order_items` is `db.orderItems`), `ali.orders(...)`, `ali.orders.count()`, `ali.orders.add(...)`, `order.user()`, from `references` and `owner`. Two links to one table need `by: "buyerId"`. `db.users.with("orders.items", "notesCount").all()` and `.one()` give rows of a hidden class that extends `User`. `with` takes names in quotes only. A related call for the item of a loop is a warning.
- `db.all<Item>(sql"...", sort: sort, sortable: ["name", "price"], page: page, size: 20)` sorts by what a
  visitor chose, but only by the fields in `sortable`.
- For a table with an `owner`, commands without SQL use only the rows of `user`. Conditions must name the
  owner themselves, and `anyUser: true` is the only way around it.
- `companyId: company` in a table does the same for a whole company. It needs a class `Company` with a table, and the
  same field in the table of `User`. SQL of your own needs `company_id = {user.companyId}`, and `anyCompany: true` is the
  only way around it. Inside `allow user`, names in `cache` and `messages` must have the company in them.
  A table has `owner` or `company`, not both.
- `app.companyDatabases()` gives each company its own database. `User` and `Company` stay in `db`. One command is then about one
  company, and `anyCompany: true` needs `company_id = {company.id}` in the SQL.
- `userId: member` in a table with a `company` field says who is in which company. It needs `unique(userId, companyId)`, and `companyId` in
  `User` needs a normal value (0). That field is the chosen company. It is checked with the table each time the account is read, and is 0
  for who is not a member. The role `member("...")` is that of the member; `role("...")` is that of the `User`.
- `auth.invite` gives a code for one email address, once, for 7 days. Only its hash is saved. `auth.join` adds the member.
- `company limit field` counts the rows of the company in the same transaction that adds one. The field is an `int` or `int?` of `Company`.
- `app.companyAddress("myapp.com")` finds the company by the name in the `Host` header. An unknown name below the own address gives company 0.
- `where id in {ids}` takes a list, so related rows need one command and not one for each row.
- `db.transaction { ... }` runs several changes together: all of them happen, or none. It is undone
  when something in it fails or stops. A transaction inside another one joins it: when the inner one
  fails, the outer one cannot be saved.
- Commands of different visitors run at the same time, on up to 4 connections. An open transaction keeps its
  connection, also for the calls in `await all` inside it, and is undone when the visit is stopped.
- Lists, maps, classes and enums in a table are saved as JSON. An enum with only names is saved as its name.
- A field with `now` is filled with the time when the row is made.
- The names of tables and columns in `sql"..."` are compared with the tables while compiling. A name
  in double quotes is not checked.
- Add up decimals with `db.sum`, which is exact on all three. SQLite cannot compare decimals that
  are calculated inside SQL, such as `price * qty > 10`, so do that calculation in your program.
- When a class changes, its table changes at the next start: new fields, new names (`was`), rules and
  indexes. A change that could lose data stops the start and says what to write.
- `change "name" { ... }` is a step for the data of an old database. Each runs once, in order.
- SQL differs a little between databases. Inside `sql"..."`, use the common part. For special
  features, `sql.postgres"..."` is planned. The app will then refuse to start on another database.
- SQLite is tested with every release. MariaDB was tried on a real server. MySQL 8 and PostgreSQL still need that.

## 19. Left out on purpose

Rust's borrowing rules, multiple inheritance, macros, hidden type conversion, `eval`, raw pointers, `malloc` and `free`,
`goto`, inline assembly, and global variables that can change.

## 20. Still to decide

1. How to use existing JavaScript packages from our screens.
2. Whether `let` / `var` feels easy enough, or PHP's `$name` is better.
