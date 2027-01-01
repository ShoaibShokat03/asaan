# A server for your app

An app needs a server when several phones use the same data, when people have accounts, or when something must stay secret. In Asaan, the server and the app are in one file.

## The way

```text
the app on the phone   ->   your server   ->   the database
                                          ->   other services
```

The app never has the password of the database. Everybody who has the app can look into it, and would find the password. So the app asks your server, and the server decides who may see and change what.

## A website and an app in one file

`screen` can stand in the same file as `page`, `api` and `server fn`:

```js check
class Post {
  id: int
  title: string
}

class Draft {
  id: int
  title: string
}

table posts of Post { id: auto }
table drafts of Draft on phone { id: auto }

fn nice(title: string): string { return title.trim().upper() }

page "/" () allow public {
  title("Posts")
  for post in try await db.all<Post>() { text(nice(post.title)) }
}

screen Main() {
  state drafts = try await db.all<Draft>()
  title("Drafts")
  for draft in drafts { text(nice(draft.title)) }
}
```

`asaan run` starts the server and shows the phone. They are two programs:

- Functions and classes, like `nice`, can be used by both.
- What only the server uses is not in the app: its pages, its tables, its secrets.
- A table is on the server, or `on phone`. Each side uses only its own.
- When you close the phone, the server still runs.

`asaan build` makes the server. When a file has only screens, it makes a program that shows the phone.

## Ask your server

A `server fn` runs on your server. A screen calls it like any other function:

```js check
class Post {
  id: int
  title: string
}
table posts of Post { id: auto }

app.server("https://myshop.com")

server fn newest(): [Post] allow public {
  return await db.all<Post>(sort: "-id", take: 20) catch []
}

server fn add(title: string) fails allow public {
  if title.trim() == "" { fail PublicError("Write a title") }
  try await db.insert<Post>(title: title)
}

screen Main() {
  load posts = try await newest()
  state title = ""
  title("Posts")
  input(label: "Title", bind: title)
  button("Add", onClick: async () => {
    try await add(title)
    toast("Saved")
  })
  for post in posts { text(post.title) }
}
```

- **`app.server`** is the address of your website. A real phone needs it. With `asaan run` and `asaan dev` the phone on your computer finds the server of the same file by itself.
- The address starts with `https://`. Only to try things in your own network it can be `http://`, like `app.server("http://192.168.1.5:8080")`.
- **A call can always fail**, because a phone loses its connection. So write `try` or `catch`. With `try` the person sees the message. After `catch err`, `err.kind` is `"network"` when there was no answer.
- Asaan never sends a call twice by itself.
- The code of a `server fn` stays on the server. The app has only its name, its inputs and its result.
- Everyone can write to your server, also without your app. So look at the inputs in the `server fn`, not only in the screen.

## With a login

Write `allow user` at each `server fn` that needs a login, and make a screen with the name `Login`:

```js check
class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

class Note {
  id: int
  userId: int
  text: string
}
table notes of Note {
  id: auto
  userId: owner
}

server fn signIn(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user)
}

server fn signOut() fails allow user { try await auth.signOut() }

server fn myNotes(): [string] fails allow user {
  let mine = try await db.all<Note>((note) => note.userId == user.id)
  return mine.map((note) => note.text)
}

screen Main() {
  load notes = try await myNotes()
  title("My notes")
  for note in notes { text(note) }
  button("Sign out", onClick: async () => {
    try await signOut()
    Main().open()
    close()
  })
}

screen Login() {
  state email = ""
  state password = ""
  title("Sign in")
  input(label: "Email", type: "email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button("Sign in", kind: "main", onClick: async () => {
    try await signIn(email, password)
    close()
  })
}
```

- When the server says that nobody is signed in, **`Login` opens by itself**. After `close()`, the screen that could not open tries again.
- When that happens after a tap, the person signs in and taps again.
- To sign out, open a new `Main` and close the old one, as above. Then nothing of the last person stays on the screen.
- The phone keeps the login for the next time, locked with a key of the phone. The phone on your computer forgets it when you close it.
- `allow role("admin")` works too. The server decides, not the app.
- More about accounts: [Logins](logins.md).

## Read, add, change and delete

Four functions are enough for most tables. Each one looks at whose row it is:

```js check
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

server fn getTasks(): [Task] fails allow user {
  return try await db.all<Task>((task) => task.userId == user.id, sort: "-id", take: 50)
}

server fn addTask(text: string) fails allow user {
  let clean = text.trim()
  if clean == "" || clean.length > 200 { fail PublicError("Write 1 to 200 letters") }
  try await db.insert<Task>(userId: user.id, text: clean, done: false)
}

server fn setDone(id: int, done: bool) fails allow user {
  let changed = try await db.update<Task>((task) => task.id == id && task.userId == user.id, done: done)
  if changed == 0 { fail PublicError("This task is gone") }
}

server fn deleteTask(id: int) fails allow user {
  try await db.delete<Task>((task) => task.id == id && task.userId == user.id)
}

screen Main() {
  load first = try await getTasks()
  state tasks = first

  title("Tasks")
  for task in tasks {
    item(task.text, icon: if task.done { "check" } else { "clock" }, onClick: async () => {
      try await setDone(task.id, !task.done)
      tasks = try await getTasks()
    })
  }
}
```

- **Look at the inputs on the server.** Anybody can call your server without your app.
- **`task.userId == user.id` belongs into each change.** Else a person can change the rows of others with a number that they guess.
- **Prices, points and roles come from your tables**, never from the app.
- `PublicError` is a message for the person. The text of other errors stays in the log of your server.

## When it does not work

| What happens | What the person sees |
|---|---|
| a `load` or the first value of a `state` fails | the reason, and a button "Try again" |
| a call after a tap fails, with `try` | the message |
| nobody is signed in | the screen `Login` |

With `catch err` you do it yourself. `err.kind` says what it was:

| `err.kind` | It means |
|---|---|
| `"network"` | no answer: no internet, or your server is down |
| `"public"` | your own `PublicError` |
| `"signedOut"` | nobody is signed in |
| `"notAllowed"` | signed in, but not allowed |
| `"badInput"` | an input is missing or has the wrong type. Often the app is older than the server |
| `"server"` | a mistake on your server. The reason is in its log |

When a call to pay or to order gives `"network"`, you do not know if it arrived. Load the orders again before the person tries once more.

## Long lists in pieces

Get 20 rows, and then the 20 after them:

```js check
class News {
  id: int
  title: string
}
table news of News { id: auto }

server fn getNews(before: int): [News] fails allow public {
  return try await db.all<News>((one) => one.id < before, sort: "-id", take: 20)
}

screen Main() {
  load first = try await getNews(1000000000)
  state news = first
  state more = first.length == 20

  title("News")
  for one in news { item(one.title) }
  if more {
    button("Show more", onClick: async () => {
      let next = try await getNews(news[news.length - 1].id)
      more = next.length == 20
      news = [...news, ...next]
    })
  }
}
```

## New rows come by themselves: `live`

**This needs the next version of Asaan, after 0.9.4.**

Write `live` in place of `load`, and the screen follows your server. When somebody else adds an order, every phone that shows the list has it in about a second:

```js check
class Order {
  id: int
  text: string
}

table orders of Order { id: auto }

server fn getOrders(word: string): [Order] fails allow public {
  return try await db.all<Order>((o) => o.text.contains(word), sort: "-id")
}

screen Main() {
  state word = ""
  live orders = try await getOrders(word)

  watch orders { print("Now {orders.length} orders") }

  title("Orders")
  input(label: "Search", bind: word)
  for o in orders { text(o.text) }
}
```

- **The `server fn` can only read.** It runs again after each change of the tables that it reads, with all its rights. Asaan refuses one that saves or sends something.
- **With a `state`:** when `word` changes, the app asks again at once.
- **`watch orders { }`** runs after each new value, for example to show a `toast` or to call `notify`. It works with every `state`, `load`, `live` and `computed` of a screen.
- **Tables on the phone** work too: `live notes = try await db.all<Note>()`. After a change in another screen, this one is new too.
- **Without a connection**, the last value stays on the screen, and the app tries again every 10 seconds.
- One line should call one `server fn`. With more in one line, the app looks every 3 seconds.
- It works only while the app is open. For a closed app, see [work on the phone](phone-reminders.md#work-while-the-app-is-closed).

In a [Windows app](windows-apps.md), `live` and `watch` work in the same way in a `window`.

## `server fn` or `api`?

| | Take it for |
|---|---|
| `server fn` | your own app and website in Asaan. You call it like a function |
| `api GET "/tasks"` | other programs, and apps in another language. They ask an address and get JSON |

Both can be in the same file and use the same tables. For an app in another language, the login is a [token](tokens.md). See [Api](api.md), and the tutorial [An api for a phone app](../tutorials/13-mobile-api.md).

## Other services

Weather, prices, maps, messages: let your server ask them with [`http.get`](http.md), and let the app ask your server.

- The key of the service stays in the [`.env` file](env.md) of the server.
- [`cache.get`](cache.md) keeps the answer for some minutes, so 1000 people do not ask 1000 times.
- When the service changes, only your server needs a new version.

The tutorial [The weather](../tutorials/29-weather.md) does all of this.

## Try it, step by step

1. **On your computer:** `asaan dev shop.an` starts both, and the phone finds the server by itself.
2. **On a real phone, in your own Wi-Fi:** write the address of your computer, like `app.server("http://192.168.1.5:8080")`. Start the server for the network with `$env:HOST = "0.0.0.0"` and `asaan run shop.an`. `ipconfig` shows the address. See [Other computers and phones](settings.md#other-computers-and-phones).
3. **For everybody:** put the server [online](online.md), and write its name with `https://`. `asaan build shop.an` makes the server, and `asaan build apk shop.an` the app.

## Old apps and a new server

People have old versions of your app for weeks. The new server must still answer them:

- Do not remove or rename a `server fn` that an old app calls.
- Give a new input a normal value: `server fn getTasks(before: int? = null)`.
- Put the new server online first, and then give out the new app.

**Step by step:** [A shop app with a login](../tutorials/22-shop-app-with-login.md), [a server for your app](../tutorials/27-app-backend.md), and [Tea House, the whole thing](../tutorials/30-tea-house.md)
