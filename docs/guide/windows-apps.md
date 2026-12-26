# Windows apps

An Asaan program can open real windows, with the real buttons and text fields of Windows. There is no browser and no web page inside.

This part is new and still small. It works only on Windows.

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
| `checkbox(label: "Done", bind: done)` | a box to check, for a `bool` |
| `select(label: "Size", options: ["Small", "Big"], bind: size)` | one of several |
| `column(gap: 2) { }` | parts below each other |
| `row(gap: 2) { }` | parts beside each other. Fields take the space that is left |

- `gap`, `padding` and `width` are in steps of 4 pixels. `width: 50` is 200 pixels.
- `bind` joins a field with a `state`, or with a `var` field of an object. When one changes, the other changes too.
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

## Good to know

- **The code of a window runs again after each change.** Only what is different changes on the screen. So keep things in `state`, because a `let` is made again each time.
- **Not possible yet:** tables, pictures, menus, colors, a dark look, your own icon, timers, choosing a file, and an installer.
- **A program is a website or a Windows app, not both.** What both need can be in files that they [import](imports.md).
- Windows shows a warning when people download a program that is not signed. A certificate for that costs money.
