# An app with many places

Tasks, people, help, settings: soon an app has more places than fit at the bottom of the screen. You build an app with a side menu, and you learn to keep a growing app tidy.

Do [A trip app with many screens](https://asaan.devatstack.com/tutorials/20-moving-between-screens) first. It explains `drawer` for the first time.

**The side menu needs the next version of Asaan, after 0.9.2.** Until then, use `tabs` in place of `drawer`, without step 3.

## Step 1: one view for each place

```js file day.an
class Task {
  id: int
  text: string
  done: bool = false
}

class Contact {
  id: int
  name: string
  phone: string
}

table tasks of Task on phone {
  id: auto
  text: max 200
}

table contacts of Contact on phone {
  id: auto
  name: max 80
  phone: max 30
}

// Everything that more than one place needs.
class Home {
  var tasks: [Task]
  var contacts: [Contact]
  async fn read() fails {
    this.tasks = try await db.all<Task>(sort: "id")
    this.contacts = try await db.all<Contact>(sort: "name")
  }
}

async fn firstHome(): Home fails {
  return Home(try await db.all<Task>(sort: "id"), try await db.all<Contact>(sort: "name"))
}

view Today(home: Home) {
  let open = home.tasks.filter((task) => !task.done)
  heading(if open.length == 0 { "Nothing to do" } else { "{open.length} to do" })
  for task in open.slice(0, 5) { item(task.text, icon: "clock") }
}

view Tasks(home: Home) {
  button("New task", kind: "main", icon: "plus", onClick: () => NewTask(home).open())
  for task in home.tasks {
    item(task.text, icon: if task.done { "check" } else { "clock" }, onClick: async () => {
      try await db.update<Task>(task.id, done: !task.done)
      try await home.read()
    })
  }
}

view People(home: Home) {
  button("New person", kind: "main", icon: "plus", onClick: () => NewPerson(home).open())
  if home.contacts.length == 0 { text("Nobody yet") }
  for one in home.contacts { item(one.name, text: one.phone, icon: "user") }
}

screen Main() {
  load first = firstHome()
  state home = Home(first.tasks, first.contacts)

  title("My day")
  drawer("My day", text: "Everything in one place") {
    tab("Today", icon: "home") { Today(home) }
    tab("Tasks", icon: "check") { Tasks(home) }
    tab("People", icon: "users") { People(home) }
  }
}

screen NewTask(home: Home) {
  state words = ""
  title("New task")
  input(label: "What?", bind: words)
  button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
    try await db.insert<Task>(text: words.trim())
    try await home.read()
    close()
  })
}

screen NewPerson(home: Home) {
  state name = ""
  state number = ""
  title("New person")
  input(label: "Name", bind: name)
  input(label: "Phone", type: "tel", bind: number)
  button("Save", kind: "main", disabled: name.trim() == "", onClick: async () => {
    try await db.insert<Contact>(name: name.trim(), phone: number.trim())
    try await home.read()
    close()
  })
}
```

- Tap the three lines at the top. Each `tab` in `drawer` is a place.
- **Each place is a `view` of its own.** So `Main` is short, and shows at one look what the app has. In a bigger app, each view gets its own file, and `Main` brings them together with [`import`](https://asaan.devatstack.com/guide/imports).
- `Home` holds what more than one place needs. "Today" and "Tasks" show the same tasks. A change in one is seen in the other.
- A `view` in an app has no `state` of its own. So writing something new is a screen: `NewTask`. That is also better for a small display.

## Step 2: a place with only words

```js file day.an
class Task {
  id: int
  text: string
  done: bool = false
}

class Contact {
  id: int
  name: string
  phone: string
}

table tasks of Task on phone {
  id: auto
  text: max 200
}

table contacts of Contact on phone {
  id: auto
  name: max 80
  phone: max 30
}

// Everything that more than one place needs.
class Home {
  var tasks: [Task]
  var contacts: [Contact]
  async fn read() fails {
    this.tasks = try await db.all<Task>(sort: "id")
    this.contacts = try await db.all<Contact>(sort: "name")
  }
}

async fn firstHome(): Home fails {
  return Home(try await db.all<Task>(sort: "id"), try await db.all<Contact>(sort: "name"))
}

view Today(home: Home) {
  let open = home.tasks.filter((task) => !task.done)
  heading(if open.length == 0 { "Nothing to do" } else { "{open.length} to do" })
  for task in open.slice(0, 5) { item(task.text, icon: "clock") }
}

view Tasks(home: Home) {
  button("New task", kind: "main", icon: "plus", onClick: () => NewTask(home).open())
  for task in home.tasks {
    item(task.text, icon: if task.done { "check" } else { "clock" }, onClick: async () => {
      try await db.update<Task>(task.id, done: !task.done)
      try await home.read()
    })
  }
}

view People(home: Home) {
  button("New person", kind: "main", icon: "plus", onClick: () => NewPerson(home).open())
  if home.contacts.length == 0 { text("Nobody yet") }
  for one in home.contacts { item(one.name, text: one.phone, icon: "user") }
}

screen Main() {
  load first = firstHome()
  state home = Home(first.tasks, first.contacts)

  title("My day")
  drawer("My day", text: "Everything in one place") {
    tab("Today", icon: "home") { Today(home) }
    tab("Tasks", icon: "check") { Tasks(home) }
    tab("People", icon: "users") { People(home) }
    tab("Help", icon: "info") {
      text("Tap a task when it is done. Tap it again when it is not.")
      text("Everything stays on this phone.")
    }
  }
}

screen NewTask(home: Home) {
  state words = ""
  title("New task")
  input(label: "What?", bind: words)
  button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
    try await db.insert<Task>(text: words.trim())
    try await home.read()
    close()
  })
}

screen NewPerson(home: Home) {
  state name = ""
  state number = ""
  title("New person")
  input(label: "Name", bind: name)
  input(label: "Phone", type: "tel", bind: number)
  button("Save", kind: "main", disabled: name.trim() == "", onClick: async () => {
    try await db.insert<Contact>(name: name.trim(), phone: number.trim())
    try await home.read()
    close()
  })
}
```

A small place needs no view.

## Step 3: things in the menu that are no places

```js file day.an
class Task {
  id: int
  text: string
  done: bool = false
}

class Contact {
  id: int
  name: string
  phone: string
}

table tasks of Task on phone {
  id: auto
  text: max 200
}

table contacts of Contact on phone {
  id: auto
  name: max 80
  phone: max 30
}

// Everything that more than one place needs.
class Home {
  var tasks: [Task]
  var contacts: [Contact]
  var hideDone: bool = false
  async fn read() fails {
    this.tasks = try await db.all<Task>(sort: "id")
    this.contacts = try await db.all<Contact>(sort: "name")
  }
}

async fn firstHome(): Home fails {
  return Home(try await db.all<Task>(sort: "id"), try await db.all<Contact>(sort: "name"))
}

view Today(home: Home) {
  let open = home.tasks.filter((task) => !task.done)
  heading(if open.length == 0 { "Nothing to do" } else { "{open.length} to do" })
  for task in open.slice(0, 5) { item(task.text, icon: "clock") }
}

view Tasks(home: Home) {
  button("New task", kind: "main", icon: "plus", onClick: () => NewTask(home).open())
  for task in home.tasks.filter((task) => !home.hideDone || !task.done) {
    item(task.text, icon: if task.done { "check" } else { "clock" }, onClick: async () => {
      try await db.update<Task>(task.id, done: !task.done)
      try await home.read()
    })
  }
}

view People(home: Home) {
  button("New person", kind: "main", icon: "plus", onClick: () => NewPerson(home).open())
  if home.contacts.length == 0 { text("Nobody yet") }
  for one in home.contacts { item(one.name, text: one.phone, icon: "user") }
}

screen Main() {
  load first = firstHome()
  state home = Home(first.tasks, first.contacts)

  title("My day")
  drawer("My day", text: "Everything in one place") {
    tab("Today", icon: "home") { Today(home) }
    tab("Tasks", icon: "check") { Tasks(home) }
    tab("People", icon: "users") { People(home) }
    tab("Help", icon: "info") {
      text("Tap a task when it is done. Tap it again when it is not.")
      text("Everything stays on this phone.")
    }
    divider()
    switch(label: "Hide what is done", bind: home.hideDone)
    item("Delete what is done", icon: "trash", onClick: async () => {
      let gone = try await db.delete<Task>((task) => task.done == true)
      try await home.read()
      toast("{gone} tasks are gone")
    })
  }
}

screen NewTask(home: Home) {
  state words = ""
  title("New task")
  input(label: "What?", bind: words)
  button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
    try await db.insert<Task>(text: words.trim())
    try await home.read()
    close()
  })
}

screen NewPerson(home: Home) {
  state name = ""
  state number = ""
  title("New person")
  input(label: "Name", bind: name)
  input(label: "Phone", type: "tel", bind: number)
  button("Save", kind: "main", disabled: name.trim() == "", onClick: async () => {
    try await db.insert<Contact>(name: name.trim(), phone: number.trim())
    try await home.read()
    close()
  })
}
```

- Everything in `drawer` that is no `tab` stands in the menu itself. `divider()` separates it from the places.
- The switch changes `home.hideDone`, and "Tasks" follows.
- `db.delete` with a rule deletes many rows, and tells how many.

## Tabs at the bottom, or a side menu?

| | |
|---|---|
| 2 to 5 places that people use all the time | `tabs` at the bottom. One tap, and always in sight |
| more places, or some that people need once a month | `drawer` |

A menu hides things. So the first place should have what people want most.

## Common mistakes

| What you see | Why |
|---|---|
| a place shows old things | it has its own list. Take the one in `Home` |
| a `view` does not take `state` | give it an object with `var` fields |

## Try it yourself

- Put a birthday into `Contact`, and show today's birthdays in "Today".
- Make a file for each view.

## What you learned

`drawer`, one view for each place, one object for all, and when a menu is right.

Next: [An app in English and Urdu](https://asaan.devatstack.com/tutorials/89-english-and-urdu).
