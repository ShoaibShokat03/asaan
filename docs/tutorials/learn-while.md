# Loops with `while`: until something happens

With `for` you know how many times. With `while` you do not know. You only know **when to stop**: when the money is gone, when the answer is right.

## `while`

```js
var money = 100
var rides = 0
while money >= 30 {
  money -= 30
  rides++
}
print("{rides} rides, and {money} left")
```

```output
3 rides, and 10 left
```

Before each turn, Asaan looks at the condition. When it is false, the loop ends.

## Something must change

If `money` did not change inside the loop, it would never end. Did it happen? Press **Ctrl+C** in the terminal.

## `do`: at least one time

`do` runs first, and looks at the condition after it:

```js
var number = 0
do {
  number++
  print("Try {number}")
} while number < 3
```

```output
Try 1
Try 2
Try 3
```

## Without an end, with `break`

Sometimes the place to stop is in the middle. Then write `while true`, and leave with `break`:

```js
var number = 27
var steps = 0
while true {
  if number == 1 { break }
  number = if number % 2 == 0 { div(number, 2) } else { number * 3 + 1 }
  steps++
}
print("Reached 1 after {steps} steps")
```

```output
Reached 1 after 111 steps
```

## Real example: how long do I pay for the motorbike?

A motorbike costs 150,000. You pay 12,000 each month, and the shop adds 2% to what is still open. Nobody knows the number of months before, so it is a `while`:

```js
var open: decimal = 150000
let payment: decimal = 12000
let percent: decimal = 2

var months = 0
var paid: decimal = 0
while open > 0 {
  open += math.round(open * percent / 100, 2)
  let now = math.min(payment, open)
  open -= now
  paid += now
  months++
}

print("You pay for {months} months")
print("Last payment is smaller, so in total you pay {paid.money("Rs ")}")
print("That is {(paid - 150000).money("Rs ")} more than the price")
```

```output
You pay for 15 months
Last payment is smaller, so in total you pay Rs 174,359.25
That is Rs 24,359.25 more than the price
```

`math.min(payment, open)` takes the smaller one, so in the last month you do not pay too much. Try it with a payment of 3,000. The loop never ends, because the shop adds just as much each month. A good program checks that first.

## Real example: a guessing game

```js
const secret = 42
var tries = 0
while true {
  let guess = int(input("Your number from 1 to 100? ").trim(), 0)
  tries++
  if guess == secret { break }
  print(guess < secret ? "Higher" : "Lower")
}
print("Right! You needed {tries} tries")
```

```input
50
25
42
```

```output
Your number from 1 to 100? Lower
Your number from 1 to 100? Higher
Your number from 1 to 100? Right! You needed 3 tries
```

In your own game, write `let secret = random.int(1, 100)` in place of the first line.

## `for` or `while`?

| Use | When |
|---|---|
| `for` | you have a list, or you know how many times |
| `while` | you only know when to stop |

## Try it yourself

A sheet of paper is 0.1 mm thick. How many times must you fold it until it is thicker than 1,000 mm? Each fold makes it two times as thick. One answer:

```js
var thick = 0.1
var folds = 0
while thick <= 1000 {
  thick *= 2
  folds++
}
print("{folds} times")
```

```output
14 times
```

**Next:** [Functions](learn-functions.md). More about this: [Loops](../guide/loops.md)
