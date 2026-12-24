# Values one by one: `each` and `yield`

A function gives one result with `return`. It can also give many values, one after the other, with `yield`:

```js
fn count(to: int): each int {
  var i = 1
  while i <= to {
    yield i
    i += 1
  }
}

for n in count(3) { print(n) }
```

```output
1
2
3
```

The result type is `each int`: it gives `int` values, one by one. The function is used in a `for`.

## A value is only made when the loop wants it

The function waits at each `yield` until the loop wants the next value. So it can go on forever, and the loop decides when to stop:

```js
fn doubles(): each int {
  var n = 1
  while true {
    yield n
    n *= 2
  }
}

for n in doubles() {
  if n > 20 { break }
  print(n)
}
```

```output
1
2
4
8
16
```

This is also good for a lot of data. Only one value is in memory, and not a long list.

When you only want the first few, write `take`:

```js
fn all(): each int {
  var n = 1
  while true {
    yield n
    n += 1
  }
}

for n in all().take(2) { print(n) }
```

```output
1
2
```

## When the loop stops early

After a `break`, a `return` or an error in the loop, the function ends too. Its [`defer`](functions.md#work-for-the-end-of-a-function-defer) lines run:

```js
fn work(): each string {
  defer print("closed")
  yield "first"
  yield "second"
}

for step in work() {
  print(step)
  break
}
```

```output
first
closed
```

To end the function itself, write `return` without a value.

## When it can fail

Write `fails` after the type, and `try` in the loop. The values before the [error](errors.md) have already been used:

```js
fn lines(): each string fails {
  yield "one"
  fail "The file is broken"
}

try {
  for line in try lines() { print(line) }
} catch err {
  print("Stopped: {err.message}")
}
```

```output
one
Stopped: The file is broken
```

## One inside another

```js
class Folder {
  name: string
  folders: [Folder]

  fn all(): each string {
    yield this.name
    for folder in this.folders {
      for inner in folder.all() { yield "{this.name}/{inner}" }
    }
  }
}

let home = Folder("home", [Folder("pictures", []), Folder("work", [Folder("old", [])])])
for name in home.all() { print(name) }
```

```output
home
home/pictures
home/work
home/work/old
```

## Good to know

- It is not a value, so `let c = count(3)` is refused. When you need all values, put them in a list in the loop.
- It works in a `fn`, also in a class and with [`<T>`](generics.md). A `server fn`, an `api`, a `page` and a short function cannot use `yield`.
- The loop has one name. To count the values, use a `var`.
- In the parts of a page or view, show a list. The loop goes in a function that makes the list.
- `yield` cannot be used in `defer` or in `db.transaction`.
