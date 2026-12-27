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

## Rules

- The name is plain text, without values in `{ }`.
- `expect` can only stand directly in a test, not in a function that the test calls.
- Code outside functions does not run during the tests.
- `visit` is only for tests. For another website, use [`http.get`](http.md).
