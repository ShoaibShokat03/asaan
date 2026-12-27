# Phone apps

You write the screens of a phone app with `screen`, and see them in a phone on your computer. The buttons and fields are real ones. There is no browser and no web page inside.

**This part is still being built, and comes with the next setup.** The setup of 0.9.1 does not know `screen` yet. The phone on your computer works on Windows. You can also make an app for a real Android phone, see [On a real phone](#on-a-real-phone). A screen cannot call your server yet.

```js check
screen Main() {
  title("Counter")
  state count = 0

  heading("Count: {count}")
  button("Add", kind: "main", onClick: () => count += 1)
}
```

Try it with `asaan run counter.an`. With `asaan dev counter.an` the phone opens again after every change.

The app starts with the screen `Main`. When `count` changes, the screen changes by itself, as in a [page](live-screens.md).

## The phone on your computer

| Key | What it does |
|---|---|
| Escape | goes back, like the back button of a phone |
| F2 | a larger phone, and small again |
| F3 | turns the phone |
| F4 | changes between light and dark |

The X of the window closes the whole app.

## The parts

| Write | What it shows |
|---|---|
| `title("Notes")` | the title in the bar at the top |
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
| `icon("star", color: "#b7791f")` | one of the [icons of Asaan](design.md) |
| `tabs { tab("Home", icon: "home") { } }` | tabs. Directly in the screen they are at the bottom, see below |
| `image("logo.png", label: "Our logo")` | a picture |
| `divider()` | a thin line |
| `column(gap: 2) { }`, `row(gap: 2) { }` | parts below or beside each other |

They work as in a [Windows app](windows-apps.md#the-parts). `size`, `menu`, `table` and `key` do not exist on a phone. When not everything fits, the screen scrolls.

## Icon, first picture and color

```text
app.name("Tea House")
app.icon("logo.png")
app.color("#a63e14")
app.version("1.2.0")
```

- `app.icon` is a .png or .jpg beside your program, best 512 by 512. Asaan makes the round icon of the phone from it, and the first picture that is shown while the app starts. Without it, the icon is the first letter of the name.
- [Dates and times](time.md) use the clock of the phone. `app.zone("+05:00")` chooses another one.
- `app.color` is the main color: main buttons, switches, the open tab, and the first picture. The dark look gets a lighter one by itself. Without it, the color is green.

## Tabs at the bottom

Write `tabs` directly in a screen, and they stand at the bottom, as in most phone apps. What is outside of `tabs` is shown with every tab:

```js check
class Tea {
  name: string
  about: string
}

screen Main() {
  state teas = [Tea("Green tea", "Fresh, from Hunza"), Tea("Kahwa", "With almonds")]
  state orders: [string] = []
  state news = true

  title("Tea House")
  tabs {
    tab("Menu", icon: "cup") {
      card("Tea of the day") {
        text("Kahwa with almonds and honey.")
        button("Order", kind: "main", icon: "cart", onClick: () => orders.add("Kahwa"))
      }
      for tea in teas {
        item(tea.name, text: tea.about, icon: "cup", onClick: () => orders.add(tea.name))
      }
    }
    tab("Orders", icon: "cart") {
      list(orders, text: (o) => "On its way", icon: (o) => "clock", label: "Your orders", empty: "No orders yet")
    }
    tab("Settings", icon: "settings") {
      switch(label: "News from the shop", bind: news)
    }
  }
}
```

- Three to five tabs with one short word are best.
- Inside a `card`, `row` or `column`, `tabs` stand above their parts.
- `list` can have a second `text` and an `icon` for each row, and `empty`: what it says when there is nothing.
- For a few rows take `for` with `item`. For hundreds take `list`: it makes only the rows that can be seen.

## Notifications and reminders

```js check
screen Main() {
  title("Water")
  state text = ""

  button("Tea is ready", onClick: () => notify("Tea is ready", text: "It is in the kitchen"))

  input(label: "Remind me of", bind: text)
  button("Tomorrow at 9", kind: "main", disabled: text == "", onClick: () => {
    remind(text, at: time.tomorrow.clock(9))
  })
  button("Water every day at 10", onClick: () => remind("Drink water", at: time.today.clock(10), every: "day", name: "water"))
  button("No more water", onClick: () => cancelReminder("water"))
}
```

| Write | What it does |
|---|---|
| `notify("Tea is ready", text: "...")` | shows a notification now |
| `remind("Drink water", at: time.tomorrow.clock(9))` | shows it at this [time](time.md) |
| `remind(..., every: "day")` | shows it again and again: `"hour"`, `"day"`, `"week"`, `"month"` or `"year"` |
| `cancelReminder("Drink water")` | stops it, and takes it away from the list of the phone |

- The phone itself keeps the reminders. They need no internet, no server and no Google, and come also when the app is closed or the phone was off. One that was missed comes when the phone is on again.
- A reminder has one name. Without `name`, its title is the name. A new one with the same name takes the place of the old one, so nothing comes twice.
- The phone asks the person once if the app may show notifications. Asaan does that at the first `notify` or `remind`. After a no, the app shows a message with a button to the settings.
- A tap on a notification opens the app.
- A time that is already over: the reminder comes at once. With `every`, it comes at the next time.
- Some phones stop apps to save battery, or when a person stops the app by force in the settings. Then reminders come again after the app was opened.
- `notify` can also have a `name`. Then a new one takes the place of the old one, for example for a score.
- The phone on your computer shows a small card at the top. It keeps reminders only while the app is open.
- For the Play shop of Google: it allows reminders at the exact minute only in apps whose main work is reminders, alarms or a calendar.

Messages that a server sends to a phone (push) do not exist yet.

## More than one screen

Open another screen with `.open()`. It gets its inputs like a function:

```js check
class Friend {
  name: string
  city: string
}

screen Main() {
  let friends = [Friend("Ali", "Lahore"), Friend("Sara", "Karachi")]
  title("Friends")
  list(friends, row: (f) => f.name, label: "All", onOpen: (f) => Details(f).open())
}

screen Details(friend: Friend) {
  title(friend.name)
  text("Lives in {friend.city}")
  button("Ready", onClick: () => close())
}
```

The new screen has an arrow at the top. The arrow, Escape and `close()` go back, and the screen before is as you left it.

## Data on the phone

A table with `on phone` is stored on the phone itself. It works without internet, and is still there after a restart:

```js check
class Note {
  id: int
  text: string
}

table notes of Note on phone { id: auto }

screen Main() {
  state word = ""
  state notes = try await db.all<Note>()

  title("Notes")
  input(label: "New note", bind: word)
  button("Save", kind: "main", disabled: word == "", onClick: async () => {
    try await db.insert<Note>(text: word)
    word = ""
    notes = try await db.all<Note>()
  })
  list(notes, row: (n) => n.text, label: "Your notes")
}
```

Everything from [Database](database.md) works there. On your computer the data is in the file `phone.db`, in the folder where you start the app. On a real phone it is inside the app:

- Other apps cannot read it.
- It stays when you install a newer version of your app. New fields and tables are added by themselves, as in [Database](database.md).
- When a person deletes the app, its data is deleted too. There is no copy anywhere else yet.

## A website and an app in one file

`screen` can stand in the same file as `page`, `api` and `server fn`:

```js check
class Post {
  id: int
  title: string
}

class Draft {
  id: int
  title: string
}

table posts of Post { id: auto }
table drafts of Draft on phone { id: auto }

fn nice(title: string): string { return title.trim().upper() }

page "/" () allow public {
  title("Posts")
  for post in try await db.all<Post>() { text(nice(post.title)) }
}

screen Main() {
  state drafts = try await db.all<Draft>()
  title("Drafts")
  for draft in drafts { text(nice(draft.title)) }
}
```

`asaan run` starts the server and shows the phone. They are two programs:

- Functions and classes, like `nice`, can be used by both.
- What only the server uses is not in the app: its pages, its tables, its secrets.
- A table is on the server, or `on phone`. Each side uses only its own.
- When you close the phone, the server still runs.

`asaan build` makes the server. When a file has only screens, it makes a program that shows the phone.

## On a real phone

```text
asaan build counter.an --android
```

This makes `counter.apk`, an app for phones with Android 8 or newer and a 64-bit ARM processor. Most phones have one. Copy the file to the phone and open it there. Android asks once if you allow apps from this place.

All the parts above work on it, and tables with `on phone`. Calls to a server come later. Asaan tells you when your app uses something that is missing.

You write nothing for these things. Every app has them:

- **Safe areas.** Your parts stay away from the camera, the round corners, the bars of the phone and the keyboard. The field where a person writes stays visible.
- **The right keyboard** for `type: "email"`, `"number"`, `"tel"`, `"url"` and `"password"`.
- **Light or dark**, like the phone, and letters as big as the person chose.
- **Loading and mistakes.** When a new screen needs longer to open, the app shows that it is loading. When it cannot open, the app says why, with a button "Try again".
- **Long lists are fast**, because only the rows that can be seen are made.
- **Tablets:** the parts do not get wider than is good to read.
- **Few permissions:** the app asks for nothing, not even for the internet.
- **Buttons and fields** are big enough for a finger and have names for people who cannot see the screen.

You need the Android tools (the NDK, a JDK, the build tools and a platform), and the source of [SQLite](https://sqlite.org/download.html) when your app has a table. Asaan does not install them yet. The setting `ASAAN_ANDROID` is the folder with them, and in it are the folders `ndk`, `jdk`, `bt/android-14`, `pf/android-34`, and `sqlite` with the file `sqlite3.c`. The first app with a table takes half a minute longer.

- `app.name("Counter")` is the name below the icon. For a new version of your app, make `app.version("1.0.1")` higher.
- What the app prints is in the log of the phone.
- The app is signed with a key for trying, in `.asaan` in your user folder. It is not for the Play Store.
