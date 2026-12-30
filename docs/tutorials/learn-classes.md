# Classes: your own things

A book has a title, a writer and a price. These belong together. A **class** describes such a thing. An **object** is one of them: one real book.

## Fields

```js
class Book {
  title: string
  writer: string
  price: decimal
}

let first = Book("Peer-e-Kamil", "Umera Ahmed", 950)
let second = Book(title: "Raja Gidh", writer: "Bano Qudsia", price: 800)
print("{first.title} costs {first.price}")
print(second.writer)
```

```output
Peer-e-Kamil costs 950
Bano Qudsia
```

There is no `new`, and you write no constructor. The inputs are the fields, in their order. You can also name them.

## Functions in a class

```js
class Rectangle {
  width: float
  height: float

  fn area(): float { return this.width * this.height }
  fn isSquare(): bool { return this.width == this.height }
}

let room = Rectangle(4, 5.5)
print(room.area())
print(room.isSquare())
```

```output
22
false
```

`this` is the object itself. `room.area()` uses the width and height of `room`.

## Fields that change

A field stays as it is, unless you write `var`. A field can also have a ready value:

```js
class Counter {
  name: string
  var count: int = 0

  fn add(number: int = 1) { this.count += number }
}

let cars = Counter("Cars")
cars.add()
cars.add(5)
print("{cars.name}: {cars.count}")
```

```output
Cars: 6
```

## Two names, one object

Numbers, text, lists and maps are copied. An object is **not** copied:

```js
class Counter { var count: int = 0 }

let a = Counter()
let b = a
b.count = 10
print(a.count)
```

```output
10
```

`a` and `b` are two names for the same counter.

## Real example: a bank account

Nobody may change the money directly. It changes only through `deposit` and `withdraw`, and each change is written down. `private` makes sure of that:

```js
class Account {
  owner: string
  private var balance: decimal = 0
  private var history: [string] = []

  fn deposit(amount: decimal) {
    this.balance += amount
    this.note("+ {amount.format(2)}")
  }

  fn withdraw(amount: decimal): bool {
    if amount > this.balance {
      this.note("refused {amount.format(2)}")
      return false
    }
    this.balance -= amount
    this.note("- {amount.format(2)}")
    return true
  }

  fn send(amount: decimal, to: Account): bool {
    if !this.withdraw(amount) { return false }
    to.deposit(amount)
    return true
  }

  fn show() {
    print("{this.owner}: {this.balance.format(2)}")
    for line in this.history { print("  {line}") }
  }

  private fn note(text: string) { this.history.add(text) }
}

let ali = Account("Ali")
let sara = Account("Sara")
ali.deposit(5000)
print(ali.send(1500, to: sara))
print(ali.withdraw(9000))
ali.show()
sara.show()
```

```output
true
false
Ali: 3,500.00
  + 5,000.00
  - 1,500.00
  refused 9,000.00
Sara: 1,500.00
  + 1,500.00
```

What happens when somebody tries to change the money from outside?

```js
class Account {
  owner: string
  private var balance: decimal = 0
}
let ali = Account("Ali")
ali.balance = 1000000
```

```error
Error: `balance` is private, so it can only be used inside `Account`
  in hello.an, line 6, column 5

    6 | ali.balance = 1000000
      |     ^^^^^^^
```

## Common mistakes

| You wrote | Write this |
|---|---|
| `new Book("A")` | `Book("A")` |
| `width * height` inside a class | `this.width * this.height` |
| two fields on one line with `,` | one line for each field |
| a class for one single number | a normal variable |

## Try it yourself

Make a class `Lamp` that can be switched on and off with one function. One answer:

```js
class Lamp {
  var isOn: bool = false
  fn press() { this.isOn = !this.isOn }
}
let lamp = Lamp()
lamp.press()
print(lamp.isOn)
lamp.press()
print(lamp.isOn)
```

```output
true
false
```

**Next:** [One class from another](learn-inheritance.md). More about this: [Classes](../guide/classes.md)
