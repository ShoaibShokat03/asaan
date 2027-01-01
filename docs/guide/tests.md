# Tests

A test is a small program that checks your code. Run your tests after every change, and you know at once what broke.

```js
fn double(n: int): int {
  return n * 2
}

test "double works" {
  expect(double(4) == 8)
  expect(double(0) == 0)
}
```

```tests
ok    double works

1 passed, 0 failed
```

You see this with `asaan test hello.an`. `asaan run` does not run the tests.

`expect` needs a condition that is `true`. Tests stand in the same file as the code, or in a file that is imported.

## Only the tests that are needed

This needs the next version of Asaan, after 0.9.5.

In a large program, a small change needs only a few tests. So `asaan test` leaves out a test that passed before, when nothing that it uses has changed:

```
ok    total

1 passed, 0 failed
41 tests were left out: they passed before, and no change can affect them. To run all: asaan test shop.an --all
```

- When Asaan is not sure, the test runs. So a test with `await`, the time, random values or a database runs each time.
- A test that failed runs again, until it passes.
- After a new version of Asaan, all tests run once.
- `asaan test shop.an --all` runs all of them. Use it before you put a program online. `asaan mcp` always runs all.

Asaan remembers only which tests passed, in its own folder on your computer, and not in your project.

## When a test fails

```js
fn double(n: int): int {
  return n + 2
}

test "double works" {
  expect(double(2) == 4)
  expect(double(4) == 8)
}

test "small numbers" {
  expect(double(1) < 10)
}
```

```tests
  line 7: expected 6 == 8
FAIL  double works
ok    small numbers

1 passed, 1 failed
```

You see the line, what came out, and what should have come. The other tests still run. The exit code of the command is then 1, so
other tools can see it too.

## Testing work that can fail or wait

Inside a test you can use `try` and `await`. When something fails, only this test fails.

```js
fn readAge(text: string): int fails {
  let age = try int.parse(text)
  if age > 150 { fail "Age {age} is not possible" }
  return age
}

test "a good age" {
  expect((try readAge("25")) == 25)
}

test "a wrong age is refused" {
  var message = ""
  readAge("900") catch err { message = err.message }
  expect(message == "Age 900 is not possible")
}

test "files" {
  try await file.write("test.txt", "x")
  expect(await file.exists("test.txt"))
  try await file.remove("test.txt")
}
```

```tests
ok    a good age
ok    a wrong age is refused
ok    files

3 passed, 0 failed
```

## Testing the database

Tests never touch your real data. They get their own empty [database](database.md), which is gone after the tests. All tests of one run
share it, from top to bottom.

```js
class Note {
  id: int
  text: string
}
table notes of Note {
  id: auto
  text: max 200
}

test "notes are saved" {
  let note = try await db.insert<Note>(text: "Buy milk")
  expect(note.id == 1)
  let all = try await db.all<Note>(sql"select * from notes")
  expect(all.length == 1)
}
```

```tests
ok    notes are saved

1 passed, 0 failed
```

## Testing whole pages: `visit`

`visit` opens a page of your website in a test. No server starts, and the test has its own empty database:

```js website
page "/shop" (page: int = 1) allow public {
  heading("Shop")
  text("Page {page}")
}

api POST "/save" (name: string min 2) allow public {
  goTo("/shop", page: 2, flash: "Saved {name}")
}

test "the shop opens" {
  let page = try await visit("/shop")
  expect(page.status == 200)
  expect(page.text == "Shop Page 1")
}

test "saving a name" {
  let page = try await visit("/save", send: { "name": "Tea" })
  expect(page.path == "/shop")
  expect(page.text == "Saved Tea Shop Page 2")
  expect((try await visit("/save", send: { "name": "T" })).status == 400)
}
```

| Write | It does |
|---|---|
| `visit("/shop?page=2")` | opens a page, or a `GET` api |
| `visit("/save", send: { "name": "Tea" })` | sends a form |
| `visit("/api/notes", json: { "text": "Hi" })` | sends JSON to an api, with the names of its inputs |
| `visit("/notes", user: sara)` | signs this user in first |
| `visit("/me", token: token)` | uses a [token](tokens.md) |
| `visit("/notes/3", method: "DELETE")` | another method |

You get `status`, `text` (the words that a person sees), `html`, and `path` (where the visitor is at the end, after each `goTo`). Cookies stay during one test, so after
`user:` the next visits are signed in too. Each test starts as a new visitor. When the code of the page itself stops, such as with a position that is not in a list, the test fails and
shows that line. The JavaScript of [live pages](live-screens.md) does not run in `visit`.

## Random values: `random`

You often forget the difficult cases: an empty list, 0, a number below 0, a very long text. Let Asaan look for them. Write the values in `( )` after the name, with `random` before the type:

```js check
class Order {
  price: int
  count: int
}

fn total(orders: [Order]): int {
  var sum = 0
  for order in orders { sum += order.price * order.count }
  return sum
}

test "the total is never negative" (orders: random [Order]) {
  expect(total(orders) >= 0)
}
```

Asaan runs this test 100 times, each time with other orders. When it fails, Asaan looks for the smallest values with which it still fails, and shows only those:

```text
  line 13: expected -1 >= 0
  The smallest values with which it fails:
    orders: [{"price":-1,"count":1}]
  Try it again: asaan test shop.an --again 48213
FAIL  the total is never negative
```

The number at the end brings back exactly these values, also tomorrow. Repair the mistake, and run that line again.

[Rules of a type](types.md#rules-for-a-type-min-max-and-email) are followed. With `type Price = int min 0`, the test above gets only prices that can really happen:

```js
type Price = int min 0
type Count = int min 1 max 100

test "the total is never negative" (price: random Price, count: random Count) {
  expect(price * count >= 0)
}
```

```tests
ok    the total is never negative, with 100 random cases

1 passed, 0 failed
```

Numbers go up to 1,000,000,000. In a test with the database, the rows of all 100 tries stay there until the end. A test that passes is not a proof: it only says that these 100 cases were good.

## Without the real clock, files, network and email: `use fake`

A bill is late after 31 days, but a test cannot wait so long. Write `use fake clock` at the start of the test, and move the time yourself:

```js
class Bill {
  total: int
  made: time = time.now
}

fn isLate(bill: Bill): bool { return bill.made.addDays(30) < time.now }

test "a bill is late after 30 days" {
  use fake clock
  let bill = Bill(500)
  expect(!isLate(bill))
  clock.forward("31 days")
  expect(isLate(bill))
}
```

```tests
ok    a bill is late after 30 days

1 passed, 0 failed
```

Your program itself stays as it is. These can be fake, also several at once: `use fake clock, fake files`

| Write | What happens in this test |
|---|---|
| `use fake clock` | the time stands still. `clock.forward("31 days")` and `clock.set(time.of(2030, 1, 2))` change it |
| `use fake files` | each test starts with its own empty folder. Your real files cannot be read or changed with `file` |
| `use fake network` | nothing goes to the internet. You write the answers |
| `use fake email` | nothing is sent. `email.sent("ali@example.com")` counts the emails to this address, and `email.last()` is the text of the last one |
| `use fake random` | `random.int` and the others give the same values each time |

With a fake network you can test what is hard to see in real life: an error, or a server that is too slow.

```js
async fn rate(): decimal {
  let answer = await http.get("https://rates.example.com/eur") catch err { return 1 }
  return if answer.status == 200 { decimal(answer.text, 1) } else { 1 }
}

test "the rate" {
  use fake network
  network.answer("https://rates.example.com/*", "1.08")
  expect(await rate() == 1.08)
  network.answer("https://rates.example.com/*", "", status: 500)
  expect(await rate() == 1)
  network.stop("https://rates.example.com/*")
  expect(await rate() == 1)
}
```

```tests
ok    the rate

1 passed, 0 failed
```

- `*` at the end stands for any ending. The last answer that you wrote for an address counts.
- `after: "3 seconds"` makes the answer slow. When that is longer than the call waits, it fails at once.
- `network.asked(address)` says how often the program asked it. An address without an answer is an error.
- Other programs, started with `program.run`, are still real.

## Rules

- The name is plain text, without values in `{ }`.
- `expect` can only stand directly in a test, not in a function that the test calls.
- Code outside functions does not run during the tests.
- `visit` is only for tests. For another website, use [`http.get`](http.md).
