# 54. A to-do list that stays

In [Your first Windows app](https://asaan.devatstack.com/tutorials/16-windows-app), a file keeps the list. A database is better when there is more: it finds, sorts and changes one row without writing everything again. You need no server for it, and nothing to install.

You need to know [windows and `state`](https://asaan.devatstack.com/tutorials/50-window-with-fields).

## Step 1: a table

```js file todo.an
class Task {
  id: int
  text: string
  done: bool = false
  at: time
}

table tasks of Task {
  id: auto
  text: max 200
  at: now
}

async fn allTasks(): [Task] fails {
  return try await db.all<Task>(sort: "id")
}

window Main() {
  load tasks = allTasks()
  state typed = ""

  async fn add() fails {
    try await db.insert<Task>(text: typed.trim())
    typed = ""
    tasks = try await allTasks()
  }

  title("To do")
  size(460, 480)
  row {
    input(label: "What is to do?", bind: typed)
    button("Add", kind: "main", disabled: typed.trim() == "", onClick: add)
  }
  list(tasks, row: (task) => task.text)
}
```

Add two tasks, close the window, and start the program again. They are still there.

- `class Task` says what one task is. `table tasks of Task` says that they are saved.
- They are in the file `app.db`, in the folder where the program runs. This is SQLite.
- `load` gets the tasks before the window opens. It is like `state`, but its first value may take time.
- After `db.insert`, read the list again. The window shows `tasks`, not the database itself.

## Step 2: done, and delete

```js file todo.an
app.zone("+05:00") // the clock of Pakistan

class Task {
  id: int
  text: string
  done: bool = false
  at: time
}

table tasks of Task {
  id: auto
  text: max 200
  at: now
}

async fn allTasks(): [Task] fails {
  return try await db.all<Task>(sort: "done")
}

window Main() {
  load tasks = allTasks()
  state typed = ""
  state chosen: Task? = null

  async fn add() fails {
    try await db.insert<Task>(text: typed.trim())
    typed = ""
    tasks = try await allTasks()
  }
  async fn turn() fails {
    if chosen == null { return }
    try await db.update<Task>(chosen.id, done: !chosen.done)
    tasks = try await allTasks()
    chosen = null
  }
  async fn remove() fails {
    let task = chosen
    if task == null { return }
    if !(await confirm("Delete \"{task.text}\"?")) { return }
    try await db.delete<Task>(task.id)
    tasks = try await allTasks()
    chosen = null
  }

  title("To do")
  size(460, 480)
  row {
    input(label: "What is to do?", bind: typed)
    button("Add", kind: "main", disabled: typed.trim() == "", onClick: add)
  }
  table(["Task", "Done", "Since"], tasks, row: (task) => [task.text, if task.done { "yes" } else { "" }, task.at.format("d MMM")], bind: chosen, onOpen: async (task) => { try await turn() }, label: "Tasks")
  row {
    button(if chosen?.done ?? false { "Not done" } else { "Done" }, disabled: chosen == null, onClick: turn)
    button("Delete", disabled: chosen == null, onClick: remove)
  }
}
```

- `table` shows columns. `row` gives the texts of one row.
- `chosen` is the row that the person clicked. At first there is none, so the type is `Task?`, and the buttons are gray.
- `app.zone("+05:00")` is the clock of your country. Without it, a Windows app uses the world time, and the date can be wrong at night.
- `onOpen` runs after a double click.
- `let task = chosen` in `remove`: while the window asks "Delete?", the program waits. In this time, `chosen` could change. The `let` keeps the right one.
- Set `chosen = null` after each change. The old row is not in the new list any more.

## Step 3: search, and hide

```js file todo.an
app.zone("+05:00") // the clock of Pakistan

class Task {
  id: int
  text: string
  done: bool = false
  at: time
}

table tasks of Task {
  id: auto
  text: max 200
  at: now
}

async fn allTasks(): [Task] fails {
  return try await db.all<Task>(sort: "done")
}

window Main() {
  load tasks = allTasks()
  state typed = ""
  state chosen: Task? = null
  state hide = false
  state word = ""
  computed shown = tasks.filter((task) => (!hide || !task.done) && task.text.lower().contains(word.lower()))
  computed open = tasks.filter((task) => !task.done).length

  async fn add() fails {
    try await db.insert<Task>(text: typed.trim())
    typed = ""
    tasks = try await allTasks()
  }
  async fn turn() fails {
    if chosen == null { return }
    try await db.update<Task>(chosen.id, done: !chosen.done)
    tasks = try await allTasks()
    chosen = null
  }
  async fn remove() fails {
    let task = chosen
    if task == null { return }
    if !(await confirm("Delete \"{task.text}\"?")) { return }
    try await db.delete<Task>(task.id)
    tasks = try await allTasks()
    chosen = null
  }

  title("To do: {open} open")
  size(460, 480)
  row {
    input(label: "What is to do?", bind: typed)
    button("Add", kind: "main", disabled: typed.trim() == "", onClick: add)
  }
  row {
    input(label: "Search", bind: word)
    checkbox(label: "Hide what is done", bind: hide)
  }
  table(["Task", "Done", "Since"], shown, row: (task) => [task.text, if task.done { "yes" } else { "" }, task.at.format("d MMM")], bind: chosen, onOpen: async (task) => { try await turn() }, label: "Tasks")
  row {
    button(if chosen?.done ?? false { "Not done" } else { "Done" }, disabled: chosen == null, onClick: turn)
    button("Delete", key: "Ctrl+D", disabled: chosen == null, onClick: remove)
  }
}
```

- The search does not ask the database. It looks through the tasks that are loaded already, in a `computed`. With some thousand rows, that is fast enough, and the list follows each letter.
- With a hundred thousand rows, let the database search, as in [Search, filters and pages](https://asaan.devatstack.com/tutorials/33-search-and-filters).
- The title counts by itself: `To do: 2 open`.

## Where is my data?

When you install a program with a setup, it has its own folder, and `app.db` is there. It stays when you install a new version. To look into it while you build, type `asaan db todo.an`.

## Common mistakes

| What you see | Why |
|---|---|
| the new task is not in the window | the list was not read again after `db.insert` |
| the list is empty after you moved the program | `app.db` is still in the old folder. Take it along |
| "This may be `null`" | nothing is chosen at first. Check it with `if` |

## Try it yourself

- Add a field `day: string = ""`, and show it in a column.
- Add a button that deletes all that is done: `db.delete<Task>((task) => task.done)`.

## What you learned

A database in a Windows app, `load`, `table` with a chosen row, questions before deleting, and a search in memory.

Next: [An address book](https://asaan.devatstack.com/tutorials/55-address-book).
