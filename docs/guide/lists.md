# Lists

A list holds many values of one type, in order.

```js
let fruits = ["apple", "mango", "banana"]
print(fruits[0])
print(fruits.length)
```

```output
apple
3
```

**The first item is number 0.** So the last one is number `length - 1`.

The type of a list is written with `[ ]` around the type of its items: `[string]`, `[int]`, `[Product]`.

## An empty list

An empty list does not show what it will hold, so write the type:

```js
var names: [string] = []
names.add("Ali")
print(names)
```

```output
["Ali"]
```

## Change a list

A list can only change when its name is a `var`.

```js
var fruits = ["apple", "mango"]
fruits.add("banana")
fruits[0] = "orange"
fruits.remove(1)
print(fruits)
```

```output
["orange", "banana"]
```

`remove` takes the **position**, not the item. To remove an item by its value, keep all others:

```js
var fruits = ["apple", "mango", "apple"]
fruits = fruits.filter((fruit) => fruit != "apple")
print(fruits)
```

```output
["mango"]
```

## Everything a list can do

| Write | Does |
|---|---|
| `list[0]` | gives the item. Stops the program when there is no such position |
| `list.get(0)` | gives the item, or `null` when there is no such position |
| `list[0] = x` | changes an item that is already there |
| `list.length` | the number of items |
| `list.add(x)` | adds at the end |
| `list.remove(0)` | removes the item at this position |
| `list.contains(x)` | is `x` in the list? |
| `list.map((x) => ...)` | a new list, with each item changed |
| `list.filter((x) => ...)` | a new list, with only the items you want |
| `list.sort()` | a new list, in order |
| `list.join(", ")` | one text from a list of text |

There are more, such as `find`, `slice`, `reverse`, `sum`, `any` and `groupBy`. See [Ready functions](ready-functions.md#lists).

`add`, `remove` and `list[0] = x` change the list. All others leave it as it is.

## A position that does not exist

```js
let fruits = ["apple"]
print(fruits[5])
```

```error
Error: Position 5 is not in this list. Its positions are 0 to 0
  in hello.an, line 2
```

Use `get` when you are not sure:

```js
let fruits = ["apple"]
print(fruits.get(5) ?? "nothing there")
```

```output
nothing there
```

A position below 0 does not count from the end, as it does in some languages. The last item is `list[list.length - 1]`.

## Go through a list

```js
let fruits = ["apple", "mango"]
for fruit in fruits { print(fruit) }
for i, fruit in fruits { print("{i + 1}. {fruit}") }
```

```output
apple
mango
1. apple
2. mango
```

## Change or choose items

```js
let prices = [5, 20, 12]
let double = prices.map((price) => price * 2)
let high = prices.filter((price) => price > 10)
print("{double} {high}")
print(prices.map((price) => "Rs {price}").join(", "))
```

```output
[10, 40, 24] [20, 12]
Rs 5, Rs 20, Rs 12
```

The function that you give to `map`, `filter` or `sort` cannot fail and cannot wait. For such work, use a loop.

## Put a list in order

```js
class Person {
  name: string
  age: int
}

let people = [Person("Sara", 25), Person("Ali", 30), Person("Zain", 19)]
print(people.sort((person) => person.name).map((person) => person.name))
print(people.sort((person) => -person.age).map((person) => person.name))
print([3, 1, 2].sort())
```

```output
["Ali", "Sara", "Zain"]
["Ali", "Sara", "Zain"]
[1, 2, 3]
```

The function says what to sort by. It must give a number or text. A minus sign turns the order of numbers around, and
`descending: true` turns every order around: `people.sort((person) => person.name, descending: true)`.

`sort` gives a **new** list. Save it: `names = names.sort()`. In text, big letters come before small ones. To avoid that, sort
by `name.lower()`.

## A list is a copy

```js
var a = [1, 2]
var b = a
b.add(3)
print("{a} {b}")
print([1, 2] == [1, 2])
```

```output
[1, 2] [1, 2, 3]
true
```

The objects inside a list are not copied. See [Classes](classes.md#objects-are-shared).

## A part of a list, and lists together

```js check
let items = ["a", "b", "c", "d", "e"]
let part = items[1..3]
let all = [...part, "z"]
print(part)
print(all)
```

- `items[1..3]` has the positions 1, 2 **and** 3, as in a loop: `["b", "c", "d"]`.
- `...` puts all items of a list in a new one. More about this is on the page [Copies](copies.md).
- To keep each value only once, use a [set](sets.md).

## Lists in lists

```js
let rows = [[1, 2], [3, 4]]
print(rows[1][0])
```

```output
3
```

## Common mistakes

```js
let fruits = ["apple"]
fruits.add("mango")
```

```error
Error: `fruits` cannot change
  in hello.an, line 2, column 1

    2 | fruits.add("mango")
      | ^^^^^^

  Help: Use `var` instead of `let` on line 1.
```

| You wrote | Write this |
|---|---|
| `list.push(x)`, `$list[] = x` | `list.add(x)` |
| `count(list)`, `list.length()` | `list.length` |
| `[1, "two"]` | One type in each list. For different things, make a [class](classes.md) |
| `a + b` for two lists | `for x in b { a.add(x) }` |
| `list[list.length] = x` | `list.add(x)` |

## Lists of small numbers

**This needs the next version of Asaan, after 0.9.2.**

A normal number needs 8 bytes. For millions of small numbers, say how large they are:

```js
var shades: [uint8] = [0, 128, 255]
shades.add(7)
print(shades)
print(shades.sum())
```

```output
[0, 128, 255, 7]
390
```

`[uint8]` holds 0 to 255 and needs one byte for each. There are also `[int8]`, `[int16]`, `[uint16]`, `[int32]`, `[uint32]` and `[float32]`. All functions of lists work as always.
