# 63. Notes, each in its own file

A database is good for rows. But notes as files can be opened by any program, copied to a stick, and read in twenty years. You make a notebook that works like that.

Do [A text editor](https://asaan.devatstack.com/tutorials/59-text-editor) first.

## Step 1: a folder of notes

```js file notebook.an
const folder = "notes"

async fn names(): [string] fails {
  try await file.makeFolder(folder)
  return (try await file.list(folder)).filter((name) => name.endsWith(".txt")).map((name) => name.slice(0, name.length - 4))
}

// A name for a file: without the signs that Windows does not allow.
fn clean(name: string): string {
  var good = name.trim()
  for sign in "\\/:*?\"<>|".split("") { good = good.replace(sign, " ") }
  return good.slice(0, 60).trim()
}

test "clean" {
  expect(clean(" What? a/b ") == "What  a b")
}

window Main() {
  load all = names()
  state chosen: string? = null
  state open = "" // the note that is in the field
  state words = ""
  state saved = ""
  state fresh = ""

  async fn save() fails {
    if open == "" || words == saved { return }
    try await file.write("{folder}/{open}.txt", words)
    saved = words
  }
  async fn show(name: string) fails {
    try await save()
    words = try await file.read("{folder}/{name}.txt")
    saved = words
    open = name
  }
  async fn add() fails {
    let name = clean(fresh)
    if name == "" { return }
    if await file.exists("{folder}/{name}.txt") { fail "There is a note with this name" }
    try await file.write("{folder}/{name}.txt", "")
    fresh = ""
    all = try await names()
    try await show(name)
  }

  title(if open == "" { "Notes" } else { "{open}{if words != saved { " *" } else { "" }}" })
  size(680, 560)
  row {
    input(label: "New note", bind: fresh)
    button("Make it", disabled: fresh.trim() == "", onClick: add)
  }
  row {
    list(all, bind: chosen, onOpen: async (name) => { try await show(name) }, label: "Notes", width: 45, height: 80)
    textarea(label: "Text", bind: words, rows: 16)
  }
  row {
    button("Open", disabled: chosen == null, onClick: async () => {
      let name = chosen
      if name != null { try await show(name) }
    })
    button("Save", key: "Ctrl+S", disabled: open == "" || words == saved, onClick: save)
  }
}
```

- `file.makeFolder` is no problem when the folder is there. So it can run at each start.
- The name of the note is the name of the file. `clean` takes away the signs that Windows does not allow, such as `?` and `/`. Without it, a person could even write into another folder.
- **`show` saves first.** Before another note comes into the field, the old one goes to the disk.
- `open` and `chosen` are two things. `chosen` is the line in the list, and `open` is the note in the field.

## Step 2: save by itself, and a bin

```js file notebook.an
app.zone("+05:00") // the clock of Pakistan

const folder = "notes"

async fn names(): [string] fails {
  try await file.makeFolder(folder)
  return (try await file.list(folder)).filter((name) => name.endsWith(".txt")).map((name) => name.slice(0, name.length - 4))
}

// A name for a file: without the signs that Windows does not allow.
fn clean(name: string): string {
  var good = name.trim()
  for sign in "\\/:*?\"<>|".split("") { good = good.replace(sign, " ") }
  return good.slice(0, 60).trim()
}

test "clean" {
  expect(clean(" What? a/b ") == "What  a b")
}

window Main() {
  load all = names()
  state chosen: string? = null
  state open = "" // the note that is in the field
  state words = ""
  state saved = ""
  state fresh = ""

  async fn save() fails {
    if open == "" || words == saved { return }
    try await file.write("{folder}/{open}.txt", words)
    saved = words
  }
  async fn show(name: string) fails {
    try await save()
    words = try await file.read("{folder}/{name}.txt")
    saved = words
    open = name
  }
  async fn add() fails {
    let name = clean(fresh)
    if name == "" { return }
    if await file.exists("{folder}/{name}.txt") { fail "There is a note with this name" }
    try await file.write("{folder}/{name}.txt", "")
    fresh = ""
    all = try await names()
    try await show(name)
  }
  async fn remove() fails {
    if open == "" || !(await confirm("Put {open} into the bin?")) { return }
    try await file.makeFolder("{folder}/bin")
    try await file.write("{folder}/bin/{open} {time.now.format("yyyy-MM-dd HH-mm-ss")}.txt", words)
    try await file.remove("{folder}/{open}.txt")
    open = ""
    words = ""
    saved = ""
    all = try await names()
  }

  timer 2000 { try await save() }

  title(if open == "" { "Notes" } else { "{open}{if words != saved { " *" } else { "" }}" })
  size(680, 560)
  row {
    input(label: "New note", bind: fresh)
    button("Make it", disabled: fresh.trim() == "", onClick: add)
    button("Into the bin", disabled: open == "", onClick: remove)
  }
  row {
    list(all, bind: chosen, onOpen: async (name) => { try await show(name) }, label: "Notes", width: 45, height: 80)
    textarea(label: "Text", bind: words, rows: 16)
  }
  row {
    button("Open", disabled: chosen == null, onClick: async () => {
      let name = chosen
      if name != null { try await show(name) }
    })
    button("Save", key: "Ctrl+S", disabled: open == "" || words == saved, onClick: save)
  }
}
```

- Every two seconds, the timer calls `save`. `save` does nothing when nothing changed. So the disk rests.
- Delete does not delete. The note goes into the folder `bin`, with the time in its name. People click wrong, and then they are happy.
- `app.zone` makes it the time of your country.

## Step 3: search in all notes

```js file notebook.an
app.zone("+05:00") // the clock of Pakistan

const folder = "notes"

async fn names(): [string] fails {
  try await file.makeFolder(folder)
  return (try await file.list(folder)).filter((name) => name.endsWith(".txt")).map((name) => name.slice(0, name.length - 4))
}

// A name for a file: without the signs that Windows does not allow.
fn clean(name: string): string {
  var good = name.trim()
  for sign in "\\/:*?\"<>|".split("") { good = good.replace(sign, " ") }
  return good.slice(0, 60).trim()
}

test "clean" {
  expect(clean(" What? a/b ") == "What  a b")
}

window Main() {
  load all = names()
  state chosen: string? = null
  state open = "" // the note that is in the field
  state words = ""
  state saved = ""
  state fresh = ""
  state search = ""
  state found: [string]? = null
  computed shown = found ?? all

  async fn save() fails {
    if open == "" || words == saved { return }
    try await file.write("{folder}/{open}.txt", words)
    saved = words
  }
  async fn show(name: string) fails {
    try await save()
    words = try await file.read("{folder}/{name}.txt")
    saved = words
    open = name
  }
  async fn add() fails {
    let name = clean(fresh)
    if name == "" { return }
    if await file.exists("{folder}/{name}.txt") { fail "There is a note with this name" }
    try await file.write("{folder}/{name}.txt", "")
    fresh = ""
    all = try await names()
    try await show(name)
  }
  async fn remove() fails {
    if open == "" || !(await confirm("Put {open} into the bin?")) { return }
    try await file.makeFolder("{folder}/bin")
    try await file.write("{folder}/bin/{open} {time.now.format("yyyy-MM-dd HH-mm-ss")}.txt", words)
    try await file.remove("{folder}/{open}.txt")
    open = ""
    words = ""
    saved = ""
    all = try await names()
  }

  timer 2000 { try await save() }
  async fn look() fails {
    let word = search.trim().lower()
    if word == "" {
      found = null
      return
    }
    try await save()
    var hits: [string] = []
    for name in all {
      let text = try await file.read("{folder}/{name}.txt")
      if "{name} {text}".lower().contains(word) { hits.add(name) }
    }
    found = hits
  }

  title(if open == "" { "Notes" } else { "{open}{if words != saved { " *" } else { "" }}" })
  size(680, 560)
  row {
    input(label: "New note", bind: fresh)
    button("Make it", disabled: fresh.trim() == "", onClick: add)
    button("Into the bin", disabled: open == "", onClick: remove)
  }
  row {
    input(label: "Search in all notes", bind: search)
    button("Search", kind: "main", onClick: look)
  }
  row {
    list(shown, bind: chosen, onOpen: async (name) => { try await show(name) }, label: "Notes", width: 45, height: 70)
    textarea(label: "Text", bind: words, rows: 14)
  }
  row {
    button("Open", disabled: chosen == null, onClick: async () => {
      let name = chosen
      if name != null { try await show(name) }
    })
    button("Save", key: "Ctrl+S", disabled: open == "" || words == saved, onClick: save)
  }
}
```

- The program reads all files. For some hundred notes, you do not feel it. For many thousands, a [database](https://asaan.devatstack.com/tutorials/54-to-do-list) is better: it finds without reading everything.
- `found` is `null` when nobody searches, and an empty list when nothing was found. These are two different things.

## Common mistakes

| What you see | Why |
|---|---|
| the text of one note is in another | the old note was not saved, or `open` changed too early |
| the notes are gone | the folder is beside the program. Started from another place, it is another folder |

## Try it yourself

- Show the notes of the bin, and bring one back.
- Put the newest note first: write the day at the beginning of its name.

## What you learned

Files or a database, safe names, saving by itself, and a bin.

Next: [Menus and shortcuts](https://asaan.devatstack.com/tutorials/64-menus-and-shortcuts).
