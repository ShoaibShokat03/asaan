# Functions: write it once, use it often

A function is a piece of code with a name. You write it one time, and call it as often as you like.

## Your first function

```js
fn line() {
  print("--------------------")
}

line()
print("Asaan Tea Shop")
line()
```

```output
--------------------
Asaan Tea Shop
--------------------
```

`fn line()` makes the function. Nothing happens yet. `line()` runs it.

## Give it values

```js
fn greet(name: string, table: int) {
  print("Welcome {name}, your table is number {table}")
}

greet("Ali", 4)
greet("Sara", 7)
```

```output
Welcome Ali, your table is number 4
Welcome Sara, your table is number 7
```

For each input, write its name and its type.

## Get a value back: `return`

```js
fn area(width: float, length: float): float {
  return width * length
}

let room = area(4, 5.5)
print(room)
print(area(2, 3) + room)
```

```output
22
28
```

- The type after the last `:` says what comes back.
- `return` gives it, and ends the function at once.

`print` shows something to people. `return` gives a value to the program. Beginners often mix them up: a function that only prints cannot be used to calculate.

## Leave early

```js
fn canDrive(age: int, hasLicence: bool): bool {
  if age < 18 { return false }
  return hasLicence
}
print(canDrive(16, true))
print(canDrive(30, true))
```

```output
false
true
```

## Inputs with a ready value

```js
fn price(amount: decimal, discount: decimal = 0, gift: bool = false): decimal {
  let less = amount - amount * discount / 100
  return if gift { less + 50 } else { less }
}

print(price(1000))
print(price(1000, 10))
print(price(1000, gift: true))
```

```output
1000
900
1050
```

When you leave an input out, it gets its ready value. `gift: true` names the input, so you can jump over `discount`.

## A function sees only what you give it

```js
let shop = "Asaan Tea Shop"
fn title() { print(shop) }
title()
```

```error
Error: `shop` does not exist here
  in hello.an, line 2, column 20

    2 | fn title() { print(shop) }
      |                    ^^^^

  Help: It is made outside all functions. Give it to this function as an input, or, if it never changes, make it with `const` instead of `let`.
```

This is good. When you look at a function, you see everything that it needs. Give the value as an input, or make it a `const`.

## Two results at once

```js
fn split(total: int, people: int): (int, int) {
  return (div(total, people), total % people)
}
let (each, left) = split(1000, 3)
print("{each} for each, {left} is left")
```

```output
333 for each, 1 is left
```

## Real example: the salary of a worker

Without functions this would be one long piece of code. With them, each small question has its own name, and the main part reads like a sentence:

```js
const hoursPerMonth = 176

fn overtimePay(hourPay: decimal, hours: int): decimal {
  let more = hours - hoursPerMonth
  return if more > 0 { hourPay * decimal(more) * 1.5 } else { 0 }
}

// Up to 50,000 there is no tax. Above it, 5% of the part above.
fn tax(amount: decimal): decimal {
  if amount <= 50000 { return 0 }
  return math.round((amount - 50000) * 5 / 100, 2)
}

fn showSlip(name: string, hourPay: decimal, hours: int, advance: decimal = 0) {
  let normal = hourPay * decimal(math.min(hours, hoursPerMonth))
  let extra = overtimePay(hourPay, hours)
  let minus = tax(normal + extra)
  print("{name}: {normal} + overtime {extra} - tax {minus} - advance {advance} = {normal + extra - minus - advance}")
}

showSlip("Ali", 300, 180)
showSlip("Sara", 420, 160, advance: 5000)
showSlip("Zain", 250, 176)
```

```output
Ali: 52800 + overtime 1800 - tax 230 - advance 0 = 54370
Sara: 67200 + overtime 0 - tax 860 - advance 5000 = 61340
Zain: 44000 + overtime 0 - tax 0 - advance 0 = 44000
```

When the tax changes next year, you change one function.

## Common mistakes

| You wrote | Write this |
|---|---|
| `fn area(a, b)` | `fn area(a: float, b: float): float` |
| `line` alone | `line()` |
| `print` where a value is needed | `return` |
| `function`, `def`, `func` | `fn` |

## Try it yourself

Write a function that says if a year is a leap year: it can be divided by 4, but not by 100, unless also by 400. One answer:

```js
fn isLeap(year: int): bool {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0
}
for year in [2024, 2026, 1900, 2000] { print("{year}: {isLeap(year)}") }
```

```output
2024: true
2026: false
1900: false
2000: true
```

**Next:** [Lists](learn-lists.md). More about this: [Functions](../guide/functions.md)
