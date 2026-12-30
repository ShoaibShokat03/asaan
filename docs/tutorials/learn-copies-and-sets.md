# Copies, sets, and one of several types

Four small tools that make your code shorter.

## A copy with a change: `with`

```js
class Settings {
  color: string
  size: int
  dark: bool = false
}

let normal = Settings("green", 16)
let night = normal with { dark: true }
let large = night with { size: 22 }
print("{normal.dark} {night.dark}")
print("{large.color} {large.size} {large.dark}")
```

```output
false true
green 22 true
```

The old object stays as it was. So nobody else who uses it is surprised.

## Lists and maps together: `...`

```js
let morning = ["tea", "bread"]
let evening = ["rice"]
print([...morning, "fruit", ...evening])

let usual = {"tea": 50, "coffee": 120}
let holiday = {...usual, "coffee": 90}
print(holiday)
```

```output
["tea", "bread", "fruit", "rice"]
{"tea": 50, "coffee": 90}
```

In a map, the last one wins.

## Take an object apart

```js
class User {
  name: string
  city: string
  age: int
}
let { name, city } = User("Ali", "Lahore", 30)
print("{name} from {city}")
```

```output
Ali from Lahore
```

## Each value only once: `Set`

```js
var tags = Set(["new", "sale", "new"])
print(tags.length)
tags.add("hot")
tags.add("hot")
print(tags.has("hot"))
for tag in tags { print(tag) }
```

```output
2
true
new
sale
hot
```

A list looks at every item to find one. A set finds it at once, also with a million values.

## A number or a text: `int | string`

```js
fn show(id: int | string): string {
  return match id {
    int => "customer number {id}"
    string => "customer code {id.upper()}"
  }
}
print(show(42))
print(show("vip-7"))
```

```output
customer number 42
customer code VIP-7
```

In each line of the `match`, Asaan knows which type it is.

## Real example: who came to the course?

A school has two lists: who paid, and who was in the room each day. Who came without paying? Who paid and never came?

```js
let paid = ["Ali", "Sara", "Zain", "Hina"]
let monday = ["Ali", "Sara", "Omar", "Ali"]
let tuesday = ["Sara", "Omar", "Zain"]

let came = Set([...monday, ...tuesday])
let hasPaid = Set(paid)

print("Different people: {came.length}")
var notPaid: [string] = []
for name in came { if !hasPaid.has(name) { notPaid.add(name) } }
print("Came without paying: {notPaid.join(", ")}")
print("Paid, but never came: {paid.filter((name) => !came.has(name)).join(", ")}")

let inMonday = Set(monday)
let always = tuesday.filter((name) => inMonday.has(name))
print("On both days: {always.join(", ")}")
```

```output
Different people: 4
Came without paying: Omar
Paid, but never came: Hina
On both days: Sara, Omar
```

Ali is in the list of Monday two times. The set counts them once.

## Try it yourself

Which letters are in both words, `"mango"` and `"orange"`? One answer:

```js
let first = Set("mango".split(""))
print("orange".split("").filter((letter) => first.has(letter)))
```

```output
["o", "a", "n", "g"]
```

**Next:** [Your own functions on text and numbers](learn-own-methods.md). More about this: [Copies](../guide/copies.md), [Sets](../guide/sets.md), [One of several types](../guide/one-of-several.md)
