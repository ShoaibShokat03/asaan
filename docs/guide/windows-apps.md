# Windows apps

An Asaan program can open real windows, with the real buttons and text fields of Windows. There is no browser and no web page inside.

This part is new and still small. It works only on Windows. To make an app step by step, follow the tutorial [Your first Windows app](../tutorials/16-windows-app.md).

```js check
window Main() {
  title("Counter")
  size(300, 200)
  state count = 0

  heading("Count: {count}")
  button("Add", onClick: () => count += 1)
}
```

The program starts with the window `Main`. Try it with `asaan run counter.an`. With `asaan build counter.an` you get one `.exe` file. It starts with a double click, and other computers do not need Asaan for it.

When `count` changes, the window changes by itself, as in a [page](live-screens.md).

## The parts

| Write | What it shows |
|---|---|
| `text("Hello")` | text. A long one goes on in the next line |
| `heading("Notes", level: 2)` | a large text. Level 1 is the largest |
| `button("Save", onClick: save)` | a button. With `disabled: true` nobody can click it |
| `button("Save", kind: "main", onClick: save)` | the button that the Enter key clicks too |
| `input(label: "Name", bind: name)` | a text field. `placeholder: "..."` shows a hint, `type: "password"` hides the letters |
| `textarea(label: "Notes", bind: notes)` | a field with many lines. With `rows: 5` it is 5 lines high. Without it, it takes the space that is left in the window |
| `checkbox(label: "Done", bind: done)` | a box to check, for a `bool` |
| `select(label: "Size", options: ["Small", "Big"], bind: size)` | one of several |
| `list(names, bind: chosen)` | a list to choose from. See [Lists and tables](#lists-and-tables) |
| `table(["Name", "Price"], items, ...)` | the same, with columns. A click on a title sorts it |
| `tabs { tab("First") { } }` | pages behind each other, with their titles above. See [Tabs](#tabs) |
| `image("logo.png", label: "Our logo")` | a picture. See [Pictures](#pictures) |
| `menu("File") { }` | a menu at the top. See [Menus and shortcuts](#menus-and-shortcuts) |
| `column(gap: 2) { }` | parts below each other |
| `row(gap: 2) { }` | parts beside each other. Fields take the space that is left |

- `gap`, `padding` and `width` are in steps of 4 pixels. `width: 50` is 200 pixels.
- `bind` joins a field with a `state`, or with a `var` field of an object. When one changes, the other changes too.
- In a `textarea`, a new line is `"\n"` in your text, also when the file had the longer line ends of Windows.
- `title("...")` is the text at the top. `size(400, 300)` is the size inside the window, in pixels. On a screen with larger letters, the window is larger too.
- When not everything fits, the window gets a scroll bar.
- When the title is in Urdu or Arabic, the window starts at the right side.

You can use `if`, `for` and `match` between the parts, and make your own parts with `view`:

```js check
class Task {
  var name: string
  var done: bool = false
}

view Line(task: Task, onRemove: fn()) {
  row {
    checkbox(label: task.name, bind: task.done)
    button("Remove", onClick: onRemove)
  }
}

window Main() {
  state word = ""
  state tasks: [Task] = []
  computed open = tasks.filter((t) => !t.done).length

  fn add() {
    tasks.add(Task(word))
    word = ""
  }

  title("Tasks")
  row {
    input(label: "New task", bind: word)
    button("Add", kind: "main", disabled: word == "", onClick: add)
  }
  for i, task in tasks {
    Line(task, onRemove: () => { tasks.remove(i) })
  }
  text("{open} to do")
}
```

## Lists and tables

```js check
class Item {
  var name: string
  var price: int
}

window Main() {
  state items = [Item("Tea", 50), Item("Milk", 200)]
  state chosen: Item? = null
  state search = ""
  computed found = items.filter((item) => item.name.lower().contains(search.lower()))

  title("Shop")
  input(label: "Search", bind: search)
  table(["Name", "Price"], found,
    row: (item) => [item.name, "{item.price}"],
    bind: chosen,
    onOpen: (item) => Edit(item).open())
  if chosen != null { text("Chosen: {chosen.name}") }
}

window Edit(item: Item) {
  title("Edit")
  input(label: "Name", bind: item.name)
}
```

- `row` gives the text of one item: one text for a `list`, a list of texts for a `table`. A list of plain text needs no `row`.
- `bind` is the item that the person chose. Its type has a `?`, because at first nothing is chosen.
- `onOpen` runs after a double click, or the Enter key.
- When you remove the chosen item from your list, write `chosen = null` too.
- **A click on the title of a column sorts the table.** A second click turns it around, and a third shows your own order again. Numbers such as `"1,200"`, `"$20"` and `"12%"` are sorted as numbers. Only the rows on the screen move: your list stays as it is. `sort: false` turns it off.
- A list takes the space that is left in the window. `height: 50` makes it 200 pixels high.
- `row` runs only for the rows that can be seen. So 100,000 items are no problem.

## Colors and the dark look

```js check
window Main() {
  state dark = false
  state late = true

  title("Bills")
  darkMode(dark)
  menu("View") { checkbox(label: "Dark", bind: dark) }
  column(background: "#fdecea") {
    heading("Water", level: 2)
    text(late ? "Late" : "Paid", color: late ? "#b42318" : "#1a7f37")
  }
  button("Pay", color: "#1a7f37", onClick: () => late = false)
}
```

- `color` is for the letters of a `text` or `heading`, and for a whole `button`. `background` is what is behind a `row` or `column`.
- Letters on a `background` or on a `button` become black or white by themselves, so that people can read them.
- **An app is dark when Windows is dark.** Write your colors only for the light look. Asaan makes the dark ones from them.
- `darkMode(dark)` lets your app decide, with `true` or `false`. `darkMode(false)` keeps it always light.
- Windows before version 1903 always shows the light look. When a person chose strong contrast in Windows, Windows chooses all colors.
- Messages and the window to choose a file stay light.

## Every second: `timer`

```js check
window Main() {
  state seconds = 0
  state runs = false

  timer 1000 { if runs { seconds += 1 } }

  title("Clock")
  heading("{seconds} seconds")
  button(runs ? "Stop" : "Start", onClick: () => runs = !runs)
}
```

- The number is in milliseconds. 1000 is one second, and 50 is the smallest.
- It runs while the window is open. The first time is after one second, not at once.
- It can wait for files, the database or the internet with `await`. It does not start again before it is ready.
- When something fails in it, the person sees the message. Use [`catch`](errors.md), so that a problem with the internet does not show a message each time.

## Tabs

```js check
window Main() {
  state words = ""
  state name = ""

  title("Notes")
  tabs {
    tab("Text") { textarea(label: "Notes", bind: words) }
    tab("About you") { input(label: "Name", bind: name) }
  }
}
```

- Only the open tab is made. What people wrote in the others stays in your `state`.
- A tab can come and go with `if`, and `for` can make several.

## Pictures

`image("logo.png", label: "Our logo", width: 50)` shows a png, jpg or webp picture. The name starts at the folder of your main file.
The picture goes into your `.exe`, so you do not have to send it along.

- `label` says what is on it, for people who cannot see it. It is also shown when the picture cannot be opened.
- The name can come from a `state` too: `image(path, label: "Your photo")`. Such a picture is read from the disk while the program runs.

## Menus and shortcuts

```js check
window Main() {
  state path: string? = null
  state words = ""
  state big = false

  async fn open() fails {
    let chosen = await chooseFile("txt")
    if chosen == null { return }
    words = try await file.read(chosen)
    path = chosen
  }
  async fn save() fails {
    let chosen = path ?? await chooseSaveFile("notes.txt")
    if chosen == null { return }
    try await file.write(chosen, words)
    path = chosen
  }

  title("Notes")
  menu("File") {
    button("Open", key: "Ctrl+O", onClick: open)
    button("Save", key: "Ctrl+S", onClick: save)
    divider()
    button("Close", onClick: () => close())
  }
  menu("View") { checkbox(label: "Large", bind: big) }
  textarea(label: "Words", bind: words)
  if big { heading(words) }
}
```

- In a menu you can use `button`, `checkbox`, `divider()` and another `menu`.
- `key` is a shortcut, such as `"Ctrl+S"`, `"Ctrl+Shift+S"`, `"Alt+1"` or `"F5"`. A button in the window can have one too.

## Open and save a file

- `await chooseFile("txt", "md")` lets the person choose a file with one of these endings. Without endings, all files are shown.
- `await chooseSaveFile("notes.txt")` asks where to save. Windows asks before it writes over a file.
- Both give the full path, or `null` when the person chose nothing. They do not open or save anything: do that with [`file.read` and `file.write`](files.md).

## Files and the database

There is no server between, so the function of a button can use [files](files.md), the [database](database.md) and [other servers](http.md) directly. `load` gets what the window needs before it opens.

```js check
class Note {
  id: int
  var text: string
}

table notes of Note { id: auto }

async fn allNotes(): [Note] fails {
  return try await db.all<Note>()
}

window Main() {
  load notes = allNotes()
  state word = ""

  title("Notes")
  input(label: "Note", bind: word)
  button("Save", kind: "main", onClick: async () => {
    try await db.insert<Note>(text: word)
    word = ""
    notes = try await allNotes()
  })
  for note in notes { text(note.text) }
}
```

- While a button waits for the database or the internet, the window stays alive. People can type and click.
- When something fails in the function of a button, the person sees the message. To do something else, use [`catch`](errors.md).
- Heavy work without `await` stops the window until it is done. Give such work to [`parallel`](parallel.md).

## More windows, and questions

`Details(note).open()` opens another window. `close()` closes the window that it is written in. The program ends when the last window is closed.

```js check
class Settings { var name: string }

window Main() {
  state settings = Settings("Sara")

  title("Hello")
  text("Hello {settings.name}")
  button("Change", onClick: () => Change(settings).open())
  button("Forget", onClick: async () => {
    if await confirm("Forget the name?") {
      settings.name = ""
      await message("It is gone")
    }
  })
}

window Change(settings: Settings) {
  title("Change")
  input(label: "Name", bind: settings.name)
  button("Ready", kind: "main", onClick: () => close())
}
```

- Each window has its own `state`. To share something, make a class with `var` fields and give the object to the other window.
- `await message("...")` shows a text. `await confirm("...")` asks yes or no.

## Your own icon, name and version

```js
app.name("Sara's Shop")
app.version("1.0.0")
app.icon("logo.png")
app.maker("Sara Khan")

window Main() { heading("Welcome") }
```

- The icon is a png, jpg or ico file beside your program. Best is a square png of 256 x 256. Asaan makes the small sizes itself.
- A version has 1 to 4 numbers with points between them. Without it, the version is 1.0.0.
- All four are fixed texts. Windows shows them in the properties of the file, in the task manager, and in its list of apps.

## A setup for other people

```text
asaan build setup shop.an
```

This makes `shop.exe` and `shop-setup.exe`. Give people only the setup. It puts the program in the start menu, on the desktop when they want it, and in the list of apps of Windows. There they can remove it again. It needs no administrator.

- **A new version:** write a higher number in `app.version`, make the setup again, and give it to people. It replaces the old program. When the program is open, the setup asks to close it first.
- **Keep the same `app.name`, and the same name of the `.exe`.** With another `app.name`, Windows sees another app.
- The program starts in its own folder. So `file.write("notes.txt")` and the database write there. These files stay after an update, and also when people remove the program.
- Pictures are in the program. Other files, such as `.env`, are not in the setup.
- For many computers: `shop-setup.exe /quiet` installs without a window. Add `/desktop` for the desktop too.

## Good to know

- **The code of a window runs again after each change.** Only what is different changes on the screen. So keep things in `state`, because a `let` is made again each time.
- **A program is a website or a Windows app, not both.** What both need can be in files that they [import](imports.md).
- Windows shows a warning when people download a program or a setup that is not signed. A certificate for that costs money.
