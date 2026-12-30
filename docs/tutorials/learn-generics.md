# Code for many types: `<T>`

You write a function for a list of numbers. Then you need the same for text, and then for customers. You do not copy it. You write it one time, for **some type** `T`.

## A function

```js
fn lastTwo<T>(items: [T]): [T] {
  return items.slice(-2)
}

print(lastTwo([1, 2, 3, 4]))
print(lastTwo(["Ali", "Sara", "Zain"]))
```

```output
[3, 4]
["Sara", "Zain"]
```

Asaan sees by itself that `T` is `int` the first time, and `string` the second time. The result has the right type too, so mistakes are still found.

## A class

```js
class Box<T> {
  var content: T
  fn swap(other: T): T {
    let old = this.content
    this.content = other
    return old
  }
}

let number = Box(5)
print(number.swap(8))
print(number.content)

let word = Box<string>("tea")
print(word.content.upper())
```

```output
5
8
TEA
```

## Only types that can do something

Inside, Asaan knows nothing about `T`. With an [interface](learn-interfaces.md), you say what it must be able to do:

```js
interface HasPrice {
  fn total(): decimal
}
class Tea implements HasPrice {
  cups: int
  fn total(): decimal { return decimal(this.cups) * 50 }
}

fn mostExpensive<T: HasPrice>(items: [T]): T? {
  return items.max((item) => item.total())
}
print(mostExpensive([Tea(2), Tea(7), Tea(4)])?.cups ?? 0)
```

```output
7
```

## Real example: pages of a long list

A shop shows its products in pages. The list of customers, the orders and the messages need the same. One class does it for all:

```js
class Page<T> {
  items: [T]
  number: int
  pages: int

  fn title(): string { return "Page {this.number} of {this.pages}" }
  fn hasNext(): bool { return this.number < this.pages }
}

fn pageOf<T>(all: [T], number: int, size: int = 3): Page<T> {
  let pages = math.max(1, div(all.length + size - 1, size))
  let safe = math.min(math.max(number, 1), pages)
  return Page<T>(all.slice((safe - 1) * size, safe * size), safe, pages)
}

class Product {
  name: string
  price: decimal
}

let products = [Product("Tea", 350), Product("Sugar", 145), Product("Milk", 210), Product("Rice", 320)]
let second = pageOf(products, 2)
print("{second.title()}: {second.items.map((product) => product.name).join(", ")}")
print("Is there more? {second.hasNext()}")

let names = ["Ali", "Sara", "Zain", "Hina", "Omar"]
let first = pageOf(names, 1, size: 2)
print("{first.title()}: {first.items.join(", ")}")
print("Page 99 becomes: {pageOf(names, 99).title()}")
```

```output
Page 2 of 2: Rice
Is there more? false
Page 1 of 3: Ali, Sara
Page 99 becomes: Page 2 of 2
```

In `second.items`, Asaan knows that these are products. So `product.name` is checked, and `product.nam` would be found.

## Do you need it?

Not often. Write a normal function first. When you want to copy it for a second type, change it to `<T>`.

## Try it yourself

Write `firstOr`, which gives the first item of any list, or another value when the list is empty. One answer:

```js
fn firstOr<T>(items: [T], other: T): T {
  return items.first() ?? other
}
print(firstOr(["Ali"], "nobody"))
print(firstOr<int>([], 0))
```

```output
Ali
0
```

**Next:** [Copies, sets and several types](learn-copies-and-sets.md). More about this: [One function or class for many types](../guide/generics.md)
