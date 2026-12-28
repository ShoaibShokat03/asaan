# 2. A calculator

You make a program that reads calculations such as `12 * 3`, and shows the answers. You learn to write your own functions, to handle mistakes, and to
test your code.

First the calculations are in a list in the program. Then they come from a file, and in the last step from the keyboard.

## Step 1: a function

Make a new file `calculator.an` in your folder:

```js file calculator.an
fn add(a: decimal, b: decimal): decimal {
  return a + b
}

print(add(2, 3))
print(add(0.1, 0.2))
```

Run it with `asaan run calculator.an`:

```output
5
0.3
```

`fn add` makes a function with the name `add`. It takes two numbers, `a` and `b`. The `: decimal` at the end says what it gives back, and `return` gives it.

## Step 2: four signs

One function can choose between the signs:

```js file calculator.an
fn calculate(a: decimal, sign: string, b: decimal): decimal {
  if sign == "+" { return a + b }
  if sign == "-" { return a - b }
  if sign == "*" { return a * b }
  return a / b
}

print(calculate(2, "+", 3))
print(calculate(12, "*", 3))
print(calculate(7, "/", 2))
```

```output
5
36
3.5
```

`return` ends the function. So when the sign is `+`, the other lines do not run.

## Step 3: what can go wrong?

What happens with the sign `?`. It would divide, and that is wrong. And a division by zero stops the program. A function that can go wrong says
`fails`, and stops with `fail` and a message:

```js file calculator.an
fn calculate(a: decimal, sign: string, b: decimal): decimal fails {
  if sign == "+" { return a + b }
  if sign == "-" { return a - b }
  if sign == "*" { return a * b }
  if sign == "/" {
    if b == 0 { fail "Cannot divide by zero" }
    return a / b
  }
  fail "I do not know the sign {sign}"
}

print(calculate(2, "+", 3))
```

```error
Error: `calculate` can fail, and that is not handled here
  in calculator.an, line 12, column 7

   12 | print(calculate(2, "+", 3))
      |       ^^^^^^^^^^^^^^^^^^^^

  Help: Write `try` before it to stop the program when it fails, or `catch` after it to handle it.
```

Asaan does not run it. It says that `calculate` can now fail, and that you must decide what happens then. Change the last line, and add another:

```js file calculator.an
fn calculate(a: decimal, sign: string, b: decimal): decimal fails {
  if sign == "+" { return a + b }
  if sign == "-" { return a - b }
  if sign == "*" { return a * b }
  if sign == "/" {
    if b == 0 { fail "Cannot divide by zero" }
    return a / b
  }
  fail "I do not know the sign {sign}"
}

print(calculate(2, "+", 3) catch 0)
print(calculate(2, "/", 0) catch 0)
```

```output
5
0
```

`catch 0` means: when it fails, use 0. That is not a good answer for a calculator. The next step shows the message.

## Step 4: read a line of text

A calculation comes as text, such as `"12 * 3"`. `split(" ")` cuts it at the spaces, and gives a list with three parts. `decimal.parse` makes a number
from a text, and can fail too. `try` means: when this fails, stop here and pass the error on.

```js file calculator.an
fn calculate(a: decimal, sign: string, b: decimal): decimal fails {
  if sign == "+" { return a + b }
  if sign == "-" { return a - b }
  if sign == "*" { return a * b }
  if sign == "/" {
    if b == 0 { fail "Cannot divide by zero" }
    return a / b
  }
  fail "I do not know the sign {sign}"
}

fn answer(line: string): decimal fails {
  let parts = line.split(" ")
  if parts.length != 3 { fail "Write it like: 12 * 3" }
  let a = try decimal.parse(parts[0])
  let b = try decimal.parse(parts[2])
  return try calculate(a, parts[1], b)
}

let lines = ["12 * 3", "7 / 2", "5 / 0", "1 plus 1", "ten + 1", "8"]
for line in lines {
  let result = answer(line) catch err {
    print("{line}  ->  {err.message}")
    continue
  }
  print("{line} = {result}")
}
```

```output
12 * 3 = 36
7 / 2 = 3.5
5 / 0  ->  Cannot divide by zero
1 plus 1  ->  I do not know the sign plus
ten + 1  ->  "ten" is not a number
8  ->  Write it like: 12 * 3
```

After `catch err`, the name `err` holds the error, and `err.message` is its text. `continue` goes on with the next line. Not one of the wrong lines could
stop the program.

## Step 5: test it

How do you know that it still works after the next change? Write tests. Add this at the end of the file:

```js file calculator.an
fn calculate(a: decimal, sign: string, b: decimal): decimal fails {
  if sign == "+" { return a + b }
  if sign == "-" { return a - b }
  if sign == "*" { return a * b }
  if sign == "/" {
    if b == 0 { fail "Cannot divide by zero" }
    return a / b
  }
  fail "I do not know the sign {sign}"
}

fn answer(line: string): decimal fails {
  let parts = line.split(" ")
  if parts.length != 3 { fail "Write it like: 12 * 3" }
  let a = try decimal.parse(parts[0])
  let b = try decimal.parse(parts[2])
  return try calculate(a, parts[1], b)
}

let lines = ["12 * 3", "7 / 2"]
for line in lines {
  let result = answer(line) catch err {
    print("{line}  ->  {err.message}")
    continue
  }
  print("{line} = {result}")
}

test "the four signs" {
  expect((try answer("2 + 3")) == 5)
  expect((try answer("2 - 3")) == -1)
  expect((try answer("2 * 3")) == 6)
  expect((try answer("3 / 2")) == 1.5)
}

test "a division by zero has a message" {
  var message = ""
  answer("5 / 0") catch err { message = err.message }
  expect(message == "Cannot divide by zero")
}
```

`asaan run calculator.an` shows the same as before. For the tests, there is another command, `asaan test calculator.an`:

```tests
ok    the four signs
ok    a division by zero has a message

2 passed, 0 failed
```

Now make a mistake on purpose: change `a - b` to `b - a`, and run the tests again. They show the line. Repair it.

## Step 6: read from a file

Write the calculations in a file `input.txt`, next to the program, each on its own line:

```text file input.txt
100 / 8
3 * 1.5
2 ^ 3
```

Then replace the list and the loop. Leave the functions and the tests as they are:

```js file calculator.an
fn calculate(a: decimal, sign: string, b: decimal): decimal fails {
  if sign == "+" { return a + b }
  if sign == "-" { return a - b }
  if sign == "*" { return a * b }
  if sign == "/" {
    if b == 0 { fail "Cannot divide by zero" }
    return a / b
  }
  fail "I do not know the sign {sign}"
}

fn answer(line: string): decimal fails {
  let parts = line.split(" ")
  if parts.length != 3 { fail "Write it like: 12 * 3" }
  let a = try decimal.parse(parts[0])
  let b = try decimal.parse(parts[2])
  return try calculate(a, parts[1], b)
}

let text = await file.read("input.txt") catch err {
  print(err.message)
  return
}
for line in text.replace("\r", "").split("\n") {
  if line == "" { continue }
  let result = answer(line) catch err {
    print("{line}  ->  {err.message}")
    continue
  }
  print("{line} = {result}")
}
```

```output
100 / 8 = 12.5
3 * 1.5 = 4.5
2 ^ 3  ->  I do not know the sign ^
```

`await` waits until the file is read. The `replace` removes a hidden sign that Notepad puts at the end of each line.

## Step 7: ask the person

`input` shows a question and waits for the answer. This is the complete calculator. It goes on until you write nothing:

```js check file calculator.an
fn calculate(a: decimal, sign: string, b: decimal): decimal fails {
  if sign == "+" { return a + b }
  if sign == "-" { return a - b }
  if sign == "*" { return a * b }
  if sign == "/" {
    if b == 0 { fail "Cannot divide by zero" }
    return a / b
  }
  fail "I do not know the sign {sign}"
}

fn answer(line: string): decimal fails {
  let parts = line.split(" ")
  if parts.length != 3 { fail "Write it like: 12 * 3" }
  let a = try decimal.parse(parts[0])
  let b = try decimal.parse(parts[2])
  return try calculate(a, parts[1], b)
}

while true {
  let line = input("Calculate: ").trim()
  if line == "" { break }
  let result = answer(line) catch err {
    print(err.message)
    continue
  }
  print("= {result}")
}

test "the four signs" {
  expect((try answer("2 + 3")) == 5)
  expect((try answer("2 - 3")) == -1)
  expect((try answer("2 * 3")) == 6)
  expect((try answer("3 / 2")) == 1.5)
}
```

Write `12 * 3` and press **Enter**. An empty line stops the program. More about this: [Asking the person at the keyboard](https://asaan.devatstack.com/guide/keyboard).

## Try it yourself

- Add the sign `%` for percent: `200 % 15` gives `30`. It needs one line in `calculate`.
- Write a test for it.

## What you know now

Functions with inputs and a result, `fail`, `try`, `catch`, lists of text, tests, reading a file, and asking the person.

**Next:** [A program that saves notes in a file](https://asaan.devatstack.com/tutorials/3-notes-in-a-file)
