# Loops

A loop runs the same code many times.

```js
for i in 1..3 {
  print("Number {i}")
}
```

```output
Number 1
Number 2
Number 3
```

## Counting

`1..3` counts from 1 to 3, **with** the 3. When the first number is bigger than the last one, the loop does not run.

```js
let last = 0
for i in 1..last { print("This line does not run") }
for i in 0..2 { print(i * 10) }
```

```output
0
10
20
```

The steps are 1. For other steps, write `step`:

```js check
for i in 0..100 step 25 { print(i) }
```

This prints 0, 25, 50, 75 and 100. A loop always goes up, so `3..1` does nothing. To count down, calculate:

```js
for i in 0..2 { print(3 - i) }
```

```output
3
2
1
```

## Going through a list

```js
let names = ["Ali", "Sara"]
for name in names { print(name) }
for i, name in names { print("{i}: {name}") }
```

```output
Ali
Sara
0: Ali
1: Sara
```

With two names, the first one is the position. It starts at 0.

The loop goes through the list as it was at the start. Adding items inside the loop is safe, and does not make the loop
longer.

## Going through a map

A map always needs two names: the key and the value.

```js
let ages = { "Ali": 30, "Sara": 25 }
for name, age in ages { print("{name} is {age}") }
```

```output
Ali is 30
Sara is 25
```

## While something is true

```js
var money = 10
while money >= 4 {
  money -= 4
  print("{money} left")
}
```

```output
6 left
2 left
```

Something inside the loop must change the condition. If nothing does, the loop never ends. Press **Ctrl+C** in the
terminal to stop a program.

## `break` and `continue`

`break` ends the loop. `continue` goes to the next turn.

```js
for i in 1..10 {
  if i == 2 { continue }
  if i == 4 { break }
  print(i)
}
```

```output
1
3
```

They belong to the nearest loop. To leave two loops at once, put them in a function and use `return`.

## A loop in a loop

```js
for row in 1..2 {
  for column in 1..3 {
    print("{row} x {column} = {row * column}")
  }
}
```

```output
1 x 1 = 1
1 x 2 = 2
1 x 3 = 3
2 x 1 = 2
2 x 2 = 4
2 x 3 = 6
```

## Adding up

```js
let prices: [decimal] = [2.50, 10, 0.99]
var total: decimal = 0
for price in prices { total += price }
print(total)
```

```output
13.49
```

Often [`map` and `filter`](lists.md#change-or-choose-items) are shorter than a loop.

## Values that are made one by one

A function can give the loop one value after the other, with `yield`. Then no list is needed, and the loop can stop at any time. See
[Values one by one](one-by-one.md).

## Common mistakes

The name of the loop cannot change:

```js
for i in 1..3 {
  i = 5
}
```

```error
Error: `i` cannot change
  in hello.an, line 2, column 3

    2 |   i = 5
      |   ^

  Help: Copy it first: var copy = i
```

| You wrote | Write this |
|---|---|
| `for (let i = 0; i < 3; i++)` | `for i in 0..2` |
| `foreach ($list as $item)` | `for item in list` |
| `for x in "abc"` | `for x in "abc".split("")` |
| `for (let i = 0; i <= 100; i += 5)` | `for i in 0..100 step 5` |
| `for i in 5` | `for i in 1..5` |
| `for i in 0..list.length` | `for i, item in list` |

The last one goes one step too far, because the positions of a list end at `length - 1`.
