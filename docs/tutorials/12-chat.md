# 12. A chat

You make a chat. When somebody writes, everybody sees it at once, without loading the page again.

For this you need a **socket**: a line between the browser and the server that stays open.

## Step 1: the smallest chat

Make a file `chat.an`:

```js website check file chat.an
socket "/chat" (message: string) allow public {
  open { send("Welcome to the chat") }
  message {
    if message.trim() != "" && message.length <= 500 { sendAll(message) }
  }
}

page "/" () allow public {
  heading("Chat")
  raw(html"""
<div id="all"></div>
<form id="new">
  <input id="text" aria-label="Message" autocomplete="off">
  <button>Send</button>
</form>
<script>
  const line = new WebSocket(location.origin.replace("http", "ws") + "/chat")
  line.onmessage = (event) => {
    const p = document.createElement("p")
    p.textContent = event.data
    document.getElementById("all").append(p)
  }
  document.getElementById("new").onsubmit = (event) => {
    event.preventDefault()
    const box = document.getElementById("text")
    line.send(box.value)
    box.value = ""
  }
</script>
    """)
}
```

Run it with `asaan run chat.an`. Open http://localhost:8080 in **two** windows, and write something in one of them. It should appear in both.

- `open` runs when somebody connects. `send` speaks only to this person.
- `message` runs when a text comes in. `sendAll` speaks to everybody.
- Never trust what comes in. So the program checks that the text is not empty, and not too long.
- The part in `<script>` is normal JavaScript. `textContent` shows a message as text. With `innerHTML`, somebody could send code to the others.

## Step 2: keep the messages

When you load the page again, the old messages are gone. Save them in the database, and show the last 20. Add the class and the table, and change the `message` part and the
page:

```js website check file chat.an
class Line {
  id: int
  text: string
}
table lines of Line {
  id: auto
  text: max 500
}

socket "/chat" (message: string) allow public {
  open { send("Welcome to the chat") }
  message {
    if message.trim() != "" && message.length <= 500 {
      await db.insert<Line>(text: message) catch err { log.error(err.message) }
      sendAll(message)
    }
  }
}

page "/" () allow public {
  heading("Chat")
  let last = try await db.all<Line>(sql"select * from lines order by id desc limit 20")
  for line in last.reverse() { text(line.text) }
  raw(html"""
<div id="all"></div>
<form id="new">
  <input id="text" aria-label="Message" autocomplete="off">
  <button>Send</button>
</form>
<script>
  const line = new WebSocket(location.origin.replace("http", "ws") + "/chat")
  line.onmessage = (event) => {
    const p = document.createElement("p")
    p.textContent = event.data
    document.getElementById("all").append(p)
  }
  document.getElementById("new").onsubmit = (event) => {
    event.preventDefault()
    const box = document.getElementById("text")
    line.send(box.value)
    box.value = ""
  }
</script>
    """)
}
```

The SQL gives the newest line first. `reverse` turns the list around, so the newest is at the bottom.

## Step 3: who is speaking?

Now everybody needs an account, and the chat shows who wrote. The accounts are the same as in [tutorial 9](9-logins.md), with a name. This is the complete program:

```js website check file chat.an
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  name: max 50
  email: unique, max 255
}

class Line {
  id: int
  text: string
}
table lines of Line {
  id: auto
  text: max 600
}

// ---------- Accounts ----------

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  heading("New here?", level: 2)
  form(to: "/signup") {
    input(label: "Your name", name: "name", required: true)
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Make an account")
  }
}

api POST "/signup" (name: string min 1 max 50, email: string email, password: string) fails allow public {
  let clean = email.trim().lower()
  let hash = try await auth.hash(password)
  let old = try await db.one<User>(sql"select * from users where email = {clean}")
  if old != null { fail PublicError("This email already has an account") }
  let user = try await db.insert<User>(name: name.trim(), email: clean, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>(sql"select * from users where email = {clean}")
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}

// ---------- The chat ----------

socket "/chat" (message: string) allow user {
  open { send("Welcome {user.name}") }
  message {
    if message.trim() != "" && message.length <= 500 {
      let line = "{user.name}: {message}"
      await db.insert<Line>(text: line) catch err { log.error(err.message) }
      sendAll(line)
    }
  }
  close { log.info("Left") }
}

page "/" () allow user {
  heading("Chat")
  let last = try await db.all<Line>(sql"select * from lines order by id desc limit 20")
  for line in last.reverse() { text(line.text) }
  raw(html"""
<div id="all"></div>
<form id="new">
  <input id="text" aria-label="Message" autocomplete="off">
  <button>Send</button>
</form>
<script>
  const line = new WebSocket(location.origin.replace("http", "ws") + "/chat")
  line.onmessage = (event) => {
    const p = document.createElement("p")
    p.textContent = event.data
    document.getElementById("all").append(p)
  }
  document.getElementById("new").onsubmit = (event) => {
    event.preventDefault()
    const box = document.getElementById("text")
    line.send(box.value)
    box.value = ""
  }
</script>
    """)
  form(to: "/logout") { button("Sign out", kind: "plain") }
}
```

- `allow user` also protects the socket. Without a login, nobody can connect.
- The name comes from the server, and not from the browser. So nobody can write with the name of somebody else.

Stop the program and delete the old `app.db` before you run this step. Then you start clean, and the lines without a name are gone. **This deletes the old
messages.**

## Try it yourself

- Show "Ali has left" to everybody, with `sendAll` in `close`.
- When the connection breaks, `line.onclose` runs in the browser. Show "Please load the page again" there.

## What you know now

| Word | It means |
|---|---|
| `socket "/chat" (message: string)` | an address where the line stays open |
| `open`, `message`, `close` | somebody comes, speaks, leaves |
| `send`, `sendAll` | to one person, to everybody |

More is in the guide: [Sockets](../guide/sockets.md).

**Next:** [An api for a phone app](13-mobile-api.md)
