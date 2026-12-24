# Classes

A class describes a thing with **fields** (what it has) and **functions** (what it can do). An **object** is one such thing.

```js
class Product {
  name: string
  price: decimal
  var stock: int = 0

  fn total(): decimal {
    return this.price * decimal(this.stock)
  }
}

let pen = Product("Pen", 2, 10)
print("{pen.name}: {pen.total()}")
```

```output
Pen: 20
```

`this` is the object itself. Inside a class you always write it: `this.price`, `this.total()`.

## Making an object

Write the name of the class with the values for its fields. There is no `new`, and no constructor to write. The inputs are the
fields, in their order. Fields with a default can be left out, and names make it clear:

```js
class Product {
  name: string
  price: decimal
  var stock: int = 0
}

let pen = Product("Pen", 2)
let book = Product(name: "Book", price: 20, stock: 5)
print("{pen.stock} {book.stock}")
```

```output
0 5
```

## Fields that can change

A field cannot change, unless it says `var`:

```js
class Product {
  name: string
  var stock: int = 0
}

let pen = Product("Pen")
pen.stock = 5
pen.stock -= 1
print(pen.stock)
pen.name = "Pencil"
```

```error
Error: The field `name` cannot change
  in hello.an, line 10, column 5

   10 | pen.name = "Pencil"
      |     ^^^^

  Help: Write `var name` on line 2.
```

The word `let` in front of `pen` means that the name always stands for this object. The `var` fields of the object can still
change.

## Objects are shared

Text, numbers, lists and maps are copied when you give them to other code. Objects are not. Two names can stand for one object:

```js
class Cart {
  var items: [string] = []
  fn add(item: string) { this.items.add(item) }
}

fn fill(cart: Cart) { cart.add("Pen") }

let cart = Cart()
let same = cart
fill(cart)
print(same.items)
print(cart == same)
print(Cart() == Cart())
```

```output
["Pen"]
true
false
```

`==` between two objects asks: is it the same object? To compare what is inside, compare the fields, or
give the class its own `==`. A class can also have `+`, `<` and others: see [Signs for your own classes](signs.md).

## Private

`private` fields and functions can only be used inside the class:

```js
class Account {
  owner: string
  private var money: decimal = 0

  fn add(amount: decimal) {
    this.money += amount
    this.report()
  }
  private fn report() { print("{this.owner} has {this.money}") }
}

let account = Account("Ali")
account.add(50)
```

```output
Ali has 50
```

```js
class Account {
  private var money: decimal = 0
}
print(Account().money)
```

```error
Error: `money` is private, so it can only be used inside `Account`
  in hello.an, line 4, column 17

    4 | print(Account().money)
      |                 ^^^^^
```

A private field without a default must still be given when the object is made. Private fields are also left out of
[JSON](json.md).

There is no word `public`. Everything is public, unless it says `private`.

## One class from another: `extends`

A class can take over everything from one parent. Its own fields come after the fields of the parent.

```js
class Animal {
  name: string
  fn sound(): string { return "..." }
  fn show() { print("{this.name}: {this.sound()}") }
}

class Dog extends Animal {
  age: int
  override fn sound(): string { return "Woof" }
}

class Puppy extends Dog {
  override fn sound(): string { return "small {super.sound()}" }
}

let animals: [Animal] = [Dog("Rex", 3), Puppy("Max", 1), Animal("Fish")]
for animal in animals { animal.show() }
```

```output
Rex: Woof
Max: small Woof
Fish: ...
```

- `override` is needed when you replace a function of the parent. So you never replace one by accident.
- `super.sound()` calls the function of the parent.
- A `Dog` can be used wherever an `Animal` is wanted.
- There is only one parent. For more, use [interfaces](interfaces.md).

## A field that is worked out: `get`

```js check
class Box {
  width: int
  height: int
  get area: int { return this.width * this.height }
  static fn square(size: int): Box { return Box(size, size) }
}

print(Box(2, 5).area)
print(Box.square(3).area)
```

- `get area` looks like a field: you write `box.area`, without `( )`. It is worked out each time. You cannot set it.
- It is not saved in the database, and it is not in JSON.

## A function of the class itself: `static fn`

`static fn square` in the example above belongs to the class, and not to one object. You call it with the name of the class: `Box.square(3)`. It has no `this`. Use
it for another way to make an object.

For a copy of an object with one other value, see [Copies](copies.md).

## Showing an object

An object cannot be shown as text by itself. Show its fields, or use `json.text` while you look for a mistake:

```js
class Product {
  name: string
  price: decimal
}
let pen = Product("Pen", 2.5)
print("{pen.name} costs {pen.price}")
print(json.text(pen))
```

```output
Pen costs 2.5
{"name":"Pen","price":"2.5"}
```

## Common mistakes

| You wrote | Write this |
|---|---|
| `new Product("Pen")` | `Product("Pen")` |
| `$this->name`, `name` inside a class | `this.name` |
| `fn constructor()`, `__construct` | Nothing. Only write the fields |
| `let name: string` as a field | `name: string` |
| two fields on one line with `,` | One line for each field |
| `static max = 5` | `const max = 5` outside the class |

For one class that works with many types, see [One function or class for many types](generics.md).
