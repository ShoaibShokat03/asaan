# Loops: do it many times with `for`

You want to print 100 tickets? You do not write 100 lines. A loop repeats your lines.

## Count

```js
for i in 1..5 {
  print("Ticket number {i}")
}
```

```output
Ticket number 1
Ticket number 2
Ticket number 3
Ticket number 4
Ticket number 5
```

`1..5` counts from 1 to 5, and the 5 is included. `i` has another number each time. You choose the name.

## In steps, and backwards

```js
for minute in 0..60 step 15 { print("{minute} minutes") }
for i in 3..1 step -1 { print(i) }
print("Go!")
```

```output
0 minutes
15 minutes
30 minutes
45 minutes
60 minutes
3
2
1
Go!
```

## Go through a list

```js
let names = ["Ali", "Sara", "Zain"]
for name in names { print("Hello {name}") }
for i, name in names { print("{i + 1}. {name}") }
```

```output
Hello Ali
Hello Sara
Hello Zain
1. Ali
2. Sara
3. Zain
```

With two names, the first one is the position. It begins at 0, so `i + 1` is better for people.

## Add up

Make a `var` **before** the loop, and add to it inside:

```js
let prices = [120, 80, 45]
var total = 0
for price in prices { total += price }
print("Total: {total}")
```

```output
Total: 245
```

If you write `var total = 0` inside the loop, it starts at 0 each time. That is a very common mistake.

## Skip and stop

`continue` goes on with the next one. `break` ends the loop:

```js
let words = ["tea", "", "sugar", "stop", "milk"]
for word in words {
  if word == "" { continue }
  if word == "stop" { break }
  print(word)
}
```

```output
tea
sugar
```

## A loop in a loop

```js
for row in 1..3 {
  var line = ""
  for column in 1..5 { line = "{line}{"{row * column}".padStart(4)}" }
  print(line)
}
```

```output
   1   2   3   4   5
   2   4   6   8  10
   3   6   9  12  15
```

The inner loop runs completely for each turn of the outer one: 3 x 5 = 15 times.

## Real example: a savings plan

You put 5,000 in the bank each month, and the bank adds 1% each month. How much is there after a year, and when do you reach 40,000?

```js
let perMonth: decimal = 5000
let percent: decimal = 1
let goal: decimal = 40000

var money: decimal = 0
var reachedIn = 0
print("Month      Saved    From bank")
for month in 1..12 {
  let extra = math.round(money * percent / 100, 2)
  money += extra + perMonth
  if reachedIn == 0 && money >= goal { reachedIn = month }
  if month % 3 == 0 {
    print("{"{month}".padStart(5)} {money.format(2).padStart(10)} {extra.format(2).padStart(12)}")
  }
}
print("You reach {goal.format()} in month {reachedIn}")
```

```output
Month      Saved    From bank
    3  15,150.50       100.50
    6  30,760.08       255.05
    9  46,842.64       414.28
   12  63,412.52       578.34
You reach 40,000.00 in month 8
```

The loop runs 12 times, but `month % 3 == 0` shows only every third month.

## Loops as in PHP and JavaScript

They work too: `foreach (names as name) { }`, `for (let i = 0; i < 3; i++) { }` and `for (const name of names) { }`. In the tutorials we use the short form.

## Common mistakes

| You wrote | Write this |
|---|---|
| `for i in 5` | `for i in 1..5` |
| `for i in 0..list.length` | `for i, item in list` |
| `for i in 5..1` | `for i in 5..1 step -1` |
| `for letter in "abc"` | `for letter in "abc".split("")` |

## Try it yourself

Show a triangle of stars with 4 lines. `"*".repeat(3)` gives `***`. One answer:

```js
for i in 1..4 { print("*".repeat(i)) }
```

```output
*
**
***
****
```

**Next:** [Loops with `while`](learn-while.md). More about this: [Loops](../guide/loops.md)
