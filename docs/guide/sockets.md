# Sockets: talking both ways

With a normal `api`, the browser asks and the server answers. With a **socket**, the line stays open, and both can speak at any time. You need this for a chat, live
prices or a small game.

```js website
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

socket "/chat" (message: string, room: string max 50) allow user {
  open { join(room) }
  message { sendTo(room, "{user.name}: {message}") }
}

page "/chat" () allow user {
  state all: [string] = []
  state text = ""
  let chat = connect("/chat", room: "sales", onMessage: (line) => all.add(line))

  heading("Chat")
  for line in all { p(line) }
  input("Message", bind: text)
  button("Send", onClick: () => chat.send(text))
}

page "/login" () allow public { heading("Sign in") }
```

The first input of a socket is always the message. All others, here `room`, come once from the address when the line opens. They are checked like the inputs of an
`api`. When one is wrong, the line does not open.

| Part | When it runs |
|---|---|
| `open { }` | somebody connects |
| `message { }` | a message comes in |
| `close { }` | the line is closed |

`allow` works as in an `api`: `allow public`, `allow user`, `allow role("admin")` or `allow token`.

## Who gets a message

| Write | Sends to |
|---|---|
| `send(text)` | this visitor |
| `sendAll(text)` | everybody who is connected to this socket |
| `sendTo("sales", text)` | everybody in this room |
| `sendToOthers("sales", text)` | everybody in this room, but not this visitor |
| `sendToUser(5, text)` | this user, on all phones and computers |

| Write | Does |
|---|---|
| `join("sales")`, `leave("sales")` | goes into a room, or out of it. One line can be in 100 rooms. When it closes, it leaves all of them |
| `online("sales")` | the ids of the users in this room. A user with two open pages is there once |
| `onlineCount("sales")` | how many. With `allow public`, it counts open lines |
| `isOnline(5)` | is this user connected? |
| `closeUser(5)` | ends all lines of this user |

Without a name, `online()` and `onlineCount()` are about everybody of this socket. To get the names of the people: `db.all<User>(in: online("sales"))`.

**A visitor can write any room in the address.** So look before `join` if they may be there:

```js check
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
  team: string = ""
}
table users of User {
  id: auto
  email: unique, max 255
}

socket "/team" (message: string, team: string max 50) allow user {
  open {
    if user.team != team { fail PublicError("This is not your team") }
    join(team)
  }
  message { sendTo(team, message) }
}
```

## From an `api` or a job

`sendTo`, `sendToUser`, `online`, `onlineCount`, `isOnline` and `closeUser` also work outside the socket. So an `api` can tell a user at once that something happened.
With more than one socket in your program, say which one:

```js check
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
  role: string = "user"
}
table users of User {
  id: auto
  email: unique, max 255
}
socket "/chat" (message: string) allow user { message { sendAll(message) } }
socket "/news" (message: string) allow user { message { send("Thank you") } }

api POST "/orders/{id}/ready" (id: int, buyer: int) allow role("admin") {
  sendToUser(buyer, "Order {id} is ready", socket: "/news")
}
```

## In the page: `connect`

`let chat = connect("/chat", room: "sales", onMessage: ...)` opens the line. It stands directly in the page, above the first part. The names after the address are the inputs
of the socket, and the compiler checks them. When such a value is a `state` and changes, the page connects to the new room.

| Write | Does |
|---|---|
| `chat.send("Hello")` | sends. Before it is connected, up to 100 messages wait |
| `chat.isConnected` | is the line open now? The page follows it |
| `chat.close()` | ends it |
| `onMessage: (text) => ...` | runs for each message |
| `onMissed: () => ...` | runs when messages were lost, so load the page again or empty the list |
| `onClose: (why) => ...` | runs when the server does not want this line any more |

**When the line breaks**, for example because a phone changes its network, the page connects again by itself. It waits longer each time, up to 30 seconds. Then it gets
the messages of its rooms that it missed. The server keeps the last 200 messages of a room for two minutes. When that is not enough, `onMissed` runs.

`open` runs again too, so the rights are checked again. Use `reconnected()` for what should happen only the first time:

```js check
class Note {
  id: int
  text: string
}
table notes of Note { id: auto }

socket "/notes" (message: string max 500) allow public {
  open {
    if !reconnected() {
      let old = try await db.all<Note>((n) => true, sort: "-id", take: 20)
      for n in old { send(n.text) }
    }
  }
  message {
    try await db.insert<Note>(text: message)
    sendAll(message)
  }
}
```

## Objects, and only the newest value

A message can also be an object of a class, an enum or a list. It goes as JSON, and it is checked before your code runs. In `onMessage`, write the type:

```js website
class Price {
  name: string
  price: decimal
}

socket "/prices" (message: Price) allow public {
  open { join("all") }
  message { sendTo("all", message, latest: message.name) }
}

page "/" () allow public {
  state gold: decimal = 0
  let line = connect("/prices", onMessage: (p: Price) => gold = p.price)

  heading("Gold {gold}")
  button("Up", onClick: () => line.send(Price("gold", gold + 1.5)))
}
```

`latest: "gold"` is for prices, places on a map and the like, where an old value has no use. When a visitor is slow, a new value then takes the place of the old one that
still waits. Messages without `latest` all arrive, and in the same order for everybody in the room.

With `message: bytes`, a socket takes bytes. That is for your own programs and devices. A page cannot send bytes.

## Without `connect`

Other programs, and pages with your own JavaScript, use the normal `WebSocket`. They get the plain messages:

```html
<script>
  const line = new WebSocket(location.origin.replace("http", "ws") + "/chat?room=sales")
  line.onmessage = (event) => { console.log(event.data) }
</script>
```

To show a message on the page, use `textContent` and never `innerHTML`. Then nobody can send code to the others.

## Good to know

- Messages are not kept for long. Save them in the [database](database.md) when people should see old ones.
- A message that breaks a rule of the socket, such as `message: string max 500`, ends the connection. To answer kindly instead, leave out the rule and use `if`.
- One visitor can send 50 messages in a second, each up to 64 KB, and one address can have 50 open lines. A school or office can need more. See [the settings](settings.md#many-visitors).
- Everything here also works with [all cores](settings.md#all-cores).
- After a new start of the program, everybody connects again, and `onMissed` runs.
- **What it is not for:** fast shooting games, because they need UDP, and that does not work in a page. Rooms also do not reach over more than one server. In a game, let the
  server decide and never the browser, because anybody can change what a browser sends.
- Do you only send from the server to the browser? Then [live messages](server.md#live-messages) are simpler.

**Step by step:** [A chat](../tutorials/12-chat.md)
