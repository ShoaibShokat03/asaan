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

A number can also be written in base 16 with `0x`, or in base 2 with `0b`. It is a normal `int`:

```js
print(0xFF)
print(0b1010)
```

```output
255
10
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

### The short way: `int(text)`

You can also write `int(text)`, `float(text)`, `decimal(text)` and `bool(text)`. A second value is used when the text is wrong, so you need no `catch`:

```js
let age = int("42")
print(age + 1)
print(int("4 apples", 0))
print(decimal("2.50", 0))
print(bool("true"))
print(string(age))
```

```output
43
0
2.5
true
42
```

- Without a second value, a wrong text stops the program with a message. In a website only that one visit stops. `catch` does not see it, so give a second value for text that a person typed.
- A wrong text that is written in the code, like `int("abc")`, is found before the program runs.
- `bool(text)` knows only `true` and `false`. Spaces around the text do not matter.
- `string(value)` is the same as `"{value}"`. [An enum](enums.md#a-choice-from-text) can be made from text too.

**This needs the next version of Asaan, after 0.9.2.** Until then, use `int.parse(text) catch 0`.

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

## Single bits

You only need this for a few things, such as colours, files of other programs, and many yes-or-no answers in one number. It is only for `int`.

| Sign | Meaning |
|---|---|
| `a & b` | the bits that are in both |
| `a \| b` | the bits that are in one of them, or both |
| `a ^ b` | the bits that are in only one of them |
| `~a` | all bits the other way round. `~5` is `-6` |
| `a << 3` | move the bits 3 places to the left |
| `a >> 3` | move them to the right. A number below 0 stays below 0 |

```js
const canRead = 0b001
const canWrite = 0b010

let rights = canRead | canWrite
print(rights)
print(rights & canWrite == 0)
print(rights & ~canWrite)
print(0x336699 >> 8 & 0xFF)
```

```output
3
false
1
102
```

- `rights & canWrite == 0` means `(rights & canWrite) == 0`. In C, PHP and JavaScript you need the `( )` there. In Asaan you do not.
- Calculating goes first, then `<<` and `>>`, then `&`, then `^`, then `|`, and then `==` and the others.
- `<<` stops the program when the result does not fit. The number after `<<` and `>>` is from 0 to 63.
- In a page, the answers are the same as on the server. In JavaScript itself they are not, because it only uses 32 bits there. A number above
  9007199254740991 is an error in the browser.
- There is no `|=` or `<<=`. Write `rights = rights | canWrite`.

In a type, `|` means something else: [`int | string`](one-of-several.md).

## Numbers of any size: `Big`

An `int` has at most 19 digits. For larger whole numbers, use `Big`:

```js
import { Big } from "asaan/big"

let large = try Big.parse("123456789012345678901234567890")
print((large * large + Big.of(1)).text())
print(Big.of(2).power(100).text())
print(large > Big.of(5))
```

```output
15241578753238836750495351562536198787501905199875019052101
1267650600228229401496703205376
true
```

- `Big.of(5)` makes one from an `int`, and `try Big.parse(text)` from text.
- `+`, `-`, `*`, `/`, `%`, `==` and `<` work between two `Big` numbers. `/` drops the rest, like `div`.
- `.text()` gives all digits. `.toInt()` gives an `int`, or `null` when it does not fit.

It is much slower than `int`, so use it only where you need it. For money, use `decimal`.

## Common mistakes

| You wrote | Write this |
|---|---|
| `1,000` | `1000` or `1_000` |
| `let price = 9.99` for money | `let price: decimal = 9.99` |
| `7 / 2` when you want `3` | `div(7, 2)` |
| `ready & open`, for two `bool` values | `ready && open` |
| `0o17` or `017` | `15` or `0xF` |
| `"5" + 1` | `(int.parse("5") catch 0) + 1` |

Square roots, random numbers and others are in [Ready functions](ready-functions.md).
