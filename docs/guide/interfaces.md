# Interfaces

An interface is a list of functions that a class must have. Code can then work with every class that has them, without knowing
which one it is.

```js
interface Shape {
  fn area(): float
}

class Square implements Shape {
  side: float
  fn area(): float { return this.side * this.side }
}

class Circle implements Shape {
  radius: float
  fn area(): float { return 3.14 * this.radius * this.radius }
}

fn show(shape: Shape) { print(shape.area()) }

show(Square(3))
show(Circle(1))
```

```output
9
3.14
```

`show` works with every shape, also with those that you write next year.

## Lists of different things

```js
interface Message {
  fn send(text: string)
}

class Email implements Message {
  address: string
  fn send(text: string) { print("Email to {this.address}: {text}") }
}

class Sms implements Message {
  phone: string
  fn send(text: string) { print("SMS to {this.phone}: {text}") }
}

let all: [Message] = [Email("ali@example.com"), Sms("0300")]
for message in all { message.send("Your order is ready") }
```

```output
Email to ali@example.com: Your order is ready
SMS to 0300: Your order is ready
```

## Rules

- An interface has functions, with or without [ready code](#ready-code). It has no fields.
- A class says `implements`, and can name more than one: `class Email implements Message, Saved { }`.
- With a parent, `extends` comes first: `class Vip extends User implements Message { }`.
- You cannot make an object of an interface, only of a class.
- With a name of the type `Shape`, you can only use what `Shape` lists.
- An interface cannot be saved in a table, or changed to JSON.

A class that forgets a function is refused:

```js
interface Shape {
  fn area(): float
}
class Square implements Shape {
  side: float
}
```

```error
Error: `Square` needs the function `area`, because `Shape` lists it
  in hello.an, line 4, column 25

    4 | class Square implements Shape {
      |                         ^^^^^

  Help: Add: fn area
```

## Ready code

A function in an interface can have code. Every class then has that function, unless it writes its own. Inside it, `this` can use
only what the interface lists:

```js
interface Shape {
  get area: float
  fn describe(): string { return "area {this.area}" }
}
class Square implements Shape {
  side: float
  get area: float { return this.side * this.side }
}
class Dot implements Shape {
  get area: float { return 0.0 }
  fn describe(): string { return "a dot" }
}

let shapes: [Shape] = [Square(2.0), Dot()]
for shape in shapes { print(shape.describe()) }
```

```output
area 4
a dot
```

When two interfaces of a class both have ready code for the same function, the class must write its own.

## Which class is it: `is`

`is` asks which class an object really has. Inside the `{ }` you can use everything of that class:

```js
interface Shape {
  fn area(): float
}
class Square implements Shape {
  side: float
  fn area(): float { return this.side * this.side }
}
class Circle implements Shape {
  radius: float
  fn area(): float { return 3.14 * this.radius * this.radius }
}

let shapes: [Shape] = [Square(2.0), Circle(1.0)]
for shape in shapes {
  if shape is Circle { print("A circle with radius {shape.radius}") } else { print("Something else") }
}
```

```output
Something else
A circle with radius 1
```

For "not", write `!(shape is Circle)`. It works for interfaces, parent classes and [errors](errors.md#errors-of-your-own-error). When you use `is` often, a function
in the interface is better.

## Interface, `extends` or enum?

| Use | When |
|---|---|
| interface | Different classes can do the same thing, each in its own way |
| [`extends`](classes.md#one-class-from-another-extends) | One class is a special kind of another, and shares its code |
| [enum](enums.md) | You know all the kinds, and they are few |
