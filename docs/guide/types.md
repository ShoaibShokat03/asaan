# Types

A **type** says what kind of value something is: text, a number, a list. Asaan checks all types before your program
runs, so many mistakes are found before a visitor can see them.

```js
let name = "Ali"
let age = 25
let price: decimal = 19.99
let isOpen = true
print("{name} {age} {price} {isOpen}")
```

```output
Ali 25 19.99 true
```

## All types

| Type | For | Example | Page |
|---|---|---|---|
| `string` | text | `"Ali"` | [Text](text.md) |
| `int` | whole numbers | `25` | [Numbers](numbers.md) |
| `decimal` | exact numbers, for money | `19.99` | [Numbers](numbers.md) |
| `float` | measurements and science | `0.5` | [Numbers](numbers.md) |
| `bool` | yes or no | `true`, `false` | [Choices](choices.md) |
| `[int]` | a list of `int` | `[1, 2, 3]` | [Lists](lists.md) |
| `{string: int}` | a map from text to `int` | `{ "Ali": 30 }` | [Maps](maps.md) |
| `string?` | text, or nothing | `null` | [Null](null.md) |
| `int \| string` | one of several types | `5`, `"a-2"` | [One of several types](one-of-several.md) |
| `fn(int): string` | a function | `(n) => "{n}"` | [Functions](functions.md#functions-as-values) |
| `time` | a date with a time | `time.now` | [Time](time.md) |
| `html` | safe HTML for a page | `html"<b>Hi</b>"` | [HTML](html.md) |
| Your own class | things with fields | `Product("Pen", 2)` | [Classes](classes.md) |
| Your own enum | one of a few choices | `Status.open` | [Enums](enums.md) |

Types can be put together. `[string?]` is a list where each item can be missing, and `{string: [int]}` is a map
that holds a list for each key.

## When do I write the type?

Asaan sees the type of `let age = 25` by itself. You write a type in these places:

- the inputs and the result of a [function](functions.md)
- the fields of a [class](classes.md)
- `decimal`, because `19.99` alone is a `float`
- an empty list or map, and `null`, because they do not show what they will hold

```js
var names: [string] = []
var ages: {string: int} = {}
var phone: string? = null
names.add("Ali")
ages["Ali"] = 30
print("{names} {ages} {phone ?? "no phone"}")
```

```output
["Ali"] {"Ali": 30} no phone
```

The type comes after the name and a `:`. It is `let age: int = 25`, not `int age = 25`.

## A name keeps its type

```js
var age = 25
age = "twenty"
```

```error
Error: This must be `int`, but it is `string`
  in hello.an, line 2, column 7

    2 | age = "twenty"
      |       ^^^^^^^^

  Help: Read the number from the text: int("twenty")
```

## Changing a value to another type

Asaan never changes a type in secret. You write it:

| From | To | Write |
|---|---|---|
| any number | `int` | `int(9.7)` gives `9` |
| any number | `float` | `float(3)` |
| any number | `decimal` | `decimal(3)` |
| text | a number | `int.parse("12")`, `float.parse("1.5")`, `decimal.parse("1.5")` |
| a number or a `bool` | text | `"{age}"` |

Reading a number from text can go wrong, because the text can be `"abc"`. So you must say what happens then:

```js
let good = int.parse("12") catch 0
let bad = int.parse("abc") catch 0
print("{good} {bad}")
```

```output
12 0
```

See [Errors](errors.md) for `catch` and `try`.

## Your own name for a type: `type`

```js check
type UserId = int

fn show(id: UserId) { print("User {id}") }
show(5)
```

It only makes the code easier to read. A `UserId` is still an `int`.

## Rules for a type: `min`, `max` and `email`

**This needs the next version of Asaan, after 0.9.3.**

Write the rule once, and Asaan checks it everywhere:

```js
type Percent = int min 0 max 100

fn discount(price: int, percent: Percent): int {
  return price - div(price * percent, 100)
}

print(discount(500, 20))
```

```output
400
```

A wrong number in your code does not even start:

```js
type Percent = int min 0 max 100

let sale: Percent = 120
print(sale)
```

```error
Error: This must be at most 100, because it is `Percent`
  in hello.an, line 3, column 21

    3 | let sale: Percent = 120
      |                     ^^^
```

The rules are for `int`, `float`, `decimal` and `string`. For text, `min` and `max` count the letters, and `email` wants an email address:

```js check
type Price = decimal min 0.01
type Name = string min 2 max 50
type Mail = string email

class Customer {
  name: Name
  mail: Mail
}
```

Values from outside are checked for you: a form, JSON, a row of the database, an Excel file and the answer of an AI. The person or the program that sent a wrong value is told what is wrong.

For a value that is only known while the program runs, write `Percent.from(...)`. It can fail, so it needs `try` or `catch`:

```js
type Percent = int min 0 max 100

for number in [40, 140] {
  try {
    let percent = try Percent.from(number)
    print("{percent} is fine")
  } catch err {
    print("{number}: {err.message}")
  }
}
```

```output
40 is fine
140: This must be at most 100
```

A `Percent` can be used as an `int` everywhere. After a calculation it is a plain `int` again, because `percent + 1` can be more than 100. To keep it as a `Percent`, write `try Percent.from(percent + 1)`.

## Names from other languages

`int`, `float` and `bool` are the same as in many languages. `text`, `str`, `boolean`, `number`, `void`, `array` and `any`
are not types here:

```js
fn hello(): text { return "Hi" }
```

```error
Error: `text` is not a type
  in hello.an, line 1, column 13

    1 | fn hello(): text { return "Hi" }
      |             ^^^^

  Help: Write: string
```

`text(...)` does exist, but it is a part of a [page](pages.md) and not a type.

There is no type for "anything". `json` can only stand as the result of an [`api`](api.md#free-json). For JSON that you do not know, see
[`json.read`](json.md#json-that-you-do-not-know-jsonread).

Other types have their own page: a moment such as a date is [`time`](time.md), and raw data such as a picture is [`bytes`](bytes.md).
