# 45. Appointments

A doctor, a hairdresser, a repair shop: people choose a day and a free time. Two people must never get the same one. You learn to work with days and hours, and to be sure when two are equally fast.

Do [Logins](https://asaan.devatstack.com/tutorials/9-logins) or [Orders](https://asaan.devatstack.com/tutorials/39-orders-with-items) first.

## Step 1: free times

```js website file visits.an
app.zone("+05:00") // the clock of Pakistan

class Visit {
  id: int
  at: time
  name: string
  phone: string
}

table visits of Visit {
  id: auto
  at: unique
  name: max 80
  phone: max 30
}

const minutes = 30

// All times of a day when somebody can come: 9:00 to 17:00, not on Sunday, and not at lunch.
fn timesOf(day: time): [time] {
  if day.format("EEEE") == "Sunday" { return [] }
  var all: [time] = []
  var at = day.startOfDay.addHours(9)
  while at < day.startOfDay.addHours(17) {
    if at.hour != 13 { all.add(at) }
    at = at.addMinutes(minutes)
  }
  return all
}

test "timesOf" {
  expect(timesOf(time.of(2026, 3, 9)).length == 14) // a Monday
  expect(timesOf(time.of(2026, 3, 8)).length == 0) // a Sunday
}

async fn freeTimes(day: time): [time] fails {
  let start = day.startOfDay
  let end = start.addDays(1)
  let taken = (try await db.all<Visit>((visit) => visit.at >= start && visit.at < end)).map((visit) => visit.at)
  return timesOf(day).filter((at) => at > time.now && !taken.contains(at))
}

// A day such as "2026-03-09" from the address. Only today and the next 60 days.
fn dayOf(text: string): time fails {
  let day = time.parse(text, "yyyy-MM-dd") catch null
  if day == null || day < time.today || day > time.today.addDays(60) { fail PublicError("Please choose one of the next 60 days") }
  return day
}

page "/" (day: string = "") allow public {
  let chosen = if day == "" { time.today.addDays(1) } else { try dayOf(day) }
  let free = try await freeTimes(chosen)
  heading("Come and see us")
  row {
    for i in 0..6 {
      let one = time.today.addDays(i)
      link(one.format("EEE d"), to: "/?day={one.format("yyyy-MM-dd")}")
    }
  }
  heading(chosen.format("EEEE, d MMMM"), level: 2)
  if free.length == 0 { text("Nothing is free on this day") }
  else {
    form(to: "/reserve/{chosen.format("yyyy-MM-dd")}") {
      select(label: "Time", name: "hour", options: free.map((at) => at.format("HH:mm")))
      input(label: "Name", name: "name", required: true)
      input(label: "Phone", name: "phone", type: "tel", required: true)
      button("Reserve")
    }
  }
}

api POST "/reserve/{day}" (day: string, hour: string, name: string min 2 max 80, phone: string min 5 max 30) fails allow public limit 10 per hour {
  let date = try dayOf(day)
  let free = try await freeTimes(date)
  let at = free.find((one) => one.format("HH:mm") == hour)
  if at == null { fail PublicError("This time is taken now. Please choose another one") }
  await db.insert<Visit>(at: at, name: name.trim(), phone: phone.trim()) catch err {
    if err.kind == "duplicate" { fail PublicError("Somebody was faster. Please choose another time") }
    fail err.message
  }
  goTo("/", flash: "See you on {at.format("EEEE, d MMMM 'at' HH:mm")}")
}
```

```visit
GET /
200 text/html
Come and see us

GET /?day=2020-01-01
400 text/html
Please choose one of the next 60 days

GET /?day=hello
400 text/html
Please choose one of the next 60 days
```

- `timesOf` makes all times of a day. It does not know the database, so the test is easy. A rule like "not at lunch" stands in one place.
- `freeTimes` takes away what is taken, and what is over already.
- **The same time for two people:** both load the page, and both see 10:00. Both click. The program looks again, but even then both can be equally fast. The last word has the database: `at: unique`. The second one gets the error `"duplicate"`, and a kind message.
- The day comes from the address, so a visitor can write anything. `dayOf` allows only the next 60 days.
- `app.zone` is important here. With the world time, 9:00 would be 14:00 in Pakistan.

## Step 2: "I cannot come"

People who cannot cancel just do not come. Give them an address with a key:

```js website file visits.an
app.zone("+05:00") // the clock of Pakistan

class Visit {
  id: int
  at: time
  name: string
  phone: string
  key: string
}

table visits of Visit {
  id: auto
  at: unique
  name: max 80
  phone: max 30
  key: unique, max 40
}

const minutes = 30

// All times of a day when somebody can come: 9:00 to 17:00, not on Sunday, and not at lunch.
fn timesOf(day: time): [time] {
  if day.format("EEEE") == "Sunday" { return [] }
  var all: [time] = []
  var at = day.startOfDay.addHours(9)
  while at < day.startOfDay.addHours(17) {
    if at.hour != 13 { all.add(at) }
    at = at.addMinutes(minutes)
  }
  return all
}

test "timesOf" {
  expect(timesOf(time.of(2026, 3, 9)).length == 14) // a Monday
  expect(timesOf(time.of(2026, 3, 8)).length == 0) // a Sunday
}

async fn freeTimes(day: time): [time] fails {
  let start = day.startOfDay
  let end = start.addDays(1)
  let taken = (try await db.all<Visit>((visit) => visit.at >= start && visit.at < end)).map((visit) => visit.at)
  return timesOf(day).filter((at) => at > time.now && !taken.contains(at))
}

// A day such as "2026-03-09" from the address. Only today and the next 60 days.
fn dayOf(text: string): time fails {
  let day = time.parse(text, "yyyy-MM-dd") catch null
  if day == null || day < time.today || day > time.today.addDays(60) { fail PublicError("Please choose one of the next 60 days") }
  return day
}

page "/" (day: string = "") allow public {
  let chosen = if day == "" { time.today.addDays(1) } else { try dayOf(day) }
  let free = try await freeTimes(chosen)
  heading("Come and see us")
  row {
    for i in 0..6 {
      let one = time.today.addDays(i)
      link(one.format("EEE d"), to: "/?day={one.format("yyyy-MM-dd")}")
    }
  }
  heading(chosen.format("EEEE, d MMMM"), level: 2)
  if free.length == 0 { text("Nothing is free on this day") }
  else {
    form(to: "/reserve/{chosen.format("yyyy-MM-dd")}") {
      select(label: "Time", name: "hour", options: free.map((at) => at.format("HH:mm")))
      input(label: "Name", name: "name", required: true)
      input(label: "Phone", name: "phone", type: "tel", required: true)
      button("Reserve")
    }
  }
}

api POST "/reserve/{day}" (day: string, hour: string, name: string min 2 max 80, phone: string min 5 max 30) fails allow public limit 10 per hour {
  let date = try dayOf(day)
  let free = try await freeTimes(date)
  let at = free.find((one) => one.format("HH:mm") == hour)
  if at == null { fail PublicError("This time is taken now. Please choose another one") }
  let key = random.text(32)
  await db.insert<Visit>(at: at, name: name.trim(), phone: phone.trim(), key: key) catch err {
    if err.kind == "duplicate" { fail PublicError("Somebody was faster. Please choose another time") }
    fail err.message
  }
  goTo("/visit/{key}")
}

page "/visit/{key}" (key: string max 40) allow public {
  let visit = try await db.one<Visit>((visit) => visit.key == key)
  if visit == null {
    status(404)
    fail PublicError("There is no such visit")
  }
  heading("See you on {visit.at.format("EEEE, d MMMM 'at' HH:mm")}")
  text("{visit.name}, {visit.phone}")
  text("Keep this address. With it, you can say that you cannot come.")
  form(to: "/visit/{key}/cancel") { button("I cannot come", kind: "danger") }
}

api POST "/visit/{key}/cancel" (key: string max 40) fails allow public {
  let now = time.now
  let gone = try await db.delete<Visit>((visit) => visit.key == key && visit.at > now)
  if gone == 0 { fail PublicError("This visit is over, or was cancelled already") }
  goTo("/", flash: "Your visit is cancelled")
}
```

`db.delete` has the rules inside: the right key, and not in the past. It tells how many rows are gone. 0 means: there was nothing to cancel. After that, the time is free again for others, without any more work.

## Step 3: the list for the staff

Write a key into `.env`, such as:

```text file .env
STAFF_KEY=made-up-key
```

```js website file visits.an
app.zone("+05:00") // the clock of Pakistan

class Visit {
  id: int
  at: time
  name: string
  phone: string
  key: string
}

table visits of Visit {
  id: auto
  at: unique
  name: max 80
  phone: max 30
  key: unique, max 40
}

const minutes = 30

// All times of a day when somebody can come: 9:00 to 17:00, not on Sunday, and not at lunch.
fn timesOf(day: time): [time] {
  if day.format("EEEE") == "Sunday" { return [] }
  var all: [time] = []
  var at = day.startOfDay.addHours(9)
  while at < day.startOfDay.addHours(17) {
    if at.hour != 13 { all.add(at) }
    at = at.addMinutes(minutes)
  }
  return all
}

test "timesOf" {
  expect(timesOf(time.of(2026, 3, 9)).length == 14) // a Monday
  expect(timesOf(time.of(2026, 3, 8)).length == 0) // a Sunday
}

async fn freeTimes(day: time): [time] fails {
  let start = day.startOfDay
  let end = start.addDays(1)
  let taken = (try await db.all<Visit>((visit) => visit.at >= start && visit.at < end)).map((visit) => visit.at)
  return timesOf(day).filter((at) => at > time.now && !taken.contains(at))
}

// A day such as "2026-03-09" from the address. Only today and the next 60 days.
fn dayOf(text: string): time fails {
  let day = time.parse(text, "yyyy-MM-dd") catch null
  if day == null || day < time.today || day > time.today.addDays(60) { fail PublicError("Please choose one of the next 60 days") }
  return day
}

page "/" (day: string = "") allow public {
  let chosen = if day == "" { time.today.addDays(1) } else { try dayOf(day) }
  let free = try await freeTimes(chosen)
  heading("Come and see us")
  row {
    for i in 0..6 {
      let one = time.today.addDays(i)
      link(one.format("EEE d"), to: "/?day={one.format("yyyy-MM-dd")}")
    }
  }
  heading(chosen.format("EEEE, d MMMM"), level: 2)
  if free.length == 0 { text("Nothing is free on this day") }
  else {
    form(to: "/reserve/{chosen.format("yyyy-MM-dd")}") {
      select(label: "Time", name: "hour", options: free.map((at) => at.format("HH:mm")))
      input(label: "Name", name: "name", required: true)
      input(label: "Phone", name: "phone", type: "tel", required: true)
      button("Reserve")
    }
  }
}

api POST "/reserve/{day}" (day: string, hour: string, name: string min 2 max 80, phone: string min 5 max 30) fails allow public limit 10 per hour {
  let date = try dayOf(day)
  let free = try await freeTimes(date)
  let at = free.find((one) => one.format("HH:mm") == hour)
  if at == null { fail PublicError("This time is taken now. Please choose another one") }
  let key = random.text(32)
  await db.insert<Visit>(at: at, name: name.trim(), phone: phone.trim(), key: key) catch err {
    if err.kind == "duplicate" { fail PublicError("Somebody was faster. Please choose another time") }
    fail err.message
  }
  goTo("/visit/{key}")
}

page "/visit/{key}" (key: string max 40) allow public {
  let visit = try await db.one<Visit>((visit) => visit.key == key)
  if visit == null {
    status(404)
    fail PublicError("There is no such visit")
  }
  heading("See you on {visit.at.format("EEEE, d MMMM 'at' HH:mm")}")
  text("{visit.name}, {visit.phone}")
  text("Keep this address. With it, you can say that you cannot come.")
  form(to: "/visit/{key}/cancel") { button("I cannot come", kind: "danger") }
}

api POST "/visit/{key}/cancel" (key: string max 40) fails allow public {
  let now = time.now
  let gone = try await db.delete<Visit>((visit) => visit.key == key && visit.at > now)
  if gone == 0 { fail PublicError("This visit is over, or was cancelled already") }
  goTo("/", flash: "Your visit is cancelled")
}

page "/today/{key}" (key: string) allow public {
  if key == "" || key != env("STAFF_KEY") {
    status(404)
    fail PublicError("Not found")
  }
  let start = time.today
  let end = start.addDays(7)
  let visits = try await db.all<Visit>((visit) => visit.at >= start && visit.at < end, sort: "at")
  heading("The next seven days")
  if visits.length == 0 { text("Nobody yet") }
  table(["When", "Who", "Phone"], visits.map((visit) => [visit.at.format("EEE d MMM, HH:mm"), visit.name, visit.phone]))
}
```

```visit
GET /today/made-up-key
200 text/html
Nobody yet

GET /today/wrong
404 text/html
Not found
```

The list has names and numbers of people. So a wrong key says "Not found": it does not even tell that there is something. For more than one person in the staff, take [A staff side](https://asaan.devatstack.com/tutorials/36-staff-side).

## Common mistakes

| What you see | Why |
|---|---|
| the times are five hours wrong | `app.zone` is missing |
| two people have the same time | `at` is not `unique` |
| the last time of the day goes on after closing | 16:30 is fine with 30 minutes, and too late with 60 |

## Try it yourself

- Send an email the day before, with a [job](https://asaan.devatstack.com/tutorials/14-jobs-and-webhooks) that runs every day.
- Two hairdressers: a field `person`, and `unique (person, at)`.

## What you learned

Making times, taking away what is taken, `unique` as the last judge, and cancelling with a key.

Next: [Fast pages](https://asaan.devatstack.com/tutorials/46-fast-pages).
