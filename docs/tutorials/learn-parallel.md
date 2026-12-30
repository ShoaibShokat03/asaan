# All cores: heavy work in less time

Your computer has more than one core, but a normal program uses only one. When something **calculates** for a long time, give it to all of them.

## `parallel`

It takes a list and a function. Each core takes the next item:

```js
fn sumTo(most: int): int {
  var sum = 0
  for i in 1..most { sum += i }
  return sum
}

let results = await parallel([1000, 2000, 3000], sumTo)
print(results)
```

```output
[500500, 2001000, 4501500]
```

The results have the same order as the list, whoever was ready first.

## `background`: one heavy job, and the program goes on

```js
fn sumTo(most: int): int {
  var sum = 0
  for i in 1..most { sum += i }
  return sum
}

let job = background(() => sumTo(5000000))
print("The program goes on")
print(await job)
```

```output
The program goes on
12500002500000
```

## `shared`: one value for all

Each core works with its own copy of your values. A value that all of them change must be `shared`:

```js
let found = shared(0)
await parallel([5, 12, 7, 20, 31], (n) => {
  if n > 10 { found.change((old) => old + 1) }
})
print(found.value)
```

```output
3
```

Only one core at a time can change it, so nothing gets lost.

## Real example: what can we expect from a new shop?

Nobody knows how many customers come tomorrow. So the program plays a whole year many times, with random days, and looks how often the shop makes a loss. That is a lot of calculating, and each group of years is independent. This is perfect for `parallel`:

```js
const yearsEach = 500
const days = 365

class Result {
  losses: int
  years: int
}

fn playYears(rentPerDay: int): Result {
  var losses = 0
  for year in 1..yearsEach {
    var money = 0
    for day in 1..days {
      let customers = random.int(10, 50)
      money += customers * 100 - rentPerDay
    }
    if money < 0 { losses++ }
  }
  return Result(losses, yearsEach)
}

let rents = [2000, 3000, 4000]
let results = await parallel(rents, playYears)
for i, rent in rents {
  let result = results[i]
  let answer = if result.losses == 0 { "never a loss" } else if result.losses == result.years { "always a loss" } else { "sometimes a loss" }
  print("Rent {rent} each day: {answer}, in {result.years} years")
}
```

```output
Rent 2000 each day: never a loss, in 500 years
Rent 3000 each day: sometimes a loss, in 500 years
Rent 4000 each day: always a loss, in 500 years
```

With 30 customers on a normal day, 3,000 comes in. So a rent of 2,000 is safe, 4,000 never works, and 3,000 is like throwing a coin. Print `result.losses` to see how often. This number is a little different each time.

## When does it help?

| Work | Use |
|---|---|
| calculates for a long time, in independent parts | `parallel` |
| waits for files or websites | [`await all`](learn-async.md) |
| is small | a normal loop. Giving out the work costs time too |

## Try it yourself

Find out in parallel for each of these numbers how many numbers divide it: 5040, 7919, 10000. One answer:

```js
fn divisors(n: int): int {
  var count = 0
  for i in 1..n { if n % i == 0 { count++ } }
  return count
}
print(await parallel([5040, 7919, 10000], divisors))
```

```output
[60, 2, 25]
```

**Next:** [Tests](learn-tests.md). More about this: [All cores](../guide/parallel.md)
