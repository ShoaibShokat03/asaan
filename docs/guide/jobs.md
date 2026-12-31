# Jobs: work in the background

Some work is slow, such as sending an email. A visitor should not wait for it. Put it in a `job`:

```js website
fn sendWelcomeMail(email: string) fails {
  if !email.contains("@") { fail "`{email}` is not an email address" }
  print("Welcome, {email}!")
}

job welcome(email: string) retry 3 {
  try sendWelcomeMail(email)
}

api POST "/join" (email: string max 200) fails allow public {
  welcome.add(email)
  goTo("/thanks")
}

page "/thanks" () allow public { heading("Thank you") }
```

`welcome.add(email)` puts the work in a queue. The visitor sees the next page at once, and the job runs a moment later.

The queue is a table in your database. So no work is lost when the program stops.

## Try again: `retry`

`retry 3` tries again after an error, up to 3 times: after 10 seconds, after 1 minute, and after 5 minutes. Without `retry`, a job is tried once.

After the last try, the job stays in the table `asaan_jobs` with `failed = 1`, and the error is in the window of your program.

When the program stops in the middle of a job with `retry`, the job starts again later. **So write a job so that running it twice does no harm.** For example,
check first if the bill is already paid.

## At fixed times: `every`

```js website
job cleanUp() every "1 day" {
  print("Removing old things")
}

page "/" () allow public { heading("Hello") }
```

- The job starts by itself. It has no inputs.
- The time is kept in the database. A restart does not begin it again, and a job that was missed runs at the next start.

For small work that may be lost, there is a shorter way. It keeps its time only in memory:

```js website
every 30 minutes {
  print("Half an hour later")
}

page "/" () allow public { heading("Hello") }
```

You can use `seconds`, `minutes`, `hours` and `days`. It never runs twice at the same time. With [several servers](many-servers.md#work-at-fixed-times), one of them does it.

## Rules

- At most 5 jobs run at the same time in one program. One job may take 10 minutes.
- The inputs wait in the database as JSON. An object with a `secret` or `private` field is not possible: give its id. Never give a password.
- Inside [`db.transaction`](database.md#all-or-nothing-dbtransaction), the job is only there when everything else is saved too.
- In a test, call it like a function: `try await welcome("ali@example.com")`. Jobs in the queue do not run in tests.

When one thing must start several jobs, use an [event](event-and-on.md).

**Step by step:** [Jobs and webhooks](../tutorials/14-jobs-and-webhooks.md)
