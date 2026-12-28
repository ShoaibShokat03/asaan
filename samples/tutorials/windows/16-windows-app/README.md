# 16. Your first Windows app

You make a shopping list that opens in a real window of Windows: a list, buttons, a menu, and a file that remembers everything. This tutorial works only on Windows.

It helps when you know classes and files. They are in the tutorial about [notes in a file](https://asaan.devatstack.com/tutorials/3-notes-in-a-file).

## Step 1: a window

Make a file `shopping.an`:

```js file shopping.an
window Main() {
  state count = 0

  title("Shopping list")
  size(420, 400)
  heading("Hello")
  button("Clicked {count} times", onClick: () => count += 1)
}
```

Start it:

```text
asaan run shopping.an
```

A window opens. Click the button, and the number goes up.

- The program starts with the window `Main`, and ends when you close it.
- `state` is a value that the window shows. When it changes, the window changes by itself.

## Step 2: a list

Now the real program. Write this in the same file, in place of the first code:

```js file shopping.an
class Item {
  name: string
  var done: bool = false
}

// The text of one line in the list.
fn line(item: Item): string {
  return if item.done { "{item.name} (done)" } else { item.name }
}

window Main() {
  state items: [Item] = []
  state word = ""
  state chosen: Item? = null

  fn add() {
    items.add(Item(word.trim()))
    word = ""
  }

  title("Shopping list")
  size(420, 400)
  row {
    input(label: "What do you need?", bind: word)
    button("Add", kind: "main", disabled: word.trim() == "", onClick: add)
  }
  list(items, row: line, bind: chosen)
  if chosen != null { text("Chosen: {chosen.name}") }
}
```

Type `Milk`, and press **Enter**. Add some more, and click one of them.

- `bind: word` joins the field with `word`. When `add` makes `word` empty, the field is empty too.
- `kind: "main"` is the button that the Enter key clicks. With an empty field it is `disabled`, so nobody can click it.
- `row: line` says which text the list shows for one item.
- `chosen` is the item that you clicked. At first there is none, so its type is `Item?`.

## Step 3: done, remove, and remember

When you close the window, the list is lost. So the program writes it to a file after each change, and reads it at the start.

```js file shopping.an
class Item {
  name: string
  var done: bool = false
}

async fn readList(path: string): [Item] fails {
  if !(await file.exists(path)) { return [] }
  return try json.parse<[Item]>(try await file.read(path))
}

async fn writeList(path: string, items: [Item]) fails {
  try await file.write(path, json.text(items))
}

// The text of one line in the list.
fn line(item: Item): string {
  return if item.done { "{item.name} (done)" } else { item.name }
}

window Main() {
  load items = readList("shopping.json")
  state word = ""
  state chosen: Item? = null
  computed open = items.filter((item) => !item.done).length

  async fn add() fails {
    items.add(Item(word.trim()))
    word = ""
    try await writeList("shopping.json", items)
  }
  async fn mark() fails {
    if chosen == null { return }
    chosen.done = !chosen.done
    try await writeList("shopping.json", items)
  }
  async fn remove() fails {
    items = items.filter((item) => item != chosen)
    chosen = null
    try await writeList("shopping.json", items)
  }

  title("Shopping list")
  size(420, 400)
  row {
    input(label: "What do you need?", bind: word)
    button("Add", kind: "main", disabled: word.trim() == "", onClick: add)
  }
  list(items, row: line, bind: chosen)
  row {
    button("Done", disabled: chosen == null, onClick: mark)
    button("Remove", disabled: chosen == null, onClick: remove)
  }
  text("{open} to buy")
}
```

Add some things, close the window, and start the program again. Everything is still there.

- `load` gets the list before the window opens.
- `computed` is counted again by itself when the list changes.
- Work with files can fail, for example when the disk is full. Then the person sees the message in a small window. You write nothing for that: `fails` and `try` are enough.

## Step 4: a menu

The last part is a menu at the top. With it you can save a copy of the list where you want, and open it again. This is the complete program:

```js file shopping.an
class Item {
  name: string
  var done: bool = false
}

async fn readList(path: string): [Item] fails {
  if !(await file.exists(path)) { return [] }
  return try json.parse<[Item]>(try await file.read(path))
}

async fn writeList(path: string, items: [Item]) fails {
  try await file.write(path, json.text(items))
}

// The text of one line in the list.
fn line(item: Item): string {
  return if item.done { "{item.name} (done)" } else { item.name }
}

window Main() {
  load items = readList("shopping.json")
  state word = ""
  state chosen: Item? = null
  computed open = items.filter((item) => !item.done).length

  async fn add() fails {
    items.add(Item(word.trim()))
    word = ""
    try await writeList("shopping.json", items)
  }
  async fn mark() fails {
    if chosen == null { return }
    chosen.done = !chosen.done
    try await writeList("shopping.json", items)
  }
  async fn remove() fails {
    items = items.filter((item) => item != chosen)
    chosen = null
    try await writeList("shopping.json", items)
  }
  async fn openCopy() fails {
    let path = await chooseFile("json")
    if path == null { return }
    items = try await readList(path)
    chosen = null
    try await writeList("shopping.json", items)
  }
  async fn saveCopy() fails {
    let path = await chooseSaveFile("my-shopping.json")
    if path == null { return }
    try await writeList(path, items)
  }

  title("Shopping list")
  size(420, 400)
  menu("File") {
    button("Open a list", key: "Ctrl+O", onClick: openCopy)
    button("Save a copy", key: "Ctrl+S", onClick: saveCopy)
    divider()
    button("Close", onClick: () => close())
  }
  row {
    input(label: "What do you need?", bind: word)
    button("Add", kind: "main", disabled: word.trim() == "", onClick: add)
  }
  list(items, row: line, bind: chosen)
  row {
    button("Done", disabled: chosen == null, onClick: mark)
    button("Remove", disabled: chosen == null, onClick: remove)
  }
  text("{open} to buy")
}
```

- `key: "Ctrl+S"` is a shortcut. It also works when the menu is closed.
- `chooseSaveFile` and `chooseFile` open the window of Windows for files. They give the path, or `null` when the person chose nothing.
- When somebody opens a file that is no list, a message says what is wrong, and the old list stays.

## Try it yourself

- Ask before removing: `if !(await confirm("Remove it?")) { return }`.
- Give each item a number, and show it with a [table](https://asaan.devatstack.com/guide/windows-apps#lists-and-tables).
- Put the finished items in a [tab](https://asaan.devatstack.com/guide/windows-apps#tabs) of their own.

## You learned

| | |
|---|---|
| `window Main() { }` | a real window |
| `state`, `computed`, `load` | what the window shows |
| `list(items, row: ..., bind: chosen)` | a list to choose from |
| `menu` and `key` | a menu, with shortcuts |
| `chooseFile`, `chooseSaveFile` | ask for a file |

More is in the guide: [Windows apps](https://asaan.devatstack.com/guide/windows-apps).

Next: [Give your app to other people](https://asaan.devatstack.com/tutorials/17-share-your-app).
