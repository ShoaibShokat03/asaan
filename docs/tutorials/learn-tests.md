# Tests: be sure that it works

You change one line, and something else breaks. You do not notice, but your customer does. A test is a small program that checks your code. You run all of them in a second, after every change.

## Your first test

```js
fn discount(price: decimal, percent: decimal): decimal {
  return price - price * percent / 100
}

test "ten percent" {
  expect(discount(200, 10) == 180)
}
test "no discount" {
  expect(discount(200, 0) == 200)
}
```

Run it with `asaan test hello.an`:

```tests
ok    ten percent
ok    no discount

2 passed, 0 failed
```

`expect` wants a condition that is true. `asaan run` does not run the tests.

## When it is wrong

Here is a mistake in the function:

```js
fn isAdult(age: int): bool { return age > 18 }

test "adults" {
  expect(isAdult(30))
  expect(isAdult(18))
}
test "children" {
  expect(!isAdult(10))
}
```

```tests
  line 5: expected true, but it was false
FAIL  adults
ok    children

1 passed, 1 failed
```

You see the line. With 18 a person is an adult, so it must be `>=`. Mistakes love the **edges**: exactly 18, zero, an empty list, the last day of the month. Test those.

## Test that it fails

```js
fn half(number: int): int fails {
  if number % 2 != 0 { fail "{number} is odd" }
  return div(number, 2)
}

test "an odd number is refused" {
  var message = ""
  half(7) catch err { message = err.message }
  expect(message == "7 is odd")
}
test "an even number" {
  expect((try half(8)) == 4)
}
```

```tests
ok    an odd number is refused
ok    an even number

2 passed, 0 failed
```

## Real example: the price of a taxi

The rules: 150 to begin, and 3 km are included. Then 40 for each km that has begun. At night, from 22 to 6 o'clock, it is 25% more. First write the rules as tests, and then the function until all are good:

```js
fn taxi(km: float, hour: int): decimal fails {
  if km < 0 { fail "The way cannot be below 0" }
  if hour < 0 || hour > 23 { fail "There is no hour {hour}" }
  var price: decimal = 150
  if km > 3 { price += decimal(math.ceil(km - 3)) * 40 }
  let isNight = hour >= 22 || hour < 6
  return if isNight { price * 125 / 100 } else { price }
}

test "a short way costs the start price" {
  expect((try taxi(0, 12)) == 150)
  expect((try taxi(2.5, 12)) == 150)
  expect((try taxi(3, 12)) == 150)
}
test "each km that has begun counts" {
  expect((try taxi(3.1, 12)) == 190)
  expect((try taxi(4, 12)) == 190)
  expect((try taxi(4.1, 12)) == 230)
}
test "the night begins at 22 and ends at 6" {
  expect((try taxi(1, 21)) == 150)
  expect((try taxi(1, 22)) == 187.5)
  expect((try taxi(1, 5)) == 187.5)
  expect((try taxi(1, 6)) == 150)
}
test "wrong values are refused" {
  var problems = 0
  taxi(-1, 12) catch _ { problems++ }
  taxi(5, 24) catch _ { problems++ }
  expect(problems == 2)
}
```

```tests
ok    a short way costs the start price
ok    each km that has begun counts
ok    the night begins at 22 and ends at 6
ok    wrong values are refused

4 passed, 0 failed
```

Look at the third test: 21, 22, 5 and 6. These are the edges of the night. If somebody changes `<` to `<=` by accident, this test says so.

## Code that is easy to test

- A function that **returns** a value is easy to test. One that prints is not.
- Give `today` or the hour as an input, as here. A function that looks at the clock itself gives another answer each day.
- Keep `input` and `print` in the main part, and the rules in functions.

## Try it yourself

Write a test for `initials("Ali Raza")`, which must give `AR`. Then write the function. One answer:

```js
fn initials(name: string): string {
  return name.words().map((word) => word.slice(0, 1).upper()).join("")
}
test "initials" {
  expect(initials("Ali Raza") == "AR")
  expect(initials("  sara ") == "S")
  expect(initials("") == "")
}
```

```tests
ok    initials

1 passed, 0 failed
```

**Next:** [The big project](learn-big-project.md). More about this: [Tests](../guide/tests.md)
