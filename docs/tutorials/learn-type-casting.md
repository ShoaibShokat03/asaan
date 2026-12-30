# Type casting: from one type to another

What a person types is always text. To calculate with it, you must make a number from it. To change a value from one type to another is called **casting**.

Asaan never does this in secret. You write it, so you always know what happens.

## From a number to another number

```js
let count = 3
let price: decimal = 19.99
print(price * decimal(count))

print(int(9.7))
print(float(3) / 2)
```

```output
59.97
9
1.5
```

| Write | You get |
|---|---|
| `int(9.7)` | `9`. The part after the point is cut off, not rounded |
| `math.round(9.7)` | `10`, when you want to round |
| `float(3)` | the same number as a `float` |
| `decimal(3)` | the same number as a `decimal`, for money |

Without the cast, Asaan stops you:

```js
let count = 3
let price: decimal = 19.99
print(price * count)
```

```error
Error: `*` needs both sides to have the same type, but they are `decimal` and `int`
  in hello.an, line 3, column 7

    3 | print(price * count)
      |       ^^^^^^^^^^^^^

  Help: Convert one side: decimal(count)
```

## From text to a number

Text can be wrong: `"abc"` is no number. So say what happens then, with `catch`:

```js
let good = int.parse("42") catch 0
let bad = int.parse("abc") catch 0
print(good + 1)
print(bad + 1)

let price = decimal.parse("149.50") catch 0
print(price * 2)
```

```output
43
1
299
```

`catch 0` means: when it is not a number, take 0.

There is also a short way. The second value is used when the text is wrong:

```js
print(int("42", 0) + 1)
print(int("4 apples", 0))
print(decimal("2.50", 0))
print(bool("true", false))
```

```output
43
0
2.5
true
```

Without a second value, a wrong text stops the program. So give one for each text that comes from a person.

## Spaces around the number

People often type a space. `trim()` takes it away:

```js
let typed = "  42 "
print(int.parse(typed.trim()) catch 0)
```

```output
42
```

## From a number to text

Put it in a text with `{ }`. That is all:

```js
let age = 25
let text = "{age}"
print(text.length)
print("In ten years: {age + 10}")
```

```output
2
In ten years: 35
```

## Real example: an order that came as text

A shop gets its orders as lines of text, from a phone or a file. Everything in them is text, so each part is cast before the program calculates:

```js
let orders = ["Tea, 3, 50", "Sugar, 2, 145.50", "Milk, two, 210"]

var total: decimal = 0
for order in orders {
  let parts = order.split(",")
  let name = parts[0].trim()
  let count = int(parts[1].trim(), 0)
  let price = decimal(parts[2].trim(), 0)
  if count == 0 {
    print("{name}: \"{parts[1].trim()}\" is not a number. Please check it")
    continue
  }
  let sum = price * decimal(count)
  total += sum
  print("{name}: {count} x {price} = {sum}")
}
print("Total: {total}")
```

```output
Tea: 3 x 50 = 150
Sugar: 2 x 145.5 = 291
Milk: "two" is not a number. Please check it
Total: 441
```

One wrong line did not stop the shop. You learn the loop and the `if` in the next lessons.

## Common mistakes

| You wrote | Write this |
|---|---|
| `"5" + 1` | `int("5", 0) + 1` |
| `(int) price` | `int(price)` |
| `int(9.7)` when you want `10` | `math.round(9.7)` |
| `price * count` with two types | `price * decimal(count)` |

## Try it yourself

`"37.5"` is a temperature in Celsius, as text. Show it in Fahrenheit: times 1.8, plus 32. One answer:

```js
let celsius = float("37.5", 0.0)
print("{celsius} C is {celsius * 1.8 + 32} F")
```

```output
37.5 C is 99.5 F
```

**Next:** [Text](learn-text.md). More about this: [Types](../guide/types.md#changing-a-value-to-another-type)
