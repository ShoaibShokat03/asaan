# Events: mouse, finger, keys and scrolling

**This needs the next version of Asaan, after 0.9.3.**

These are parts of [live screens](live-screens.md). Read that page first.

Each part of a page can have events. The function runs in the browser:

```js website check
page "/" () allow public {
  state answer = "Touch the box"

  box(padding: 6, background: theme.surface, onClick: (x, y) => { answer = "Here: {x}, {y}" }, onLeave: () => { answer = "Gone" }) {
    text(answer)
  }
}

app.start()
```

## All events

| Event | When | What the function can get |
|---|---|---|
| `onClick`, `onDoubleClick`, `onRightClick` | a click. `onRightClick` replaces the menu of the browser | `x`, `y`, `held` |
| `onLongPress` | the finger or mouse stays for half a second | `x`, `y` |
| `onHover`, `onLeave` | the mouse comes, and goes. Not with a finger | |
| `onPress`, `onMove`, `onRelease` | for drawing and for things to pull | `x`, `y`, `held` |
| `onSwipe` | a quick move over the part | `"left"`, `"right"`, `"up"` or `"down"` |
| `onKey` | a key is pressed in this part | the key, `held` |
| `onChange` | a field with `bind` has a new value. It is already in the `state` | |
| `onFocus`, `onBlur` | the cursor comes into the part, and leaves it | |
| `onPaste` | somebody pastes a text | the text |
| `onScroll` | the part is scrolled. Give it a `height` | how far to the side, and down |
| `onSeen` | the part is now on the screen | |
| `onReorder` | the parts inside have a new order | from which position, to which |
| `onLoad`, `onError` | a picture is there, or cannot be shown | |
| `onPlay`, `onPause`, `onEnd` | a video | |

- `x` and `y` are counted from the top left of the part.
- `held` says which keys are held: `""`, `"Ctrl"`, `"Shift"`, `"Alt"`, or more, such as `"Ctrl+Shift"`. On a Mac, Cmd is `"Ctrl"`.
- Leave out what you do not need: `onClick: () => save()`, `onClick: (x) => ...` and `onClick: save` are all right.
- A box with `onClick` also works with the keyboard.
- `onSubmit` belongs to [forms](forms.md), and `onDrop` is on the page about [dragging](keys-and-timers.md#dragging-draggable-and-ondrop).

## Search while somebody types: `wait`

```js website check
page "/" () allow public {
  state word = ""
  state found: [string] = []
  let names = ["Ali", "Amina", "Sara", "Zain"]

  fn search() { found = names.filter((n) => n.contains(word)) }

  input("Search", bind: word, onChange: search, wait: 300)
  for name in found { text(name) }
}

app.start()
```

- `wait: 300` runs the function when nothing has changed for 300 milliseconds. So a search does not run for each letter.
- `most: 200` runs it at most once in 200 milliseconds, also while it goes on.
- Without them, `onChange`, `onMove` and `onScroll` run at most once for each picture on the screen. The last value always counts.

## A button inside a box: `only`

A click on a button is also a click on the box around it. `only: true` keeps it at the button:

```js website check
page "/" () allow public {
  state open = false
  state items = 3

  box(padding: 4, onClick: () => { open = !open }) {
    text("{items} items")
    button("Remove one", only: true, onClick: () => { items -= 1 })
  }
  if open { text("These are the details.") }
}

app.start()
```

## A new order: `onReorder`

```js website check
page "/" () allow public {
  state tasks = ["Buy milk", "Call Ali", "Water the plants"]

  fn move(from: int, to: int) {
    let task = tasks[from]
    tasks.remove(from)
    tasks.insert(to, task)
  }

  column(gap: 2, onReorder: move) {
    for task in tasks { box(padding: 3, border: theme.border) { text(task) } }
  }
}

app.start()
```

- With the mouse, pull a row. With a finger, hold it for a moment first. With the keyboard, choose a row with Tab and press Alt and an arrow key.
- Put only the `for` in this part, so that the positions are the same as in your list.

## Keys for the whole page: `shortcut`

```js website check
page "/" () allow public {
  state text = ""
  state said = ""

  shortcut "Ctrl+S" { said = "Saved" }
  shortcut "Escape" { text = "" }

  input("Text", bind: text)
  text(said)
}

app.start()
```

- It stands at the top of a `page`, `layout` or `view`, like `timer`.
- Write Ctrl, then Shift, then Alt, then one key: `"Ctrl+Shift+P"`, `"Alt+N"`, `"F2"`, `"?"`.
- A key without Ctrl or Alt does nothing while somebody writes in a field. `"Escape"` and `"F2"` always work.
- Browsers keep a few for themselves, such as Ctrl+T. Asaan warns you.

## Work with one part: `as`

Most of the time you change a `state`, and the page follows. Some things are not a value, such as putting the cursor into a field. For them, give the part a name:

```js website check
page "/" () allow public {
  state word = ""

  input("Search", bind: word, as: search)
  button("Look again", onClick: () => {
    word = ""
    search.focus()
  })
}

app.start()
```

| Write | It does |
|---|---|
| `search.focus()`, `search.select()` | puts the cursor there, and chooses the text |
| `part.scrollTo()` | moves the page until the part is on the screen |
| `part.toTop()`, `part.toEnd()` | scrolls inside the part, for example to the last message |
| `part.fullScreen()` | shows it on the whole screen. Escape ends it |
| `part.width`, `part.height`, `part.x`, `part.y` | the size, and the place on the screen |
| `help.open()`, `help.close()` | for `dialog`, `dropdown` and `accordion` |
| `film.play()`, `film.pause()`, `film.volume(50)`, `film.seek(30.0)` | for `video` |
| `film.isPlaying`, `film.time`, `film.length` | for `video`, in seconds |

- Use them in events. While the page is made, there is no part yet.
- A name belongs to one `page` or `view`. In a loop, put the part in a `view`: then each one has its own.
- When the part is not on the page at this moment, the program stops with an error in the console of the browser. Nothing happens silently.
