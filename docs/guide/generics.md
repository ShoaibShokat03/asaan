# One function or class for many types

Some code is the same for every type. With `<T>` you write it once.

```js
fn firstOr<T>(items: [T], other: T): T {
  return items.get(0) ?? other
}

print(firstOr(["Pen", "Book"], "nothing"))
print(firstOr([5, 6], 0))
```

```output
Pen
5
```

`T` is a name for "some type". You choose the name. It starts with a capital letter. Asaan sees which type it is from the values that you give.

When it cannot see it, write the type yourself:

```js
fn firstOr<T>(items: [T], other: T): T {
  return items.get(0) ?? other
}
print(firstOr<int>([], 0))
```

```output
0
```

## Classes

```js
class Page<T> {
  items: [T]
  total: int
}

let names = Page<string>(["Ali", "Sara"], 25)
let numbers = Page<int>([1, 2, 3], 3)
print("{names.items.length} of {names.total}")
print(numbers.items)
```

```output
2 of 25
[1, 2, 3]
```

## Only some types: `<T: Shape>`

In the function, Asaan does not know much about a `T`. Say which [interface](interfaces.md) or parent class it must have. Then you can use its functions:

```js
interface Shape {
  fn area(): float
}
class Square implements Shape {
  side: float
  fn area(): float { return this.side * this.side }
}

fn biggest<T: Shape>(first: T, second: T): T {
  return if first.area() > second.area() { first } else { second }
}

print(biggest(Square(2.0), Square(3.0)).side)
```

```output
3
```

## Good to know

- You can have more than one: `<K, V>`.
- Only a normal `fn` and a `class` can have them. A function inside a class cannot have its own.
- Asaan checks the code inside for each type that you use it with. A mistake in a function that you never use is not found.
- You need this less often than you think. Write a normal function first. When you copy it for a second type, use `<T>`.
