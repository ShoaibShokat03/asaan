# 61. Rename many files at once

A camera calls your photos `IMG_0412.jpg`. You want `001 Trip to Hunza.jpg`, for all 300 of them. You make a program that shows first what it will do. That is the most important part.

Do [A text editor](https://asaan.devatstack.com/tutorials/59-text-editor) first.

**Try this program with copies of your files, until you trust it.**

## Step 1: show the plan

```js file rename.an
class Change {
  old: string
  now: string
}

// The folder of a path: everything before the last \
fn folderOf(path: string): string {
  let parts = path.split("\\")
  return parts.slice(0, parts.length - 1).join("\\")
}

// "photo.jpg" becomes "photo" and ".jpg"
fn cut(name: string): (string, string) {
  let parts = name.split(".")
  if parts.length < 2 { return (name, "") }
  return (parts.slice(0, parts.length - 1).join("."), ".{parts[parts.length - 1]}")
}

fn newName(name: string, find: string, put: string, number: int): string {
  let (start, end) = cut(name)
  let words = if find == "" { start } else { start.replace(find, put) }
  return if number == 0 { "{words}{end}" } else { "{"{number}".padStart(3, "0")} {words}{end}" }
}

test "newName" {
  expect(newName("IMG_12.jpg", "IMG_", "Trip ", 0) == "Trip 12.jpg")
  expect(newName("a.b.txt", "a", "x", 7) == "007 x.b.txt")
}

fn planOf(names: [string], find: string, put: string, count: bool): [Change] {
  var all: [Change] = []
  for i, name in names { all.add(Change(name, newName(name, find, put, if count { i + 1 } else { 0 }))) }
  return all.filter((one) => one.old != one.now)
}

window Main() {
  state folder = ""
  state names: [string] = []
  state find = ""
  state put = ""
  state count = false
  computed changes = planOf(names, find, put, count)

  async fn read() fails { names = (try await file.list(folder)).filter((name) => name.contains(".")) }

  async fn choose() fails {
    let path = await chooseFile()
    if path == null { return }
    folder = folderOf(path)
    try await read()
  }

  title(if folder == "" { "Rename files" } else { folder })
  size(620, 520)
  row {
    button("Choose a file in the folder", onClick: choose)
  }
  if folder != "" {
    row {
      input(label: "Find in the name", bind: find)
      input(label: "Put this in its place", bind: put)
    }
    checkbox(label: "A number at the beginning: 001, 002 ...", bind: count)
    table(["Now", "New"], changes, row: (one) => [one.old, one.now], label: "Changes")
    text("{changes.length} of {names.length} files get a new name")
  }
}
```

- Asaan cannot ask for a folder yet. So the person chooses one file, and the program takes its folder.
- `cut` keeps the ending apart. `.jpg` must not change, or Windows does not know the file any more.
- `newName` is a normal function with a test. It changes nothing on the disk.
- The table shows the old and the new name while you type. This program does nothing else yet, and you can already see your mistakes.

`(string, string)` is two values together. `let (start, end) = cut(name)` takes them apart.

## Step 2: do it, carefully

```js file rename.an
class Change {
  old: string
  now: string
}

// The folder of a path: everything before the last \
fn folderOf(path: string): string {
  let parts = path.split("\\")
  return parts.slice(0, parts.length - 1).join("\\")
}

// "photo.jpg" becomes "photo" and ".jpg"
fn cut(name: string): (string, string) {
  let parts = name.split(".")
  if parts.length < 2 { return (name, "") }
  return (parts.slice(0, parts.length - 1).join("."), ".{parts[parts.length - 1]}")
}

fn newName(name: string, find: string, put: string, number: int): string {
  let (start, end) = cut(name)
  let words = if find == "" { start } else { start.replace(find, put) }
  return if number == 0 { "{words}{end}" } else { "{"{number}".padStart(3, "0")} {words}{end}" }
}

test "newName" {
  expect(newName("IMG_12.jpg", "IMG_", "Trip ", 0) == "Trip 12.jpg")
  expect(newName("a.b.txt", "a", "x", 7) == "007 x.b.txt")
}

fn planOf(names: [string], find: string, put: string, count: bool): [Change] {
  var all: [Change] = []
  for i, name in names { all.add(Change(name, newName(name, find, put, if count { i + 1 } else { 0 }))) }
  return all.filter((one) => one.old != one.now)
}

// Asaan has no "rename". So: a copy with the new name, look at it, and only then remove the old one.
async fn rename(folder: string, old: string, now: string) fails {
  let data = try await file.readBytes("{folder}\\{old}")
  try await file.writeBytes("{folder}\\{now}", data)
  let copy = try await file.readBytes("{folder}\\{now}")
  if copy.length != data.length { fail "{old} could not be copied. Nothing is lost" }
  try await file.remove("{folder}\\{old}")
}

// What is wrong with these names, or null.
fn problem(changes: [Change], all: [string]): string? {
  for one in changes {
    let (start, _) = cut(one.now)
    if start.trim() == "" { return "{one.old} would have no name" }
    for sign in "\\/:*?\"<>|".split("") { if one.now.contains(sign) { return "The sign {sign} cannot be in a name" } }
    if changes.count((other) => other.now.lower() == one.now.lower()) > 1 { return "Two files would be called {one.now}" }
    if one.now.lower() != one.old.lower() && all.any((name) => name.lower() == one.now.lower()) { return "There is a file {one.now} already" }
  }
  return null
}

window Main() {
  state folder = ""
  state names: [string] = []
  state find = ""
  state put = ""
  state count = false
  computed changes = planOf(names, find, put, count)
  computed wrong = problem(changes, names)
  state busy = false

  async fn read() fails { names = (try await file.list(folder)).filter((name) => name.contains(".")) }

  async fn choose() fails {
    let path = await chooseFile()
    if path == null { return }
    folder = folderOf(path)
    try await read()
  }

  async fn start() fails {
    let todo = changes
    if !(await confirm("Rename {todo.length} files?")) { return }
    busy = true
    for one in todo {
      await rename(folder, one.old, one.now) catch err {
        busy = false
        await read() catch other { log.error(other.message) }
        fail err.message
      }
    }
    busy = false
    find = ""
    put = ""
    count = false
    try await read()
  }

  title(if folder == "" { "Rename files" } else { folder })
  size(620, 520)
  row {
    button("Choose a file in the folder", onClick: choose)
  }
  if folder != "" {
    row {
      input(label: "Find in the name", bind: find)
      input(label: "Put this in its place", bind: put)
    }
    checkbox(label: "A number at the beginning: 001, 002 ...", bind: count)
    table(["Now", "New"], changes, row: (one) => [one.old, one.now], label: "Changes")
    text("{changes.length} of {names.length} files get a new name")
    if wrong != null { text(wrong, color: "#b42318") }
    button("Rename", kind: "main", disabled: busy || changes.length == 0 || wrong != null, onClick: start)
  }
}
```

- `problem` looks for everything that would go wrong: a name two times, a sign that Windows does not allow, a file that is there already. **A file that is there already would be lost.** So the button stays gray.
- `rename` makes the new file, reads it again, and only then removes the old one. When the disk is full, or the power goes, the old file is still there.
- For a moment, the whole file is in the memory. For photos that is fine. For films of many gigabytes, it is not.

## Step 3: a way back

```js file rename.an
class Change {
  old: string
  now: string
}

// The folder of a path: everything before the last \
fn folderOf(path: string): string {
  let parts = path.split("\\")
  return parts.slice(0, parts.length - 1).join("\\")
}

// "photo.jpg" becomes "photo" and ".jpg"
fn cut(name: string): (string, string) {
  let parts = name.split(".")
  if parts.length < 2 { return (name, "") }
  return (parts.slice(0, parts.length - 1).join("."), ".{parts[parts.length - 1]}")
}

fn newName(name: string, find: string, put: string, number: int): string {
  let (start, end) = cut(name)
  let words = if find == "" { start } else { start.replace(find, put) }
  return if number == 0 { "{words}{end}" } else { "{"{number}".padStart(3, "0")} {words}{end}" }
}

test "newName" {
  expect(newName("IMG_12.jpg", "IMG_", "Trip ", 0) == "Trip 12.jpg")
  expect(newName("a.b.txt", "a", "x", 7) == "007 x.b.txt")
}

fn planOf(names: [string], find: string, put: string, count: bool): [Change] {
  var all: [Change] = []
  for i, name in names { all.add(Change(name, newName(name, find, put, if count { i + 1 } else { 0 }))) }
  return all.filter((one) => one.old != one.now)
}

// Asaan has no "rename". So: a copy with the new name, look at it, and only then remove the old one.
async fn rename(folder: string, old: string, now: string) fails {
  let data = try await file.readBytes("{folder}\\{old}")
  try await file.writeBytes("{folder}\\{now}", data)
  let copy = try await file.readBytes("{folder}\\{now}")
  if copy.length != data.length { fail "{old} could not be copied. Nothing is lost" }
  try await file.remove("{folder}\\{old}")
}

// What is wrong with these names, or null.
fn problem(changes: [Change], all: [string]): string? {
  for one in changes {
    let (start, _) = cut(one.now)
    if start.trim() == "" { return "{one.old} would have no name" }
    for sign in "\\/:*?\"<>|".split("") { if one.now.contains(sign) { return "The sign {sign} cannot be in a name" } }
    if changes.count((other) => other.now.lower() == one.now.lower()) > 1 { return "Two files would be called {one.now}" }
    if one.now.lower() != one.old.lower() && all.any((name) => name.lower() == one.now.lower()) { return "There is a file {one.now} already" }
  }
  return null
}

window Main() {
  state folder = ""
  state names: [string] = []
  state find = ""
  state put = ""
  state count = false
  computed changes = planOf(names, find, put, count)
  computed wrong = problem(changes, names)
  state busy = false
  state last: [Change] = []

  async fn read() fails { names = (try await file.list(folder)).filter((name) => name.contains(".")) }

  async fn choose() fails {
    let path = await chooseFile()
    if path == null { return }
    folder = folderOf(path)
    last = []
    try await read()
  }

  async fn start() fails {
    let todo = changes
    if !(await confirm("Rename {todo.length} files?")) { return }
    busy = true
    last = []
    for one in todo {
      await rename(folder, one.old, one.now) catch err {
        busy = false
        await read() catch other { log.error(other.message) }
        fail err.message
      }
      last.add(one)
    }
    busy = false
    find = ""
    put = ""
    count = false
    try await read()
  }

  async fn back() fails {
    let todo = last
    last = []
    for one in todo.reverse() { try await rename(folder, one.now, one.old) }
    try await read()
  }

  title(if folder == "" { "Rename files" } else { folder })
  size(620, 520)
  row {
    button("Choose a file in the folder", onClick: choose)
    button("Take the names back", disabled: last.length == 0, onClick: back)
  }
  if folder != "" {
    row {
      input(label: "Find in the name", bind: find)
      input(label: "Put this in its place", bind: put)
    }
    checkbox(label: "A number at the beginning: 001, 002 ...", bind: count)
    table(["Now", "New"], changes, row: (one) => [one.old, one.now], label: "Changes")
    text("{changes.length} of {names.length} files get a new name")
    if wrong != null { text(wrong, color: "#b42318") }
    button("Rename", kind: "main", disabled: busy || changes.length == 0 || wrong != null, onClick: start)
  }
}
```

`last` remembers what was done. "Take the names back" goes through it from the end to the beginning. A program that changes 300 files needs such a button.

## Common mistakes

| What you see | Why |
|---|---|
| a file is missing after an error | the old one was removed too early. First write, then look, then remove |
| the numbers are in a strange order | `10` comes before `2` in a text. So the program writes `002` and `010` |

## Try it yourself

- Let the person choose where the number begins.
- Change only files with one ending, such as `.jpg`.

## What you learned

A plan before the work, looking for problems first, changing files in a safe order, and a way back.

Next: [Pictures of a folder](https://asaan.devatstack.com/tutorials/62-pictures).
