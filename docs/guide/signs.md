# Signs for your own classes

A class can say what `+` does with its objects. Write a function with the sign as its name:

```js
class Money {
  cents: int

  fn +(other: Money): Money { return Money(this.cents + other.cents) }
  fn text(): string { return "{this.cents} cents" }
}

let pen = Money(150)
let book = Money(400)
print((pen + book).text())
```

```output
550 cents
```

`this` is the object on the left side of the sign. The input is the value on the right side.

## The signs

| You write | You can use |
|---|---|
| `fn +(other: Money): Money` | `a + b`, `a += b` |
| `fn -(other: Money): Money` | `a - b`, `a -= b` |
| `fn *(times: int): Money` | `a * 3`, `a *= 3` |
| `fn /(parts: int): Money` | `a / 3`, `a /= 3` |
| `fn %(other: Money): Money` | `a % b` |
| `fn -(): Money` | `-a` |
| `fn ==(other: Money): bool` | `a == b`, `a != b` |
| `fn <(other: Money): bool` | `a < b`, `a > b`, `a <= b`, `a >= b` |

There are no others. `&&`, `||`, `!` and `=` always do the same thing.

## Another type on the right side

```js
class Money {
  cents: int
  fn *(times: int): Money { return Money(this.cents * times) }
}

let pen = Money(150)
print((pen * 3).cents)
print((3 * pen).cents)
```

```error
Error: The left side of `*` is `int`, which cannot be used with `Money`
  in hello.an, line 8, column 7

    8 | print((3 * pen).cents)
      |       ^^^^^^^^^

  Help: Write: pen * 3
```

Only the class on the left side decides. So there is one place to look when you want to know what a sign does.

## Equal

Without its own `==`, two objects are equal only when they are the same object. With it, your function decides:

```js
class Point {
  x: int
  y: int
  fn ==(other: Point): bool { return this.x == other.x && this.y == other.y }
}

let points = [Point(1, 1), Point(2, 5)]
print(Point(1, 1) == Point(1, 1))
print(Point(1, 1) != Point(1, 1))
print(points.contains(Point(2, 5)))
print(points == [Point(1, 1), Point(2, 5)])
```

```output
true
false
true
true
```

- `contains`, `indexOf`, `unique`, and `==` between lists, maps and enums use it too.
- An object is always equal to itself. Then your function is not asked.
- `==` with `null` never asks your function.
- Inside your `==`, compare the fields. `this == other` would call the same function again, without end.

## Smaller and larger

Write only `<`. The others follow from it: `a > b` is `b < a`, and `a <= b` is "not `b < a`".

```js
class Version {
  main: int
  small: int
  fn <(other: Version): bool {
    if this.main != other.main { return this.main < other.main }
    return this.small < other.small
  }
}

let old = Version(1, 9)
let new2 = Version(2, 0)
print("{old < new2} {old > new2} {old <= new2} {old >= new2}")
```

```output
true false true false
```

`sort` does not use `<`. Tell it what to sort by: `prices.sort((price) => price.cents)`.

## When a sign is missing

```js
class Money { cents: int }

print(Money(5) + Money(6))
```

```error
Error: `Money` has no `+`
  in hello.an, line 3, column 7

    3 | print(Money(5) + Money(6))
      |       ^^^^^^^^^^^^^^^^^^^

  Help: Write it inside the class `Money`: fn +(other: Money): Money { ... }
```

## Good to know

- `==` and `<` compare with another object of the same class, and give `bool`.
- A sign cannot be `async`, `fails`, `private` or `static`.
- A child class can replace a sign: `override fn +(other: Money): Money { ... }`.
- An [interface](interfaces.md) can list signs too.
- Text, numbers, lists and enums keep their own signs.

**Use signs with care.** `price + tax` is clear. For everything else, a function with a name says more: `cart.add(item)`.
