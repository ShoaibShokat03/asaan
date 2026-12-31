# JSON

JSON is a way to write data as text. Most programs and websites understand it, so it is used to save data and to send it.

```js
class Settings {
  name: string
  var visits: int = 0
}

let text = json.text(Settings(name: "Ali", visits: 3))
print(text)

let settings = try json.parse<Settings>(text)
print(settings.name)
```

```output
{"name":"Ali","visits":3}
Ali
```

| Write | Does |
|---|---|
| `json.text(value)` | makes JSON text from a value. It cannot fail |
| `try json.parse<Type>(text)` | reads JSON text, and gives a value of this type |

`< >` holds the type that you want back. It can be a class, a list, a map or any other value: `json.parse<[Product]>(text)`.

## The short way: `json(value)`

```js
class Product {
  name: string
  price: decimal
}

let text = json(Product("Pen", 2.50))
let product = json<Product>(text)
print(product.name)

let ids = json<[int]>("wrong", [])
print(ids.length)
```

```output
Pen
0
```

`json<Type>(text)` needs no `try`: a wrong text stops the program with a message. Give a second value, or use `try json.parse<Type>(text)`, for text from outside.

## What each type becomes

| Asaan | JSON |
|---|---|
| `string`, `int`, `float`, `bool` | text, number, number, `true` or `false` |
| `decimal` | **text**, such as `"2.5"`, so that it stays exact |
| `null` | `null` |
| a list | `[1,2]` |
| a map | `{"a":1}` |
| a class | an object with its fields, without the private ones |
| an enum | see [below](#enums) |

```js
class Product {
  name: string
  price: decimal
  tags: [string] = []
  note: string? = null
  private cost: int = 5
}

print(json.text([Product("Pen", 2.50, ["blue"])]))
print(json.text({ "a": true }))
```

```output
[{"name":"Pen","price":"2.5","tags":["blue"],"note":null}]
{"a":true}
```

A function, `html` and an interface cannot become JSON.

## Reading is checked

JSON from outside can be wrong. `json.parse` checks every field, and tells you what is wrong and where:

```js
class Product {
  name: string
  price: decimal
}

let texts = [
  "\{\"name\": \"Pen\", \"price\": 2.5}",
  "\{\"name\": \"Pen\", \"price\": \"2.5\", \"color\": \"red\"}",
  "\{\"name\": \"Pen\"}",
  "\{\"name\": 5, \"price\": 1}",
  "not json",
]
for text in texts {
  let product = json.parse<Product>(text) catch err {
    print(err.message)
    continue
  }
  print("{product.name} {product.price}")
}
```

```output
Pen 2.5
Pen 2.5
`price` is missing
`name` must be text, but it is a whole number
The JSON is not correct in line 1, column 1: Expected a value here: text in double quotes, a number, true, false, null, [ or {
```

- A field with a default, or with a type with `?`, may be missing.
- Fields that your class does not have are skipped.
- A `decimal` can be read from a number and from text.
- A private field cannot be read from JSON. It gets its default, so it must have one.

`{` in text is written as `\{`. JSON that you write by hand in your code is hard to read, so use `json.text` when you can.

`json.parse` also reads very large texts, of more than 16 MB. What a visitor or another website sends stays limited.

## Enums

```js
enum Payment {
  cash
  card(last4: string)
}
print(json.text(Payment.cash))
print(json.text(Payment.card("4242")))
let back = try json.parse<Payment>("\"cash\"")
print(back)
```

```output
"cash"
{"card":{"last4":"4242"}}
cash
```

## Save a list of objects

```js
class Task {
  title: string
  var done: bool = false
}

async fn load(): [Task] fails {
  if !(await file.exists("tasks.json")) { return [] }
  return try json.parse<[Task]>(try await file.read("tasks.json"))
}

async fn save(tasks: [Task]) fails {
  try await file.write("tasks.json", json.text(tasks))
}

var tasks = try await load()
tasks.add(Task("Buy milk"))
tasks[0].done = true
try await save(tasks)

for task in try await load() { print("{task.title}: {task.done}") }
```

```output
Buy milk: true
```

## JSON that you do not know: `json.read`

Most of the time you know the fields, and make a class. When you do not, `json.read` gives a value of the type `Json`. You look into it step by step:

```js check
let text = "\{\"user\": \{\"name\": \"Ali\", \"age\": 30}}"
let data = try json.read(text)
print(data["user"]["name"].text ?? "none")
print(data["user"]["city"].text ?? "none")
```

This prints `Ali` and `none`. A part that is not there does not stop the program.

| Write | Gives |
|---|---|
| `data["name"]` | the part with this name |
| `.text`, `.int`, `.float`, `.decimal`, `.bool` | the value, or `null` when it is something else |
| `.list` | the items |
| `.keys` | the names |

A class is still better when you can make one: then Asaan finds a wrong name for you. When you only need a part of the fields, make a class with only those fields.

An `api` does all this for you: it sends its result as JSON. See [Api](api.md).
