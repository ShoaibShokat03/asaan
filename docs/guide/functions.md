# Functions

A function is a piece of code with a name. You write it once, and use it as often as you like.

```js
fn greet(name: string) {
  print("Hello {name}")
}

greet("Ali")
greet("Sara")
```

```output
Hello Ali
Hello Sara
```

To **call** a function is to run it. The values that you give it are its **inputs**.

## Inputs and result

Write the type of each input. When the function gives something back, write that type after `:` at the end.

```js
fn total(price: decimal, quantity: int): decimal {
  return price * decimal(quantity)
}

print(total(9.50, 4))
```

```output
38
```

`return` gives the result, and ends the function at once. A function without a result can use `return` alone to stop early.
See [Return types](return-types.md) for everything about results.

## Default values and names

An input can have a default value. Then the caller can leave it out. An input can also be given by its name:

```js
fn order(item: string, quantity: int = 1, gift: bool = false): string {
  return "{quantity} x {item}{if gift { " in gift paper" } else { "" }}"
}

print(order("Pen"))
print(order("Pen", 3))
print(order("Pen", gift: true))
```

```output
1 x Pen
3 x Pen
1 x Pen in gift paper
```

- Inputs with a default come last.
- Values with a name come after the values without one. Between them, the order is free.
- Use `:` and not `=` in a call: `order("Pen", gift: true)`.

## Any number of inputs

Write `...` before the last input. Then the caller can give as many values as they like, also none:

```js
fn sum(...numbers: int): int {
  var total = 0
  for n in numbers { total += n }
  return total
}

print(sum(1, 2, 3))
print(sum())
```

```output
6
0
```

In the function, `numbers` is a list: `[int]`.

When you have a list already, write `...` before it in the call. You can mix lists and single values:

```js
fn sum(...numbers: int): int {
  var total = 0
  for n in numbers { total += n }
  return total
}

let list = [10, 20]
print(sum(...list))
print(sum(1, ...list, 2))
```

```output
30
33
```

- Only the last input can have `...`. Other inputs can come before it: `fn join(mark: string, ...words: string)`.
- It has no default value. When nothing is given, the list is empty.
- It works for a `fn` with a name, also in a class or inside another function. It does not work for a `page`, `api`, `job`,
  `webhook`, `view`, `server fn` or a short function. Use a list there: `numbers: [int]`.
- When you use the function as a value, it takes one list: `let f = sum`, then `f([1, 2])`.

## Several results

A function can give 2 to 5 values at once. Write their types in `( )`. See
[Several values at once](return-types.md#several-values-at-once).

## Functions do not see names outside them

```js
let shop = "Asaan Shop"
fn title() {
  print(shop)
}
title()
```

```error
Error: `shop` does not exist here
  in hello.an, line 3, column 9

    3 |   print(shop)
      |         ^^^^

  Help: It is made outside all functions. Give it to this function as an input, or, if it never changes, make it with `const` instead of `let`.
```

Give the value as an input. Then everybody can see what a function needs:

```js
let shop = "Asaan Shop"
fn title(shop: string) {
  print("Welcome to {shop}")
}
title(shop)
```

```output
Welcome to Asaan Shop
```

A value that is the same for the whole program can be a [`const`](names.md#fixed-values-const). Every function sees it:

```js
const shop = "Asaan Shop"
fn title() { print("Welcome to {shop}") }
title()
```

```output
Welcome to Asaan Shop
```

Functions can call each other, and the order in the file does not matter.

## Inputs cannot change

An input is like a `let`. Make a copy when you need to change it:

```js
fn countDown(from: int) {
  var left = from
  while left > 0 {
    print(left)
    left -= 1
  }
}
countDown(2)
```

```output
2
1
```

Lists and maps are copies too: changing a list in a function never changes the list of the caller.

## Short functions

A short function has no name. It is useful as an input for another function:

```js
let prices = [5, 20, 12]
print(prices.map((price) => price * 2))
print(prices.filter((price) => price > 10))
```

```output
[10, 40, 24]
[20, 12]
```

`(price) => price * 2` means: take `price`, and give back `price * 2`. For more lines, use `{ }` and `return`:

```js
let describe = (n: int) => {
  let kind = if n % 2 == 0 { "even" } else { "odd" }
  return "{n} is {kind}"
}
print(describe(7))
```

```output
7 is odd
```

- The inputs always need `( )`, also when there is only one.
- Write the types when Asaan cannot know them, as in `(n: int)` above. For `map` and `filter` it knows them.
- Default values are not possible here.

## Functions as values

A function can be saved in a name, in a field, or given to another function. The type looks like `fn(int): int`:

```js
class Button {
  label: string
  onClick: fn(string)
}

fn twice(work: fn(int): int, n: int): int { return work(work(n)) }
fn addTen(n: int): int { return n + 10 }

let button = Button("Save", (who) => print("{who} clicked"))
button.onClick("Ali")
print(twice(addTen, 1))
print(twice((n) => n * 10, 5))
```

```output
Ali clicked
21
500
```

`fn(string)` without a result type gives nothing back. A function that can fail or wait says so in its type:
`fn(int): int fails`, `async fn(string): string fails`.

To give a function of an object to other code, write `() => user.save()`.

## A short function has its own copy

A short function can read the names around it, but it has its own copy of them. It cannot change them:

```js
var total = 0
let add = (n: int) => { total += n }
add(2)
```

```error
Error: A short function cannot change `total`, which is outside it
  in hello.an, line 2, column 25

    2 | let add = (n: int) => { total += n }
      |                         ^^^^^

  Help: It has its own copy of the value. Use a loop, or keep the value in a `var` field of an object, which is shared.
```

To remember something, use an object. Objects are shared:

```js
class Counter {
  var clicks: int = 0
}

let counter = Counter()
let click = () => { counter.clicks += 1 }
click()
click()
print(counter.clicks)
```

```output
2
```

## A function that calls itself

```js
fn factorial(n: int): int {
  if n <= 1 { return 1 }
  return n * factorial(n - 1)
}
print(factorial(5))
```

```output
120
```

It needs a way to stop. Without one, the program ends with the message "A function called itself too many times".

## The start of a program: `main`

Small programs run from top to bottom. A bigger program can start in a function called `main`. Use one way or the other,
not both in one program:

```js
fn main() {
  print("The program starts here")
}
```

```output
The program starts here
```

## A function inside a function

A small helper can be written inside the function that needs it. It can use the names around it:

```asaan
fn main() {
  let price = 20
  fn total(count: int): int {
    return price * count
  }
  print(total(3))
}
```

```output
60
```

It can be used below the line where it is made. It cannot use its own name, have default values, or have types in `< >`:
move it outside for that. Give the values in order, without names.

## Work for the end of a function: defer

`defer` keeps a line, or a block `{ }`, for the moment the function ends. It also runs after `return`, and after an error
that is passed on. With more than one, the last one runs first:

```asaan
fn work(): string {
  defer print("closed")
  defer {
    print("cleaned")
  }
  print("working")
  return "result"
}

fn main() {
  print(work())
}
```

```output
working
cleaned
closed
result
```

Write it directly in the function, not inside a loop, an `if`, or a `page`. It cannot use `return`, `await`, or pass an
error on: handle the error there with `catch`.

## Common mistakes

| You wrote | Write this |
|---|---|
| `function f() { }`, `def f()`, `func f()` | `fn f() { }` |
| `fn f(a) { }` | `fn f(a: int) { }` |
| `fn f(int a) { }` | `fn f(a: int) { }` |
| `fn f() -> int` | `fn f(): int` |
| `n => n * 2` | `(n) => n * 2` |

Two functions in one file
cannot have the same name, also when their inputs are different.

For one function that works with many types, see [One function or class for many types](generics.md).

For a function that is called on a value, like `name.shout()`, see [Your own functions on text, numbers and lists](own-methods.md).
