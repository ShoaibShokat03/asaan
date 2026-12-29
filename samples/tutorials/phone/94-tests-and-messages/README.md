# 94. Tests, mistakes, and messages from your users

On your own phone, everything works. Then 100 people use your app, and write things that you never thought of. You learn to find mistakes before them, and to hear about the others.

Do [An app with its own server](https://asaan.devatstack.com/tutorials/27-app-backend) first.

## Step 1: test what people write

```js file worktime.an
// "2 h 30" or "150" or "2:30" becomes 150 minutes. Null when nobody can understand it.
fn minutesOf(text: string): int? {
  let clean = text.trim().lower().replace("h", ":").replace(" ", "")
  if clean == "" { return null }
  let parts = clean.split(":")
  if parts.length > 2 { return null }
  let first = int.parse(parts[0]) catch null
  if first == null || first < 0 { return null }
  if parts.length == 1 { return first }
  let second = if parts[1] == "" { 0 } else { int.parse(parts[1]) catch null }
  if second == null || second < 0 || second > 59 { return null }
  return first * 60 + second
}

fn nice(minutes: int): string { return "{div(minutes, 60)} h {minutes % 60} min" }

test "normal times" {
  expect(minutesOf("150") == 150)
  expect(minutesOf("2:30") == 150)
  expect(minutesOf("2 h 30") == 150)
  expect(minutesOf("2h") == 120)
}

test "what people also write" {
  expect(minutesOf("") == null)
  expect(minutesOf("later") == null)
  expect(minutesOf("2:75") == null)
  expect(minutesOf("-5") == null)
  expect(minutesOf("1:2:3") == null)
}

test "nice" {
  expect(nice(150) == "2 h 30 min")
}

screen Main() {
  state words = ""
  state total = 0
  state problem = ""

  title("Work time")
  heading(nice(total))
  input(label: "How long?", placeholder: "2:30", bind: words)
  if problem != "" { alert(problem, kind: "warning") }
  button("Add", kind: "main", onClick: () => {
    let minutes = minutesOf(words)
    if minutes == null {
      problem = "Write it like 2:30, or 150"
      return
    }
    problem = ""
    total += minutes
    words = ""
  })
}
```

Run the tests with `asaan test worktime.an`. No phone is needed.

- The hard part is a normal function: a text goes in, a number or `null` comes out. That is easy to test. A screen is not.
- Look at the second test. **The strange inputs are the important ones:** nothing, words, 75 minutes, a minus.
- `div(minutes, 60)` drops the rest. `minutes / 60` would give 2.5, and the app would show "2.5 h 30 min". The test "nice" finds that in a second.
- When somebody finds a mistake, first write a test that shows it. Then repair it. So it never comes back.

## Step 2: hear about it

```js file worktime.an
app.zone("+05:00") // the clock of Pakistan
app.server("https://myserver.com")

const version = "1.0.3"

// "2 h 30" or "150" or "2:30" becomes 150 minutes. Null when nobody can understand it.
fn minutesOf(text: string): int? {
  let clean = text.trim().lower().replace("h", ":").replace(" ", "")
  if clean == "" { return null }
  let parts = clean.split(":")
  if parts.length > 2 { return null }
  let first = int.parse(parts[0]) catch null
  if first == null || first < 0 { return null }
  if parts.length == 1 { return first }
  let second = if parts[1] == "" { 0 } else { int.parse(parts[1]) catch null }
  if second == null || second < 0 || second > 59 { return null }
  return first * 60 + second
}

fn nice(minutes: int): string { return "{div(minutes, 60)} h {minutes % 60} min" }

test "normal times" {
  expect(minutesOf("150") == 150)
  expect(minutesOf("2:30") == 150)
  expect(minutesOf("2 h 30") == 150)
  expect(minutesOf("2h") == 120)
}

test "what people also write" {
  expect(minutesOf("") == null)
  expect(minutesOf("later") == null)
  expect(minutesOf("2:75") == null)
  expect(minutesOf("-5") == null)
  expect(minutesOf("1:2:3") == null)
}

test "nice" {
  expect(nice(150) == "2 h 30 min")
}

// ---------- The server ----------

class Trouble {
  id: int
  place: string
  text: string
  version: string
  at: time
}

table troubles of Trouble {
  id: auto
  place: max 60
  text: max 500
  version: max 20
  at: now
}

server fn tell(place: string, text: string, app: string) fails allow public {
  if place.length > 60 || app.length > 20 { return }
  try await db.insert<Trouble>(place: place, text: text.slice(0, 500), version: app)
}

// ---------- The app ----------

// Tells the server, and never makes a second problem out of the first.
async fn report(place: string, text: string) {
  await tell(place, text, version) catch err { log.info(err.message) }
}

screen Main() {
  state words = ""
  state total = 0
  state problem = ""

  title("Work time")
  heading(nice(total))
  input(label: "How long?", placeholder: "2:30", bind: words)
  if problem != "" { alert(problem, kind: "warning") }
  button("Add", kind: "main", onClick: async () => {
    let minutes = minutesOf(words)
    if minutes == null {
      problem = "Write it like 2:30, or 150"
      await report("Main, add", "Not understood: {words}")
      return
    }
    problem = ""
    total += minutes
    words = ""
  })
}
```

- `report` tells your server where it happened, what, and in which version. In a week, you know what people really type. Maybe many write `2.30`, and then you teach that to `minutesOf`.
- `report` itself must never make trouble. Without internet, it does nothing.
- `slice(0, 500)`: everybody can write to your server. Never save a text without an end.

**Say it to the people, and send only what you need.** Here it is the text of one field for hours. Never send names, passwords or whole notes. The Play Store asks you what your app sends.

## Step 3: let people write to you

Write a key into `.env`:

```text file .env
STAFF_KEY=made-up-key
```

```js file worktime.an
app.zone("+05:00") // the clock of Pakistan
app.server("https://myserver.com")

const version = "1.0.3"

// "2 h 30" or "150" or "2:30" becomes 150 minutes. Null when nobody can understand it.
fn minutesOf(text: string): int? {
  let clean = text.trim().lower().replace("h", ":").replace(" ", "")
  if clean == "" { return null }
  let parts = clean.split(":")
  if parts.length > 2 { return null }
  let first = int.parse(parts[0]) catch null
  if first == null || first < 0 { return null }
  if parts.length == 1 { return first }
  let second = if parts[1] == "" { 0 } else { int.parse(parts[1]) catch null }
  if second == null || second < 0 || second > 59 { return null }
  return first * 60 + second
}

fn nice(minutes: int): string { return "{div(minutes, 60)} h {minutes % 60} min" }

test "normal times" {
  expect(minutesOf("150") == 150)
  expect(minutesOf("2:30") == 150)
  expect(minutesOf("2 h 30") == 150)
  expect(minutesOf("2h") == 120)
}

test "what people also write" {
  expect(minutesOf("") == null)
  expect(minutesOf("later") == null)
  expect(minutesOf("2:75") == null)
  expect(minutesOf("-5") == null)
  expect(minutesOf("1:2:3") == null)
}

test "nice" {
  expect(nice(150) == "2 h 30 min")
}

// ---------- The server ----------

class Trouble {
  id: int
  place: string
  text: string
  version: string
  at: time
}

table troubles of Trouble {
  id: auto
  place: max 60
  text: max 500
  version: max 20
  at: now
}

server fn tell(place: string, text: string, app: string) fails allow public {
  if place.length > 60 || app.length > 20 { return }
  try await db.insert<Trouble>(place: place, text: text.slice(0, 500), version: app)
}

page "/troubles/{word}" (word: string) allow public {
  if word != env("STAFF_KEY") { fail PublicError("Not found") }
  heading("What went wrong")
  let all = try await db.all<Trouble>(sort: "-id", take: 200)
  for one in all { text("{one.at.format("d MMM HH:mm")}, {one.version}, {one.place}: {one.text}") }
}

// ---------- The app ----------

// Tells the server, and never makes a second problem out of the first.
async fn report(place: string, text: string) {
  await tell(place, text, version) catch err { log.info(err.message) }
}

screen Main() {
  state words = ""
  state total = 0
  state problem = ""

  title("Work time")
  heading(nice(total))
  input(label: "How long?", placeholder: "2:30", bind: words)
  if problem != "" { alert(problem, kind: "warning") }
  button("Add", kind: "main", onClick: async () => {
    let minutes = minutesOf(words)
    if minutes == null {
      problem = "Write it like 2:30, or 150"
      await report("Main, add", "Not understood: {words}")
      return
    }
    problem = ""
    total += minutes
    words = ""
  })
  button("Write to us", onClick: () => Message().open())
}

screen Message() {
  state words = ""

  title("Write to us")
  text("What went wrong, or what do you miss? We also get the version of the app, and nothing else.")
  textarea(label: "Your message", rows: 5, bind: words)
  button("Send", kind: "main", disabled: words.trim() == "", onClick: async () => {
    try await tell("message", words.trim(), version)
    toast("Thank you")
    close()
  })
}
```

- A message goes with `try`, and not with `report`. The person waits for "Thank you", so they must also hear when it did not work.
- The page `/troubles/made-up-key` shows both kinds.

## Before each new version

1. `asaan test`, and then `asaan check`.
2. Use the app once on a real phone, from the first screen to the last.
3. Put the new version over the old one. Is the old data still there?
4. Try it without internet, and with large letters.
5. Write a higher number in `app.version`, and here in `version`.

## Common mistakes

| What you see | Why |
|---|---|
| it works in `asaan run`, but not on the phone | [this table](https://asaan.devatstack.com/guide/phone-store) has the usual reasons |
| hundreds of the same message | an error in a `timer` sends each time. Remember what you sent |

## Try it yourself

- Teach `minutesOf` the text `2,5`. Write the test first.
- Count the messages by version.

## What you learned

Testing what is hard, strange inputs, messages from the app, and a list before each version.

You have reached the end of the phone tutorials. Look at [all tutorials](https://asaan.devatstack.com/tutorials), or build your own app now.
