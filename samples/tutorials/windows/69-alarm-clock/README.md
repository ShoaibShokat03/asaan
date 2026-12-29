# 69. A clock with alarms

A clock that says: 16:30, drink tea. You keep the alarms in a database, and make sure that each one rings once, and only once.

Do [A stopwatch and a timer](https://asaan.devatstack.com/tutorials/68-stopwatch) first.

## Step 1: the clock and the list

```js file clock.an
app.zone("+05:00") // the clock of Pakistan

class Alarm {
  id: int
  clock: string // such as "07:30"
  name: string
  on: bool = true
  last: string = "" // the last day when it rang
}

table alarms of Alarm {
  id: auto
  clock: max 5
  name: max 60
}

async fn allAlarms(): [Alarm] fails { return try await db.all<Alarm>(sort: "clock") }

// "7:5" becomes "07:05". Null when it is no time.
fn clockOf(text: string): string? {
  let parts = text.trim().split(":")
  if parts.length != 2 { return null }
  let hour = int.parse(parts[0]) catch -1
  let minute = int.parse(parts[1]) catch -1
  if hour < 0 || hour > 23 || minute < 0 || minute > 59 { return null }
  return "{"{hour}".padStart(2, "0")}:{"{minute}".padStart(2, "0")}"
}

test "clockOf" {
  expect(clockOf("7:5") == "07:05")
  expect(clockOf("24:00") == null)
  expect(clockOf("soon") == null)
}

window Main() {
  load alarms = allAlarms()
  state now = time.now
  state clock = ""
  state name = ""
  state chosen: Alarm? = null
  computed good = clockOf(clock)

  timer 1000 { now = time.now }

  async fn add() fails {
    if good == null { return }
    try await db.insert<Alarm>(clock: good, name: name.trim())
    clock = ""
    name = ""
    alarms = try await allAlarms()
  }

  title("Clock")
  size(440, 460)
  heading(now.format("HH:mm:ss"))
  text(now.format("EEEE, d MMMM yyyy"))
  row {
    input(label: "When?", placeholder: "7:30", bind: clock)
    input(label: "What for?", bind: name)
    button("Add", kind: "main", disabled: good == null, onClick: add)
  }
  table(["Time", "What for", "On"], alarms, row: (one) => [one.clock, one.name, if one.on { "yes" } else { "no" }], bind: chosen, label: "Alarms")
  row {
    button("On or off", disabled: chosen == null, onClick: async () => {
      let one = chosen
      if one == null { return }
      try await db.update<Alarm>(one.id, on: !one.on)
      chosen = null
      alarms = try await allAlarms()
    })
    button("Delete", disabled: chosen == null, onClick: async () => {
      let one = chosen
      if one == null { return }
      try await db.delete<Alarm>(one.id)
      chosen = null
      alarms = try await allAlarms()
    })
  }
}
```

- `app.zone` is the time of your country.
- People write `7:5`, and mean `07:05`. `clockOf` understands both, and says `null` for nonsense. Then the button "Add" stays gray.
- With two digits each, sorting the texts also sorts the times.

## Step 2: ring

```js file clock.an
app.zone("+05:00") // the clock of Pakistan

class Alarm {
  id: int
  clock: string // such as "07:30"
  name: string
  on: bool = true
  last: string = "" // the last day when it rang
}

table alarms of Alarm {
  id: auto
  clock: max 5
  name: max 60
}

async fn allAlarms(): [Alarm] fails { return try await db.all<Alarm>(sort: "clock") }

// "7:5" becomes "07:05". Null when it is no time.
fn clockOf(text: string): string? {
  let parts = text.trim().split(":")
  if parts.length != 2 { return null }
  let hour = int.parse(parts[0]) catch -1
  let minute = int.parse(parts[1]) catch -1
  if hour < 0 || hour > 23 || minute < 0 || minute > 59 { return null }
  return "{"{hour}".padStart(2, "0")}:{"{minute}".padStart(2, "0")}"
}

test "clockOf" {
  expect(clockOf("7:5") == "07:05")
  expect(clockOf("24:00") == null)
  expect(clockOf("soon") == null)
}

// Must it ring now? Each alarm once a day, and at most ten minutes late.
fn mustRing(alarm: Alarm, now: time): bool {
  if !alarm.on || alarm.last == now.format("yyyy-MM-dd") { return false }
  let at = time.parse("{now.format("yyyy-MM-dd")} {alarm.clock}", "yyyy-MM-dd HH:mm") catch null
  return at != null && now >= at && now < at.addMinutes(10)
}

test "mustRing" {
  let alarm = Alarm(1, "07:30", "Tea")
  expect(!mustRing(alarm, time.of(2026, 3, 9, 7, 29)))
  expect(mustRing(alarm, time.of(2026, 3, 9, 7, 31)))
  expect(!mustRing(alarm, time.of(2026, 3, 9, 7, 45)))
  expect(!mustRing(Alarm(1, "07:30", "Tea", true, "2026-03-09"), time.of(2026, 3, 9, 7, 31)))
}

window Main() {
  load alarms = allAlarms()
  state now = time.now
  state clock = ""
  state name = ""
  state chosen: Alarm? = null
  computed good = clockOf(clock)

  timer 1000 {
    now = time.now
    for alarm in alarms {
      if !mustRing(alarm, now) { continue }
      try await db.update<Alarm>(alarm.id, last: now.format("yyyy-MM-dd"))
      alarms = try await allAlarms()
      Ring(alarm).open()
    }
  }

  async fn add() fails {
    if good == null { return }
    try await db.insert<Alarm>(clock: good, name: name.trim())
    clock = ""
    name = ""
    alarms = try await allAlarms()
  }

  title("Clock")
  size(440, 460)
  heading(now.format("HH:mm:ss"))
  text(now.format("EEEE, d MMMM yyyy"))
  row {
    input(label: "When?", placeholder: "7:30", bind: clock)
    input(label: "What for?", bind: name)
    button("Add", kind: "main", disabled: good == null, onClick: add)
  }
  table(["Time", "What for", "On"], alarms, row: (one) => [one.clock, one.name, if one.on { "yes" } else { "no" }], bind: chosen, label: "Alarms")
  row {
    button("On or off", disabled: chosen == null, onClick: async () => {
      let one = chosen
      if one == null { return }
      try await db.update<Alarm>(one.id, on: !one.on)
      chosen = null
      alarms = try await allAlarms()
    })
    button("Delete", disabled: chosen == null, onClick: async () => {
      let one = chosen
      if one == null { return }
      try await db.delete<Alarm>(one.id)
      chosen = null
      alarms = try await allAlarms()
    })
  }
}

window Ring(alarm: Alarm) {
  state bright = true
  timer 500 { bright = !bright }

  title("{alarm.clock} {alarm.name}")
  size(420, 200)
  column(background: if bright { "#ffd54a" } else { "#fdecea" }, padding: 6) {
    heading(alarm.clock)
    heading(if alarm.name == "" { "It is time" } else { alarm.name }, level: 2)
  }
  button("I have seen it", kind: "main", onClick: () => close())
}
```

- **Do not ask "is it exactly 07:30:00?"** The timer can miss that second. Ask: is it 07:30 or later, and did it not ring today?
- `last` keeps the day. It is written into the database **before** the window opens. So it does not ring again after a new start of the program.
- "At most ten minutes late" stops old alarms. Who starts the computer at noon does not want the alarm of the morning.
- `mustRing` gets the time from outside. So the test can say what time it is.
- `Ring` changes its color two times a second. A Windows app cannot play a sound yet, so it must be seen.

The program must be open for this. It can be small at the bottom, but not closed.

## Common mistakes

| What you see | Why |
|---|---|
| it rings again and again | `last` is not saved, or only after the window |
| it is wrong by some hours | `app.zone` is missing |

## Try it yourself

- Add a button "In five minutes again".
- Add alarms for one day of the week: `now.format("EEEE")`.

## What you learned

Reading a time from people, ringing once, time as an input for tests, and a window that blinks.

Next: [Time for a break](https://asaan.devatstack.com/tutorials/70-break-reminder).
