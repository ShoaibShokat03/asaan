# Copies, and taking values apart

## A copy with a change: `with`

Often you want the same object with one other value. `with` makes a new object. The old one stays as it is.

```js check
class User {
  name: string
  age: int
}

let user = User("Ali", 30)
let older = user with { age: 31 }
print("{user.age} and {older.age}")
```

This prints `30 and 31`. You can change more than one field: `user with { name: "Sara", age: 25 }`.

## Putting lists and maps together: `...`

`...` puts all values of a list in a new list:

```js check
let first = [1, 2]
let second = [3, 4]
let all = [...first, ...second]
let more = [0, ...first, 9]
print(all)
print(more)
```

With maps too. When a key is there twice, the last one counts:

```js check
let prices = { "pen": 20, "book": 300 }
let sale = { ...prices, "book": 250 }
print(sale)
```

## Taking an object apart

`let { }` takes fields out of an object, and gives each one a name:

```js check
class User {
  name: string
  age: int
}

let user = User("Ali", 30)
let { name, age } = user
print("{name} is {age}")
```

- The names are the names of the fields. Take only the ones that you need.
- It works for objects of a class. For a map, write `map["key"]`.
- With `( )` it takes the results of a function apart: `let (low, high) = minMax(list)`. See
  [Several values at once](return-types.md#several-values-at-once).
