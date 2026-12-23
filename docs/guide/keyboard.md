# Asking the person at the keyboard

`ask` shows a question, waits, and gives you the answer as text:

```js check
let name = ask("Your name? ")
print("Hello {name}")
```

The program stops at this line until the person presses **Enter**.

## A number

The answer is always text. Change it with `int.parse`. It can fail, because the person can type anything:

```js check
let age = int.parse(ask("Your age? ")) catch 0
if age > 0 { print("Next year you are {age + 1}") } else { print("That is not a number") }
```

## Ask again until it is right

```js check
fn askNumber(question: string): int {
  while true {
    let number = int.parse(ask(question)) catch err {
      print("Please write a number, such as 5")
      continue
    }
    return number
  }
}

let width = askNumber("Width? ")
let height = askNumber("Height? ")
print("The area is {width * height}")
```

## A small menu

`match` chooses what to do. See [Choices](choices.md#many-values-match).

```js check
var names: [string] = []
while true {
  let choice = ask("(a)dd, (s)how or (q)uit? ").trim().lower()
  match choice {
    "a" => names.add(ask("Name? "))
    "s" => print(names)
    "q" => { break }
    else => print("Please write a, s or q")
  }
}
```

## Good to know

- An empty answer is `""`.
- The answers can also come from a file: `asaan run hello.an < answers.txt`. When there are no more lines, the program stops with an error.
- `ask` holds up the whole program. So it cannot be used in a `page`, an `api` or a test. Visitors of a website answer with a [form](forms.md).
- For words behind the command, such as `asaan run copy.an one.txt`, see [Words behind the command](commands.md#words-behind-the-command).
