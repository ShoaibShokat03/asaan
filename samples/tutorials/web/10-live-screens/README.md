# Live screens: a shopping list

You make a shopping list that changes at once when you press a button, without loading the page again. At the end it is kept in a database. You learn
`state`, `bind`, lists on the screen, `view` and `server fn`.

You need nothing but Asaan and a browser. You write no JavaScript.

The boxes below show what the server sends first. The clicks you try yourself.

## Step 1: a button that counts

Make a new folder, and in it a file `list.an`:

```js website file list.an
page "/" () allow public {
  state count = 0

  heading("Count: {count}")
  button("Add", onClick: () => count += 1)
}
```

Run `asaan run list.an`, and open http://localhost:8080:

```visit
GET /
200 text/html
Count: 0
Add
```

Press **Add** a few times. The number goes up, and the page does not load again.

- `state count = 0` is a value that may change while the page is open.
- `onClick: () => count += 1` says: when somebody clicks, make `count` one higher.
- The heading uses `count`, so it changes by itself.

Load the page again. The count is 0 again, because a `state` lives only as long as the page is open. We change that in step 5.

## Step 2: write in an input

Stop the program with **Ctrl+C**, and change the file:

```js website file list.an
page "/" () allow public {
  state draft = ""

  heading("Shopping list")
  input(label: "What do you need?", bind: draft)
  if draft != "" { text("You write: {draft}") }
}
```

Run it again, and write something. The text below follows each letter.

```visit
GET /
200 text/html
Shopping list
What do you need?
```

- `bind: draft` connects the input with `draft`. When you write, `draft` changes.
- `if` shows the text only when there is something.

## Step 3: a list

```js website file list.an
class Item {
  id: int
  name: string
}

page "/" () allow public {
  state items: [Item] = []
  state draft = ""
  state nextId = 1

  fn add() {
    if draft.trim() == "" { return }
    items.add(Item(nextId, draft.trim()))
    nextId += 1
    draft = ""
  }

  heading("Shopping list")
  form(onSubmit: add) {
    input(label: "What do you need?", bind: draft)
    button("Add")
  }
  if items.length == 0 { text("Nothing yet.") }
  for item in items by item.id { text(item.name) }
}
```

```visit
GET /
200 text/html
Nothing yet.
```

Write `Milk`, and press **Enter** or the button. Add `Bread` too.

- `fn add()` is a function of this page. It must come before the parts that the visitor sees.
- `form(onSubmit: add)` runs it for the button and for Enter. Write `add`, not `add()`.
- `draft = ""` empties the input.
- `by item.id` says which row belongs to which item. Each item needs its own number, so we count with `nextId`.

## Step 4: remove an item, with a `view`

A row gets more parts now. A `view` is a piece of screen with a name:

```js website file list.an
class Item {
  id: int
  name: string
  var done: bool = false
}

view ItemRow(item: Item, onRemove: fn()) {
  row(justify: "between") {
    checkbox(label: item.name, bind: item.done)
    button("Remove", kind: "plain", onClick: onRemove)
  }
}

page "/" () allow public {
  state items: [Item] = []
  state draft = ""
  state nextId = 1
  computed left = items.filter((i) => !i.done).length

  fn add() {
    if draft.trim() == "" { return }
    items.add(Item(nextId, draft.trim()))
    nextId += 1
    draft = ""
  }

  heading("{left} to buy")
  form(onSubmit: add) {
    input(label: "What do you need?", bind: draft)
    button("Add")
  }
  for item in items by item.id {
    ItemRow(item, onRemove: () => items = items.filter((i) => i.id != item.id))
  }
}
```

```visit
GET /
200 text/html
0 to buy
```

Add three items, tick one, and remove one. Look at the number above.

- `computed left` is worked out again each time `items` changes.
- `var done` has `var`, because the checkbox changes it.
- `onRemove: fn()` means: the page tells this view what to do. Here the page keeps all items but this one.

## Step 5: keep it in a database

Now the list goes to the server. A `server fn` runs there, and the page can call it:

```js website file list.an
class Item {
  id: int
  name: string
  done: bool = false
}

table items of Item {
  id: auto
  name: max 100
}

server fn getItems(): [Item] fails allow public {
  return try await db.all<Item>(sort: "done")
}

server fn addItem(name: string) fails allow public {
  let clean = name.trim()
  if clean == "" { fail PublicError("Write something first") }
  if clean.length > 100 { fail PublicError("Use at most 100 letters") }
  try await db.insert<Item>(name: clean)
}

server fn setDone(id: int, done: bool) fails allow public {
  try await db.update<Item>(id, done: done)
}

server fn removeItem(id: int) fails allow public {
  try await db.delete<Item>(id)
}

view ItemRow(item: Item, onDone: fn(), onRemove: fn()) {
  row(justify: "between") {
    text(item.name)
    if item.done { badge("Done", kind: "good") }
    row {
      button(if item.done { "Not done" } else { "Done" }, onClick: onDone)
      button("Remove", kind: "plain", onClick: onRemove)
    }
  }
}

page "/" () allow public {
  load items = getItems()
  state draft = ""
  state problem = ""
  computed left = items.filter((i) => !i.done).length

  async fn refresh() {
    items = await getItems() catch err {
      problem = err.message
      return
    }
  }

  async fn add() {
    await addItem(draft) catch err {
      problem = err.message
      return
    }
    draft = ""
    problem = ""
    await refresh()
  }

  async fn mark(id: int, done: bool) {
    await setDone(id, done) catch err {
      problem = err.message
      return
    }
    await refresh()
  }

  async fn remove(id: int) {
    await removeItem(id) catch err {
      problem = err.message
      return
    }
    await refresh()
  }

  heading("{left} to buy")
  form(onSubmit: add) {
    input(label: "What do you need?", bind: draft)
    button("Add")
  }
  if problem != "" { alert(problem, kind: "bad") }
  if items.length == 0 { text("Nothing yet.") }
  for item in items by item.id {
    ItemRow(item, onDone: () => mark(item.id, !item.done), onRemove: () => remove(item.id))
  }
}
```

```visit
GET /
200 text/html
0 to buy
Nothing yet.
```

Add some items, and load the page again. They are still there, also after you stop the program and start it again. In your folder there is now a file `app.db`.
This is the database.

- `load items = getItems()` gets the list on the server before the page is sent.
- `await addItem(draft)` calls the server. The connection can break, so you must write `catch`.
- `fail PublicError("...")` in the `server fn` becomes `err.message` in the page. Press **Add** with an empty input to see it.
- `refresh` asks for the list again after each change.
- The server checks the text itself. Anybody can call a `server fn`, also without your page.

## What you know now

| Word | It means |
|---|---|
| `state` | a value that the screen follows |
| `bind` | connects an input with a state |
| `computed` | worked out from other values |
| `view` | a piece of screen with a name |
| `server fn` | runs on the server, and the page can call it |
| `load` | data that is there from the start |

## Try it yourself

- Add a button that removes everything that is done. You need one more `server fn`.
- Show an `alert` with `kind: "good"` when the list is not empty, and `left` is 0.

## Before you use it for real

Everybody who opens this page sees and changes the same list. For a list for each person, use accounts as in the tutorial [Logins, and private notes](https://asaan.devatstack.com/tutorials/9-logins).

More about all these words is in the guide: [Live screens](https://asaan.devatstack.com/guide/live-screens).

**Next:** [A page with your own design](https://asaan.devatstack.com/tutorials/11-design)
