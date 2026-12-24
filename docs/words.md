# The language: new parts

## Read from the keyboard

`input` shows a question, waits, and gives what the person typed, as text:

```js ask
let name = input("Your name? ")
let age = try int.parse(input("Age? "))
print("Hello {name}, next year you are {age + 1}")
```

- An empty answer is `""`. A wrong number stops the program with a message, or use `catch`.
- Answers can also come from a file: `asaan run hello.an < answers.txt`. When there are no more lines,
  the program stops with an error.
- `input` holds up the whole program, so it cannot be used in a `page`, an `api` or a test. Visitors of
  a website answer with a form.

## Errors in a small program

`try` works in code outside functions. An error that nobody handles stops the program with its
message, the file and the line, and exit code 1.

```js
try await file.write("a.txt", "Hello")
let text = try await file.read("a.txt")
print(text)
```

Every error has a `kind`: `public` (made with `PublicError`), `badInput` (text or JSON that could not
be read), or `server` for others.

An own error carries values, and `is` finds out which error it was:

```js
error OutOfStock {
  product: string
  left: int
}

fn buy(count: int) fails {
  if count > 2 { fail OutOfStock("Not enough pens", product: "Pen", left: 2) }
}

buy(5) catch err {
  if err is OutOfStock { print("Only {err.left} left") } else { print(err.message) }
}
```

- An error is written like a class, but it has only fields. `message` is always there and comes first.
- `export error` works, so other files can use it.
- Visitors of a website never see its message. Use `PublicError` for what they may read.
- `is` works for classes and interfaces too: `if shape is Circle { print(shape.radius) }`. For "not": `!(shape is Circle)`.

## Constants

```js part
const taxRate: decimal = 0.17
export const maxItems = 50
const sizes = ["small", "big"]
```

- They are outside functions, and every function, page and `api` in the file can use them.
- Another file writes `import { maxItems } from "./settings.an"`.
- A constant holds numbers, text, lists, maps, choices of an `enum`, sums of these, and other constants. Calling a function in it
  is an error. For a secret, use `env("NAME")` in a function, and not a constant.

## `match` on numbers and text

```js part
fn describe(status: int): string {
  return match status {
    200 => "OK"
    400..499 => "Your mistake"
    500, 503 => "Server problem"
    else => "Unknown"
  }
}
```

- `else` is required and comes last. A `match` on an `enum` has a line for every choice, and no `else`.
- A range such as `400..499` includes both ends. Constants can be used: `maxItems => "Full"`.
- A line can also run code: `200 => { save() }`.

## Raw data: `bytes`

```js part
let photo: bytes = try await file.readBytes("photo.jpg")
print(photo.length)
try await file.writeBytes("copy.jpg", photo)
let data = "Salam".toBytes()
let words = try data.toText()
```

- `length` counts bytes. A letter such as `é` is 2 bytes.
- `toText` fails when the data is not real text.
- Bytes cannot be shown, and they cannot be in JSON, in the database or in the browser. Save them in a file.

## One function or class for many types

```js
interface Shape {
  fn area(): float
}

fn firstOr<T>(items: [T], other: T): T { return items.get(0) ?? other }

fn biggest<T: Shape>(first: T, second: T): T {
  return if first.area() > second.area() { first } else { second }
}

class Page<T> {
  items: [T]
  total: int
}

let page = Page<string>(["a", "b"], 2)
print(firstOr(page.items, "nothing"))
```

- `T` is a name that you choose. It starts with a capital letter, and there can be more: `<K, V>`.
- Asaan works `T` out from the inputs. When it cannot, write it: `firstOr<int>([], 0)`.
- The code inside is checked for each type that you use it with. If you never use it, mistakes inside are not found yet.
- `<T: Shape>` allows only types with that interface or parent class, so `first.area()` can be used.
- It is as fast as writing the function for each type by hand, because Asaan makes one copy for each type.
- Only a normal `fn` and a `class` can have them. A function inside a class cannot have its own.

## Copies, and taking things apart

```js
class Person {
  name: string
  age: int
}

let ali = Person("Ali", 30)
let older = ali with { age: 31 }
let { name, age } = older
print("{name}, {ali.age}, {age}")

let first = [1, 2]
let second = [3, 4, 5]
let all = [...first, ...second]
print(all[1..3])
```

- `with` makes a new object. `ali` stays as it was. The new one is made like any other object, so every type is checked.
- `let { name, age }` makes the names `name` and `age`. They must be fields of the object.
- `let (low, high) = minMax(list)` takes the values of a function that gives several: `fn minMax(list: [int]): (int, int)`.
- `...` puts all items of a list in the new list. For an object, use `with`.
- `all[1..3]` has the items at positions 1, 2 and 3, like a loop from 1 to 3. The first item is at position 0.

## More for classes

```js
class Box {
  width: int
  height: int
  get area: int { return this.width * this.height }
  static fn square(size: int): Box { return Box(size, size) }
}

print(Box(2, 5).area)
print(Box.square(3).area)
```

- `get` is a field that is worked out each time you read it. You cannot set it.
- `static fn` belongs to the class itself, so it has no `this`. It is good for another way to make an object.

## More for enums

```js
enum Size {
  small
  large
  fn label(): string {
    return match this {
      small => "S"
      large => "L"
    }
  }
}

for size in Size.all { print(size.label()) }
```

- Functions come after the choices.
- `Size.all` is a list of all choices, in the order of the code. It only works when no choice carries data.

A line of `match` can have a condition:

```js part
match payment {
  card(name) if name != "" => print(name)
  card(name) => print("No name")
  cash => print("Cash")
}
```

The lines are tried from top to bottom. Every choice still needs a line without a condition.

## Small things

```js
type UserId = int
let big = 1_000_000
for i in 0..100 step 5 { print(i) }
for word in program.args { print(word) }
```

- `type` gives a type another name, outside functions. A `UserId` is still an `int`, so both can be mixed.
- `_` in a number is only there for your eyes.
- `program.args` holds the words after the program: `asaan run hello.an one two` gives `["one", "two"]`.

## JSON of any shape

When you know the shape, make a class and use `json.parse<Settings>(text)`. It checks everything. For JSON that you do not know:

```js part
let data = try json.read(text)
print(data["user"]["name"].text ?? "none")
```

A part that is not there does not stop the program: `.text` then gives `null`. It also gives `null` for a number or a list.

## Functions as values

```js
class Button {
  label: string
  onClick: fn(string)
}

fn twice(work: fn(int): int, n: int): int { return work(work(n)) }

let button = Button("Save", (who) => print("{who} clicked"))
button.onClick("Ali")
print(twice((n) => n * 10, 5))
```

- A short function can have many lines: `(n) => { ... }`. Then it gives a value with `return`.
- Write `async` before a short function that uses `await`:

```js
async fn load(name: string): string fails {
  return try await file.read(name)
}
async fn show(work: async fn(): string fails) {
  print(await work() catch "Not found")
}
await show(async () => try await load("a.txt"))
```

- A normal function can be used where an `async` or `fails` function is wanted, but not the other way
  round.
- A short function has its own copy of the names around it, so it cannot change a `var` outside it.
  To remember something, use an object. Objects are shared:

```js
class Counter { var clicks: int = 0 }

let counter = Counter()
let click = () => { counter.clicks += 1 }
click()
click()
print(counter.clicks)
```

- To give a function of an object to other code, write `() => user.save()`.

## Warnings

`asaan check` and `asaan build` warn about a name that is never used and about code that never runs.
The program still works. Start a name with `_` to keep it without a warning.
