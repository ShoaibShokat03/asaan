# Async: work that takes time

Reading a file or asking a database takes time. Such work must be waited for with `await`.

```js
try await file.write("hello.txt", "Hi")
let text = try await file.read("hello.txt")
print(text)
```

```output
Hi
```

`await` says: wait here until it is ready. `try` is there because this work can also fail. The order is always `try await`.

## What needs `await`

- everything in [`file`](files.md)
- everything in [`db`](database.md)
- your own functions that say `async`

Asaan tells you when you forget it, and also when it is not needed.

```js
print(file.exists("hello.txt"))
```

```error
Error: `file.exists` takes time, so it needs `await`
  in hello.an, line 1, column 7

    1 | print(file.exists("hello.txt"))
      |       ^^^^^^^^^^^^^^^^^^^^^^^^

  Help: Write: await file.exists(...)
```

## Your own async function

A function that uses `await` says `async` in front:

```js
async fn load(name: string): string fails {
  return try await file.read(name)
}

try await file.write("a.txt", "The text of a")
print(try await load("a.txt"))
print(await load("b.txt") catch "There is no b")
```

```output
The text of a
There is no b
```

With `catch` there is no `try`: `await load("b.txt") catch ...`.

## Where `await` can be used

| Place | |
|---|---|
| `async fn` | yes |
| `page`, `api` and `test` | yes, without the word `async` |
| code outside functions, and `fn main()` | yes, without the word `async` |
| a normal `fn` | no. Write `async fn` |
| a short function | only with `async` in front: `async () => ...` |

## Async functions as values

```js
async fn show(work: async fn(): string fails) {
  print(await work() catch "Not found")
}

try await file.write("a.txt", "Hello")
await show(async () => try await file.read("a.txt"))
await show(async () => try await file.read("none.txt"))
```

```output
Hello
Not found
```

A normal function can be used where an async one is wanted, but not the other way round. `map`, `filter` and `sort` cannot wait. Use a
loop:

```js
try await file.write("1.txt", "one")
try await file.write("2.txt", "two")
var texts: [string] = []
for name in ["1.txt", "2.txt"] {
  texts.add(try await file.read(name))
}
print(texts)
```

```output
["one", "two"]
```

## Wait on purpose

`sleep` waits a number of milliseconds. 1000 is one second.

```js
print("One")
await sleep(100)
print("Two")
```

```output
One
Two
```

In a website, other visitors are served during the pause.

## Two things at the same time

`await a()` and then `await b()` needs the time of both. `all` starts them together, and waits until the last one is ready:

```js
async fn price(shop: string, amount: int): int {
  await sleep(200)
  print("{shop} answered")
  return amount
}

let (first, second) = await all(price("One", 20), price("Two", 30))
print(first + second)
```

```output
One answered
Two answered
50
```

This takes 200 milliseconds and not 400.

- Give `all` two or more calls. Write only the calls, without `await` or `try` inside. `try` and `catch` stand outside:
  `let (a, b) = try await all(f(), g())`.
- Each result gets a name, in the same order. Write `_` for one that you do not need: `let (a, _) = ...`.
- Without results, leave the names out: `await all(save(a), save(b))`.
- When one call fails, the others stop at their next `await`, and you get that error.
- Two calls cannot use the same object when it has `var` fields. Give each its own.

`let (a, b) = ...` only works with `all`. To take an object apart, see [Copies](copies.md#taking-an-object-apart).

To ask other websites, see [Other servers](http.md).

## The first answer wins

**This needs the next version of Asaan, after 0.9.3.**

Two places know the same thing, and you want the quicker answer. `first` starts all calls together and gives the first good answer. The others stop:

```js
async fn rateFrom(place: string, wait: int): string fails {
  await sleep(wait)
  if place == "one" { fail "one is closed" }
  return "{place}: 280"
}

print(try await first(rateFrom("one", 10), rateFrom("two", 50), rateFrom("three", 900)))
```

```output
two: 280
```

- When one call fails, `first` waits for the others. It fails only when all of them fail, and gives the error that came first.
- All calls must give the same type.
- **Use it only for reading.** Two calls that save could both be done before one of them stops. Asaan warns you when it sees this.

## A time limit

**This needs the next version of Asaan, after 0.9.3.**

`within` gives an error when a call takes too long:

```js
async fn loadWeather(city: string): string {
  await sleep(3000)
  return "Sunny in {city}"
}

print(await within("1 second", loadWeather("Lahore")) catch "No weather now")

try {
  print(try await within("200 milliseconds", loadWeather("Karachi")))
} catch err {
  print(err.message)
}
```

```output
No weather now
This took longer than 200 milliseconds
```

- Write the time as plain text, with `milliseconds`, `seconds`, `minutes` or `hours`. The most is 24 hours.
- It always needs `try` or `catch`.
- A stopped call ends at its next `await`. An open `db.transaction` is taken back. A long calculation without `await` cannot be stopped this way.
- Both can be used together: `first(within("2 seconds", a()), b())`.
- What a stopped call had in memory is given back when the visit, the job or the program ends. So in a program that runs for days, do not stop thousands of
  calls that hold much data.
- Do you have your own function `first` or `within`? Then yours is used.

## Many visitors

You write nothing for this. While one visitor waits for `sleep`, a file, the database or another server, the others are served. Each visit has its own
memory and [its own limits](settings.md#limits), so a mistake in one visit does not stop the others.
