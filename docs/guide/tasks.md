# Work with steps: `task`

**This needs the next version of Asaan, after 0.9.3.**

A `task` is work that takes longer than one visit. It has steps, goes on after a restart, and can wait for days until a person says yes:

```js website
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }

class Order {
  id: int
  month: int
  price: int
}
table orders of Order { id: auto }

task monthReport "Makes the monthly report" (month: int min 1 max 12) retry 3 allow role("admin") {
  step "Collect the orders" {
    let orders = try await db.all<Order>((o) => o.month == month)
    let total = orders.sum((o) => o.price)
  }
  step "Send it to the boss" {
    ask "Send the report of month {month} with Rs {total}?"
    try await email.send(to: "boss@shop.com", subject: "Month {month}", text: "Rs {total}")
  }
}

page "/login" () allow public { heading("Sign in") }
page "/work" () allow role("admin") {
  heading("Work")
  ai.work()
}
page "/report" (month: int) allow role("admin") {
  let work = try await monthReport.start(month)
  text("Started: {work.about}")
}
```

`monthReport.start(...)` puts the work in the queue and comes back at once. `ai.work()` shows the list, with a question and the buttons Yes and No.

## Steps

- After each step, everything is saved. When the computer loses its power, the work goes on with the step that was cut off. The steps before it do not run again.
- What you make with `let` directly in a step can be used in all later steps. It is saved as text, so a `var`, `bytes` and objects with `secret` fields cannot go on. Save those yourself, and read them again.
- A step can take up to 10 minutes. Make more steps out of longer work.
- A step that was cut off runs again from its beginning. So put one thing that cannot be undone, such as an email, alone into a step.

## A yes in the middle: `ask`

A step can have one `ask`. Before it there can only be `let` and `if`, as in an [`action`](actions.md). The work then waits, also over a restart.

- When the person says yes, the step reads everything again. If the question is another one now, because a price has changed, the person is asked again.
- A yes counts once, for this question, and for 10 minutes.
- When the program ends in the middle after a yes, nobody can know if the email was sent. Then the work stops and says so. Look first, and press "Try again".
- After a no, the work is over.

## Who can start and see it

`allow` works as everywhere. The work runs with the rights of the person who started it, and these are checked again before each step. With `allow role("admin")`, all admins see the work and can answer. With `allow user`, each person sees only their own.

An AI can start a task too, because each task is also an `action`: it asks "Makes the monthly report?" first. Write `without asking` after `allow` to leave that out. In a talk with [`ai.start`](chat.md), people can then also ask how far their work is, and stop it.

## By itself: `every` and `when`

```js website
class User {
  id: int
  email: string
  secret password: string
}
table users of User { id: auto, email: unique, max 200 }

class Order {
  id: int
  text: string
}
table orders of Order { id: auto }

class Message {
  id: int
  text: string
}
table messages of Message { id: auto }

task cleanUp "Removes old messages" () every "1 day" as "robot@shop.com" allow user {
  step "Delete" { try await db.delete<Message>((m) => m.id < 1000) }
}
task checkOrder "Looks at a new order" (id: int) when row Order as "robot@shop.com" allow user {
  step "Look" {
    let order = try await db.one<Order>(id)
    try await db.insert<Message>(text: "New: {order?.text ?? ""}")
  }
}
task readBill "Reads a new bill" (path: string) when file "D:/bills/new" as "robot@shop.com" allow user {
  step "Read" { try await db.insert<Message>(text: try await file.read(path)) }
}

page "/login" () allow public { heading("Sign in") }
page "/" () allow user { ai.work() }
```

- `as "robot@shop.com"` says with whose rights it works, because nobody is signed in then. Make a user for that, with only the rights that it needs.
- With [companies](companies.md), this user belongs to one company, and the work sees only the rows of that one.
- `every` does not start a second one while the last one still works or waits.
- `when row Order` starts for each row that your program adds. The row and its work are saved together, so none is forgotten. Rows from your own SQL, and rows that this same task adds, do not count.
- `when file` looks into the folder every few seconds. Files that were there at the very first start do not count. Hidden files, links, folders, and files that are still being copied are left out.

## Messages and mistakes

```js website
class Message {
  id: int
  text: string
}
table messages of Message { id: auto }

async fn tellBoss(work: Work) fails { try await db.insert<Message>(text: "{work.about}: {work.state} {work.question}{work.problem}") }

task printLabels "Prints the labels" () retry 3 tell tellBoss allow public {
  step "Print" { fail PublicError("The printer has no paper") }
}
page "/" () allow public { ai.work() }
```

- `tell` calls your function when the work waits, is done, or has failed. Send an email there, or a [message to the phone](notify.md).
- `retry 3` tries a step again: after 10 seconds, 1 minute, 5 minutes, and so on. A `PublicError` is not tried again. Its text is shown in the list.
- `work.state` is `running`, `waits`, `done`, `failed` or `stopped`. There is also `work.step`, `work.done`, `work.steps`, `work.question` and `work.problem`.
- `try await work.look()` reads it again, `work.stop()` stops it, and `work.again()` tries the failed step once more.

One piece of work: `ai.work(work.id)`. Other words: `ai.work(yes: "Ja", no: "Nein", waits: "Wartet auf Sie")`.

## Tests

In a test, all steps run at once, without waiting. `yes()` and `no()` answer the question:

```text
test "the report waits for a yes" {
  let work = try await monthReport.start(3)
  expect(work.state == "waits")
  expect((try await work.yes()).state == "done")
}
```

## Good to know

- The work is in the table `asaan_work`. Each start, yes, no and end is a line in the folder `ai-log`.
- When you change a task while old work still waits, the old work can miss a value. It says so, and you start a new one.
- For short work without steps, a [`job`](jobs.md) is enough. For work where an AI finds the steps, see [`ai.agent`](agents.md).
