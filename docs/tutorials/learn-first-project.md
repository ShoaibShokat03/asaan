# The first real program: a cash book

You know enough for a program that you can use every day. This one keeps what comes in and what goes out, and shows where the money goes. It has variables, casting, conditions, `match`, loops, functions, lists and maps in one program.

## What it must do

The person writes short commands:

| Command | Does |
|---|---|
| `in 5000 salary` | money comes in |
| `out 350 food` | money goes out |
| `list` | shows all lines |
| `sum` | shows how much is left, and what was spent for what |
| `quit` | ends the program |

Think about this before you write code: which **data** do I keep, and which **small questions** must the program answer? Here one line of the book has an amount and a word for what it was. Money that goes out is below zero. So the sum of all is what is left.

## Step 1: the data and the small functions

```js file cashbook.an
class Entry {
  amount: decimal // below zero when the money goes out
  about: string
}

fn balance(entries: [Entry]): decimal {
  return entries.sum((entry) => entry.amount)
}

fn spentByKind(entries: [Entry]): {string: decimal} {
  var sums: {string: decimal} = {}
  for entry in entries {
    if entry.amount < 0 { sums[entry.about] = (sums[entry.about] ?? 0) - entry.amount }
  }
  return sums
}

let entries = [Entry(5000, "salary"), Entry(-350, "food"), Entry(-200, "bus"), Entry(-150, "food")]
print(balance(entries))
print(spentByKind(entries))
```

```output
4300
{"food": 500, "bus": 200}
```

Try the small functions first, with a few fixed lines. When they are right, build the rest around them.

## Step 2: the whole program

```js file cashbook.an
class Entry {
  amount: decimal // below zero when the money goes out
  about: string
}

fn balance(entries: [Entry]): decimal {
  return entries.sum((entry) => entry.amount)
}

fn spentByKind(entries: [Entry]): {string: decimal} {
  var sums: {string: decimal} = {}
  for entry in entries {
    if entry.amount < 0 { sums[entry.about] = (sums[entry.about] ?? 0) - entry.amount }
  }
  return sums
}

// "out 350 food" becomes an entry. Null when something is wrong.
fn readEntry(words: [string]): Entry? {
  let amount = decimal(words.get(1) ?? "", 0)
  if amount <= 0 { return null }
  let about = if words.length > 2 { words.slice(2).join(" ") } else { "other" }
  return Entry(if words[0] == "out" { 0 - amount } else { amount }, about)
}

fn showList(entries: [Entry]) {
  if entries.isEmpty() { print("The book is empty") }
  for i, entry in entries {
    print("{"{i + 1}".padStart(3)}. {entry.about.padEnd(10)} {entry.amount.format(2).padStart(10)}")
  }
}

fn showSum(entries: [Entry]) {
  let sums = spentByKind(entries)
  let all = sums.values().sum()
  for about in sums.keys().sort((about) => sums[about] ?? 0, descending: true) {
    let sum = sums[about] ?? 0
    print("{about.padEnd(10)} {sum.format(2).padStart(10)}  {math.round(sum * 100 / all)}%")
  }
  print("Left: {balance(entries).format(2)}")
}

print("Your cash book. Commands: in, out, list, sum, quit")
var entries: [Entry] = []
while true {
  let words = input("> ").lower().words()
  match words.first() ?? "" {
    "" => { continue }
    "quit" => { break }
    "list" => showList(entries)
    "sum" => showSum(entries)
    "in", "out" => {
      let entry = readEntry(words)
      if entry == null {
        print("Write it like: out 350 food")
      } else {
        entries.add(entry)
        print("Saved. Left: {balance(entries).format(2)}")
      }
    }
    else => print("I know only in, out, list, sum and quit")
  }
}
print("Goodbye")
```

Try it with these answers:

```input
in 5000 salary
out 350 food
out lots food
out 200 bus
out 150 food
pay 20
list
sum
quit
```

```output
Your cash book. Commands: in, out, list, sum, quit
> Saved. Left: 5,000.00
> Saved. Left: 4,650.00
> Write it like: out 350 food
> Saved. Left: 4,450.00
> Saved. Left: 4,300.00
> I know only in, out, list, sum and quit
>   1. salary       5,000.00
  2. food          -350.00
  3. bus           -200.00
  4. food          -150.00
> food           500.00  71%
bus            200.00  29%
Left: 4,300.00
> Goodbye
```

(The answers come from a file on this page, so the text stands directly behind each `>`.)

## How it is made

- `while true` with `break` keeps the program going until `quit`.
- `match` chooses what to do. Each command is one line, so a new command is easy to add.
- `readEntry` gives `Entry?`. The main part must look if it is `null`, and a typing mistake cannot stop the program.
- Each function does one thing, and has a name that says it.

## Make it better

- Add `delete 3`, which takes away line 3. Think about `delete 99`.
- Add `month`, or a limit: say something when more than 1,000 went to `food`.
- When you end the program, the book is gone. In the advanced part you learn [files](learn-files.md) and [JSON](learn-json.md), and then it stays.

**You know the basics of the language now.** Go on with [Classes](learn-classes.md), or make something you can see first: [your first website](4-first-website.md), [a window](50-window-with-fields.md) or [a phone app](18-phone-screens.md).
