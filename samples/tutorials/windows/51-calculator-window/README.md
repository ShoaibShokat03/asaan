# 51. A calculator with a window

A calculator looks easy. But it must remember what you pressed before. You learn to keep the thinking apart from the look, and to test it.

Do [A window with fields and buttons](https://asaan.devatstack.com/tutorials/50-window-with-fields) first.

## Step 1: many buttons with a few lines

```js file calculator.an
window Main() {
  state shown = "0"

  fn digit(key: string) {
    shown = if shown == "0" { key } else { "{shown}{key}" }
  }

  title("Calculator")
  size(300, 330)
  heading(shown)
  for line in [["7", "8", "9"], ["4", "5", "6"], ["1", "2", "3"], ["0"]] {
    row {
      for key in line { button(key, width: 14, onClick: () => digit(key)) }
    }
  }
  button("Clear", onClick: () => shown = "0")
}
```

- Ten buttons need no ten lines. The list has the rows, and two loops make the buttons.
- `width: 14` is 56 pixels, because all sizes are in steps of 4. So all buttons are the same.
- Each button gives its own `key` to `digit`.

## Step 2: it calculates

What must a calculator remember? The number before the sign, the sign, and if the next digit begins a new number. These are three `state`:

```js file calculator.an
// Works out one step: 12 + 3
fn work(a: float, sign: string, b: float): float fails {
  return match sign {
    "+" => a + b
    "-" => a - b
    "x" => a * b
    "/" => {
      if b == 0.0 { fail "Nothing can be divided by 0" }
      a / b
    }
    else => b
  }
}

window Main() {
  state shown = "0"
  state first = 0.0 // the number before the sign
  state sign = ""
  state fresh = true // the next digit begins a new number

  fn digit(key: string) {
    if fresh {
      shown = if key == "." { "0." } else { key }
      fresh = false
      return
    }
    if key == "." && shown.contains(".") { return }
    if shown.length < 12 { shown = "{shown}{key}" }
  }

  fn press(next: string) fails {
    let second = try float.parse(shown)
    if sign != "" && !fresh { first = try work(first, sign, second) } else if sign == "" { first = second }
    shown = "{first}"
    sign = if next == "=" { "" } else { next }
    fresh = true
  }

  fn clear() {
    shown = "0"
    first = 0.0
    sign = ""
    fresh = true
  }

  title("Calculator")
  size(300, 330)
  heading(shown)
  for line in [["7", "8", "9", "/"], ["4", "5", "6", "x"], ["1", "2", "3", "-"], ["0", ".", "=", "+"]] {
    row {
      for key in line {
        if "0123456789.".contains(key) { button(key, width: 14, onClick: () => digit(key)) }
        else { button(key, width: 14, kind: if key == "=" { "main" } else { "plain" }, onClick: () => { try press(key) }) }
      }
    }
  }
  button("Clear", onClick: clear)
}
```

Try `12 + 3 x 2 =`. It works from left to right, like a cheap calculator, and gives 30.

- `work` knows nothing about windows. It gets two numbers and a sign, and gives the answer.
- It can fail, so it has `fails`, and the button uses `try`. When you divide by 0, the person sees your message. The program does not stop.
- `match` chooses by the sign. `else` is for "=", where there is nothing to do.
- `fresh` is the small secret of each calculator. After a sign, the old number stays on the screen until you press a digit.

## Step 3: nicer numbers, a shortcut, and a test

```js file calculator.an
// Works out one step: 12 + 3
fn work(a: float, sign: string, b: float): float fails {
  return match sign {
    "+" => a + b
    "-" => a - b
    "x" => a * b
    "/" => {
      if b == 0.0 { fail "Nothing can be divided by 0" }
      a / b
    }
    else => b
  }
}

// 12.0 is shown as 12
fn show(number: float): string {
  return if number == float(math.round(number)) { "{math.round(number)}" } else { "{math.round(number, 6)}" }
}

test "work" {
  expect(try work(2.0, "+", 3.0) == 5.0)
  expect(try work(2.0, "x", 3.0) == 6.0)
  expect(show(12.0) == "12")
}

window Main() {
  state shown = "0"
  state first = 0.0 // the number before the sign
  state sign = ""
  state fresh = true // the next digit begins a new number

  fn digit(key: string) {
    if fresh {
      shown = if key == "." { "0." } else { key }
      fresh = false
      return
    }
    if key == "." && shown.contains(".") { return }
    if shown.length < 12 { shown = "{shown}{key}" }
  }

  fn press(next: string) fails {
    let second = try float.parse(shown)
    if sign != "" && !fresh { first = try work(first, sign, second) } else if sign == "" { first = second }
    shown = show(first)
    sign = if next == "=" { "" } else { next }
    fresh = true
  }

  fn clear() {
    shown = "0"
    first = 0.0
    sign = ""
    fresh = true
  }

  title("Calculator")
  size(300, 330)
  heading(shown)
  text(if sign == "" { " " } else { "{show(first)} {sign}" })
  for line in [["7", "8", "9", "/"], ["4", "5", "6", "x"], ["1", "2", "3", "-"], ["0", ".", "=", "+"]] {
    row {
      for key in line {
        if "0123456789.".contains(key) { button(key, width: 14, onClick: () => digit(key)) }
        else { button(key, width: 14, kind: if key == "=" { "main" } else { "plain" }, onClick: () => { try press(key) }) }
      }
    }
  }
  button("Clear", key: "Ctrl+D", onClick: clear)
}
```

- `show` makes `12` from `12.0`, and keeps at most 6 digits after the point.
- `key: "Ctrl+D"` is a shortcut for "Clear".
- The `test` checks the thinking without a window. Run it with:

```text
asaan test calculator.an
```

That is why `work` and `show` stand outside the window. A test cannot press your buttons, but it can call your functions. Put as much as possible into such functions.

## Common mistakes

| What you see | Why |
|---|---|
| the number has 20 digits | a `float` is not always exact. Round it only when you show it, never while you calculate |
| 0.1 + 0.2 is not 0.3 | the same reason. For money, take `decimal`. See [Tip and bill](https://asaan.devatstack.com/tutorials/53-tip-and-bill) |
| "This cannot be the `key` of a button" | a shortcut needs `Ctrl`, `Alt`, or a key such as `F5` |

## Try it yourself

- Add a button `%` that divides the shown number by 100.
- Add a list with the last ten answers.

## What you learned

Loops that make buttons, a `state` for each thing to remember, `match`, `fails` in a window, and tests.

Next: [Change units](https://asaan.devatstack.com/tutorials/52-unit-changer).
