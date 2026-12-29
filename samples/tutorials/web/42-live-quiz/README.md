# 42. A live quiz for a whole room

You press "Next question", and it appears on the phones of all players. They answer, you close it, and everybody sees who was right. You learn a pattern that is good for many things: the line only rings a bell.

Do [Rooms](https://asaan.devatstack.com/tutorials/41-rooms) first.

## The idea

You could send the whole question over the line. But who comes later, or loses the line for a moment, would have missed it. So:

1. The truth is in the database: which question is it now?
2. When it changes, the line says only "look".
3. Each page then asks the server: "What is there now?"

A page that comes late asks the same question, and is right at once.

## Step 1: the game

The person who leads the game needs a secret address. Write the key into a file `.env`:

```text file .env
HOST_KEY=made-up-key
```

```js website file quiz.an
class Question {
  text: string
  answers: [string]
  right: int
}

fn questions(): [Question] {
  return [
    Question("Which one is a planet?", ["Moon", "Mars", "Sun"], 1),
    Question("How much is 7 x 8?", ["54", "56", "63"], 1),
    Question("Where are the pyramids?", ["Egypt", "Peru", "Spain"], 0)
  ]
}

// There is only one row: the game that runs now.
class Game {
  id: int
  now: int // the question, from 0. -1: not started
  open: bool // may people answer?
}

table games of Game { id: auto }

class Answer {
  id: int
  player: string
  question: int
  choice: int
}

table answers of Answer {
  id: auto
  player: max 40
  unique (player, question)
}

async fn game(): Game fails {
  return try await db.one<Game>((one) => true) ?? try await db.insert<Game>(now: -1, open: false)
}

// What a player may see. The right answer is only in it when the question is closed.
class Shown {
  number: int
  text: string
  answers: [string]
  open: bool
  right: int
}

async fn shown(): Shown fails {
  let now = try await game()
  let question = questions().get(now.now)
  if question == null { return Shown(now.now, if now.now < 0 { "We begin soon" } else { "The end" }, [], false, -1) }
  return Shown(now.now, question.text, question.answers, now.open, if now.open { -1 } else { question.right })
}

server fn look(): Shown fails allow public { return try await shown() }

server fn answer(player: string, question: int, choice: int) fails allow public {
  if player.trim() == "" || player.length > 40 { fail PublicError("Please write a name of up to 40 letters") }
  let now = try await game()
  if !now.open || now.now != question { fail PublicError("Too late") }
  await db.insert<Answer>(player: player.trim(), question: question, choice: choice) catch err {
    if err.kind == "duplicate" { fail PublicError("You have answered already") }
    fail err.message
  }
}

// The line only says "look again". It carries no secret.
socket "/bell" (message: string) allow public {
  open { join("all") }
  message { }
}

page "/" () allow public {
  load now = shown()
  state player = ""
  state ready = false
  state note = ""
  state mine = -1
  let bell = connect("/bell", onMessage: async (word) => {
    let next = await look() catch null
    if next == null { return }
    if next.number != now.number {
      mine = -1
      note = ""
    }
    now = next
  })

  async fn choose(i: int) {
    note = "Sent"
    mine = i
    await answer(player, now.number, i) catch err { note = err.message }
  }

  heading("Quiz")
  if !bell.isConnected { text("Connecting...") }
  if !ready {
    input(label: "Your name", bind: player)
    button("I am in", disabled: player.trim() == "", onClick: () => ready = true)
  } else {
    heading(now.text, level: 2)
    for i, text in now.answers {
      row {
        button(text, disabled: !now.open || mine >= 0, onClick: () => choose(i))
        if now.right == i { badge("right", kind: "good") }
        if mine == i { badge("yours") }
      }
    }
    if note != "" { text(note) }
  }
}

// ---------- The person who leads the game ----------

fn isHost(key: string): bool { return key != "" && key == env("HOST_KEY") }

page "/host/{key}" (key: string) allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  let question = questions().get(now.now)
  heading(question?.text ?? "No question")
  if now.open { form(to: "/host/{key}/close") { button("Close, and show the answer") } }
  else if now.now < questions().length { form(to: "/host/{key}/next") { button("Next question") } }
}

api POST "/host/{key}/next" (key: string) fails allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  try await db.update<Game>(now.id, now: now.now + 1, open: now.now + 1 < questions().length)
  sendTo("all", "look")
  goTo("/host/{key}")
}

api POST "/host/{key}/close" (key: string) fails allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  try await db.update<Game>(now.id, open: false)
  sendTo("all", "look")
  goTo("/host/{key}")
}
```

```visit
GET /
200 text/html
Quiz

GET /host/wrong
404 text/html
Not found

POST /host/made-up-key/next
303 /host/made-up-key

GET /host/made-up-key
200 text/html
Which one is a planet?
```

Open http://localhost:8080 on some phones, and http://localhost:8080/host/made-up-key on your computer.

- `shown` decides what a player gets. While the question is open, `right` is -1. **What the browser gets, a player can read**, also when the page does not show it. So the answer must not even be sent.
- `unique (player, question)` lets each player answer only once. The database is sure, also when somebody taps very fast.
- `answer` looks again if the question is still open. A gray button in the browser is only kind. The server is the judge.
- The socket has an empty `message`. Players can say nothing over the line, and so they cannot ring the bell.

## Step 2: how did the others answer?

```js website file quiz.an
class Question {
  text: string
  answers: [string]
  right: int
}

fn questions(): [Question] {
  return [
    Question("Which one is a planet?", ["Moon", "Mars", "Sun"], 1),
    Question("How much is 7 x 8?", ["54", "56", "63"], 1),
    Question("Where are the pyramids?", ["Egypt", "Peru", "Spain"], 0)
  ]
}

// There is only one row: the game that runs now.
class Game {
  id: int
  now: int // the question, from 0. -1: not started
  open: bool // may people answer?
}

table games of Game { id: auto }

class Answer {
  id: int
  player: string
  question: int
  choice: int
}

table answers of Answer {
  id: auto
  player: max 40
  unique (player, question)
}

async fn game(): Game fails {
  return try await db.one<Game>((one) => true) ?? try await db.insert<Game>(now: -1, open: false)
}

// What a player may see. The right answer is only in it when the question is closed.
class Shown {
  number: int
  text: string
  answers: [string]
  open: bool
  right: int
  counts: [int]
}

async fn shown(): Shown fails {
  let now = try await game()
  let question = questions().get(now.now)
  if question == null { return Shown(now.now, if now.now < 0 { "We begin soon" } else { "The end" }, [], false, -1, []) }
  var given: [Answer] = []
  if !now.open { given = try await db.all<Answer>((one) => one.question == now.now) }
  var counts: [int] = []
  for i, _ in question.answers { counts.add(given.count((one) => one.choice == i)) }
  return Shown(now.now, question.text, question.answers, now.open, if now.open { -1 } else { question.right }, counts)
}

server fn look(): Shown fails allow public { return try await shown() }

server fn answer(player: string, question: int, choice: int) fails allow public {
  if player.trim() == "" || player.length > 40 { fail PublicError("Please write a name of up to 40 letters") }
  let now = try await game()
  if !now.open || now.now != question { fail PublicError("Too late") }
  await db.insert<Answer>(player: player.trim(), question: question, choice: choice) catch err {
    if err.kind == "duplicate" { fail PublicError("You have answered already") }
    fail err.message
  }
}

// The line only says "look again". It carries no secret.
socket "/bell" (message: string) allow public {
  open { join("all") }
  message { }
}

page "/" () allow public {
  load now = shown()
  state player = ""
  state ready = false
  state note = ""
  state mine = -1
  let bell = connect("/bell", onMessage: async (word) => {
    let next = await look() catch null
    if next == null { return }
    if next.number != now.number {
      mine = -1
      note = ""
    }
    now = next
  })

  async fn choose(i: int) {
    note = "Sent"
    mine = i
    await answer(player, now.number, i) catch err { note = err.message }
  }

  heading("Quiz")
  if !bell.isConnected { text("Connecting...") }
  if !ready {
    input(label: "Your name", bind: player)
    button("I am in", disabled: player.trim() == "", onClick: () => ready = true)
  } else {
    heading(now.text, level: 2)
    for i, text in now.answers {
      row {
        button(text, disabled: !now.open || mine >= 0, onClick: () => choose(i))
        if now.right == i { badge("right", kind: "good") }
        if mine == i { badge("yours") }
        if !now.open { text("{now.counts.get(i) ?? 0} people") }
      }
    }
    if note != "" { text(note) }
  }
}

// ---------- The person who leads the game ----------

fn isHost(key: string): bool { return key != "" && key == env("HOST_KEY") }

page "/host/{key}" (key: string) allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  let question = questions().get(now.now)
  heading(question?.text ?? "No question")
  if now.open { form(to: "/host/{key}/close") { button("Close, and show the answer") } }
  else if now.now < questions().length { form(to: "/host/{key}/next") { button("Next question") } }
}

api POST "/host/{key}/next" (key: string) fails allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  try await db.update<Game>(now.id, now: now.now + 1, open: now.now + 1 < questions().length)
  sendTo("all", "look")
  goTo("/host/{key}")
}

api POST "/host/{key}/close" (key: string) fails allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  try await db.update<Game>(now.id, open: false)
  sendTo("all", "look")
  goTo("/host/{key}")
}
```

`counts` has one number for each answer. It stays empty while the question is open, for the same reason as above.

## Step 3: the winners

```js website file quiz.an
class Question {
  text: string
  answers: [string]
  right: int
}

fn questions(): [Question] {
  return [
    Question("Which one is a planet?", ["Moon", "Mars", "Sun"], 1),
    Question("How much is 7 x 8?", ["54", "56", "63"], 1),
    Question("Where are the pyramids?", ["Egypt", "Peru", "Spain"], 0)
  ]
}

// There is only one row: the game that runs now.
class Game {
  id: int
  now: int // the question, from 0. -1: not started
  open: bool // may people answer?
}

table games of Game { id: auto }

class Answer {
  id: int
  player: string
  question: int
  choice: int
}

table answers of Answer {
  id: auto
  player: max 40
  unique (player, question)
}

async fn game(): Game fails {
  return try await db.one<Game>((one) => true) ?? try await db.insert<Game>(now: -1, open: false)
}

// What a player may see. The right answer is only in it when the question is closed.
class Shown {
  number: int
  text: string
  answers: [string]
  open: bool
  right: int
  counts: [int]
}

async fn shown(): Shown fails {
  let now = try await game()
  let question = questions().get(now.now)
  if question == null { return Shown(now.now, if now.now < 0 { "We begin soon" } else { "The end" }, [], false, -1, []) }
  var given: [Answer] = []
  if !now.open { given = try await db.all<Answer>((one) => one.question == now.now) }
  var counts: [int] = []
  for i, _ in question.answers { counts.add(given.count((one) => one.choice == i)) }
  return Shown(now.now, question.text, question.answers, now.open, if now.open { -1 } else { question.right }, counts)
}

server fn look(): Shown fails allow public { return try await shown() }

server fn answer(player: string, question: int, choice: int) fails allow public {
  if player.trim() == "" || player.length > 40 { fail PublicError("Please write a name of up to 40 letters") }
  let now = try await game()
  if !now.open || now.now != question { fail PublicError("Too late") }
  await db.insert<Answer>(player: player.trim(), question: question, choice: choice) catch err {
    if err.kind == "duplicate" { fail PublicError("You have answered already") }
    fail err.message
  }
}

// The line only says "look again". It carries no secret.
socket "/bell" (message: string) allow public {
  open { join("all") }
  message { }
}

page "/" () allow public {
  load now = shown()
  state player = ""
  state ready = false
  state note = ""
  state mine = -1
  let bell = connect("/bell", onMessage: async (word) => {
    let next = await look() catch null
    if next == null { return }
    if next.number != now.number {
      mine = -1
      note = ""
    }
    now = next
  })

  async fn choose(i: int) {
    note = "Sent"
    mine = i
    await answer(player, now.number, i) catch err { note = err.message }
  }

  heading("Quiz")
  if !bell.isConnected { text("Connecting...") }
  if !ready {
    input(label: "Your name", bind: player)
    button("I am in", disabled: player.trim() == "", onClick: () => ready = true)
  } else {
    heading(now.text, level: 2)
    for i, text in now.answers {
      row {
        button(text, disabled: !now.open || mine >= 0, onClick: () => choose(i))
        if now.right == i { badge("right", kind: "good") }
        if mine == i { badge("yours") }
        if !now.open { text("{now.counts.get(i) ?? 0} people") }
      }
    }
    if note != "" { text(note) }
  }
}

// ---------- The person who leads the game ----------

fn isHost(key: string): bool { return key != "" && key == env("HOST_KEY") }

page "/host/{key}" (key: string) allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  let question = questions().get(now.now)
  heading(question?.text ?? "No question")
  if now.open { form(to: "/host/{key}/close") { button("Close, and show the answer") } }
  else if now.now < questions().length { form(to: "/host/{key}/next") { button("Next question") } }
  heading("The best", level: 2)
  let all = try await db.all<Answer>()
  let names = all.map((one) => one.player).unique()
  let points = names.map((name) => Points(name, all.count((one) => one.player == name && questions().get(one.question)?.right == one.choice)))
  table(["Name", "Points"], points.sort((one) => -one.points).slice(0, 10).map((one) => [one.name, "{one.points}"]))
  form(to: "/host/{key}/again") { button("Start from the beginning", kind: "danger") }
}

api POST "/host/{key}/next" (key: string) fails allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  try await db.update<Game>(now.id, now: now.now + 1, open: now.now + 1 < questions().length)
  sendTo("all", "look")
  goTo("/host/{key}")
}

api POST "/host/{key}/close" (key: string) fails allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  try await db.update<Game>(now.id, open: false)
  sendTo("all", "look")
  goTo("/host/{key}")
}

class Points {
  name: string
  points: int
}

api POST "/host/{key}/again" (key: string) fails allow public {
  if !isHost(key) {
    status(404)
    fail PublicError("Not found")
  }
  let now = try await game()
  try await db.delete<Answer>((one) => one.id > 0)
  try await db.update<Game>(now.id, now: -1, open: false)
  sendTo("all", "look")
  goTo("/host/{key}")
}
```

Points are not saved. They are worked out from the answers. So they can never be wrong, and when you correct a question, all points are right again.

## Before you put it online

- The key is in the address, and the browser remembers it. Do not show it on the wall. For something important, use a [login](https://asaan.devatstack.com/tutorials/35-complete-accounts).
- A name is not a proof. Two people can take the same name, and only the first answer counts.

## Common mistakes

| What you see | Why |
|---|---|
| "Not found" for the host | `HOST_KEY` is not in `.env`, or the key in the address is another one |
| a player sees nothing new | the line is down. The page says "Connecting...", and looks again by itself |

## Try it yourself

- Close each question by itself after 20 seconds, with a [job](https://asaan.devatstack.com/tutorials/14-jobs-and-webhooks).
- Give more points to the fastest player.

## What you learned

The bell pattern, never sending secrets to the browser, one answer for each person, and results that are worked out.

Next: [A bill by email](https://asaan.devatstack.com/tutorials/43-bill-by-email).
