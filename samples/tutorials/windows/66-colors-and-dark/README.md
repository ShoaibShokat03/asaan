# 66. Colors and the dark look

Colors help people to see what matters: red is late, green has time. And in the evening, many people like a dark window. You make a list of bills with both.

Do [A to-do list](https://asaan.devatstack.com/tutorials/54-to-do-list) first.

## Step 1: colors that say something

```js file bills.an
class Bill {
  name: string
  days: int // until it must be paid. Less than 0: late
}

fn wordOf(days: int): string {
  return if days < 0 { "{-days} days late" } else if days == 0 { "today" } else { "in {days} days" }
}

fn colorOf(days: int): string {
  return if days < 0 { "#fdecea" } else if days < 4 { "#fff4e5" } else { "#eaf6ee" }
}

window Main() {
  let bills = [Bill("Water", -3), Bill("Internet", 2), Bill("School", 14)]

  title("Bills")
  size(440, 340)
  heading("Bills", level: 2, color: "#0b5d4e")
  for bill in bills {
    row(background: colorOf(bill.days)) {
      text(bill.name)
      text(wordOf(bill.days), color: if bill.days < 0 { "#b42318" } else { "#1a7f37" })
    }
  }
  button("Pay all", color: "#0b5d4e", onClick: async () => { await message("Not today") })
}
```

- A color is written like in web pages: `#` and six signs, two each for red, green and blue.
- The background is very light, and the text is strong. The other way around, nobody can read it.
- **Never say something with color alone.** Some people cannot see the difference between red and green. So the words "3 days late" are there too.

## Step 2: let people choose

```js file bills.an
class Setting {
  id: int
  name: string
  value: string
}

table settings of Setting {
  id: auto
  name: unique, max 50
}

async fn setting(name: string, normal: string): string fails {
  return (try await db.one<Setting>((one) => one.name == name))?.value ?? normal
}

async fn keep(name: string, value: string) fails {
  try await db.save<Setting>(by: "name", name: name, value: value)
}

class Bill {
  name: string
  days: int // until it must be paid. Less than 0: late
}

fn wordOf(days: int): string {
  return if days < 0 { "{-days} days late" } else if days == 0 { "today" } else { "in {days} days" }
}

fn colorOf(days: int): string {
  return if days < 0 { "#fdecea" } else if days < 4 { "#fff4e5" } else { "#eaf6ee" }
}

window Main() {
  let bills = [Bill("Water", -3), Bill("Internet", 2), Bill("School", 14)]
  load saved = setting("dark", normal: "system")
  load color = setting("accent", normal: "#0b5d4e")
  state dark = saved
  state accent = color

  title("Bills")
  size(440, 340)
  if dark == "dark" { darkMode(true) }
  if dark == "light" { darkMode(false) }
  heading("Bills", level: 2, color: accent)
  for bill in bills {
    row(background: colorOf(bill.days)) {
      text(bill.name)
      text(wordOf(bill.days), color: if bill.days < 0 { "#b42318" } else { "#1a7f37" })
    }
  }
  button("Pay all", color: accent, onClick: async () => { await message("Not today") })
  row {
    select(label: "Look", options: ["system", "light", "dark"], bind: dark)
    select(label: "Color", options: ["#0b5d4e", "#1d4ed8", "#9a3412"], bind: accent)
    button("Keep it", onClick: async () => {
      try await keep("dark", value: dark)
      try await keep("accent", value: accent)
      await message("It looks like this the next time too")
    })
  }
}
```

- Without `darkMode`, your window follows Windows by itself: dark there, dark here. That is the best start.
- `darkMode(true)` is always dark, and `darkMode(false)` always light.
- You do not write a second set of colors. In the dark look, Asaan makes your light backgrounds dark, and the texts lighter.
- The choice goes into the table `settings`. The next start reads it. `db.save` with `by: "name"` writes a new row, or changes the old one.

## Step 3: a part with its own name

```js file bills.an
class Setting {
  id: int
  name: string
  value: string
}

table settings of Setting {
  id: auto
  name: unique, max 50
}

async fn setting(name: string, normal: string): string fails {
  return (try await db.one<Setting>((one) => one.name == name))?.value ?? normal
}

async fn keep(name: string, value: string) fails {
  try await db.save<Setting>(by: "name", name: name, value: value)
}

class Bill {
  name: string
  days: int // until it must be paid. Less than 0: late
}

view Line(bill: Bill, accent: string) {
  row(background: colorOf(bill.days)) {
    text(bill.name)
    text(wordOf(bill.days), color: if bill.days < 0 { "#b42318" } else { accent })
  }
}

fn wordOf(days: int): string {
  return if days < 0 { "{-days} days late" } else if days == 0 { "today" } else { "in {days} days" }
}

fn colorOf(days: int): string {
  return if days < 0 { "#fdecea" } else if days < 4 { "#fff4e5" } else { "#eaf6ee" }
}

window Main() {
  let bills = [Bill("Water", -3), Bill("Internet", 2), Bill("School", 14)]
  load saved = setting("dark", normal: "system")
  load color = setting("accent", normal: "#0b5d4e")
  state dark = saved
  state accent = color

  title("Bills")
  size(440, 340)
  if dark == "dark" { darkMode(true) }
  if dark == "light" { darkMode(false) }
  heading("Bills", level: 2, color: accent)
  for bill in bills { Line(bill, accent: accent) }
  button("Pay all", color: accent, onClick: async () => { await message("Not today") })
  row {
    select(label: "Look", options: ["system", "light", "dark"], bind: dark)
    select(label: "Color", options: ["#0b5d4e", "#1d4ed8", "#9a3412"], bind: accent)
    button("Keep it", onClick: async () => {
      try await keep("dark", value: dark)
      try await keep("accent", value: accent)
      await message("It looks like this the next time too")
    })
  }
}
```

`Line` is a `view`: a piece of a window with its own name. Now `Main` is easy to read, and a change to the line is made in one place.

## Common mistakes

| What you see | Why |
|---|---|
| the text is hard to read | text and background are too near. Try it in the dark look too |
| everything is colored | then nothing is important. Take one color for buttons, and red only for problems |

## Try it yourself

- Add a third look of your own, with other colors.
- Sort the bills, so that the late ones are at the top.

## What you learned

Colors for texts, buttons and backgrounds, `darkMode`, keeping a setting, and `view`.

Next: [A large form](https://asaan.devatstack.com/tutorials/67-large-form).
