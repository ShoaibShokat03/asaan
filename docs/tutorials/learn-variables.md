# Variables: a name for a value

A program must remember things: a name, a price, how many. You give the value a name, and use the name later. That is a variable.

## `let`: a value that stays

```js
let name = "Ali"
let city = "Lahore"
print(name)
print("{name} lives in {city}")
```

```output
Ali
Ali lives in Lahore
```

- `let name = "Ali"` makes the name and puts a value in it.
- `{name}` puts the value inside a text.
- `name` without quotes is the variable. `"name"` with quotes is only a word.

## `var`: a value that can change

```js
var visitors = 10
print(visitors)
visitors = 12
visitors += 3
visitors++
print(visitors)
```

```output
10
16
```

| You write | It does |
|---|---|
| `visitors = 12` | puts in a new value |
| `visitors += 3` | adds 3. There are also `-=`, `*=` and `/=` |
| `visitors++` | adds 1. `visitors--` takes 1 away |

## A `let` cannot change

```js
let price = 50
price = 60
print(price)
```

```error
Error: `price` cannot change
  in hello.an, line 2, column 1

    2 | price = 60
      | ^^^^^

  Help: Use `var` instead of `let` on line 1.
```

This is a help, not a punishment. Use `let` first. Take `var` only when the value must change. Then nobody changes a value by accident.

## `const`: one value for the whole file

Functions do not see a `let` that is outside them. A `const` is seen everywhere in the file. Use it for a fixed value, such as a tax:

```js
const shop = "Asaan Tea Shop"
const seats = 24

fn welcome() { print("Welcome to {shop}. We have {seats} seats.") }
welcome()
```

```output
Welcome to Asaan Tea Shop. We have 24 seats.
```

You learn `fn` in the lesson about [functions](learn-functions.md).

## Good names

| Good | Not so good | Not possible |
|---|---|---|
| `totalPrice` | `x` | `total price` |
| `customerName` | `cn` | `2ndName` |
| `isOpen` | `flag` | `class` |

Begin with a small letter, and write each next word with a big one.

## Real example: the electricity bill

The meter shows a number each month. The bill is the difference, times the price of one unit:

```js
const pricePerUnit = 42
const meterRent = 150

let customer = "Ali Raza"
let lastMonth = 18240
let thisMonth = 18395

let units = thisMonth - lastMonth
var bill = units * pricePerUnit
print("{customer} used {units} units")
print("Electricity:  {bill}")

bill += meterRent
print("Meter rent:   {meterRent}")
print("To pay:       {bill}")
```

```output
Ali Raza used 155 units
Electricity:  6510
Meter rent:   150
To pay:       6660
```

Next month you change only two numbers. All other lines stay as they are. That is why we use variables.

## Common mistakes

| You wrote | Write this |
|---|---|
| `name = "Ali"` for a new name | `let name = "Ali"` |
| `let total` without a value | `var total = 0` |
| `print("name")` | `print(name)` |
| `Name` and `name` for the same thing | They are two names. Use one |

## Try it yourself

A bus has 40 seats. 28 people get in, and then 5 get out. Show how many seats are free. One answer:

```js
const seats = 40
var people = 28
people -= 5
print("Free seats: {seats - people}")
```

```output
Free seats: 17
```

**Next:** [Types](learn-types.md). More about this: [Names and values](../guide/names.md)
