# JSON: save and send whole objects

JSON is a way to write data as text. Nearly every program and website understands it. You use it to save your objects in a file, and to talk with other programs.

## From an object to text, and back

```js
class User {
  name: string
  age: int
  cities: [string] = []
}

let ali = User("Ali", 30, ["Lahore", "Multan"])
let text = json.text(ali)
print(text)

let again = try json.parse<User>(text)
print("{again.name} knows {again.cities.length} cities")
```

```output
{"name":"Ali","age":30,"cities":["Lahore","Multan"]}
Ali knows 2 cities
```

`json.parse<User>` says which type you want back. For a list, write `json.parse<[User]>(text)`.

## It is checked

JSON from outside can be wrong. Asaan looks at every field:

```js
class User {
  name: string
  age: int
}

let texts = [
  "\{\"name\": \"Ali\", \"age\": 30}",
  "\{\"name\": \"Sara\"}",
  "\{\"name\": \"Zain\", \"age\": \"ten\"}",
  "hello",
]
for text in texts {
  let user = json.parse<User>(text) catch err {
    print("Wrong: {err.message}")
    continue
  }
  print("Good: {user.name}")
}
```

```output
Good: Ali
Wrong: `age` is missing
Wrong: `age` must be a whole number, but it is text
Wrong: The JSON is not correct in line 1, column 1: Expected a value here: text in double quotes, a number, true, false, null, [ or {
```

In your code, `{` in a text is written as `\{`. JSON that comes from a file or the internet looks normal.

## New fields later

Your program grows. Give a new field a ready value, and old files can still be read:

```js
class User {
  name: string
  points: int = 0
  email: string? = null
}
let old = try json.parse<User>("\{\"name\": \"Ali\"}")
print("{old.name} has {old.points} points, email: {old.email ?? "unknown"}")
```

```output
Ali has 0 points, email: unknown
```

## Real example: a phone book that stays

The whole phone book is one list. After each change it is saved. At the start it is read again:

```js file phonebook.an
const place = "phonebook.json"

class Contact {
  name: string
  phone: string
  tags: [string] = []
}

async fn load(): [Contact] fails {
  if !(await file.exists(place)) { return [] }
  return try json.parse<[Contact]>(try await file.read(place))
}

async fn save(contacts: [Contact]) fails {
  try await file.write(place, json.text(contacts))
}

async fn add(name: string, phone: string, ...tags: string) fails {
  var contacts = try await load()
  if contacts.any((contact) => contact.phone == phone) { fail "{phone} is already there" }
  contacts.add(Contact(name, phone, tags))
  try await save(contacts)
}

async fn find(word: string): [Contact] fails {
  let small = word.lower()
  return (try await load()).filter((contact) => contact.name.lower().contains(small) || contact.tags.contains(small))
}

try await add("Ali Raza", "0300-111", "work")
try await add("Sara Khan", "0321-222", "family", "work")
await add("Ali again", "0300-111") catch err { print("Not saved: {err.message}") }

for contact in try await find("work") { print("{contact.name}: {contact.phone}") }
print(try await file.read(place))
```

```output
Not saved: 0300-111 is already there
Ali Raza: 0300-111
Sara Khan: 0321-222
[{"name":"Ali Raza","phone":"0300-111","tags":["work"]},{"name":"Sara Khan","phone":"0321-222","tags":["family","work"]}]
```

Notice that `load` passes an error on with `try`. If the file is broken, the program stops. It must **not** begin with an empty list then, because the next `save` would write over the old phone book.

For a few hundred entries a JSON file is good. For more, or for many people at once, use a [database](../guide/database.md).

## Common mistakes

| You wrote | Write this |
|---|---|
| `json.parse(text)` | `json.parse<User>(text)` |
| `JSON.stringify(user)` | `json.text(user)` |
| `price: float` for money | `price: decimal`. In JSON it becomes a text, so it stays exact |

## Try it yourself

Make a map with three prices, change it to JSON, and read it back. One answer:

```js
let text = json.text({"tea": 50, "milk": 210, "rice": 320})
print(text)
let prices = try json.parse<{string: int}>(text)
print(prices["milk"] ?? 0)
```

```output
{"tea":50,"milk":210,"rice":320}
210
```

**Next:** [Dates and time](learn-dates.md). More about this: [JSON](../guide/json.md)
