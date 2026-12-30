# Errors: when something goes wrong

A file is missing. The internet is away. A person types letters where a number should be. A good program knows this, and goes on. In Asaan a function says that it **can fail**, and you cannot forget to handle it.

## Say that it can fail

```js
fn half(number: int): int fails {
  if number % 2 != 0 { fail "{number} cannot be divided by 2" }
  return div(number, 2)
}

print(half(10) catch 0)
print(half(7) catch 0)
```

```output
5
0
```

- `fails` stands after the type.
- `fail "..."` stops the function with a message.
- `catch 0` says what to take when it fails.

## You cannot forget it

```js
fn half(number: int): int fails {
  if number % 2 != 0 { fail "{number} cannot be divided by 2" }
  return div(number, 2)
}
print(half(10))
```

```error
Error: `half` can fail, and that is not handled here
  in hello.an, line 5, column 7

    5 | print(half(10))
      |       ^^^^^^^^

  Help: Write `try` before it to stop the program when it fails, or `catch` after it to handle it.
```

## Three ways to handle it

**1. Take another value:** `half(7) catch 0`

**2. Do something, and see the message:**

```js
fn half(number: int): int fails {
  if number % 2 != 0 { fail "{number} cannot be divided by 2" }
  return div(number, 2)
}

for number in [8, 5, 2] {
  let result = half(number) catch err {
    print("Problem: {err.message}")
    continue
  }
  print(result)
}
```

```output
4
Problem: 5 cannot be divided by 2
1
```

**3. Pass it on with `try`.** Then your function can fail too, and whoever calls it must decide:

```js
fn half(number: int): int fails {
  if number % 2 != 0 { fail "{number} cannot be divided by 2" }
  return div(number, 2)
}

fn quarter(number: int): int fails {
  return try half(try half(number))
}

print(quarter(12) catch -1)
quarter(6) catch err { print(err.message) }
```

```output
3
3 cannot be divided by 2
```

## Many lines at once

```js
try {
  let a = int.parse("12")
  let b = int.parse("x")
  print(a + b)
} catch err {
  print("Stopped: {err.message}")
}
print("The program goes on")
```

```output
Stopped: "x" is not a whole number
The program goes on
```

## Errors with their own data

Sometimes a text is not enough. Give the error a name and fields:

```js
error NotEnough {
  missing: decimal
}

fn buy(money: decimal, price: decimal) fails {
  if money < price { fail NotEnough("Not enough money", missing: price - money) }
  print("Bought")
}

buy(100, 250) catch err {
  if err is NotEnough { print("Please add {err.missing}") } else { print(err.message) }
}
```

```output
Please add 150
```

## Real example: read a list of payments

The bank sends a list. Some lines are broken. The program must not stop, must not leave out a line in secret, and must say exactly what is wrong:

```js
class Payment {
  name: string
  amount: decimal
}

fn readPayment(line: string): Payment fails {
  let parts = line.split(";")
  if parts.length != 2 { fail "it needs a name and an amount" }
  let name = parts[0].trim()
  if name == "" { fail "the name is missing" }
  let amount = decimal.parse(parts[1].trim()) catch _ { fail "\"{parts[1].trim()}\" is not an amount" }
  if amount <= 0 { fail "the amount must be above 0" }
  return Payment(name, amount)
}

let lines = ["Ali; 1500", "Sara; 20x0", "; 300", "Zain; -5", "Hina; 700.50", "just text"]

var good: [Payment] = []
var problems: [string] = []
for i, line in lines {
  let payment = readPayment(line) catch err {
    problems.add("Line {i + 1}: {err.message}")
    continue
  }
  good.add(payment)
}

print("{good.length} payments, {good.sum((payment) => payment.amount)} together")
print("{problems.length} problems:")
for problem in problems { print("  {problem}") }
```

```output
2 payments, 2200.5 together
4 problems:
  Line 2: "20x0" is not an amount
  Line 3: the name is missing
  Line 4: the amount must be above 0
  Line 6: it needs a name and an amount
```

## Mistakes in the program are different

A position that is not in a list, or a division by zero, is a mistake in **your code**. `catch` does not hide it. The program stops and shows the line, so that you repair it.

## Common mistakes

| You wrote | Write this |
|---|---|
| `throw "x"` | `fail "x"` |
| `try f() catch 0` | only one of them: `f() catch 0` |
| `catch (e) { }` | `catch err { }` |
| an empty `catch err { }` | at least print the message. Somebody will look for it |

## Try it yourself

Write `readAge(text)`. It fails when the text is no number, or not between 0 and 130. One answer:

```js
fn readAge(text: string): int fails {
  let age = try int.parse(text)
  if age < 0 || age > 130 { fail "{age} is not an age" }
  return age
}
for text in ["30", "200", "old"] {
  readAge(text) catch err { print(err.message) }
}
```

```output
200 is not an age
"old" is not a whole number
```

**Next:** [Files](learn-files.md). More about this: [Errors](../guide/errors.md)
