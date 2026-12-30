# Enums: one of a few choices

An order is new, paid, sent or cancelled. Nothing else. If you keep this as text, one day somebody writes `"payed"`, and nobody notices. An **enum** is a type with fixed choices.

## Make one

```js
enum Size {
  small
  medium
  large
}

let mine = Size.medium
print(mine)
print(mine == Size.large)
print(Size.all)
```

```output
medium
false
[small, medium, large]
```

A wrong word is found at once:

```js
enum Size {
  small
  large
}
print(Size.big)
```

```error
Error: `Size` has no choice called `big`
  in hello.an, line 5, column 12

    5 | print(Size.big)
      |            ^^^
```

## `match` never forgets one

```js
enum Size {
  small
  medium
  large
}

fn price(size: Size): int {
  return match size {
    small => 100
    large => 180
  }
}
print(price(Size.small))
```

```error
Error: This `match` does not handle `medium`
  in hello.an, line 8, column 10

    8 |   return match size {
      |          ^^^^^

  Help: Add a line for each choice.
```

This is the best thing about enums. When you add a choice next year, Asaan shows you every place that needs a new line.

## Functions in an enum

```js
enum Light {
  red
  yellow
  green

  fn next(): Light {
    return match this {
      red => Light.green
      green => Light.yellow
      yellow => Light.red
    }
  }
}

var light = Light.red
for i in 1..4 {
  print(light)
  light = light.next()
}
```

```output
red
green
yellow
red
```

## Choices that carry something

Each choice can have its own data:

```js
enum Contact {
  none
  phone(number: string)
  address(street: string, city: string)
}

fn show(contact: Contact): string {
  return match contact {
    none => "no contact"
    phone(number) => "call {number}"
    address(street, city) => "write to {street}, {city}"
  }
}

print(show(Contact.none))
print(show(Contact.phone("0300-111")))
print(show(Contact.address("Mall Road 5", "Lahore")))
```

```output
no contact
call 0300-111
write to Mall Road 5, Lahore
```

## Real example: the way of an order

An order may not jump from new to delivered, and a delivered order cannot be cancelled. The enum knows the rules:

```js
enum Status {
  new
  paid
  sent(tracking: string)
  delivered
  cancelled(reason: string)

  fn text(): string {
    return match this {
      new => "Waiting for your payment"
      paid => "We are packing it"
      sent(tracking) => "On the way, number {tracking}"
      delivered => "Delivered"
      cancelled(reason) => "Cancelled: {reason}"
    }
  }

  fn canCancel(): bool {
    return match this {
      new => true
      paid => true
      sent(_) => false
      delivered => false
      cancelled(_) => false
    }
  }
}

class Order {
  id: int
  var status: Status = Status.new

  fn cancel(reason: string) {
    if this.status.canCancel() {
      this.status = Status.cancelled(reason)
    } else {
      print("Order {this.id} cannot be cancelled any more")
    }
  }
  fn show() { print("Order {this.id}: {this.status.text()}") }
}

let first = Order(1)
first.show()
first.status = Status.paid
first.show()
first.status = Status.sent("PK-7781")
first.show()
first.cancel("changed my mind")
first.show()

let second = Order(2)
second.cancel("found it cheaper")
second.show()
```

```output
Order 1: Waiting for your payment
Order 1: We are packing it
Order 1: On the way, number PK-7781
Order 1 cannot be cancelled any more
Order 1: On the way, number PK-7781
Order 2: Cancelled: found it cheaper
```

## Enum, text or class?

| Use | When |
|---|---|
| enum | you know all choices when you write the program |
| `string` | people can write anything, such as a name |
| [interface](learn-interfaces.md) | new kinds come often, and each has a lot of code |

## Try it yourself

Make an enum for the four seasons, with a function that says if you need a coat. One answer:

```js
enum Season {
  spring
  summer
  autumn
  winter
  fn needsCoat(): bool { return this == Season.winter }
}
for season in Season.all { print("{season}: {season.needsCoat()}") }
```

```output
spring: false
summer: false
autumn: false
winter: true
```

**Next:** [Errors](learn-errors.md). More about this: [Enums and `match`](../guide/enums.md)
