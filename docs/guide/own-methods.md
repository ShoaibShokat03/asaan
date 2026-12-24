# Your own functions on text, numbers and lists

Text has ready functions, such as `name.upper()`. You can add your own. Write the type, a dot and a name after `fn`:

```js
fn string.shout(): string {
  return "{this.upper()}!"
}

print("hi".shout())
let name = "Ali"
print("Hello {name.shout()}")
```

```output
HI!
Hello ALI!
```

`this` is the value in front of the dot. It cannot be set. To give a new value, use `return`.

## Which types

```js
fn int.isEven(): bool { return this % 2 == 0 }

fn decimal.withTax(rate: decimal = 0.17): decimal { return this + this * rate }

fn [int].total(): int {
  var sum = 0
  for n in this { sum += n }
  return sum
}

fn {string: int}.names(): string { return this.keys().join(" and ") }

let price: decimal = 100
print(4.isEven())
print(price.withTax())
print(price.withTax(rate: 0.05))
print([5, 10, 20].total())
print({ "Ali": 3, "Sara": 5 }.names())
```

```output
true
117
105
35
Ali and Sara
```

It works for `string`, `int`, `float`, `decimal`, `bool`, `time`, `bytes`, `html`, lists, maps, sets, enums, errors, and classes from
another file. A class in the same file has its functions inside its own `{ }`.

`fn [int].total()` is only for a list of `int`. For a list of `decimal`, write one more: `fn [decimal].total()`.

## When there may be no value

Use `?.`, as with ready functions:

```js
fn string.shout(): string { return "{this.upper()}!" }

fn find(id: int): string? { return if id == 1 { "Ali" } else { null } }

print(find(1)?.shout() ?? "Nobody")
print(find(2)?.shout() ?? "Nobody")
```

```output
ALI!
Nobody
```

## Functions that can fail, or that wait

`fails` and `async` work as in every other function:

```js
fn string.toAge(): int fails {
  let age = try int.parse(this)
  if age < 0 { fail "An age cannot be below 0" }
  return age
}

print("31".toAge() catch 0)
print("abc".toAge() catch 0)
```

```output
31
0
```

## In another file

Write `export` before the function, and `import` its short name:

```js file text.an
export fn string.shout(): string { return "{this.upper()}!" }
```

```js
import { shout } from "./text.an"

print("hi".shout())
```

```output
HI!
```

Without `export`, only its own file can use it. When you forget the `import`, Asaan tells you where the function is.
If the file has `shout` for more types, one `import { shout }` brings all of them.

## Names that are taken

You cannot replace a ready function:

```js
fn string.upper(): string { return this }
```

```error
Error: `string` already has `upper`
  in hello.an, line 1, column 11

    1 | fn string.upper(): string { return this }
      |           ^^^^^

  Help: Choose another name.
```

## Good to know

- They can only be written at the top of a file, and not inside a function, a page or a class.
- They cannot have types in `< >`. For that, make a [normal function](generics.md).
- They also work in the browser, on [live screens](live-screens.md).
- For a class from another file, they cannot use its `private` fields.
- For a class with children, the type that is written in the code decides. A name of the type `Animal` always uses the function of
  `Animal`, also when it holds a `Dog`. For a function that a child can replace, write it inside the class.

For `+` and `==` in your own classes, see [Signs for your own classes](signs.md).
