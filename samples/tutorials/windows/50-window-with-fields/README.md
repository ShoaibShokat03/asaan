# 50. A window with fields and buttons

You make a small window to order a pizza. It shows how each part of a window works together with your values. When you understand this one page, you understand all Windows apps in Asaan.

You need to know names, text and `if`. They are in [Your first program](https://asaan.devatstack.com/tutorials/1-first-program). This tutorial works only on Windows.

## Step 1: a field that answers

```js file pizza.an
window Main() {
  state name = ""

  title("Pizza")
  size(420, 260)
  heading("Order a pizza")
  input(label: "Your name", bind: name)
  text(if name == "" { "Who are you?" } else { "Hello {name}!" })
}
```

Start it with `asaan dev pizza.an`, and write your name. The text below changes with each letter.

- `window Main` is the first window. The program ends when the last window is closed.
- `state name = ""` is a value that the window remembers.
- `bind: name` joins the field with it. When you type, `name` changes. When `name` changes, the field changes.
- **You never say "draw this again".** You say what the window looks like for a value. Asaan changes what is different.

Leave the program open. With `asaan dev`, it takes your changes when you save the file.

## Step 2: choose one of several

```js file pizza.an
window Main() {
  state name = ""
  state size = "Small"

  title("Pizza")
  size(420, 260)
  heading("Order a pizza")
  input(label: "Your name", bind: name)
  select(label: "Size", options: ["Small", "Middle", "Large"], bind: size)
  text("{name} would like a pizza: {size}")
}
```

`select` gives you the text that the person chose. A person cannot write something wrong there. So take `select` when there are only a few answers.

## Step 3: work something out

```js file pizza.an
const prices = { "Small": 600, "Middle": 900, "Large": 1300 }

window Main() {
  state name = ""
  state size = "Small"
  state cheese = false
  state count = 1
  computed total = ((prices[size] ?? 0) + (if cheese { 150 } else { 0 })) * count

  title("Pizza")
  size(420, 380)
  heading("Order a pizza")
  input(label: "Your name", bind: name)
  select(label: "Size", options: prices.keys(), bind: size)
  checkbox(label: "With more cheese, Rs 150", bind: cheese)
  row {
    button("Less", disabled: count <= 1, onClick: () => count -= 1)
    button("More", disabled: count >= 10, onClick: () => count += 1)
    text("{count} pizzas")
  }
  heading("Rs {total}", level: 2)
}
```

- `computed total` is worked out from other values. When one of them changes, the total changes by itself. So the total can never be old.
- `prices` is a map: a name, and its price. The sizes in `select` come from it. A new size needs only one new word in one place.
- `prices[size] ?? 0`: a map can have nothing under a name. `??` says what to take then.
- `row` puts parts beside each other.
- `disabled` makes a button gray. "Less" does not work at 1, so nobody orders 0 pizzas.

**`state` or `computed`?** What the person does is `state`. What follows from it is `computed`. Do not save a total in a `state`: some day you forget to change it.

## Step 4: a button that asks

```js file pizza.an
const prices = { "Small": 600, "Middle": 900, "Large": 1300 }

window Main() {
  state name = ""
  state size = "Small"
  state cheese = false
  state count = 1
  computed total = ((prices[size] ?? 0) + (if cheese { 150 } else { 0 })) * count

  async fn order() {
    if !(await confirm("Order {count} for Rs {total}?")) { return }
    await message("Thank you, {name}! Your pizza is in the oven.")
    name = ""
    count = 1
  }

  title("Pizza")
  size(420, 380)
  heading("Order a pizza")
  input(label: "Your name", bind: name)
  select(label: "Size", options: prices.keys(), bind: size)
  checkbox(label: "With more cheese, Rs 150", bind: cheese)
  row {
    button("Less", disabled: count <= 1, onClick: () => count -= 1)
    button("More", disabled: count >= 10, onClick: () => count += 1)
    text("{count} pizzas")
  }
  heading("Rs {total}", level: 2)
  button("Order", kind: "main", disabled: name.trim() == "", onClick: order)
}
```

- `confirm` asks yes or no, and gives `true` or `false`. `message` shows a text.
- Both wait for the person. So they need `await`, and the function is an `async fn`.
- `kind: "main"` is the button that the **Enter** key clicks.
- `name = ""` at the end empties the field, because of `bind`.

## Give it to a friend

```text
asaan build pizza.an
```

This makes one file, `pizza.exe`. Your friend needs no Asaan for it.

## Common mistakes

| What you see | Why |
|---|---|
| a value does not change on the window | it is a `let`. A `let` is made new each time. Take `state` |
| "`+` is only for numbers" | join texts with `"{a}{b}"` |
| nothing happens after a click | `onClick: order()` would run it at once. Write `onClick: order`, or `onClick: () => order()` |

## Try it yourself

- Add a `checkbox` for "Bring it to my home", for Rs 100 more.
- Show a hint when somebody orders more than 5: `if count > 5 { text("This needs an hour") }`.

## What you learned

`window`, `state`, `bind`, `computed`, `select`, `checkbox`, `row`, `disabled`, `confirm` and `message`.

Next: [A calculator with a window](https://asaan.devatstack.com/tutorials/51-calculator-window).
