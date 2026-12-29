# 41. Rooms, and messages for only one person

A chat where everybody reads everything is too loud. You build rooms for subjects, and messages between two people that nobody else can read.

Do [A chat](https://asaan.devatstack.com/tutorials/12-chat) first.

## Step 1: rooms

```js website file rooms.an
class User {
  id: int
  name: string
  secret passwordHash: string
}

table users of User {
  id: auto
  name: unique, max 40
}

class Line {
  id: int
  room: string
  name: string
  text: string
  at: time
}

table lines of Line {
  id: auto
  room: index, max 40
  name: max 40
  text: max 500
  at: now
}

const rooms = ["general", "football", "cooking"]

page "/login" () allow public {
  heading("Come in")
  text("A new name makes a new account")
  form(to: "/login") {
    input(label: "Name", name: "name", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Come in")
  }
}

api POST "/login" (name: string min 2 max 40, password: string min 8) fails allow public limit 20 per hour {
  let clean = name.trim()
  var user = try await db.one<User>((user) => user.name == clean)
  if user == null {
    let hash = try await auth.hash(password)
    user = try await db.insert<User>(name: clean, passwordHash: hash)
  } else {
    let right = try await auth.check(password, user.passwordHash, login: clean)
    if !right { fail PublicError("This name is taken, or the password is wrong") }
  }
  if user != null { try await auth.signIn(user, goTo: "/") }
}

socket "/chat" (message: string, room: string max 40) allow user {
  open {
    if !rooms.contains(room) { fail PublicError("There is no such room") }
    join(room)
  }
  message {
    let words = message.trim()
    if words == "" || words.length > 500 { return }
    try await db.insert<Line>(room: room, name: user.name, text: words)
    sendTo(room, "{user.name}: {words}")
  }
}

page "/" () allow user {
  heading("Hello {user.name}")
  for room in rooms { link(room, to: "/room/{room}") }
}

page "/room/{room}" (room: string max 40) allow user {
  if !rooms.contains(room) { fail PublicError("There is no such room") }
  let old = try await db.all<Line>((line) => line.room == room, sort: "-id", take: 50)
  state all = old.reverse().map((line) => "{line.name}: {line.text}")
  state words = ""
  let chat = connect("/chat", room: room, onMessage: (line) => all.add(line))

  link("All rooms", to: "/")
  heading(if rooms.contains(room) { room } else { "Only you two" })
  for line in all { text(line) }
  form(onSubmit: () => {
    chat.send(words)
    words = ""
  }) {
    input(label: "Message", bind: words)
    button("Send")
  }
}
```

```visit
POST /login name=Sara&password=seven green cups
303 /

GET /
200 text/html
Hello Sara
football

GET /room/football
200 text/html
Message

GET /room/secret
400 text/html
There is no such room
```

- The socket has a second input: `room`. The page gives it when it opens the line. `join(room)` puts the person into it, and `sendTo` reaches everybody who is in there.
- **Anybody can write any room into the address.** So look first, and then `join`.
- Each line is saved with its room. The page gets the last 50 from the database, and everything new from the line.

This login makes an account when the name is new. That is short, and good for a small group. For a real website, take [Complete accounts](https://asaan.devatstack.com/tutorials/35-complete-accounts).

## Step 2: only we two

A private talk needs nothing new. It is a room where only two people may go in:

```js website file rooms.an
class User {
  id: int
  name: string
  secret passwordHash: string
}

table users of User {
  id: auto
  name: unique, max 40
}

class Line {
  id: int
  room: string
  name: string
  text: string
  at: time
}

table lines of Line {
  id: auto
  room: index, max 40
  name: max 40
  text: max 500
  at: now
}

const rooms = ["general", "football", "cooking"]

page "/login" () allow public {
  heading("Come in")
  text("A new name makes a new account")
  form(to: "/login") {
    input(label: "Name", name: "name", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Come in")
  }
}

api POST "/login" (name: string min 2 max 40, password: string min 8) fails allow public limit 20 per hour {
  let clean = name.trim()
  var user = try await db.one<User>((user) => user.name == clean)
  if user == null {
    let hash = try await auth.hash(password)
    user = try await db.insert<User>(name: clean, passwordHash: hash)
  } else {
    let right = try await auth.check(password, user.passwordHash, login: clean)
    if !right { fail PublicError("This name is taken, or the password is wrong") }
  }
  if user != null { try await auth.signIn(user, goTo: "/") }
}

// The room of two people: the smaller number is always first, such as "two-3-7".
fn roomOfTwo(a: int, b: int): string {
  return "two-{math.min(a, b)}-{math.max(a, b)}"
}

// May this person be in this room?
fn mayEnter(room: string, id: int): bool {
  if rooms.contains(room) { return true }
  let parts = room.split("-")
  if parts.length != 3 || parts[0] != "two" { return false }
  let a = int.parse(parts[1]) catch 0
  let b = int.parse(parts[2]) catch 0
  return a != b && (a == id || b == id) && room == roomOfTwo(a, b)
}

test "mayEnter" {
  expect(mayEnter("general", 3))
  expect(mayEnter("two-3-7", 3))
  expect(!mayEnter("two-3-7", 5))
  expect(!mayEnter("two-7-3", 3))
}

socket "/chat" (message: string, room: string max 40) allow user {
  open {
    if !mayEnter(room, user.id) { fail PublicError("This room is not for you") }
    join(room)
  }
  message {
    let words = message.trim()
    if words == "" || words.length > 500 { return }
    try await db.insert<Line>(room: room, name: user.name, text: words)
    sendTo(room, "{user.name}: {words}")
  }
}

page "/" () allow user {
  heading("Hello {user.name}")
  for room in rooms { link(room, to: "/room/{room}") }
  let others = try await db.all<User>((one) => one.id != user.id, sort: "name", take: 100)
  if others.length > 0 { heading("Write to one person", level: 2) }
  for one in others { link(one.name, to: "/room/{roomOfTwo(user.id, one.id)}") }
}

page "/room/{room}" (room: string max 40) allow user {
  if !mayEnter(room, user.id) { fail PublicError("This room is not for you") }
  let old = try await db.all<Line>((line) => line.room == room, sort: "-id", take: 50)
  state all = old.reverse().map((line) => "{line.name}: {line.text}")
  state words = ""
  let chat = connect("/chat", room: room, onMessage: (line) => all.add(line))

  link("All rooms", to: "/")
  heading(if rooms.contains(room) { room } else { "Only you two" })
  for line in all { text(line) }
  form(onSubmit: () => {
    chat.send(words)
    words = ""
  }) {
    input(label: "Message", bind: words)
    button("Send")
  }
}
```

```visit
POST /login name=Sara&password=seven green cups
303 /

POST /login name=Omar&password=nine blue doors
303 /

POST /login name=Ali&password=four old trees
303 /

GET /room/two-1-3
200 text/html
Only you two

GET /room/two-1-2
400 text/html
This room is not for you
```

- `roomOfTwo` always writes the smaller number first. Without this rule, Sara would wait in `two-7-3`, and Ali in `two-3-7`.
- `mayEnter` is the lock. It has two doors: the page shows the old lines, and the socket brings the new ones. **Both must ask.** A lock on only one door is no lock.
- The test tries what a curious person would try: a room of two others, and the numbers the wrong way around.

## Step 3: who is here?

```js website file rooms.an
class User {
  id: int
  name: string
  secret passwordHash: string
}

table users of User {
  id: auto
  name: unique, max 40
}

class Line {
  id: int
  room: string
  name: string
  text: string
  at: time
}

table lines of Line {
  id: auto
  room: index, max 40
  name: max 40
  text: max 500
  at: now
}

const rooms = ["general", "football", "cooking"]

page "/login" () allow public {
  heading("Come in")
  text("A new name makes a new account")
  form(to: "/login") {
    input(label: "Name", name: "name", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Come in")
  }
}

api POST "/login" (name: string min 2 max 40, password: string min 8) fails allow public limit 20 per hour {
  let clean = name.trim()
  var user = try await db.one<User>((user) => user.name == clean)
  if user == null {
    let hash = try await auth.hash(password)
    user = try await db.insert<User>(name: clean, passwordHash: hash)
  } else {
    let right = try await auth.check(password, user.passwordHash, login: clean)
    if !right { fail PublicError("This name is taken, or the password is wrong") }
  }
  if user != null { try await auth.signIn(user, goTo: "/") }
}

// The room of two people: the smaller number is always first, such as "two-3-7".
fn roomOfTwo(a: int, b: int): string {
  return "two-{math.min(a, b)}-{math.max(a, b)}"
}

// May this person be in this room?
fn mayEnter(room: string, id: int): bool {
  if rooms.contains(room) { return true }
  let parts = room.split("-")
  if parts.length != 3 || parts[0] != "two" { return false }
  let a = int.parse(parts[1]) catch 0
  let b = int.parse(parts[2]) catch 0
  return a != b && (a == id || b == id) && room == roomOfTwo(a, b)
}

test "mayEnter" {
  expect(mayEnter("general", 3))
  expect(mayEnter("two-3-7", 3))
  expect(!mayEnter("two-3-7", 5))
  expect(!mayEnter("two-7-3", 3))
}

socket "/chat" (message: string, room: string max 40) allow user {
  open {
    if !mayEnter(room, user.id) { fail PublicError("This room is not for you") }
    join(room)
  }
  message {
    let words = message.trim()
    if words == "" || words.length > 500 { return }
    try await db.insert<Line>(room: room, name: user.name, text: words)
    sendTo(room, "{user.name}: {words}")
  }
}

server fn whoIsHere(): [int] allow user { return online() }

page "/" () allow user {
  load here = whoIsHere()
  heading("Hello {user.name}")
  for room in rooms { link(room, to: "/room/{room}") }
  let others = try await db.all<User>((one) => one.id != user.id, sort: "name", take: 100)
  if others.length > 0 { heading("Write to one person", level: 2) }
  for one in others {
    row {
      link(one.name, to: "/room/{roomOfTwo(user.id, one.id)}")
      if here.contains(one.id) { badge("here now", kind: "good") }
    }
  }
}

page "/room/{room}" (room: string max 40) allow user {
  if !mayEnter(room, user.id) { fail PublicError("This room is not for you") }
  let old = try await db.all<Line>((line) => line.room == room, sort: "-id", take: 50)
  state all = old.reverse().map((line) => "{line.name}: {line.text}")
  state words = ""
  let chat = connect("/chat", room: room, onMessage: (line) => all.add(line))

  link("All rooms", to: "/")
  heading(if rooms.contains(room) { room } else { "Only you two" })
  if !chat.isConnected { text("Connecting...") }
  for line in all { text(line) }
  form(onSubmit: () => {
    chat.send(words)
    words = ""
  }) {
    input(label: "Message", bind: words)
    button("Send")
  }
}
```

- `online()` gives the ids of everybody who has a line open. The question runs on the server, so it stands in a `server fn`.
- `chat.isConnected` tells the visitor when the line is down. What they write in this time waits, and goes out later.

## Before you put it online

The owner of the server can read all lines in the database. Say this to your visitors, or do not promise that it is secret.

## Common mistakes

| What you see | Why |
|---|---|
| a message never comes | the sender is in another room. Look at the name of the room on both sides |
| each message is there two times | you add it by yourself, and it also comes back from `sendTo` |

## Try it yourself

- Show how many people are in each room: `onlineCount("football")`.
- Let people make their own rooms, in a table.

## What you learned

Rooms, a private room with a lock on both doors, and who is online.

Next: [A live quiz](https://asaan.devatstack.com/tutorials/42-live-quiz).
