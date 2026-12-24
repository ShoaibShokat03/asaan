# Return types

The return type says what a function gives back. It stands after the inputs and a `:`.

```js
fn double(n: int): int {
  return n * 2
}
print(double(4))
```

```output
8
```

This page is about functions. What an `api` sends to a browser or another program is in
[What each return type sends](api.md#what-each-return-type-sends).

## All kinds of results

| Write | The function gives |
|---|---|
| `fn f()` | nothing |
| `fn f(): string` | text. `int`, `decimal`, `float` and `bool` work in the same way |
| `fn f(): string?` | text or `null` |
| `fn f(): [int]` | a list |
| `fn f(): {string: int}` | a map |
| `fn f(): Product` | an object of your class, or of a class that extends it |
| `fn f(): Status` | a choice of your enum |
| `fn f(): int \| string` | [one of several types](one-of-several.md) |
| `fn f(): each int` | [values one by one](one-by-one.md), for a loop |
| `fn f(): html` | a piece of a page |
| `fn f(): fn(int): int` | a function |
| `fn f(): (int, string)` | several values. See [below](#several-values-at-once) |
| `fn f(): int fails` | a number, or an error |
| `async fn f(): int` | a number, after waiting |
| `async fn f(): int fails` | both. This order is fixed: type, then `fails` |

```js
class Product {
  name: string
  price: decimal
}

fn cheapest(products: [Product]): Product? {
  var best: Product? = null
  for product in products {
    if best == null || product.price < best.price { best = product }
  }
  return best
}

fn names(products: [Product]): [string] {
  return products.map((product) => product.name)
}

let products = [Product("Book", 20), Product("Pen", 2)]
print(cheapest(products)?.name ?? "nothing")
print(names(products))
print(cheapest([])?.name ?? "nothing")
```

```output
Pen
["Book", "Pen"]
nothing
```

## Every way must end with `return`

```js
fn size(n: int): string {
  if n > 100 { return "big" }
}
print(size(5))
```

```error
Error: `size` must give back a `string`, but it can end without `return`
  in hello.an, line 1, column 4

    1 | fn size(n: int): string {
      |    ^^^^

  Help: Make sure every path ends with `return`.
```

Add what happens in the other case:

```js
fn size(n: int): string {
  if n > 100 { return "big" }
  return "small"
}
print(size(5))
```

```output
small
```

A line after `return` never runs. `asaan check` warns about it.

## The value must fit the type

```js
fn age(): string {
  return 25
}
print(age())
```

```error
Error: This must be `string`, but it is `int`
  in hello.an, line 2, column 10

    2 |   return 25
      |          ^^

  Help: Turn it into text: "{25}"
```

A number that you write in the code fits every number type, so `return 5` is fine for `: decimal`. A calculated `int` is
not. Write `decimal(count)`.

## Nothing

A function without a return type gives nothing. There is no word such as `void`. Its call cannot be used as a value:

```js
fn hello() { print("Hello") }
let answer = hello()
```

```error
Error: This gives nothing back, so it cannot be used as a value
  in hello.an, line 2, column 14

    2 | let answer = hello()
      |              ^^^^^^^
```

The other way round is allowed: you may call a function and not use what it gives.

## More than one value

There are three ways to give back more than one value:

- **Several values in `( )`**, when the caller takes them apart at once.
- **A class**, when the values belong together, or when you keep them or send them.
- **A list**, when they are all of the same kind, and you do not know how many there are.

### Several values at once

Write the types in `( )` after the inputs, and `return` the values in `( )`. The caller gives each value a name with
`let ( )`:

```js
fn minMax(list: [int]): (int, int) {
  var low = list[0]
  var high = list[0]
  for n in list {
    if n < low { low = n }
    if n > high { high = n }
  }
  return (low, high)
}

let (low, high) = minMax([5, 2, 9])
print("{low} to {high}")

let (_, top) = minMax([3, 8])
print(top)
```

```output
2 to 9
8
```

- There can be 2 to 5 values. Each can have another type: `(int, string, [Product])`.
- Write a name for each value, in the same order. `_` skips a value that you do not need.
- With `var (a, b) = ...` the names can change.

It works with errors and with waiting, like any other function:

```js
fn split(text: string): (string, int) fails {
  let parts = text.split(":")
  if parts.length != 2 { fail "Write it like: tea:3" }
  return (parts[0], try int.parse(parts[1]))
}

let (name, count) = split("tea:3") catch ("nothing", 0)
print("{count} x {name}")

let (name2, count2) = split("tea") catch ("nothing", 0)
print("{count2} x {name2}")
```

```output
3 x tea
0 x nothing
```

For waiting, write `let (a, b) = await load()`, or `try await load()`.

You can only give such a result back or take it apart. This also works: `return minMax(list)`, in a function with the same
types. You cannot keep the values together in one name, a field or a list:

```js
fn size(): (int, int) { return (3, 4) }
let box = size()
```

```error
Error: This gives 2 values, so it cannot be used as one value
  in hello.an, line 2, column 11

    2 | let box = size()
      |           ^^^^^^

  Help: Give each value a name: let (a, b) = size(). To keep them together, make a class.
```

An `api` and a `server fn` cannot give several values. Use a class there.

### A class

```js
class Bill {
  amount: decimal
  tax: decimal
}

fn bill(amount: decimal): Bill {
  return Bill(amount: amount, tax: amount * 0.15)
}

let result = bill(200)
print("{result.amount} + {result.tax}")
```

```output
200 + 30
```

## Common mistakes

| You wrote | Write this |
|---|---|
| `fn f(): void` | `fn f()` |
| `fn f(): text`, `fn f(): str` | `fn f(): string` |
| `fn f(): boolean` | `fn f(): bool` |
| `fn f() fails: int` | `fn f(): int fails` |
| `return a, b` | `return (a, b)` |
| `let a, b = f()` | `let (a, b) = f()` |
