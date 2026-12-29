# 72. A chat for the office

Two windows on two computers cannot see each other. They need a place in the middle: a server. You write both, and then you can talk.

Do [The weather in a window](https://asaan.devatstack.com/tutorials/71-weather-window) first, and [an api](https://asaan.devatstack.com/tutorials/13-mobile-api).

## Step 1: the server

```js website file server.an
app.zone("+05:00") // the clock of Pakistan

class Line {
  id: int
  name: string
  text: string
  at: time
}

table lines of Line {
  id: auto
  name: max 40
  text: max 500
  at: now
}

// Is this the secret word of our office?
fn mayEnter(word: string): bool { return word != "" && word == env("CHAT_WORD") }

api POST "/read" (word: string, after: int): [Line] fails allow public {
  if !mayEnter(word) { fail PublicError("Wrong word") }
  if after == 0 { return (try await db.all<Line>(sort: "-id", take: 50)).reverse() }
  return try await db.all<Line>(sort: "id", after: after, take: 200)
}

api POST "/write" (word: string, name: string min 1 max 40, text: string min 1 max 500) fails allow public limit 60 per minute {
  if !mayEnter(word) { fail PublicError("Wrong word") }
  try await db.insert<Line>(name: name, text: text)
}
```

Next to it, the file `.env` has the secret word:

```text file .env
CHAT_WORD=green
```

```visit
POST /read word=wrong&after=0
400 text/html
```

- `/write` puts a line into the table, and `/read` gives lines.
- `after` is the trick: the window says which line it has last, and gets only newer ones. So asking often costs nearly nothing.
- Both look at the secret word **on the server**. A check only in the window helps nothing, because somebody can write their own program.
- `limit 60 per minute` stops somebody who wants to fill your disk.

## Step 2: the window

```js file chat.an
app.zone("+05:00") // the clock of Pakistan

class Line {
  id: int
  name: string
  text: string
  at: time
}

// What we send
class Read {
  word: string
  after: int
}
class Write {
  word: string
  name: string
  text: string
}
// What comes back when the server says no
class Problem { error: string }

fn server(): string { return env("CHAT_SERVER") ?? "http://localhost:8080" }

async fn read(word: string, after: int): [Line] fails {
  let reply = try await http.post("{server()}/read", Read(word, after), timeoutMs: 5000)
  if reply.status != 200 { fail (try reply.json<Problem>()).error }
  return try reply.json<[Line]>()
}

async fn write(word: string, name: string, text: string) fails {
  let reply = try await http.post("{server()}/write", Write(word, name, text), timeoutMs: 5000)
  if reply.status >= 400 { fail (try reply.json<Problem>()).error }
}

window Main() {
  state name = ""
  state word = ""
  state problem = ""

  title("Chat")
  size(340, 240)
  input(label: "Your name", bind: name)
  input(label: "Secret word", type: "password", bind: word)
  if problem != "" { text(problem, color: "#b42318") }
  button("Come in", kind: "main", disabled: name.trim() == "" || word == "", onClick: async () => {
    let first = await read(word, 0) catch err {
      problem = err.message
      return
    }
    Room(name.trim(), word, first).open()
    close()
  })
}

window Room(name: string, word: string, first: [Line]) {
  state lines = first
  state words = ""
  state online = true
  state busy = false

  async fn look() {
    if busy { return }
    busy = true
    let new = await read(word, lines.get(lines.length - 1)?.id ?? 0) catch err {
      online = false
      busy = false
      return
    }
    online = true
    busy = false
    // The timer and a click can bring the same line. Take each one once.
    lines = [...lines, ...new.filter((one) => !lines.any((old) => old.id == one.id))]
  }
  async fn send() fails {
    let text = words.trim()
    if text == "" { return }
    try await write(word, name, text)
    words = ""
    await look()
  }

  timer 2000 { await look() }

  title("Chat: {name}")
  size(460, 480)
  if !online { text("No connection. I try again", color: "#b42318") }
  list(lines.slice(-200).reverse(), row: (one) => "{one.at.format("HH:mm")}  {one.name}: {one.text}", label: "The newest is at the top")
  row {
    input(label: "Message", bind: words)
    button("Send", kind: "main", disabled: words.trim() == "", onClick: send)
  }
}
```

Start the server in one terminal, and the window in another. Start the window two times, with two names:

```powershell
asaan run server.an
asaan run chat.an
```

- Every two seconds, `look` asks for new lines.
- **Without a connection, nothing breaks.** The window says it, and tries again.
- After "Send", the timer and the click can both bring the same line. So we take each `id` only once.
- `lines.slice(-200)` shows the last 200. A list that only grows makes a window slow.

## In the real office

Start the server on one computer that is always on. On the others, a file `.env` next to `chat.exe` says where it is, with the name of that computer:

```text
CHAT_SERVER=http://office-pc:8080
```

Do this only in your own network, because `http` can be read on the way. For the internet you need `https`, as in [Going online](https://asaan.devatstack.com/tutorials/8-online), and a real [login](https://asaan.devatstack.com/tutorials/9-logins) for each person.

## Common mistakes

| What you see | Why |
|---|---|
| "No connection" on another computer | the Firewall of Windows asks when the server starts. Allow it for private networks |
| "Wrong word" everywhere | `.env` must be in the folder where you start the server |

## Try it yourself

- Add rooms: a field `room` in the table, and in both apis.
- Ask only every ten seconds when nothing new came for a while.

## What you learned

A server and a window together, asking only for what is new, a secret word, and working without a connection.

Next: [One set of rules for app and website](https://asaan.devatstack.com/tutorials/73-shared-rules).
