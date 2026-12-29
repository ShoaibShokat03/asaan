# 59. A text editor

Open, change, save: you make your own small Notepad. The hard part is to never lose what somebody wrote.

You need to know [windows](https://asaan.devatstack.com/tutorials/50-window-with-fields). It helps to know [files](https://asaan.devatstack.com/tutorials/3-notes-in-a-file).

## Step 1: open and save

```js file editor.an
window Main() {
  state path: string? = null
  state words = ""

  async fn open() fails {
    let chosen = await chooseFile("txt", "md")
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

  title(path ?? "New text")
  size(640, 480)
  menu("File") {
    button("Open", key: "Ctrl+O", onClick: open)
    button("Save", key: "Ctrl+S", onClick: save)
  }
  textarea(label: "Text", bind: words)
}
```

- `menu("File")` is the menu at the top. `key: "Ctrl+S"` works from the whole window.
- `chooseFile` gives the path, or `null` when the person changed their mind. Then do nothing.
- `path ?? await chooseSaveFile(...)`: a new text has no place yet. So only the first "Save" asks.
- A `textarea` without `rows` takes the whole space that is left.

## Step 2: "The text is not saved"

```js file editor.an
window Main() {
  state path: string? = null
  state words = ""
  state saved = "" // what is in the file
  computed changed = words != saved

  // True when nothing would be lost.
  async fn sure(): bool {
    return !changed || await confirm("The text is not saved. Go on, and lose it?")
  }
  async fn open() fails {
    if !(await sure()) { return }
    let chosen = await chooseFile("txt", "md")
    if chosen == null { return }
    words = try await file.read(chosen)
    saved = words
    path = chosen
  }
  async fn save() fails {
    let chosen = path ?? await chooseSaveFile("notes.txt")
    if chosen == null { return }
    try await file.write(chosen, words)
    saved = words
    path = chosen
  }
  async fn fresh() {
    if !(await sure()) { return }
    words = ""
    saved = ""
    path = null
  }
  async fn leave() {
    if await sure() { close() }
  }

  title("{if changed { "* " } else { "" }}{path ?? "New text"}")
  size(640, 480)
  menu("File") {
    button("New", key: "Ctrl+N", onClick: fresh)
    button("Open", key: "Ctrl+O", onClick: open)
    button("Save", key: "Ctrl+S", onClick: save)
    divider()
    button("Close", key: "Ctrl+W", onClick: leave)
  }
  textarea(label: "Text", bind: words)
}
```

- `saved` is the text in the file. `changed` compares it with what is on the screen. So the star in the title goes away also when you take the change back by hand.
- `sure` asks only when something would be lost. "New", "Open" and "Close" all use it.

**One thing does not work yet:** a program cannot ask when somebody clicks the X of the window. Windows closes it at once. So step 3 makes sure that nothing is lost in that case either.

## Step 3: a draft

```js file editor.an
window Main() {
  state path: string? = null
  state words = ""
  state saved = "" // what is in the file
  computed changed = words != saved
  load draft = readDraft()

  timer 5000 {
    if changed { try await file.write("draft.txt", words) }
  }

  // True when nothing would be lost.
  async fn sure(): bool {
    return !changed || await confirm("The text is not saved. Go on, and lose it?")
  }
  async fn open() fails {
    if !(await sure()) { return }
    let chosen = await chooseFile("txt", "md")
    if chosen == null { return }
    words = try await file.read(chosen)
    saved = words
    path = chosen
  }
  async fn save() fails {
    let chosen = path ?? await chooseSaveFile("notes.txt")
    if chosen == null { return }
    try await file.write(chosen, words)
    saved = words
    path = chosen
    if await file.exists("draft.txt") { try await file.remove("draft.txt") }
  }
  async fn fresh() {
    if !(await sure()) { return }
    words = ""
    saved = ""
    path = null
  }
  async fn leave() {
    if await sure() { close() }
  }

  title("{if changed { "* " } else { "" }}{path ?? "New text"}")
  size(640, 480)
  menu("File") {
    button("New", key: "Ctrl+N", onClick: fresh)
    button("Open", key: "Ctrl+O", onClick: open)
    button("Save", key: "Ctrl+S", onClick: save)
    divider()
    button("Close", key: "Ctrl+W", onClick: leave)
  }
  if draft != "" && words == "" {
    row {
      text("There is a text that was never saved")
      button("Bring it back", onClick: () => words = draft)
    }
  }
  textarea(label: "Text", bind: words)
  text("{words.split("\n").length} lines, {words.replace("\n", " ").split(" ").count((word) => word != "")} words, {words.length} letters")
}

async fn readDraft(): string fails {
  if !(await file.exists("draft.txt")) { return "" }
  return try await file.read("draft.txt")
}
```

- `timer 5000` writes the text into `draft.txt` every five seconds, but only when it was changed. After a power cut, or a click on the X, at most five seconds are gone.
- At the next start, `load` reads the draft, and the window offers it.
- After a real "Save", the draft is not needed any more.
- The line at the bottom counts. `split` makes a list, and `count` leaves out the empty pieces between two spaces.

## Common mistakes

| What you see | Why |
|---|---|
| strange signs in the text | the file is not UTF-8. Old programs save in another way. Open it in Notepad, and save it as UTF-8 |
| the star never goes away | `saved = words` is missing after saving |

## Try it yourself

- Add "Save as" that always asks for a place.
- Remember the last file in a small file of your own, and open it at the start.

## What you learned

Menus, shortcuts, choosing files, knowing if something was changed, and a draft against bad luck.

Next: [A viewer for CSV files](https://asaan.devatstack.com/tutorials/60-csv-viewer).
