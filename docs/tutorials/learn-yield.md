# Values one by one: `yield`

`return` gives one result, and the function is over. `yield` gives a value, waits, and goes on when the loop wants the next one.

## Your first one

```js
fn countDown(from: int): each int {
  var n = from
  while n > 0 {
    yield n
    n--
  }
}

for n in countDown(3) { print(n) }
```

```output
3
2
1
```

`each int` means: it gives `int` values, one after the other.

## Without an end

A list must end somewhere. This does not have to, because each value is only made when it is needed:

```js
fn billNumbers(year: int): each string {
  var n = 1
  while true {
    yield "{year}-{"{n}".padStart(4, "0")}"
    n++
  }
}

for number in billNumbers(2026).take(3) { print(number) }
```

```output
2026-0001
2026-0002
2026-0003
```

`take(3)` stops after three. `break` works too.

## Real example: on which days must I pay?

A loan is paid each month, on the same day. When that day is a Sunday, the bank takes the Monday. The function knows the rule, and whoever uses it decides how far to go:

```js
fn paymentDays(first: time): each time {
  var i = 0
  while true {
    let day = first.addMonths(i)
    yield if day.weekday == 7 { day.addDays(1) } else { day }
    i++
  }
}

let start = time.of(2026, 1, 31)
print("The first five:")
for day in paymentDays(start).take(5) { print("  {day.format("EEE d MMM yyyy")}") }

var open: decimal = 40000
var last = start
var count = 0
for day in paymentDays(start) {
  if open <= 0 { break }
  open -= math.min(open, 7500)
  last = day
  count++
}
print("With 7,500 each month it takes {count} payments, until {last.format("d MMMM yyyy")}")
```

```output
The first five:
  Sat 31 Jan 2026
  Sat 28 Feb 2026
  Tue 31 Mar 2026
  Thu 30 Apr 2026
  Mon 1 Jun 2026
With 7,500 each month it takes 6 payments, until 30 June 2026
```

One loop wants five days, the other goes on until the money is paid. The rule about Sundays stands in one place.

## `yield` or a list?

| Use | When |
|---|---|
| a list | you need all values, or need them more than once |
| `yield` | there are very many, or you do not know before how many you need |

## Try it yourself

Give the numbers 1, 1, 2, 3, 5, 8, ... Each one is the sum of the two before it. Show the first eight. One answer:

```js
fn fibonacci(): each int {
  var a = 1
  var b = 1
  while true {
    yield a
    let next = a + b
    a = b
    b = next
  }
}
for n in fibonacci().take(8) { print(n) }
```

```output
1
1
2
3
5
8
13
21
```

**Next:** [All cores](learn-parallel.md). More about this: [Values one by one](../guide/one-by-one.md)
