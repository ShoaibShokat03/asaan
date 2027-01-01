# Parts of a phone screen

A screen is made of ready parts: text, buttons, fields, lists, charts and many more. Write them below each other in the order in which a person should see them. They come with their look, their size and their colors, so you need no design.

## The parts

| Write | What it shows |
|---|---|
| `title("Notes")` | the title in the bar at the top. With `large: true` it is large above the parts, and gets small when the person scrolls |
| `text("Hello")`, `heading("Notes", level: 2)` | text |
| `button("Save", icon: "check", onClick: save)` | a button. With `kind: "main"` it has the main color, with `"danger"` red words. The `icon` can be left out |
| `input(label: "Name", bind: name)` | a text field |
| `textarea(label: "Notes", bind: notes)` | a field with many lines |
| `checkbox(label: "Done", bind: done)` | a box to check |
| `switch(label: "News", bind: news)` | on or off |
| `select(label: "Size", options: ["Small", "Big"], bind: size)` | one of several |
| `list(names, onOpen: (name) => show(name))` | a long list. One tap opens a line |
| `item("Ali", text: "Lahore", icon: "user", onClick: open)` | one ready row. Everything after the title can be left out, and `image` shows a picture instead of the icon |
| `card("Tea of the day") { }` | parts together in a thin round frame |
| `stat("Sales", "1,250", change: 12)` | a card with a large number. `change` is in percent: green when it is more, red when it is less. It can be left out |
| `icon("star", color: "#b7791f")` | one of the [icons of Asaan](design.md) |
| `tabs { tab("Home", icon: "home") { } }` | tabs. Directly in the screen they are [at the bottom](phone-screens.md#tabs-at-the-bottom) |
| `drawer("Tea House") { tab("Home", icon: "home") { } }` | a menu at the side, see [A menu at the side](phone-screens.md#a-menu-at-the-side) |
| `image("logo.png", label: "Our logo")` | a picture |
| `shimmer { }` | grey shapes of the parts inside, while something is loading |
| `tour([["Save", "Press it to save"]])` | shows a new person around, see below |
| `divider()` | a thin line |
| `column(gap: 2) { }`, `row(gap: 2) { }` | parts below or beside each other |

They work as in a [Windows app](windows-apps.md#the-parts). `size`, `menu`, `table` and `key` do not exist on a phone. When not everything fits, the screen scrolls.

## Which part for what?

| I want to show | Take |
|---|---|
| a few rows | `for` with `item` |
| hundreds of rows | `list`. It makes only the rows that can be seen |
| one important number | `stat`, or `counter` |
| how much of a goal is done | `ring`, or `progress` |
| numbers for days or months | `chart` |
| a yes or no | `switch` for a setting, `checkbox` in a form |
| one of 2 to 4 options | `choice`. For more, `select` or `radio` |
| several options | `chips` |
| a small extra question | `sheet` |

## Groups, suggestions and a tour

```js check
class Task {
  text: string
  day: string
}

screen Main() {
  let cities = ["Lahore", "Karachi", "Multan", "Islamabad"]
  state city = ""
  state tasks = [Task("Buy milk", "Today"), Task("Call Sara", "Today"), Task("Pay the rent", "Friday")]

  title("My week", large: true)
  tour([
    ["City", "Write the first letters of your city"],
    ["Add", "Press it for a new task"],
  ])
  row {
    stat("Tasks", "{tasks.length}")
    stat("Done", "80", change: 5)
  }
  input(label: "City", bind: city, suggest: cities)
  button("Add", onClick: () => tasks.add(Task("New task", "Friday")))
  list(tasks, row: (task) => task.text, group: (task) => task.day)
}
```

![The app My week: two numbers, a field for the city, the button Add, and a list with the groups Today and Friday](../../website/public/phone/week.webp)

- **Groups:** `group` gives the title of the group of an item. The titles stay at the top while their rows scroll. Sort the list first, because a title comes each time the group changes.
- **Suggestions:** `suggest` is a list of words. While a person writes, up to six of them that fit are shown below the field. The person can also write something else.
- **Tour:** each step has a title and a text. When the title is the text of a button, field or tab, a frame shows where that part is. The phone shows a tour once. When you change its texts, it comes once more. The phone on your computer shows it at each start, so you can try it.

## Choose, rate and write

```js check
screen Main() {
  state cups = 2
  state sugar = 1
  state stars = 0
  state size = "Small"
  state pay = "Cash"
  state extras: [string] = []
  state words: [string] = []
  state liked = false
  state day = ""

  title("Order tea")
  stepper(label: "Cups", min: 1, max: 9, bind: cups)
  slider(label: "Sugar", max: 5, bind: sugar)
  choice(label: "Size", options: ["Small", "Big"], bind: size)
  radio(label: "Pay with", options: ["Cash", "Card"], bind: pay)
  chips(label: "With", options: ["Milk", "Mint"], bind: extras)
  tags(label: "Notes for the kitchen", bind: words)
  input(label: "Day", type: "date", bind: day)
  rating(label: "How was the last one?", bind: stars)
  like(label: "My favourite shop", bind: liked)
  slideTo("Slide to order", onClick: () => {
    toast("Your order is sent")
    celebrate()
  })
}
```

| Write | What it shows | The `state` is |
|---|---|---|
| `slider(label: "Volume", max: 100, bind: volume)` | a line with a knob. Also `min` and `step` | a whole number |
| `stepper(label: "Cups", min: 1, max: 9, bind: cups)` | a number with less and more. Also `step` | a whole number |
| `rating(label: "How was it?", bind: stars)` | five stars. `max` changes how many | a whole number |
| `choice(label: "Size", options: ["Small", "Big"], bind: size)` | a few options side by side | text |
| `radio(label: "Size", options: ["Small", "Big"], bind: size)` | the options below each other | text |
| `chips(label: "With", options: ["Milk", "Sugar"], bind: extras)` | options, and several can be chosen | a list of text |
| `tags(label: "Words", bind: words)` | words that the person writes. A tap takes one away | a list of text |
| `like(label: "I like it", bind: liked)` | a heart | true or false |
| `input(label: "Day", type: "date", bind: day)` | the calendar of the phone, like `2026-12-31`. With `"time"` its clock, like `09:30`. With `"search"` a field for searching | text |
| `slideTo("Slide to pay", onClick: pay)` | a knob to move to the other end, so nobody does it by accident | |

Two short words for events:

- `toast("Saved")` shows a small text for a moment.
- `celebrate()` lets colored paper fall once, for example after an order. The phone on your computer does not show it.

## Numbers, charts and messages

```js check
screen Main() {
  title("My shop")
  row {
    ring(70, label: "Goal")
    ring(12, label: "Orders", max: 40)
  }
  progress(40, label: "Packed")
  counter(1250, label: "Visitors")
  chart(["May", "June", "July"], [120, 150, 90], label: "Sales")
  spark([3, 5, 4, 8], label: "This week")
  heat([0, 2, 5, 1, 3, 0, 4], label: "Orders each day")
  steps(["Cart", "Address", "Pay"], at: 1)
  bubble("Is it ready?")
  bubble("Yes, come!", mine: true)
  qr("https://example.com", label: "Our website")
}
```

| Write | What it shows |
|---|---|
| `ring(70, label: "Steps")`, `progress(40, label: "Done")` | how much is done, as a ring or a line. It is of 100, or of `max` |
| `counter(1250, label: "Visitors")` | a large number that counts up to its new value |
| `chart(["May", "June"], [120, 150], label: "Sales")` | bars. With `kind: "line"` a line |
| `spark([3, 5, 4, 8], label: "This week")` | a small line without names |
| `heat([0, 2, 5, 1], label: "This month")` | a square for each day, darker when the number is larger |
| `steps(["Cart", "Address", "Pay"], at: 1)` | where the person is. The first step is 0 |
| `badge("New", kind: "good")`, `alert("Saved", kind: "good")` | a small word, or a message in the screen. `kind`: `"info"`, `"good"`, `"warning"` or `"bad"` |
| `done("Order sent")`, `loading("One moment")` | a large check mark, or a turning ring with a text |
| `ticker("Sale today")` | a text that moves sideways |
| `avatar("Sara Khan")`, `avatars(["Sara Khan", "Ali"])` | the first letters of a name in a circle, or its `image`. And several people |
| `bubble("Hello", mine: true)` | a message of a chat. Without `mine` it is from the other person |
| `qr("https://example.com", label: "Our website")` | a QR code |

## Days, photos and sounds

```js
screen Main() {
  state day = ""
  state price = [0, 500]

  cover("garden.jpg", label: "Our garden", title: "Tea garden", text: "Open until 10 in the evening")
  banner("Free tea today", text: "For each new guest", icon: "gift", button: "Show", onClick: () => Offer().open())
  calendar(label: "When do you come?", marks: ["2027-02-14"], bind: day)
  range(label: "Price", max: 500, step: 10, bind: price)
  timeline(["Ordered", "Packed", "On the way"], times: ["09:00", "10:30"])
  countdown(time.tomorrow, label: "The offer ends in")
  gallery(["one.jpg", "two.jpg", "three.jpg"], label: "Our guests")
  compare("before.jpg", "after.jpg", label: "The new kitchen")
  player("song.mp3", label: "Morning song")
}

screen Offer() {
  title("Free tea")
  text("Show this at the door.")
}
```

| Write | What it shows |
|---|---|
| `cover("garden.jpg", label: "Our garden", title: "Tea garden")` | a large picture, for the top of a screen. It gets smaller when the person scrolls. `title` and `text` stand on it |
| `banner("Free tea", text: "Today", button: "Show", onClick: show)` | a message with a button. Only the title is needed. `button` and `onClick` come together |
| `calendar(label: "Day", bind: day)` | a whole month. `day` is text like `2027-02-14`, and empty at the start. Days in `marks` get a small dot |
| `range(label: "Price", max: 500, bind: price)` | a line with two knobs. `price` is a list of two whole numbers: from and to. Also `min` and `step` |
| `timeline(["Ordered", "Packed"], times: ["09:00", "10:30"])` | what happened, one below the other. `times` can be left out, or have fewer |
| `countdown(sale.ends, label: "The sale ends in")` | the time that is left until this `time`. At the end it stays at zero |
| `gallery(photos, label: "Our trip")` | many pictures, three beside each other. A tap shows one large, and a finger to the side the next one |
| `compare("before.jpg", "after.jpg", label: "Our kitchen")` | two pictures over each other. A finger moves the line between them |
| `player("song.mp3", label: "Morning song")` | plays a sound: play, pause, and a line to jump. It stops when the screen closes |

- Pictures and sounds can be files beside your program, or names that `camera()`, `choosePhoto()` and `record()` gave.
- The phone on your computer shows them in a simple way: the calendar has `−` and `+` for one day, and the countdown does not run.

## Letters at the side of a long list

```js check
class Person {
  name: string
}

screen Main() {
  let people = [Person("Ali"), Person("Bilal"), Person("Sara"), Person("Zara")]

  title("People")
  list(people, row: (person) => person.name, letters: true)
}
```

With `letters: true`, the first letters of the rows stand at the side. A finger on a letter jumps to its first row. Sort the list by that text first. It looks at the first 5000 rows.

## Places for parts

```js check
screen Main() {
  state names = ["Sara", "Ali", "Umar"]
  state open = false

  title("Friends")
  refresh(async () => {
    await sleep(500)
    names = ["Sara", "Ali", "Umar"]
  })
  grid(columns: 2) {
    card("Tea") { text("Hot") }
    card("Bread") { text("Fresh") }
  }
  shelf {
    card("One") { text("First") }
    card("Two") { text("Second") }
  }
  accordion("When are you open?") { text("Every day from 9 to 5") }
  list(names, onSwipe: (name) => names = names.filter((n) => n != name))
  button("Filter", onClick: () => open = true)
  sheet("Filter", bind: open) {
    button("Close", onClick: () => open = false)
  }
  button("Add", icon: "plus", floating: true, onClick: () => names.add("Zain"))
}
```

- **`refresh`**: pulling the screen down runs this function, to load again.
- **`grid(columns: 2) { }`** puts parts into columns, and **`shelf { }`** into a row that moves sideways.
- **`accordion("Title") { }`** opens and closes with a tap. With `open: true` it is open at the start.
- **`sheet("Title", bind: open) { }`** comes up from below while `open` is true. When the person sends it away, `open` is false.
- **`onSwipe`** of a `list` runs when a row is moved far to the side. Take the item out of the list there.
- **`floating: true`** keeps a `button` at the bottom, over the parts. It goes away while the keyboard is open, so it does not cover the field.

## While something loads

For a part of a screen that loads, show `shimmer` with parts that look like the real ones:

```js check
screen Main() {
  state names: [string] = []
  state loading = true

  title("Friends")
  button("Load", onClick: async () => {
    loading = true
    await sleep(2000)
    names = ["Ali", "Sara"]
    loading = false
  })
  if loading {
    shimmer {
      item("A name", icon: "user")
      item("Another name", icon: "user")
    }
  } else {
    for name in names { item(name, icon: "user") }
  }
}
```

More about waiting is in [Loading and movement](phone-look.md#loading-and-movement).

**Step by step:** [A tea shop app](../tutorials/19-tea-shop-app.md)
