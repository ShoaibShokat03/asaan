# 1. Your first program in 10 minutes

You make a small program that knows your name, calculates a price and decides something.

## Step 1: check that Asaan is there

Open the **Start** menu, type `powershell`, and press **Enter**. A window opens where you type commands. It is called the terminal. Type this, and
press **Enter**:

```text
asaan version
```

You should see `asaan` and a number. If the terminal says that `asaan` is not recognized, close it, open a new one, and try again.

## Step 2: a folder and a file

Make a folder for your programs, and go into it:

```text
mkdir C:\my-asaan
cd C:\my-asaan
notepad hello.an
```

Notepad asks if it should make a new file. Choose **Yes**. Write this line, and save with **Ctrl+S**:

```js file hello.an
print("Hello from Asaan")
```

Back in the terminal, run it:

```text
asaan run hello.an
```

You see:

```output
Hello from Asaan
```

This is a whole program. `print` shows something. The text stands between `"` and `"`.

**For each next step:** change the file, save it, and run the same command again.

## Step 3: a name for a value

Replace the line with these:

```js file hello.an
let name = "Ali"
print("Hello {name}")
print("Welcome, {name}!")
```

```output
Hello Ali
Welcome, Ali!
```

`let name = "Ali"` gives the text a name. `{name}` puts it inside another text. Write your own name instead of `Ali`, and run it again. You change it
in one place, and both lines are different.

## Step 4: make a mistake on purpose

Everybody makes mistakes, so learn now how they look. Write `nam` instead of `name` in the last line:

```js file hello.an
let name = "Ali"
print("Hello {name}")
print("Welcome, {nam}!")
```

```error
Error: `nam` does not exist here
  in hello.an, line 3, column 18

    3 | print("Welcome, {nam}!")
      |                  ^^^

  Help: Did you mean `name`?
```

Asaan shows the line, puts `^` under the wrong part, and says how to fix it. It did not run anything. Fix it before you go on.

## Step 5: calculate

```js file hello.an
let name = "Ali"
let price: decimal = 19.99
let count = 3
let total = price * decimal(count)
print("{name} pays {total}")
```

```output
Ali pays 59.97
```

- `decimal` is the kind of number for money. Always write it for prices.
- `count` is a whole number, an `int`. Two kinds of numbers do not mix, so `decimal(count)` changes it first.
- `*` means times. The others are `+`, `-` and `/`.

## Step 6: decide

```js file hello.an
let name = "Ali"
let price: decimal = 19.99
let count = 3
let total = price * decimal(count)
print("{name} pays {total}")

if total > 50 {
  print("Delivery is free")
} else {
  print("Delivery costs 5")
}
```

```output
Ali pays 59.97
Delivery is free
```

`if` runs the first part only when `total > 50` is true. Otherwise the part after `else` runs. Change `count` to `1` and run it again. What do
you see?

## Step 7: do it many times

```js file hello.an
let price: decimal = 19.99
for count in 1..5 {
  let total = price * decimal(count)
  print("{count} pieces: {total}")
}
```

```output
1 pieces: 19.99
2 pieces: 39.98
3 pieces: 59.97
4 pieces: 79.96
5 pieces: 99.95
```

`for count in 1..5` runs the lines between `{` and `}` five times. Each time `count` is one more.

"1 pieces" is not nice. Repair it with `if`, which can also give a value:

```js file hello.an
let price: decimal = 19.99
for count in 1..3 {
  let total = price * decimal(count)
  let word = if count == 1 { "piece" } else { "pieces" }
  print("{count} {word}: {total}")
}
```

```output
1 piece: 19.99
2 pieces: 39.98
3 pieces: 59.97
```

## Try it yourself

Show the table of 7: `7 x 1 = 7` up to `7 x 10 = 70`. One answer:

```js
for i in 1..10 {
  print("7 x {i} = {7 * i}")
}
```

```output
7 x 1 = 7
7 x 2 = 14
7 x 3 = 21
7 x 4 = 28
7 x 5 = 35
7 x 6 = 42
7 x 7 = 49
7 x 8 = 56
7 x 9 = 63
7 x 10 = 70
```

Or ask the person for a number, and show its table. `input` waits for an answer, and `int.parse` makes a number from it:

```js check
let number = int.parse(input("Which table? ")) catch 7
for i in 1..10 {
  print("{number} x {i} = {number * i}")
}
```

`catch 7` means: when the answer is not a number, take 7.

## What you know now

`print`, `input`, `let`, text with values, `decimal` and `int`, `if`, and `for`. That is already enough for useful programs.

**Next:** [A calculator](https://asaan.devatstack.com/tutorials/2-calculator)
