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

## Rules

- The name is plain text, without values in `{ }`.
- `expect` can only stand directly in a test, not in a function that the test calls.
- Code outside functions does not run during the tests.
- A test cannot open a page or call an `api`. Put the work in a function, and test that. To try a whole website, use `curl` as in
  the [api tutorial](../tutorials/6-json-api.md).
