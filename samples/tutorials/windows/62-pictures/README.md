# 62. Look at the pictures of a folder

You make a small viewer: the names on the left, the picture on the right, and a show that goes on by itself.

Do [A text editor](https://asaan.devatstack.com/tutorials/59-text-editor) first.

## Step 1: a list and a picture

```js file pictures.an
fn folderOf(path: string): string {
  let parts = path.split("\\")
  return parts.slice(0, parts.length - 1).join("\\")
}

fn isPicture(name: string): bool {
  let small = name.lower()
  return small.endsWith(".jpg") || small.endsWith(".jpeg") || small.endsWith(".png")
}

window Main() {
  state folder = ""
  state names: [string] = []
  state chosen: string? = null
  computed at = if chosen == null { -1 } else { names.indexOf(chosen) ?? -1 }

  async fn open() fails {
    let path = await chooseFile("jpg", "jpeg", "png")
    if path == null { return }
    folder = folderOf(path)
    names = (try await file.list(folder)).filter((name) => isPicture(name))
    chosen = path.split("\\").get(path.split("\\").length - 1)
  }

  title(chosen ?? "Pictures")
  size(760, 560)
  if folder == "" {
    text("Choose one picture. The others of its folder come too")
    button("Open", kind: "main", onClick: open)
  } else {
    row {
      list(names, bind: chosen, label: "Names", width: 50)
      column {
        if chosen != null { image("{folder}\\{chosen}", label: chosen, width: 120) }
        text("{at + 1} of {names.length}")
      }
    }
  }
}
```

- `file.list` gives all names in the folder. `isPicture` keeps only those with the right ending. `lower()` is for `PHOTO.JPG`.
- `bind: chosen` joins the list and the picture. A click changes `chosen`, and the picture follows.
- `image` reads the file from the disk when `chosen` changes. Only one picture is in the memory.
- In a text, `\` is written `\\`.

## Step 2: next and before

```js file pictures.an
fn folderOf(path: string): string {
  let parts = path.split("\\")
  return parts.slice(0, parts.length - 1).join("\\")
}

fn isPicture(name: string): bool {
  let small = name.lower()
  return small.endsWith(".jpg") || small.endsWith(".jpeg") || small.endsWith(".png")
}

window Main() {
  state folder = ""
  state names: [string] = []
  state chosen: string? = null
  computed at = if chosen == null { -1 } else { names.indexOf(chosen) ?? -1 }

  async fn open() fails {
    let path = await chooseFile("jpg", "jpeg", "png")
    if path == null { return }
    folder = folderOf(path)
    names = (try await file.list(folder)).filter((name) => isPicture(name))
    chosen = path.split("\\").get(path.split("\\").length - 1)
  }
  // The next one, or back at the other end of the list.
  fn go(by: int) {
    if names.length == 0 { return }
    chosen = names[(at + by + names.length) % names.length]
  }

  title(chosen ?? "Pictures")
  size(760, 560)
  menu("Pictures") {
    button("Open", key: "Ctrl+O", onClick: open)
    button("Next", key: "Alt+2", onClick: () => go(1))
    button("Before", key: "Alt+1", onClick: () => go(-1))
  }
  if folder == "" {
    text("Choose one picture. The others of its folder come too")
    button("Open", kind: "main", onClick: open)
  } else {
    row {
      list(names, bind: chosen, label: "Names", width: 50)
      column {
        if chosen != null { image("{folder}\\{chosen}", label: chosen, width: 120) }
        text("{at + 1} of {names.length}")
      }
    }
  }
}
```

- After the last picture comes the first. `%` gives the rest of a division: with 5 pictures, 5 % 5 is 0.
- `+ names.length` is for going back from the first one. Without it, the number would be below 0.
- `Alt+1` and `Alt+2` work in the whole window. Arrow keys alone cannot be shortcuts. They move in the list, when you have clicked it.

## Step 3: a show, and the best ones

```js file pictures.an
fn folderOf(path: string): string {
  let parts = path.split("\\")
  return parts.slice(0, parts.length - 1).join("\\")
}

fn isPicture(name: string): bool {
  let small = name.lower()
  return small.endsWith(".jpg") || small.endsWith(".jpeg") || small.endsWith(".png")
}

window Main() {
  state folder = ""
  state names: [string] = []
  state chosen: string? = null
  computed at = if chosen == null { -1 } else { names.indexOf(chosen) ?? -1 }
  state runs = false
  state note = ""

  async fn open() fails {
    let path = await chooseFile("jpg", "jpeg", "png")
    if path == null { return }
    folder = folderOf(path)
    names = (try await file.list(folder)).filter((name) => isPicture(name))
    chosen = path.split("\\").get(path.split("\\").length - 1)
  }
  // The next one, or back at the other end of the list.
  fn go(by: int) {
    if names.length == 0 { return }
    chosen = names[(at + by + names.length) % names.length]
  }
  timer 3000 { if runs { go(1) } }

  async fn keep() fails {
    let name = chosen
    if name == null { return }
    try await file.makeFolder("{folder}\\Best")
    try await file.writeBytes("{folder}\\Best\\{name}", try await file.readBytes("{folder}\\{name}"))
    note = "{name} is in the folder Best"
  }

  title(chosen ?? "Pictures")
  size(760, 560)
  menu("Pictures") {
    button("Open", key: "Ctrl+O", onClick: open)
    button("Next", key: "Alt+2", onClick: () => go(1))
    button("Before", key: "Alt+1", onClick: () => go(-1))
    checkbox(label: "Go on every 3 seconds", bind: runs)
    button("Copy into the folder Best", key: "Ctrl+B", disabled: chosen == null, onClick: keep)
  }
  if folder == "" {
    text("Choose one picture. The others of its folder come too")
    button("Open", kind: "main", onClick: open)
  } else {
    row {
      list(names, bind: chosen, label: "Names", width: 50)
      column {
        if chosen != null { image("{folder}\\{chosen}", label: chosen, width: 120) }
        text("{at + 1} of {names.length}")
        if note != "" { text(note) }
      }
    }
  }
}
```

- The timer always runs, but does something only when `runs` is true. So you need no start and stop.
- "Best" gets a copy. Your own pictures stay where they are.

## Common mistakes

| What you see | Why |
|---|---|
| no picture, only its name | the file is broken, or it is no jpg or png inside |
| an old picture stays | the path in `image` did not change. It must be built from `chosen` |

## Try it yourself

- Let the person choose how many seconds each picture stays.
- Do not copy a picture that is in "Best" already: `file.exists`.

## What you learned

Lists from the disk, going around in a circle with `%`, and a show with `timer`.

Next: [Notes as files](https://asaan.devatstack.com/tutorials/63-notes-as-files).
