# 65. Windows that give a value back

A program often opens a small window, and needs an answer from it: which meal, which table, which name? You make a guest list with such windows, and one of them works for every question.

You need to know [windows](https://asaan.devatstack.com/tutorials/16-windows-app) and [lists](https://asaan.devatstack.com/tutorials/54-to-do-list).

## Step 1: one object, two windows

```js file guests.an
// A value that a small window can change.
class Choice { var value: string }

class Guest {
  name: string
  meal: Choice
}

window Main() {
  state guests = [Guest("Sara", Choice("?")), Guest("Ali", Choice("?"))]
  state chosen: Guest? = null

  title("Guests")
  size(460, 380)
  table(["Name", "Meal"], guests, row: (one) => [one.name, one.meal.value], bind: chosen, label: "Guests")
  row {
    button("Meal", disabled: chosen == null, onClick: () => { if chosen != null { Meals(chosen.meal).open() } })
  }
}

window Meals(choice: Choice) {
  state chosen: string? = null

  fn ready() {
    if chosen == null { return }
    choice.value = chosen
    close()
  }

  title("Which meal?")
  size(300, 320)
  text("Now: {choice.value}")
  list(["Rice", "Fish", "Salad", "Soup"], bind: chosen, onOpen: (one) => ready(), label: "Choose")
  row {
    button("Take it", kind: "main", disabled: chosen == null, onClick: ready)
    button("Cancel", key: "Ctrl+W", onClick: () => close())
  }
}
```

- A window cannot `return` a value, because it stays open while the rest goes on.
- So you give it an **object**. `chosen.meal` is a `Choice`, and both windows hold the same one. When the small window changes `value`, the table shows it at once.
- `bind: chosen` is the line that is marked. `onOpen` is a double click, or Enter.
- "Cancel" changes nothing. It only closes.

## Step 2: one window for all questions

`Meals` knows only meals. For the tables, we would write nearly the same window again. Better: give it the question and the answers.

```js file guests.an
// A value that a small window can change.
class Choice { var value: string }

class Guest {
  name: string
  meal: Choice
  place: Choice
}

window Main() {
  state guests = [Guest("Sara", Choice("?"), Choice("?")), Guest("Ali", Choice("?"), Choice("?"))]
  state chosen: Guest? = null

  title("Guests")
  size(460, 380)
  table(["Name", "Meal", "Table"], guests, row: (one) => [one.name, one.meal.value, one.place.value], bind: chosen, label: "Guests")
  row {
    button("Meal", disabled: chosen == null, onClick: () => { if chosen != null { Pick("Which meal?", ["Rice", "Fish", "Salad", "Soup"], chosen.meal).open() } })
    button("Table", disabled: chosen == null, onClick: () => { if chosen != null { Pick("Which table?", ["At the window", "In the middle", "Outside"], chosen.place).open() } })
  }
}

// Asks for one of several. Good for each program.
window Pick(question: string, options: [string], choice: Choice) {
  state chosen: string? = null

  fn ready() {
    if chosen == null { return }
    choice.value = chosen
    close()
  }

  title(question)
  size(300, 320)
  text("Now: {choice.value}")
  list(options, bind: chosen, onOpen: (one) => ready(), label: "Choose")
  row {
    button("Take it", kind: "main", disabled: chosen == null, onClick: ready)
    button("Cancel", key: "Ctrl+W", onClick: () => close())
  }
}
```

`Pick` knows nothing about guests. You can copy it into your next program, and it works there too.

## Step 3: a window that stays open

```js file guests.an
// A value that a small window can change.
class Choice { var value: string }

class Guest {
  name: string
  meal: Choice
  place: Choice
}

class Party {
  var guests: [Guest] = []
  fn add(name: string) { this.guests = [...this.guests, Guest(name, Choice("?"), Choice("?"))] }
}

window Main() {
  state party = Party()
  state chosen: Guest? = null

  title("Guests")
  size(460, 380)
  table(["Name", "Meal", "Table"], party.guests, row: (one) => [one.name, one.meal.value, one.place.value], bind: chosen, label: "Guests")
  row {
    button("New guest", onClick: () => NewGuest(party).open())
    button("Meal", disabled: chosen == null, onClick: () => { if chosen != null { Pick("Which meal?", ["Rice", "Fish", "Salad", "Soup"], chosen.meal).open() } })
    button("Table", disabled: chosen == null, onClick: () => { if chosen != null { Pick("Which table?", ["At the window", "In the middle", "Outside"], chosen.place).open() } })
  }
}

// Asks for one of several. Good for each program.
window Pick(question: string, options: [string], choice: Choice) {
  state chosen: string? = null

  fn ready() {
    if chosen == null { return }
    choice.value = chosen
    close()
  }

  title(question)
  size(300, 320)
  text("Now: {choice.value}")
  list(options, bind: chosen, onOpen: (one) => ready(), label: "Choose")
  row {
    button("Take it", kind: "main", disabled: chosen == null, onClick: ready)
    button("Cancel", key: "Ctrl+W", onClick: () => close())
  }
}

window NewGuest(party: Party) {
  state name = ""
  computed clean = name.trim()
  computed double = party.guests.any((one) => one.name.lower() == clean.lower())

  title("New guest")
  size(360, 190)
  input(label: "Name", bind: name)
  if double { text("{clean} is in the list already", color: "#b42318") }
  row {
    button("Add", kind: "main", disabled: clean == "" || double, onClick: () => {
      party.add(clean)
      name = ""
    })
    button("Ready", onClick: () => close())
  }
}
```

- `Party` holds the whole list. `NewGuest` gets it, and can call `add`.
- After "Add", the window stays, and the field is empty again. So ten guests need ten names, and not ten times opening a window.
- `computed double` looks while you type if the name is there already.

## Common mistakes

| What you see | Why |
|---|---|
| "A window cannot take a function" | give it an object, and change that |
| the first window does not change | the window got a text or a number. That is a copy. Give it an object |

## Try it yourself

- Mark the old value in `Pick` when it opens: `state chosen: string? = choice.value`.
- Write a window `Ask` with one input. It changes the name of a guest.

## What you learned

Sharing an object between windows, a window for any question, and one that stays open.

Next: [Colors and the dark look](https://asaan.devatstack.com/tutorials/66-colors-and-dark).
