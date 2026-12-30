# Interfaces: different things, the same job

A shop takes cash, cards and mobile money. They work in different ways, but each of them can do one thing: **pay**. An interface says what a class must be able to do. It does not say how.

## Your first interface

```js
interface Sound {
  fn play(): string
}

class Bell implements Sound {
  fn play(): string { return "Ding" }
}

class Phone implements Sound {
  owner: string
  fn play(): string { return "The phone of {this.owner} rings" }
}

let all: [Sound] = [Bell(), Phone("Ali")]
for thing in all { print(thing.play()) }
```

```output
Ding
The phone of Ali rings
```

A bell and a phone have nothing else in common. For the loop that does not matter.

## Asaan checks the promise

```js
interface Sound {
  fn play(): string
}
class Drum implements Sound {
  size: int
}
```

```error
Error: `Drum` needs the function `play`, because `Sound` lists it
  in hello.an, line 4, column 23

    4 | class Drum implements Sound {
      |                       ^^^^^

  Help: Add: fn play
```

## Which one is it: `is`

```js
interface Sound { fn play(): string }
class Bell implements Sound { fn play(): string { return "Ding" } }
class Phone implements Sound {
  owner: string
  fn play(): string { return "Ring" }
}

let things: [Sound] = [Bell(), Phone("Ali")]
for thing in things {
  if thing is Phone { print("Call {thing.owner}") } else { print(thing.play()) }
}
```

```output
Ding
Call Ali
```

Inside the `{ }`, `thing` is a `Phone`, with all its fields.

## Real example: ways to pay

Each way has its own rules and costs. The desk knows only the interface `Payment`:

```js
interface Payment {
  fn name(): string
  fn fee(amount: decimal): decimal
  // Null when it worked. Otherwise the reason.
  fn pay(amount: decimal): string?
}

class Cash implements Payment {
  given: decimal
  fn name(): string { return "Cash" }
  fn fee(amount: decimal): decimal { return 0 }
  fn pay(amount: decimal): string? {
    if this.given < amount { return "{amount - this.given} is missing" }
    return null
  }
}

class Card implements Payment {
  last4: string
  limit: decimal
  fn name(): string { return "Card {this.last4}" }
  fn fee(amount: decimal): decimal { return math.round(amount * 2 / 100, 2) }
  fn pay(amount: decimal): string? {
    return if amount > this.limit { "the bank said no" } else { null }
  }
}

class MobileMoney implements Payment {
  phone: string
  var balance: decimal
  fn name(): string { return "Mobile {this.phone}" }
  fn fee(amount: decimal): decimal { return 15 }
  fn pay(amount: decimal): string? {
    if amount > this.balance { return "only {this.balance} is there" }
    this.balance -= amount
    return null
  }
}

fn checkout(price: decimal, way: Payment) {
  let total = price + way.fee(price)
  let problem = way.pay(total)
  if problem == null { print("{way.name()}: paid {total}") } else { print("{way.name()}: not paid, {problem}") }
}

let mobile = MobileMoney("0300-111", 2000)
checkout(1200, Cash(1500))
checkout(1200, Card("4242", 50000))
checkout(1200, mobile)
checkout(1200, mobile)
```

```output
Cash: paid 1200
Card 4242: paid 1224
Mobile 0300-111: paid 1215
Mobile 0300-111: not paid, only 785 is there
```

When a new way to pay comes, you write one new class. `checkout` does not change. In tests, you can give it a pretend payment, and no real money moves.

## `extends` or interface?

| Use | When |
|---|---|
| [`extends`](learn-inheritance.md) | they are the same kind of thing, and share code |
| interface | they are different things that can do the same job |

## Try it yourself

Make an interface `Shape` with `area()`, a `Square` and a `Circle`, and show the area of both together. One answer:

```js
interface Shape { fn area(): float }
class Square implements Shape {
  side: float
  fn area(): float { return this.side * this.side }
}
class Circle implements Shape {
  radius: float
  fn area(): float { return 3.14 * this.radius * this.radius }
}
let shapes: [Shape] = [Square(3), Circle(1)]
print(shapes.sum((shape) => shape.area()))
```

```output
12.14
```

**Next:** [Enums](learn-enums.md). More about this: [Interfaces](../guide/interfaces.md)
