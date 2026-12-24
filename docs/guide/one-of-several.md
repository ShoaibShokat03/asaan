# One of several types: `int | string`

Sometimes a value can be a number or a text. Write both types with `|` between them:

```js
let id: int | string = 5
print("{id}")

fn show(id: int | string): string {
  return match id {
    int => "number {id + 1}"
    string => "text {id.upper()}"
  }
}
print(show(5))
print(show("abc"))
```

```output
5
number 6
text ABC
```

A value goes in by itself. To take it out, first ask which type it has.

## Ask with `match`

`match` has one line for each type. In that line, the name has that type. So `id + 1` works in the line of `int`.

`match` must have a line for every type, and there is no `else`. When you add a type later, Asaan shows you every place that must change.

A line can also give the value a new name, and have a condition:

```js
let answer: int | string = 200
match answer {
  int(code) if code >= 400 => print("a mistake: {code}")
  int(code) => print("fine: {code}")
  string(text) => print(text)
}
```

```output
fine: 200
```

## Ask with `is`

```js
let values: [int | string] = [1, "two", 3]
var total = 0
for value in values {
  if value is int { total += value }
}
print(total)
```

```output
4
```

Inside the `{ }` the name has the type `int`. With only two types, it has the other type in the `else`.

Using it without asking is refused:

```js
let id: int | string = 5
print(id + 1)
```

```error
Error: This can be `int` or `string`, so it cannot be used like this
  in hello.an, line 2, column 7

    2 | print(id + 1)
      |       ^^

  Help: Check it first: if id is int { ... }. Or use `match`, with a line for each type.
```

## With `null`

`int | string | null` can also be nothing. `null` then gets a line of its own in `match`:

```js
fn about(value: int | string | null): string {
  return match value {
    null => "nothing"
    int => "a number"
    string => "a text"
  }
}
print(about(null))
print(about("hi"))
```

```output
nothing
a text
```

You can also ask with `if value != null { }`, as with every [value that can be missing](null.md).

## Lists and your own types

These types can be used: `int`, `float`, `decimal`, `bool`, `string`, [enums](enums.md), [classes](classes.md), and one list.

```js
class Person { name: string }

fn names(from: Person | [string]): string {
  return match from {
    Person => from.name
    [string] => from.join(", ")
  }
}
print(names(Person("Ali")))
print(names(["Sara", "Zain"]))
```

```output
Ali
Sara, Zain
```

Give a long one a name with `type`:

```js
type Id = int | string

class Row { id: Id }
let rows = [Row(1), Row("a-2")]
for row in rows { print("{row.id}") }
```

```output
1
a-2
```

## In JSON and in an `api`

The value is written as it is: `5` or `"abc"`. When JSON is read, Asaan looks at the kind of the value:

```js
class Row { id: int | string }
print(json.text(Row(5)))
let row = try json.parse<Row>("\{\"id\": \"abc\"\}")
print("{row.id}")
```

```output
{"id":5}
abc
```

So the types must look different in JSON. `int | string` is fine. Two classes both look like `{ }`, `int` and `float` are both
numbers, and a `decimal` is a text or a number: these cannot be used in JSON, and Asaan tells you.

## Good to know

- `int | string` and `string | int` are the same type.
- A smaller one goes into a bigger one: `int | string` fits where `int | string | bool` is wanted.
- `==` works: `id == 5` is only true when it holds the number 5.
- It cannot be a column of a [database](database.md) table. Make a field with `?` for each type.
- A map, a set, a `time` or a function cannot be one of the types. Put it in a class. Two lists are not possible either, because an
  empty list would fit both.
- When the values need names, use an [enum that holds data](enums.md#choices-that-carry-data): `cash` and `card(last: string)`.
