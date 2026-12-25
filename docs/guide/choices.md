# Choices: `if` and `else`

`if` runs code only when something is true.

```js
let age = 20
if age >= 18 {
  print("Welcome")
}
```

```output
Welcome
```

## The short form: `? :`

To choose between two values, write the question, `?`, the value for yes, `:`, and the value for no:

```js
let age = 20
print(age > 17 ? "adult" : "child")
let price = age > 60 ? 5 : age > 17 ? 10 : 7
print(price)
```

```output
adult
10
```

It is the same as `if age > 17 { "adult" } else { "child" }`. Both values must have the same type. For a value that can be `null`, use
`name ?? "nobody"`.

## More than two ways

```js
let marks = 72
if marks >= 80 {
  print("Excellent")
} else if marks >= 50 {
  print("Pass")
} else {
  print("Try again")
}
```

```output
Pass
```

Asaan looks from top to bottom, and runs only the first part that is true. The `{ }` are always needed. `( )` around the
condition are allowed, but not needed.

## Conditions

A condition is `true` or `false`. This type is called `bool`.

| Write | Meaning |
|---|---|
| `a == b` | the same |
| `a != b` | not the same |
| `a < b`, `a > b` | smaller, bigger. Only for numbers |
| `a <= b`, `a >= b` | smaller or the same, bigger or the same |
| `a && b` | both are true |
| `a \|\| b` | at least one is true |
| `!a` | not true |

```js
let age = 30
let hasTicket = true
if age >= 18 && hasTicket { print("Come in") }
if age < 5 || age > 65 { print("Free") } else { print("Please pay") }
if !hasTicket { print("Buy a ticket first") }
```

```output
Come in
Please pay
```

With `&&`, the right side is only looked at when the left side is true. With `||`, only when the left side is false.

Two values are compared at a time. Write `1 < x && x < 10`, not `1 < x < 10`.

`==` compares what is inside text, lists and maps. Two class objects are only the same when they are one and the same
object. See [Classes](classes.md#objects-are-shared).

## Only `bool` can be a condition

In PHP and JavaScript, `0`, `""` and empty lists count as false. In Asaan you write what you mean:

```js
let items = 3
if items {
  print("There are items")
}
```

```error
Error: This must be `bool`, but it is `int`
  in hello.an, line 2, column 4

    2 | if items {
      |    ^^^^^

  Help: Compare it, like: items != 0
```

| Instead of | Write |
|---|---|
| `if count` | `if count != 0` |
| `if name` | `if name != ""` |
| `if list` | `if list.length > 0` |
| `if user` | `if user != null` |

## `if` as a value

`if` can also give a value. This is what `a ? b : c` does in other languages, which Asaan does not have.

```js
let marks = 72
let result = if marks >= 50 { "passed" } else { "failed" }
print("Ali {result}")

let size = if marks > 90 { "big" } else if marks > 60 { "middle" } else { "small" }
print(size)
```

```output
Ali passed
middle
```

Then it always needs an `else`, and all parts must give the same type.

## One of a few fixed choices

When something has a few fixed choices, such as `open`, `paid` and `sent`, use an [enum with `match`](enums.md). Then
Asaan tells you when you forget one.

## Many values: `match`

For numbers and text, `match` is shorter than many `else if`:

```js
fn describe(status: int): string {
  return match status {
    200 => "OK"
    400..499 => "Your mistake"
    500, 503 => "Server problem"
    else => "Unknown"
  }
}

print(describe(200))
print(describe(404))
print(describe(503))
```

```output
OK
Your mistake
Server problem
```

- `400..499` means from 400 to 499, with both ends.
- With `,` one line stands for more values.
- `else` is needed, and comes last.
- A [constant](names.md#fixed-values-const) can be used too: `maxItems => "Full"`.
- A line can also do something: `"stop" => { print("Bye") }`.

There is no `switch`, and no `break` at the end of a line. Only one line runs.

## Common mistakes

```js
let age = 18
if age = 18 { print("Just 18") }
```

```error
Error: `=` sets a value. It does not compare
  in hello.an, line 2, column 8

    2 | if age = 18 { print("Just 18") }
      |        ^

  Help: Use == to compare.
```

| You wrote | Write this |
|---|---|
| `if a = 1` | `if a == 1` |
| `a === b` | `a == b` |
| `a and b`, `a or b`, `not a` | `a && b`, `a \|\| b`, `!a` |
| `elseif`, `elif` | `else if` |
| `switch`, `case` | `match` |
| `ready ? 1 : 2` | `if ready { 1 } else { 2 }` |
