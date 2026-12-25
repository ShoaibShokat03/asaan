# Numbers and decimal

There are three number types:

| Type | For | Limits |
|---|---|---|
| `int` | whole numbers: counts, ages, ids | -9223372036854775808 to 9223372036854775807 |
| `decimal` | exact numbers: **money** | about 26 digits before the point, 12 after it |
| `float` | measurements and science | very big and very small, but not exact |

```js
let count = 3
let price: decimal = 19.99
let size = 1.75
print("{count} {price} {size}")
```

```output
3 19.99 1.75
```

A number with a point is a `float`, unless you write `decimal`. A whole number in your code fits any number type:
`let price: decimal = 20`.

In a long number you can put `_` to read it better. It changes nothing:

```js check
let big = 1_000_000
print(big)
```

## Money is always `decimal`

A `float` keeps numbers in a fast way that is not exact. Small mistakes grow when you add many of them.

```js
print(0.1 + 0.2)
let a: decimal = 0.1
let b: decimal = 0.2
print(a + b)
```

```output
0.30000000000000004
0.3
```

## Calculating

| Sign | Meaning |
|---|---|
| `+` `-` `*` | plus, minus, times |
| `/` | divide. Two `int` give a `float` |
| `div(a, b)` | divide whole numbers, and drop the rest |
| `a % b` | what is left over after `div` |

```js
print(7 / 2)
print(div(7, 2))
print(7 % 2)
print(div(-7, 2))
print(-7 % 2)
print(2 + 3 * 4)
print((2 + 3) * 4)
```

```output
3.5
3
1
-3
-1
14
20
```

`*`, `/` and `%` go before `+` and `-`, as in school. Use `( )` when you want another order.

`count++` adds 1, and `count--` takes 1 away. They stand on a line of their own, and are not values.

## Two types do not mix

```js
let price: decimal = 5
let count = 3
print(price * count)
```

```error
Error: `*` needs both sides to have the same type, but they are `decimal` and `int`
  in hello.an, line 3, column 7

    3 | print(price * count)
      |       ^^^^^^^^^^^^^

  Help: Convert one side: decimal(count)
```

Change one of them. For money, make the other one `decimal`:

```js
let price: decimal = 5
let count = 3
print(price * decimal(count))
let people = 3
print(price / decimal(people))
```

```output
15
1.666666666667
```

| Write | Gives |
|---|---|
| `int(9.7)` | `9`. The part after the point is dropped, not rounded |
| `float(3)` | the same number as `float` |
| `decimal(3)` | the same number as `decimal` |

## Rounding to cents

`math.round` takes the number, and how many digits you want after the point:

```js
let price: decimal = 19.987
print(math.round(price, 2))
let other: decimal = 2.344
print(math.round(other, 2))
```

```output
19.99
2.34
```

## How numbers are shown

Zeros at the end are not shown: `2.50` is shown as `2.5`. For a price, choose how it looks:

```js
let price: decimal = 1234.5
print(price.money("Rs "))
print(price.toFixed(2))
print(price.format(2))
```

```output
Rs 1,234.50
1234.50
1,234.50
```

These give text, and not a number. More of them are in [Ready functions](ready-functions.md#numbers).

## Reading a number from text

```js
print(int.parse("42") catch 0)
print(decimal.parse("2.50") catch 0)
print(int.parse("4 apples") catch 0)
```

```output
42
2.5
0
```

`int.parse("1.5")` is an error too, because it is not a whole number.

## A wrong result stops the program

Asaan never gives a wrong number in silence. A result that does not fit, and a division by zero, stop the program with a
message. In a website only that one visit stops, and the website goes on.

```js
let people = 0
print(100 / people)
```

```error
Error: Cannot divide by zero
  in hello.an, line 2
```

Check first:

```js
let people = 0
if people == 0 { print("Nobody is here") } else { print(100 / people) }
```

```output
Nobody is here
```

## Common mistakes

| You wrote | Write this |
|---|---|
| `1,000` | `1000` or `1_000` |
| `let price = 9.99` for money | `let price: decimal = 9.99` |
| `7 / 2` when you want `3` | `div(7, 2)` |
| `"5" + 1` | `(int.parse("5") catch 0) + 1` |

Square roots, random numbers and others are in [Ready functions](ready-functions.md).
