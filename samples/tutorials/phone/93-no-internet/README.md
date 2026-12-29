# 93. No internet: save now, send later

A phone loses its connection all the time: in a lift, in a village, on the train. A good app never says "try again later". It keeps what you wrote, and sends it when it can.

Do [An app with its own server](https://asaan.devatstack.com/tutorials/27-app-backend) first.

## The idea

1. Save it on the phone. This always works.
2. Try to send it.
3. When that fails, it waits. Try again later.

## Step 1: save first

```js file reports.an
app.zone("+05:00") // the clock of Pakistan
app.server("https://myserver.com")

// ---------- On the server ----------

class Report {
  id: int
  key: string // made by the phone. The same report never comes in twice
  text: string
  at: time // when the person wrote it
}

table reports of Report {
  id: auto
  key: unique, max 50
  text: max 500
}

server fn sendReport(key: string, text: string, at: time) fails allow public {
  if text.trim() == "" || text.length > 500 || key.length > 50 { fail PublicError("Write 1 to 500 letters") }
  if try await db.exists<Report>((one) => one.key == key) { return } // it came in before
  await db.insert<Report>(key: key, text: text.trim(), at: at) catch err {
    if err.kind != "duplicate" { fail err.message }
  }
}

page "/" () allow public {
  heading("Reports")
  for one in try await db.all<Report>(sort: "-at", take: 100) { text("{one.at.format("d MMM HH:mm")}: {one.text}") }
}

// ---------- On the phone ----------

class Waiting {
  id: int
  key: string
  text: string
  at: time
  sent: bool = false
}

table waiting of Waiting on phone { id: auto }

async fn mine(): [Waiting] fails { return try await db.all<Waiting>(sort: "-id", take: 50) }

// Sends everything that waits, the oldest first.
async fn sendAll() fails {
  for one in try await db.all<Waiting>((one) => one.sent == false, sort: "id") {
    try await sendReport(one.key, one.text, one.at)
    try await db.update<Waiting>(one.id, sent: true)
  }
}

screen Main() {
  state list = try await mine()
  state words = ""
  state busy = false
  computed open = list.count((one) => !one.sent)

  async fn send() {
    if busy { return }
    busy = true
    await sendAll() catch err { log.info(err.message) }
    list = await mine() catch list
    busy = false
  }

  title("Reports")
  textarea(label: "What did you see?", rows: 3, bind: words)
  button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
    try await db.insert<Waiting>(key: random.uuid(), text: words.trim(), at: time.now)
    words = ""
    list = try await mine()
    await send()
  })
  if open > 0 {
    row {
      text("{open} wait for the internet")
      button("Send now", disabled: busy, onClick: send)
    }
  }
  for one in list { item(one.text, text: if one.sent { "Sent" } else { "Waits" }, icon: if one.sent { "check" } else { "clock" }) }
}
```

- The report is in the table on the phone **before** anything is sent. When the app is closed in this moment, nothing is lost.
- `sendAll` begins with the oldest. When one cannot be sent, the others wait too, so they arrive in the right order.
- `at` is the time when it was written, and not when it arrived.

**The key is the most important part.** Think of this: the report arrives, and then the connection breaks before the answer is back. The phone thinks that it failed, and sends it again. Now there are two. So the phone gives each report a key, with `random.uuid()`. The server looks: this key was here already? Then all is well, and it does nothing.

## Step 2: try again by itself

```js file reports.an
app.zone("+05:00") // the clock of Pakistan
app.server("https://myserver.com")

// ---------- On the server ----------

class Report {
  id: int
  key: string // made by the phone. The same report never comes in twice
  text: string
  at: time // when the person wrote it
}

table reports of Report {
  id: auto
  key: unique, max 50
  text: max 500
}

server fn sendReport(key: string, text: string, at: time) fails allow public {
  if text.trim() == "" || text.length > 500 || key.length > 50 { fail PublicError("Write 1 to 500 letters") }
  if try await db.exists<Report>((one) => one.key == key) { return } // it came in before
  await db.insert<Report>(key: key, text: text.trim(), at: at) catch err {
    if err.kind != "duplicate" { fail err.message }
  }
}

page "/" () allow public {
  heading("Reports")
  for one in try await db.all<Report>(sort: "-at", take: 100) { text("{one.at.format("d MMM HH:mm")}: {one.text}") }
}

// ---------- On the phone ----------

class Waiting {
  id: int
  key: string
  text: string
  at: time
  sent: bool = false
}

table waiting of Waiting on phone { id: auto }

async fn mine(): [Waiting] fails { return try await db.all<Waiting>(sort: "-id", take: 50) }

// Sends everything that waits, the oldest first.
async fn sendAll() fails {
  for one in try await db.all<Waiting>((one) => one.sent == false, sort: "id") {
    try await sendReport(one.key, one.text, one.at)
    try await db.update<Waiting>(one.id, sent: true)
  }
}

screen Main() {
  state list = try await mine()
  state words = ""
  state busy = false
  computed open = list.count((one) => !one.sent)

  async fn send() {
    if busy { return }
    busy = true
    await sendAll() catch err { log.info(err.message) }
    list = await mine() catch list
    busy = false
  }

  timer 15000 { if open > 0 { await send() } }

  title("Reports")
  textarea(label: "What did you see?", rows: 3, bind: words)
  button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
    try await db.insert<Waiting>(key: random.uuid(), text: words.trim(), at: time.now)
    words = ""
    list = try await mine()
    await send()
  })
  if open > 0 {
    row {
      text("{open} wait for the internet")
      button("Send now", disabled: busy, onClick: send)
    }
  }
  for one in list { item(one.text, text: if one.sent { "Sent" } else { "Waits" }, icon: if one.sent { "check" } else { "clock" }) }
}
```

- Every 15 seconds, but only when something waits.
- `busy` stops two rounds at the same time.
- It works while the app is open. When it is closed, it goes on the next time that somebody opens it.

To try it, press Ctrl+C where the server runs. Or put a real phone into flight mode.

## Step 3: when the server says no

```js file reports.an
app.zone("+05:00") // the clock of Pakistan
app.server("https://myserver.com")

// ---------- On the server ----------

class Report {
  id: int
  key: string // made by the phone. The same report never comes in twice
  text: string
  at: time // when the person wrote it
}

table reports of Report {
  id: auto
  key: unique, max 50
  text: max 500
}

server fn sendReport(key: string, text: string, at: time) fails allow public {
  if text.trim() == "" || text.length > 500 || key.length > 50 { fail PublicError("Write 1 to 500 letters") }
  if try await db.exists<Report>((one) => one.key == key) { return } // it came in before
  await db.insert<Report>(key: key, text: text.trim(), at: at) catch err {
    if err.kind != "duplicate" { fail err.message }
  }
}

page "/" () allow public {
  heading("Reports")
  for one in try await db.all<Report>(sort: "-at", take: 100) { text("{one.at.format("d MMM HH:mm")}: {one.text}") }
}

// ---------- On the phone ----------

class Waiting {
  id: int
  key: string
  text: string
  at: time
  sent: bool = false
  problem: string = ""
}

table waiting of Waiting on phone { id: auto }

async fn mine(): [Waiting] fails { return try await db.all<Waiting>(sort: "-id", take: 50) }

// Sends everything that waits, the oldest first.
async fn sendAll() fails {
  for one in try await db.all<Waiting>((one) => one.sent == false && one.problem == "", sort: "id") {
    var problem = ""
    await sendReport(one.key, one.text, one.at) catch err {
      if err.kind == "network" || err.kind == "server" { return } // later again
      problem = err.message // the server does not want it. Later is no help
    }
    if problem != "" {
      try await db.update<Waiting>(one.id, problem: problem)
      continue
    }
    try await db.update<Waiting>(one.id, sent: true)
  }
}

screen Main() {
  state list = try await mine()
  state words = ""
  state busy = false
  computed open = list.count((one) => !one.sent)

  async fn send() {
    if busy { return }
    busy = true
    await sendAll() catch err { log.info(err.message) }
    list = await mine() catch list
    busy = false
  }

  timer 15000 { if open > 0 { await send() } }

  title("Reports")
  textarea(label: "What did you see?", rows: 3, bind: words)
  button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
    try await db.insert<Waiting>(key: random.uuid(), text: words.trim(), at: time.now)
    words = ""
    list = try await mine()
    await send()
  })
  if open > 0 {
    row {
      text("{open} wait for the internet")
      button("Send now", disabled: busy, onClick: send)
    }
  }
  for one in list {
    item(one.text, text: if one.sent { "Sent" } else if one.problem != "" { one.problem } else { "Waits" }, icon: if one.sent { "check" } else if one.problem != "" { "warning" } else { "clock" })
  }
}
```

There are two kinds of "it did not work":

| `err.kind` | It means | So |
|---|---|---|
| `"network"`, `"server"` | not now | keep it, and try again |
| the others | the server does not want this report | tell the person. Trying again does not help |

Without this difference, one bad report would stop all others behind it for ever.

## Common mistakes

| What you see | Why |
|---|---|
| things arrive two times | there is no key, or a new one for each try |
| "Sent" is shown, but nothing arrived | `sent: true` was written before the answer came |

## Try it yourself

- Let people change a report while it waits.
- Send photos too, as in [A photo diary](https://asaan.devatstack.com/tutorials/28-photo-diary).

## What you learned

Saving first, a key against doubles, trying again, and two kinds of "no".

Next: [Tests, and messages from your users](https://asaan.devatstack.com/tutorials/94-tests-and-messages).
