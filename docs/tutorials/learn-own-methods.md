# Your own functions on text and numbers, and your own signs

Text has `upper()`. You can add your own, such as `price.withTax()`. And you can say what `+` means for your own class.

## Add a function to a type

```js
fn string.initials(): string {
  return this.words().map((word) => word.slice(0, 1).upper()).join("")
}
fn int.isEven(): bool { return this % 2 == 0 }

print("ali raza khan".initials())
print(7.isEven())
```

```output
ARK
false
```

Before the point stands the type. `this` is the value in front of the point.

## For lists too

```js
fn [int].spread(): int {
  return (this.max() ?? 0) - (this.min() ?? 0)
}
print([15, 40, 22].spread())
```

```output
25
```

## Your own `+`, `==` and `<`

```js
class Point {
  x: int
  y: int
  fn +(other: Point): Point { return Point(this.x + other.x, this.y + other.y) }
  fn ==(other: Point): bool { return this.x == other.x && this.y == other.y }
}

let end = Point(2, 3) + Point(10, 1)
print("{end.x}, {end.y}")
print(end == Point(12, 4))
```

```output
12, 4
true
```

Without your own `==`, two objects are the same only when they are one and the same object.

## Real example: time sheets

Workers write their hours as `7:45`. They must be added, compared, and changed into money. With normal numbers this is easy to do wrong, because 0:45 + 0:30 is not 0:75:

```js
class Hours {
  minutes: int

  fn +(other: Hours): Hours { return Hours(this.minutes + other.minutes) }
  fn -(other: Hours): Hours { return Hours(this.minutes - other.minutes) }
  fn <(other: Hours): bool { return this.minutes < other.minutes }
  fn text(): string { return "{div(this.minutes, 60)}:{"{this.minutes % 60}".padStart(2, "0")}" }
  fn pay(perHour: decimal): decimal { return math.round(perHour * decimal(this.minutes) / 60, 2) }
}

fn string.toHours(): Hours fails {
  let parts = this.split(":")
  if parts.length != 2 { fail "\"{this}\" must look like 7:45" }
  let minutes = try int.parse(parts[1])
  if minutes < 0 || minutes > 59 { fail "\"{this}\" has wrong minutes" }
  return Hours((try int.parse(parts[0])) * 60 + minutes)
}

let normal = Hours(40 * 60)
var week = Hours(0)
for text in ["8:15", "7:45", "9:30", "8:75", "8:00", "9:20"] {
  week += text.toHours() catch err {
    print("Not counted: {err.message}")
    continue
  }
}
print("Worked: {week.text()}")
if normal < week { print("Overtime: {(week - normal).text()}") }
print("Pay: {week.pay(350)}")
```

```output
Not counted: "8:75" has wrong minutes
Worked: 42:50
Overtime: 2:50
Pay: 14991.67
```

## Use it with care

`price.withTax()` is easy to read. But `+` on two customers? Nobody knows what it does. Then a name is better: `merge(first, second)`.

## Try it yourself

Add `stars()` to `int`, so that `4.stars()` gives `****-`, always five signs. One answer:

```js
fn int.stars(): string { return "*".repeat(this).padEnd(5, "-") }
print(4.stars())
print(1.stars())
```

```output
****-
*----
```

**Next:** [More than one file](learn-files-of-code.md). More about this: [Your own functions](../guide/own-methods.md), [Signs for your own classes](../guide/signs.md)
