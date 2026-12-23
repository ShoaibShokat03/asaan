# Maps

A map finds a value by its **key**, as a phone book finds a number by a name. PHP calls this an array with keys, and
JavaScript has objects and `Map` for it.

```js
var ages = { "Ali": 30, "Sara": 25 }
ages["Omar"] = 41
print(ages["Sara"] ?? 0)
```

```output
25
```

The type is `{string: int}`: first the type of the keys, then the type of the values.

## Reading gives a value or `null`

A key can be missing. So `ages["Zain"]` has the type `int?`, and you must say what happens then:

```js
let ages = { "Ali": 30 }
print(ages["Zain"] ?? 0)

let age = ages["Ali"]
if age != null {
  print("Ali is {age}")
}
```

```output
0
Ali is 30
```

## Everything a map can do

| Write | Does |
|---|---|
| `map["key"]` or `map.get("key")` | gives the value, or `null` |
| `map["key"] = x` or `map.set("key", x)` | adds the key, or changes its value |
| `map.has("key")` | is this key there? |
| `map.remove("key")` | removes it. A missing key is no error |
| `map.length` | how many keys |
| `map.keys()` | a list of all keys |

Changing a map needs a `var`, as with lists.

## An empty map

```js
var stock: {string: int} = {}
stock["pen"] = 5
print(stock)
print(stock.has("book"))
print(stock.keys())
```

```output
{"pen": 5}
false
["pen"]
```

## Go through a map

A loop over a map needs two names. Keys come in the order in which they were added.

```js
let ages = { "Sara": 25, "Ali": 30 }
for name, age in ages { print("{name}: {age}") }
for name in ages.keys().sort() { print(name) }
```

```output
Sara: 25
Ali: 30
Ali
Sara
```

## Counting

The key may not be there yet, so `+=` is not possible. Say with what the count starts:

```js
var counts: {string: int} = {}
for word in "red blue red".split(" ") {
  counts[word] = (counts[word] ?? 0) + 1
}
print(counts)
```

```output
{"red": 2, "blue": 1}
```

## A list for each key

A value that comes out of a map is a copy. Change it, and put it back:

```js
var groups: {string: [string]} = {}
var fruits = groups["fruit"] ?? []
fruits.add("mango")
groups["fruit"] = fruits
print(groups)
```

```output
{"fruit": ["mango"]}
```

## Keys

Keys can be `string`, `int`, `bool`, or an [enum](enums.md) without data. All keys have one type, and all values have one
type. Text keys need quotes:

```js
let user = { name: "Ali" }
```

```error
Error: `name` does not exist here
  in hello.an, line 1, column 14

    1 | let user = { name: "Ali" }
      |              ^^^^

  Help: A map with text keys looks like: { "name": ... }. For something with fixed fields, make a `class`.
```

## Map or class?

- **Map:** you do not know the keys when you write the program, such as words in a text.
- **[Class](classes.md):** the fields are fixed, such as a user with a name and an email. Then Asaan can check every
  name, and each field can have its own type.

## Common mistakes

| You wrote | Write this |
|---|---|
| `ages.Ali` | `ages["Ali"]` |
| `ages["Ali"] + 1` | `(ages["Ali"] ?? 0) + 1` |
| `["a" => 1]` | `{ "a": 1 }` |
| `{ "name": "Ali", "age": 30 }` | A class, because the values have two types |
| `for name in ages` | `for name, age in ages` |
