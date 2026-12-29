# A task app with its own server

An app with a server can show the same data on every phone, and it stays when a phone is lost. You build the server part from nothing: a table, functions, accounts, and a small api for other programs.

## How it goes together

```text
the app on the phone   ->   your server   ->   the database
```

The app never talks to the database itself. Everybody can open an app and read what is in it, also a password. So the password of the database, and all rules, stay on the server.

## Step 1: a server with a table

Make a file `tasks.an`:

```js website file tasks.an
class Task {
  id: int
  text: string
  done: bool
}

table tasks of Task { id: auto }

page "/" () allow public {
  title("Tasks")
  heading("Tasks")
  text("{try await db.count<Task>()} tasks are saved")
}
```

```text
asaan dev tasks.an
```

Open http://localhost:8080. It says that 0 tasks are saved. This is a server with a database, and there is no app yet.

## Step 2: functions that the app can call

```js file tasks.an
app.name("Tasks")
app.server("https://myserver.com")

class Task {
  id: int
  text: string
  done: bool
}

table tasks of Task { id: auto }

server fn getTasks(): [Task] fails allow public {
  return try await db.all<Task>(sort: "-id", take: 50)
}

server fn addTask(text: string) fails allow public {
  let clean = text.trim()
  if clean == "" { fail PublicError("Write something first") }
  if clean.length > 200 { fail PublicError("This is too long") }
  try await db.insert<Task>(text: clean, done: false)
}

page "/" () allow public {
  title("Tasks")
  heading("Tasks")
  text("{try await db.count<Task>()} tasks are saved")
}

screen Main() {
  load first = try await getTasks()
  state tasks = first
  state word = ""

  title("Tasks")
  refresh(async () => { tasks = try await getTasks() })
  input(label: "New task", bind: word)
  button("Add", kind: "main", onClick: async () => {
    try await addTask(word)
    word = ""
    tasks = try await getTasks()
  })
  for task in tasks { item(task.text, icon: "check") }
}
```

Save it, and the phone opens too. Add a task. Then load the website again: it counts one more.

- **`server fn`** runs on the server. In the app you call it with `try await`, like any other function.
- **`addTask` looks at the text itself.** The app could do it too, but a bad person can call your server without your app. So the server must always look.
- **`fail PublicError("...")`** is for the person: the app shows this message. The words of other errors stay in the log of the server.
- `take: 50` gets at most 50 rows. A list without an end makes the app slow.
- `refresh` loads again when the person pulls the screen down.

## Step 3: accounts, and your own tasks

At the moment everybody sees the same tasks. Now each person gets an account. This is the complete program:

```js file tasks.an
app.name("Tasks")
app.server("https://myserver.com")

class User {
  id: int
  email: string
  secret passwordHash: string
}

class Task {
  id: int
  userId: int
  text: string
  done: bool
}

table users of User {
  id: auto
  email: unique, max 255
}
table tasks of Task {
  id: auto
  userId: owner
  text: max 200
}

// ---------- Accounts ----------

server fn signUp(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  if !clean.contains("@") { fail PublicError("Write your email") }
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account") }
  let user = try await db.insert<User>(email: clean, passwordHash: hash)
  try await auth.signIn(user)
}

server fn signIn(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user)
}

server fn signOut() fails allow user { try await auth.signOut() }

// ---------- Tasks: everybody has only their own ----------

server fn getTasks(before: int? = null): [Task] fails allow user {
  let last = before ?? 1000000000
  return try await db.all<Task>((task) => task.userId == user.id && task.id < last, sort: "-id", take: 20)
}

server fn addTask(text: string) fails allow user {
  let clean = text.trim()
  if clean == "" { fail PublicError("Write something first") }
  if clean.length > 200 { fail PublicError("This is too long") }
  try await db.insert<Task>(userId: user.id, text: clean, done: false)
}

server fn setDone(id: int, done: bool) fails allow user {
  let changed = try await db.update<Task>((task) => task.id == id && task.userId == user.id, done: done)
  if changed == 0 { fail PublicError("This task is gone") }
}

server fn deleteTask(id: int) fails allow user {
  try await db.delete<Task>((task) => task.id == id && task.userId == user.id)
}

// ---------- For other programs ----------

api POST "/api/token" (email: string, password: string): string fails allow public {
  return try await auth.token(email.trim().lower(), password, days: 30)
}

api GET "/api/tasks" (): [Task] fails allow token {
  return try await db.all<Task>((task) => task.userId == user.id, sort: "-id", take: 50)
}

page "/" () allow public {
  title("Tasks")
  heading("Tasks")
  text("Get the app to use it.")
}

// ---------- The app ----------

screen Main() {
  load first = try await getTasks()
  state tasks = first
  state word = ""
  state more = first.length == 20

  title("My tasks")
  refresh(async () => {
    tasks = try await getTasks()
    more = tasks.length == 20
  })
  input(label: "New task", bind: word)
  button("Add", kind: "main", icon: "plus", disabled: word.trim() == "", onClick: async () => {
    try await addTask(word)
    word = ""
    tasks = try await getTasks()
  })
  for task in tasks {
    item(task.text, text: if task.done { "Done. Tap to open it again" } else { "Tap when it is done" }, icon: if task.done { "check" } else { "clock" }, onClick: async () => {
      try await setDone(task.id, !task.done)
      tasks = try await getTasks()
    })
  }
  if more {
    button("Show more", onClick: async () => {
      let next = try await getTasks(tasks[tasks.length - 1].id)
      more = next.length == 20
      tasks = [...tasks, ...next]
    })
  }
  button("Delete what is done", icon: "trash", onClick: async () => {
    for task in tasks { if task.done { try await deleteTask(task.id) } }
    tasks = try await getTasks()
  })
  button("Sign out", onClick: async () => {
    try await signOut()
    Main().open()
    close()
  })
}

screen Login() {
  state email = ""
  state password = ""
  state fresh = false

  title(if fresh { "New account" } else { "Sign in" })
  input(label: "Email", type: "email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button(if fresh { "Make my account" } else { "Sign in" }, kind: "main", onClick: async () => {
    if fresh { try await signUp(email, password) } else { try await signIn(email, password) }
    close()
  })
  switch(label: "I am new here", bind: fresh)
}
```

Make an account, add tasks, sign out, and make a second account: it has its own empty list.

**The login**

- `allow user` at a `server fn` lets in only people who are signed in. `user` is that person.
- `screen Login()` opens by itself when the server says that nobody is signed in.

**Only your own rows.** Look at `setDone`: it changes the row only when `task.userId == user.id`. Never leave this out. Else a person could send the number of a task of somebody else, and change it.

**A long list in pieces.** `getTasks` gives 20 tasks. "Show more" sends the id of the last one, and gets the 20 before it.

**An old app and a new server.** People do not get a new version of your app on the same day. So the new server must still understand the old app. Do not take away a `server fn` that an old app uses. When you add an input, give it a normal value, as in `before: int? = null`.

## Step 4: another program

A `server fn` is only for your own app and website. For an app in another language, or another program, there are the two lines with `api`. First get a token:

```text
curl.exe -d "email=ali@example.com" -d "password=blue-river-42" http://localhost:8080/api/token
```

Then send it with each question:

```text
curl.exe -H "Authorization: Bearer PUT-THE-TOKEN-HERE" http://localhost:8080/api/tasks
```

All about this is in [An api for a phone app](https://asaan.devatstack.com/tutorials/13-mobile-api).

## Step 5: from a real phone

`localhost` means "this computer", so a phone cannot use it. To try it in your own Wi-Fi:

1. Run `ipconfig` and look for "IPv4 Address", for example `192.168.1.5`.
2. Write `app.server("http://192.168.1.5:8080")` in the program.
3. Start the server for the whole network, and leave it open:

```text
$env:HOST = "0.0.0.0"
asaan run tasks.an
```

4. In a second terminal, make the app with `asaan build apk tasks.an`, and put it on the phone.

Windows can ask if the program may use the network. Do this only at home, never in a network of strangers: `http://` is not secret.

## Step 6: online

For real people, the server needs a name and `https`. The tutorial [A finished program, and going online](https://asaan.devatstack.com/tutorials/8-online) shows it step by step. Then write your name in `app.server("https://...")`, and make the app again.

`asaan build tasks.an` makes the server, and `asaan build apk tasks.an` makes the app. Both come from the same file.

## What you learned

| | |
|---|---|
| `server fn addTask(text: string) fails allow user` | code on the server, for people with a login |
| `task.userId == user.id` | only your own rows |
| `fail PublicError("...")` | a message for the person |
| `api GET "/api/tasks" () allow token` | for other programs |

More is in the guide: [A server for your app](https://asaan.devatstack.com/guide/phone-backend). Next: [A photo diary](https://asaan.devatstack.com/tutorials/28-photo-diary).
