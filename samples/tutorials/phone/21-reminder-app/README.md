# 21. An app that reminds you

You make an app that remembers what you must do, and tells you at the right time. It needs no internet, no server and no account.

## Step 1: a list that stays

Make a file `remind.an`:

```js file remind.an
app.name("Remind me")

class Task {
  id: int
  text: string
}

table tasks of Task on phone { id: auto }

screen Main() {
  state word = ""
  state tasks = try await db.all<Task>()

  title("Remind me")
  input(label: "What?", bind: word)
  button("Save", kind: "main", disabled: word.trim() == "", onClick: async () => {
    try await db.insert<Task>(text: word.trim())
    word = ""
    tasks = try await db.all<Task>()
  })
  list(tasks, row: (t) => t.text, label: "To do", empty: "Nothing to do")
}
```

The table is `on phone`, so the tasks are still there tomorrow.

## Step 2: the first notification

Before you plan anything, look at one. Write this below the `list`, inside the screen:

```text
button("Try it", onClick: () => notify("It works", text: "This is how a reminder looks"))
```

Press the button. The phone on your computer shows a small card at the top. A real phone asks once if your app may show notifications. Asaan does that by itself. When the person says no, the app still works, and a message with a button to the settings says why nothing comes.

## Step 3: at the right time

The person now chooses a day and a time. Each task keeps its time, and a tap on a task takes it and its reminder away. This is the complete app:

```js file remind.an
app.name("Remind me")

class Task {
  id: int
  text: string
  at: time
}

table tasks of Task on phone { id: auto }

screen Main() {
  state word = ""
  state day = time.today.format("yyyy-MM-dd")
  state hour = "09:00"
  state tasks = try await db.all<Task>(sort: "at")

  title("Remind me")
  input(label: "What?", bind: word)
  row {
    input(label: "Day", type: "date", bind: day)
    input(label: "Time", type: "time", bind: hour)
  }
  button("Remind me", kind: "main", icon: "clock", disabled: word.trim() == "", onClick: async () => {
    let at = try time.parse("{day} {hour}", "yyyy-MM-dd HH:mm")
    if at <= time.now {
      toast("This time is over. Choose a later one.")
      return
    }
    let task = try await db.insert<Task>(text: word.trim(), at: at)
    remind(task.text, at: at, name: "task-{task.id}")
    word = ""
    tasks = try await db.all<Task>(sort: "at")
  })

  row {
    button("Water every day", icon: "cup", onClick: () => {
      remind("Drink water", at: time.today.clock(10), every: "day", name: "water")
      toast("Every day at 10")
    })
    button("No water", onClick: () => {
      cancelReminder("water")
      toast("No more reminders for water")
    })
  }
  list(tasks, row: (t) => t.text, text: (t) => t.at.format("d MMM, HH:mm"), icon: (t) => "clock",
    label: "Tap a task when it is done", empty: "Nothing to do", onOpen: async (t) => {
      try await db.delete<Task>(t.id)
      cancelReminder("task-{t.id}")
      tasks = try await db.all<Task>(sort: "at")
      toast("Done")
    })
}
```

- **`input(type: "date")`** opens the calendar of the phone, and **`"time"`** its clock. They give text, like `2026-12-31` and `09:30`. `time.parse` makes a [time](https://asaan.devatstack.com/guide/time) from it.
- **`remind`** gives the reminder to the phone. It comes also when your app is closed, or when the phone was off.
- **`name`** makes each reminder findable. A new one with the same name takes the place of the old one, and `cancelReminder` needs it.
- **`every: "day"`** repeats it. `"hour"`, `"week"`, `"month"` and `"year"` work too.
- Always look if the time is over already. A reminder for a time in the past comes at once.

Try it with a time in two minutes, and leave the app open. The phone on your computer keeps reminders only while the app is open. A real phone keeps them always.

## What you learned

| | |
|---|---|
| `notify("It works")` | a notification now |
| `remind("Call Sara", at: at, name: "task-1")` | a notification later |
| `cancelReminder("task-1")` | takes it away |
| `time.parse("2026-12-31 09:30", "yyyy-MM-dd HH:mm")` | text to a time |

Next: [A shop app with a login](https://asaan.devatstack.com/tutorials/22-shop-app-with-login).
