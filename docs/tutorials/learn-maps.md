# Maps: find a value by its name

In a list you find a value by its position. In a map you find it by a **key**, as you find a number in a phone book by the name. PHP calls it an array with keys, Python a dictionary.

## Make one and read it

```js
let prices = {"tea": 50, "coffee": 120, "samosa": 40}
print(prices["tea"] ?? 0)
print(prices["pizza"] ?? 0)
print(prices.length)
```

```output
50
0
3
```

The key can be missing, so you say what to take then: `?? 0`.

## Change it

```js
var stock = {"pen": 10}
stock["book"] = 4
stock["pen"] = 9
stock.remove("book")
print(stock)
print(stock.has("book"))
```

```output
{"pen": 9}
false
```

An empty map needs its type: `var stock: {string: int} = {}`. That is: text keys, and numbers as values.

## Go through it

```js
let ages = {"Sara": 25, "Ali": 30}
for name, age in ages { print("{name} is {age}") }
print(ages.keys())
print(ages.values().sum())
```

```output
Sara is 25
Ali is 30
["Sara", "Ali"]
55
```

## Count things

This is what maps are used for most:

```js
let votes = ["blue", "red", "blue", "green", "blue", "red"]
var counts: {string: int} = {}
for color in votes {
  counts[color] = (counts[color] ?? 0) + 1
}
print(counts)
```

```output
{"blue": 3, "red": 2, "green": 1}
```

`(counts[color] ?? 0) + 1` means: take the old count, or 0 when it is the first, and add 1.

## Real example: the cash desk

The shop has its prices and its stock in two maps. The customer brings a basket. The program checks each thing, takes it out of the stock, and makes the bill:

```js
let prices: {string: decimal} = {"tea": 349.50, "sugar": 145, "milk": 210, "rice": 320}
var stock = {"tea": 5, "sugar": 1, "milk": 0, "rice": 20}
let basket = {"tea": 2, "sugar": 3, "milk": 1, "bread": 1, "rice": 5}

var total: decimal = 0
for name, wanted in basket {
  let price = prices[name]
  if price == null {
    print("{name}: we do not sell this")
    continue
  }
  let left = stock[name] ?? 0
  let count = math.min(wanted, left)
  if count == 0 {
    print("{name}: sold out")
    continue
  }
  if count < wanted { print("{name}: only {count} left, not {wanted}") }
  let sum = price * decimal(count)
  stock[name] = left - count
  total += sum
  print("{name}: {count} x {price} = {sum}")
}
print("Total: {total.money("Rs ")}")

let empty = stock.keys().filter((name) => (stock[name] ?? 0) == 0)
print("Order again: {empty.join(", ")}")
```

```output
tea: 2 x 349.5 = 699
sugar: only 1 left, not 3
sugar: 1 x 145 = 145
milk: sold out
bread: we do not sell this
rice: 5 x 320 = 1600
Total: Rs 2,444.00
Order again: sugar, milk
```

## List, map or class?

| Use | When |
|---|---|
| [list](learn-lists.md) | the order counts: a queue, the lines of a bill |
| map | you look for things by a name: prices, words, counts |
| [class](learn-classes.md) | one thing with fixed parts: a user with a name and an email |

## Common mistakes

| You wrote | Write this |
|---|---|
| `prices.tea` | `prices["tea"]` |
| `prices["tea"] + 1` | `(prices["tea"] ?? 0) + 1` |
| `{tea: 50}` | `{"tea": 50}` |
| `for name in prices` | `for name, price in prices` |

## Try it yourself

Count how often each letter is in `"banana"`. One answer:

```js
var counts: {string: int} = {}
for letter in "banana".split("") { counts[letter] = (counts[letter] ?? 0) + 1 }
print(counts)
```

```output
{"b": 1, "a": 3, "n": 2}
```

**Next:** [Null: nothing there](learn-null.md). More about this: [Maps](../guide/maps.md)
