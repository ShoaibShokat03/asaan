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
- A tap on a notification opens the app.
- A time that is already over: the reminder comes at once. With `every`, it comes at the next time.
- Some phones stop apps to save battery, or when a person stops the app by force in the settings. Then reminders come again after the app was opened.
- `notify` can also have a `name`. Then a new one takes the place of the old one, for example for a score.
- The phone on your computer shows a small card at the top. It keeps reminders only while the app is open.
- For the Play shop of Google: it allows reminders at the exact minute only in apps whose main work is reminders, alarms or a calendar.

Messages that a server sends to a phone (push) do not exist yet.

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

## When a reminder does not come

| Reason | What helps |
|---|---|
| the person said no to notifications | the app shows a button to the settings by itself |
| the phone stops apps to save battery | open the app sometimes. In the settings of the phone, the person can allow the app to work in the background |
| the person stopped the app by force in the settings | open the app once |
| it was on your computer, and the app was closed | the phone on your computer keeps reminders only while it is open |

**Step by step:** [An app that reminds you](../tutorials/21-reminder-app.md)
