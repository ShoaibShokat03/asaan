# Enums and `match`

An enum is a type with a few fixed choices.

```js
enum Status {
  open
  paid
  sent
}

let status = Status.paid
if status == Status.paid { print("Thank you") }
print(status)
```

```output
Thank you
paid
```

Text such as `"paid"` could be written wrong somewhere, and nobody would tell you. `Status.payd` is found at once.

## `match` looks at every choice

```js
enum Status {
  open
  paid
  sent
}

fn message(status: Status): string {
  return match status {
    open => "Please pay"
    paid => "We are packing it"
    sent => "It is on the way"
  }
}
print(message(Status.sent))
```

```output
It is on the way
```

- Write one line for each choice, without the name of the enum: `open`, not `Status.open`.
- A part can also be a block: `open => { ... }`.
- `match` can give a value, as here, or only do something.

## Forgetting one is refused

```js
enum Status {
  open
  paid
  sent
}
let status = Status.open
match status {
  open => print("Please pay")
  paid => print("Thank you")
}
```

```error
Error: This `match` does not handle `sent`
  in hello.an, line 7, column 1

    7 | match status {
      | ^^^^^

  Help: Add a line for each choice.
```

This is the reason to use an enum. When you add a choice later, Asaan shows you every place that must change. So there is
no line for "everything else".

## Choices that carry data

```js
enum Payment {
  cash
  card(last4: string)
  bank(name: string, account: int)
}

fn describe(payment: Payment): string {
  return match payment {
    cash => "Cash"
    card(last4) => "Card ending in {last4}"
    bank(name, account) => "{name}, account {account}"
  }
}

print(describe(Payment.cash))
print(describe(Payment.card("4242")))
print(describe(Payment.bank(name: "HBL", account: 77)))
```

```output
Cash
Card ending in 4242
HBL, account 77
```

`match` is the only way to get the data out.

When the kinds are only types, such as a number or a text, `int | string` is shorter. See [One of several types](one-of-several.md).

## Good to know

- Each choice stands on its own line, without `,`.
- An enum without data can be the key of a [map](maps.md).
- In [JSON](json.md#enums), `Status.paid` becomes `"paid"`.
- An enum without data can be an input of a page or an `api`: `(status: Status)`. A wrong word is refused.
- To make a choice from a text that comes from somewhere else, write a function:

```js
enum Status {
  open
  paid
}

fn readStatus(text: string): Status fails {
  if text == "open" { return Status.open }
  if text == "paid" { return Status.paid }
  fail "There is no status {text}"
}
print(try readStatus("paid"))
```

```output
paid
```

## More for a `match` line: `if`

A line can have a condition. The lines are tried from top to bottom:

```js check
enum Payment {
  cash
  card(name: string)
}

let payment = Payment.card("")
match payment {
  card(name) if name != "" => print(name)
  card(name) => print("No name")
  cash => print("Cash")
}
```

Every choice still needs a line without a condition.

## Functions of an enum, and all choices

An enum can have functions, after its choices. `this` is the choice. `Size.all` is a list of all choices:

```js check
enum Size {
  small
  large

  fn label(): string {
    return match this {
      small => "S"
      large => "L"
    }
  }
}

for size in Size.all { print(size.label()) }
```

`Size.all` only works when no choice carries data.

## A choice from text

`Size(text)` finds the choice with this name. The second value is used when there is no such choice:

```js
enum Size {
  small
  large
}

print(Size("large"))
print(Size("huge", Size.small))
```

```output
large
small
```

Without a second value, a wrong text stops the program, and the message shows the names that are possible.

**This needs the next version of Asaan, after 0.9.2.** Until then, use `match`.

## `match` for numbers and text

`match` also works for other values. Then it needs an `else` at the end. See [Choices](choices.md#many-values-match).
