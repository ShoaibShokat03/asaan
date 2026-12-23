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
| `fn f(): html` | a piece of a page |
| `fn f(): fn(int): int` | a function |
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

A function gives one value. Put values that belong together in a class, or use a list when they are all of the same kind:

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
| `return a, b` | a class or a list |
