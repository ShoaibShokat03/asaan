# Conditions: `if` and `else`

A program must decide: is the person old enough, is there enough money, is the shop open? That is what `if` is for.

## `if`

```js
let age = 20
if age >= 18 {
  print("You can vote")
}
print("Done")
```

```output
You can vote
Done
```

The lines between `{` and `}` run only when the condition is true. `Done` is always shown.

## `else`, and more ways

```js
let marks = 72

if marks >= 80 {
  print("Grade A")
} else if marks >= 60 {
  print("Grade B")
} else if marks >= 40 {
  print("Grade C")
} else {
  print("Failed")
}
```

```output
Grade B
```

Asaan looks from top to bottom, and takes the **first** one that is true. So begin with the highest.

## Compare

| Write | Means |
|---|---|
| `a == b`, `a != b` | the same, not the same |
| `a < b`, `a > b` | smaller, bigger |
| `a <= b`, `a >= b` | smaller or the same, bigger or the same |

One `=` puts in a value. Two `==` compare.

## And, or, not

```js
let age = 30
let hasTicket = true
let isMember = false

if age >= 18 && hasTicket { print("Come in") }
if isMember || age >= 60 { print("Half price") } else { print("Full price") }
if !isMember { print("Would you like to become a member?") }
```

```output
Come in
Full price
Would you like to become a member?
```

`&&` is **and**: both must be true. `||` is **or**: one is enough. `!` is **not**.

## `if` can give a value

```js
let stock = 3
let label = if stock == 0 { "sold out" } else if stock < 5 { "only {stock} left" } else { "in stock" }
print(label)

let count = 1
print("{count} {count == 1 ? "item" : "items"}")
```

```output
only 3 left
1 item
```

`question ? yes : no` is the short form, for two values.

## A condition is `true` or `false`

`if count { }` is not possible. Say what you mean:

```js
let count = 3
if count { print("There are items") }
```

```error
Error: This must be `bool`, but it is `int`
  in hello.an, line 2, column 4

    2 | if count { print("There are items") }
      |    ^^^^^

  Help: Compare it, like: count != 0
```

## Real example: can this person take money from the machine?

A cash machine checks many things, and says exactly what is wrong. The order is important: first the card, then the amount, then the money.

```js
let isBlocked = false
let balance: decimal = 8500
let takenToday: decimal = 20000
const dayLimit: decimal = 25000

for amount in [500, 750, 6000, 9000] {
  let wanted = decimal(amount)
  if isBlocked {
    print("{amount}: Your card is blocked. Please call the bank.")
  } else if amount % 500 != 0 {
    print("{amount}: Please take 500, 1000, 1500 and so on.")
  } else if wanted > balance {
    print("{amount}: You have only {balance}.")
  } else if takenToday + wanted > dayLimit {
    print("{amount}: Today you can still take {dayLimit - takenToday}.")
  } else {
    print("{amount}: Here is your money. {balance - wanted} is left.")
  }
}
```

```output
500: Here is your money. 8000 is left.
750: Please take 500, 1000, 1500 and so on.
6000: Today you can still take 5000.
9000: You have only 8500.
```

The `for` line tries four amounts, one after the other. You learn it in [Loops](learn-loops.md).

## Common mistakes

| You wrote | Write this |
|---|---|
| `if age = 18` | `if age == 18` |
| `if 1 < x < 10` | `if x > 1 && x < 10` |
| `if day == 6 \|\| 7` | `if day == 6 \|\| day == 7` |
| `if x > 5 print(x)` | `if x > 5 { print(x) }` |

## Try it yourself

A parcel costs 200 up to 1 kg, 350 up to 5 kg, and 600 above that. Over 30 kg is not possible. Show the price for 4.2 kg. One answer:

```js
let weight = 4.2
if weight > 30 {
  print("Too heavy")
} else if weight > 5 {
  print("600")
} else if weight > 1 {
  print("350")
} else {
  print("200")
}
```

```output
350
```

**Next:** [Many choices: `match`](learn-match.md). More about this: [Choices](../guide/choices.md)
