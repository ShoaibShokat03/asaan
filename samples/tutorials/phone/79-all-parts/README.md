# All parts of a screen, group by group

An app is made of ready parts. When you have seen them once, you know what to take. You make an app that shows them, and that you can keep on your phone to look things up.

Do [A trip app with many screens](https://asaan.devatstack.com/tutorials/20-moving-between-screens) first.

## Step 1: the first screen

```js file parts.an
screen Main() {
  title("All parts")
  for one in ["Texts", "Fields", "Choices", "Numbers", "Lists"] {
    item(one)
  }
}
```

## Step 2: texts and signs

```js file parts.an
screen Main() {
  title("All parts")
  item("Texts and signs", icon: "book", onClick: () => Texts().open())
}

screen Texts() {
  title("Texts and signs")
  heading("A heading")
  text("Normal text. A long one goes on in the next line by itself.")
  row {
    icon("star")
    badge("New", kind: "good")
    avatar("Sara Khan")
  }
  alert("Something to know", kind: "info")
  alert("Something is wrong", kind: "bad")
  accordion("Do you deliver?") { text("Yes, in the whole city.") }
  button("A small message", onClick: () => toast("Saved"))
}
```

| I want to say | Take |
|---|---|
| something that is always there | `text` |
| one or two words, such as "New" | `badge` |
| something important on this screen | `alert`, with `info`, `good`, `warning` or `bad` |
| "it worked", and then go away | `toast` |
| more, but only for people who ask | `accordion` |

## Step 3: fields

```js file parts.an
screen Main() {
  title("All parts")
  item("Texts and signs", icon: "book", onClick: () => Texts().open())
  item("Fields", icon: "edit", onClick: () => Fields().open())
}

screen Texts() {
  title("Texts and signs")
  heading("A heading")
  text("Normal text. A long one goes on in the next line by itself.")
  row {
    icon("star")
    badge("New", kind: "good")
    avatar("Sara Khan")
  }
  alert("Something to know", kind: "info")
  alert("Something is wrong", kind: "bad")
  accordion("Do you deliver?") { text("Yes, in the whole city.") }
  button("A small message", onClick: () => toast("Saved"))
}

screen Fields() {
  state name = ""
  state news = true
  state size = "Small"
  state stars = 4
  state people = 2
  state extras: [string] = []

  title("Fields")
  input(label: "Name", bind: name)
  switch(label: "Send me news", bind: news)
  choice(label: "Size", options: ["Small", "Big"], bind: size)
  chips(label: "With", options: ["Milk", "Sugar", "Lemon"], bind: extras)
  stepper(label: "People", bind: people, min: 1, max: 12)
  rating(label: "How was it?", bind: stars)
  card("What you chose") {
    text("{name}, {size}, for {people}, {stars} stars")
    text(if extras.length == 0 { "Nothing extra" } else { extras.join(", ") })
  }
}
```

Each field has a `bind`. Change something, and the card below follows.

- Take `choice` for 2 to 4 answers: all are seen at once. For more, take `select`.
- `switch` works at once. `chips` lets a person choose several, and gives a list.
- `stepper` is good for small numbers. Nobody has to open the keyboard.

## Step 4: numbers

```js file parts.an
screen Main() {
  title("All parts")
  item("Texts and signs", icon: "book", onClick: () => Texts().open())
  item("Fields", icon: "edit", onClick: () => Fields().open())
  item("Numbers and charts", icon: "cart", onClick: () => Numbers().open())
}

screen Texts() {
  title("Texts and signs")
  heading("A heading")
  text("Normal text. A long one goes on in the next line by itself.")
  row {
    icon("star")
    badge("New", kind: "good")
    avatar("Sara Khan")
  }
  alert("Something to know", kind: "info")
  alert("Something is wrong", kind: "bad")
  accordion("Do you deliver?") { text("Yes, in the whole city.") }
  button("A small message", onClick: () => toast("Saved"))
}

screen Fields() {
  state name = ""
  state news = true
  state size = "Small"
  state stars = 4
  state people = 2
  state extras: [string] = []

  title("Fields")
  input(label: "Name", bind: name)
  switch(label: "Send me news", bind: news)
  choice(label: "Size", options: ["Small", "Big"], bind: size)
  chips(label: "With", options: ["Milk", "Sugar", "Lemon"], bind: extras)
  stepper(label: "People", bind: people, min: 1, max: 12)
  rating(label: "How was it?", bind: stars)
  card("What you chose") {
    text("{name}, {size}, for {people}, {stars} stars")
    text(if extras.length == 0 { "Nothing extra" } else { extras.join(", ") })
  }
}

screen Numbers() {
  state goal = 6
  title("Numbers and charts")
  stat("Sales today", "Rs 12,400", change: 12)
  ring(float(goal), max: 8, label: "Glasses of water")
  slider(label: "Glasses", bind: goal, min: 0, max: 8)
  progress(float(goal), max: 8, label: "The same as a line")
  chart(["Mo", "Tu", "We", "Th"], [4, 7, 5, 8], label: "Cups")
}
```

`ring` and `slider` have the same `goal`. Move one, and the other follows. `ring` and `progress` want a `float`, so `float(goal)` changes the whole number.

On your computer, a ring is only a text with percent. Movement and curves are on the real phone.

## Step 5: lists and groups

```js file parts.an
screen Main() {
  title("All parts")
  item("Texts and signs", icon: "book", onClick: () => Texts().open())
  item("Fields", icon: "edit", onClick: () => Fields().open())
  item("Numbers and charts", icon: "cart", onClick: () => Numbers().open())
  item("Lists and groups", icon: "menu", onClick: () => Lists().open())
}

screen Texts() {
  title("Texts and signs")
  heading("A heading")
  text("Normal text. A long one goes on in the next line by itself.")
  row {
    icon("star")
    badge("New", kind: "good")
    avatar("Sara Khan")
  }
  alert("Something to know", kind: "info")
  alert("Something is wrong", kind: "bad")
  accordion("Do you deliver?") { text("Yes, in the whole city.") }
  button("A small message", onClick: () => toast("Saved"))
}

screen Fields() {
  state name = ""
  state news = true
  state size = "Small"
  state stars = 4
  state people = 2
  state extras: [string] = []

  title("Fields")
  input(label: "Name", bind: name)
  switch(label: "Send me news", bind: news)
  choice(label: "Size", options: ["Small", "Big"], bind: size)
  chips(label: "With", options: ["Milk", "Sugar", "Lemon"], bind: extras)
  stepper(label: "People", bind: people, min: 1, max: 12)
  rating(label: "How was it?", bind: stars)
  card("What you chose") {
    text("{name}, {size}, for {people}, {stars} stars")
    text(if extras.length == 0 { "Nothing extra" } else { extras.join(", ") })
  }
}

screen Numbers() {
  state goal = 6
  title("Numbers and charts")
  stat("Sales today", "Rs 12,400", change: 12)
  ring(float(goal), max: 8, label: "Glasses of water")
  slider(label: "Glasses", bind: goal, min: 0, max: 8)
  progress(float(goal), max: 8, label: "The same as a line")
  chart(["Mo", "Tu", "We", "Th"], [4, 7, 5, 8], label: "Cups")
}

screen Lists() {
  state open = false
  title("Lists and groups")
  grid(columns: 2) {
    card("Mint") { text("Rs 95") }
    card("Black") { text("Rs 80") }
  }
  shelf {
    for name in ["Lahore", "Karachi", "Multan", "Quetta"] { card(name) { text("Shop") } }
  }
  item("With a text below", text: "And a sign", icon: "clock")
  button("From below", onClick: () => open = true)
  sheet("Hello", bind: open) {
    text("Tap beside it, and it goes away")
    button("Ready", kind: "main", onClick: () => open = false)
  }
}
```

- `grid` makes columns, and `shelf` a row that moves sideways.
- `sheet` comes from below while `open` is true.

## Common mistakes

| What you see | Why |
|---|---|
| the screen is full, and nobody finds anything | one screen, one job. Put the rest on another screen |
| "This must be `float`, but it is `int`" | write `float(goal)` |

## Try it yourself

- Add a screen "More" with `qr`, `steps` and `bubble`. They are in [Parts of a phone screen](https://asaan.devatstack.com/guide/phone-parts).
- Choose another color at the top: `app.color("#7c3aed")`. All parts follow.

## What you learned

Which part to take for which job.

Next: [A quiz](https://asaan.devatstack.com/tutorials/80-quiz).
