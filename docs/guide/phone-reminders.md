# Notifications and reminders

An app can tell a person something, now or later, also when it is closed.

## Now, later, and again

```js check
screen Main() {
  title("Water")
  state text = ""

  button("Tea is ready", onClick: () => notify("Tea is ready", text: "It is in the kitchen"))

  input(label: "Remind me of", bind: text)
  button("Tomorrow at 9", kind: "main", disabled: text == "", onClick: () => {
    remind(text, at: time.tomorrow.clock(9))
  })
  button("Water every day at 10", onClick: () => remind("Drink water", at: time.today.clock(10), every: "day", name: "water"))
  button("No more water", onClick: () => cancelReminder("water"))
}
```

| Write | What it does |
|---|---|
| `notify("Tea is ready", text: "...")` | shows a notification now |
| `remind("Drink water", at: time.tomorrow.clock(9))` | shows it at this [time](time.md) |
| `remind(..., every: "day")` | shows it again and again: `"hour"`, `"day"`, `"week"`, `"month"` or `"year"` |
| `cancelReminder("Drink water")` | stops it, and takes it away from the list of the phone |

- The phone itself keeps the reminders. They need no internet, no server and no Google, and come also when the app is closed or the phone was off. One that was missed comes when the phone is on again.
- A reminder has one name. Without `name`, its title is the name. A new one with the same name takes the place of the old one, so nothing comes twice.
- The phone asks the person once if the app may show notifications. Asaan does that at the first `notify` or `remind`. After a no, the app shows a message with a button to the settings.
- A tap on a notification opens the app, or [the right screen](#open-the-right-screen).
- A time that is already over: the reminder comes at once. With `every`, it comes at the next time.
- Some phones stop apps to save battery, or when a person stops the app by force in the settings. Then reminders come again after the app was opened.
- `notify` can also have a `name`. Then a new one takes the place of the old one, for example for a score.
- The phone on your computer shows a small card at the top. It keeps reminders only while the app is open.
- For the Play shop of Google: it allows reminders at the exact minute only in apps whose main work is reminders, alarms or a calendar.

Messages that a server sends to a phone (push) do not exist yet.

## Open the right screen

**This needs the next version of Asaan, after 0.9.3.**

`open` says which screen a tap opens, with its inputs. It also works when the app was closed:

```js check
class Task {
  id: int
  text: string
  done: bool
}

table tasks of Task on phone { id: auto }

screen Main() {
  title("Tasks")
  button("Call Sara, in one hour", kind: "main", onClick: async () => {
    let task = try await db.insert<Task>(text: "Call Sara", done: false)
    remind(task.text, at: time.now.addHours(1), name: "task-{task.id}", open: Details(task.id), buttons: ["Done", "Later"])
  })
}

screen Details(id: int, answer: string = "") {
  state task = try await finish(id, answer)
  title("Task")
  if task != null { text("{task.text}: {if task.done { "done" } else { "open" }}") }
}

async fn finish(id: int, answer: string): Task? fails {
  if answer == "Done" { try await db.update<Task>(id, done: true) }
  return try await db.one<Task>((t) => t.id == id)
}
```

- The inputs of this screen can only be `int`, `string`, `bool` and `time`. So give it the `id` of a row, and read the row there: it may have changed, or be gone.
- With `buttons` or `reply`, the screen needs the input `answer: string = ""`. It is the word of the button, or what the person wrote. A tap beside the buttons leaves it as it is.

| Write, in `notify` and `remind` | What it does |
|---|---|
| `open: Details(3)` | a tap opens this screen |
| `buttons: ["Done", "Later"]` | at most 3 buttons. Each opens the screen with its `answer` |
| `reply: "Your answer"` | the person can write an answer on the notification |
| `kind: "Orders"` | a kind with this name. The person can switch off each kind alone, in the settings of the phone |
| `quiet: true` | without a sound, and it does not come over other apps |
| `image: "tea.jpg"` | a picture: one beside your program, or a photo from `camera()` |
| `progress: 40` | a line that shows how much is done, of 100. Only in `notify`. Give it a `name`, then the next one takes its place |

`await phone.canNotify()` is `true` when the person allows notifications. It does not ask them.

The phone on your computer shows no picture. There, `reply` is a button that opens the screen without a text.

## Each row with its own reminder

Give each reminder a name with the id of its row. Then you can take away the right one:

```js check
class Task {
  id: int
  text: string
  at: time
}

table tasks of Task on phone { id: auto }

screen Main() {
  state tasks = try await db.all<Task>(sort: "at")

  title("Tasks")
  button("Call Sara, in one hour", kind: "main", onClick: async () => {
    let task = try await db.insert<Task>(text: "Call Sara", at: time.now.addHours(1))
    remind(task.text, at: task.at, name: "task-{task.id}")
    tasks = try await db.all<Task>(sort: "at")
  })
  for task in tasks {
    item(task.text, text: task.at.format("HH:mm"), icon: "clock", onClick: async () => {
      try await db.delete<Task>(task.id)
      cancelReminder("task-{task.id}")
      tasks = try await db.all<Task>(sort: "at")
    })
  }
}
```

## Work while the app is closed

This needs the next version of Asaan, after 0.9.3.

```js check
class Price {
  id: int
  text: string
}

table prices of Price on phone { id: auto }

every "1 hour" on phone {
  let page = try await http.get("https://example.com/price.txt", timeoutMs: 20000)
  try await db.insert<Price>(text: page.text)
  notify("There is a new price", text: page.text, name: "price", quiet: true)
}

screen Main() {
  state prices = try await db.all<Price>()
  title("Prices")
  for p in prices { item(p.text) }
}
```

- The phone chooses the moment. It can come later than you wrote, mostly at night or with little battery. For a fixed time, use `remind`.
- 15 minutes is the shortest time, and an app can have at most 5 of these.
- It has no screen, so it cannot ask the person something. What fails is tried again at the next time.
- The app must have been open once. When the person stops it by force in the settings, it waits until the app is opened again.
- On your computer, press F7: then all of them run at once.

## When a reminder does not come

| Reason | What helps |
|---|---|
| the person said no to notifications | the app shows a button to the settings by itself |
| the phone stops apps to save battery | open the app sometimes. In the settings of the phone, the person can allow the app to work in the background |
| the person stopped the app by force in the settings | open the app once |
| it was on your computer, and the app was closed | the phone on your computer keeps reminders only while it is open |

**Step by step:** [An app that reminds you](../tutorials/21-reminder-app.md)
