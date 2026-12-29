# 68. A stopwatch and a timer

How long does your tea take? You make a stopwatch with laps, and a timer that opens a window when the time is over.

You need to know [windows](https://asaan.devatstack.com/tutorials/16-windows-app).

## Step 1: count the time

```js file stopwatch.an
// The thousandths of a second from `a` to `b`, which comes later.
fn between(a: time, b: time): int {
  return a.secondsUntil(b) * 1000 + (b.millisecond - a.millisecond + 1000) % 1000
}

test "between" {
  let a = try time.parse("2026-03-09 10:00:00.900", "yyyy-MM-dd HH:mm:ss.SSS")
  let b = try time.parse("2026-03-09 10:00:02.100", "yyyy-MM-dd HH:mm:ss.SSS")
  expect(between(a, b) == 1200)
  expect(between(a, a) == 0)
}

// 83000 thousandths of a second become "01:23.0"
fn clock(ms: int): string {
  let tenths = div(ms, 100)
  let seconds = div(tenths, 10)
  return "{"{div(seconds, 60)}".padStart(2, "0")}:{"{seconds % 60}".padStart(2, "0")}.{tenths % 10}"
}

test "clock" {
  expect(clock(83000) == "01:23.0")
  expect(clock(999) == "00:00.9")
}

window Main() {
  state start: time? = null // null: it stands still
  state before = 0 // what was counted until the last stop
  state now = time.now
  computed passed = before + (if start == null { 0 } else { between(start, now) })

  timer 50 {
    if start != null { now = time.now }
  }

  fn go() {
    now = time.now
    start = now
  }
  fn stop() {
    if start == null { return }
    now = time.now
    before += between(start, now)
    start = null
  }

  title("Stopwatch")
  size(360, 420)
  heading(clock(passed))
  row {
    if start == null { button("Start", kind: "main", onClick: go) } else { button("Stop", kind: "main", onClick: stop) }
    button("Zero", disabled: start != null || before == 0, onClick: () => {
      before = 0
    })
  }
}
```

- **Do not count the ticks of the timer.** `timer 50` runs about 20 times a second, but never exactly. After an hour, you would be wrong by minutes.
- Keep the time of the start, and look at the clock. Then a slow computer changes nothing.
- `before` keeps what was counted until the last stop. So "Start" can go on.
- `secondsUntil` gives whole seconds. `between` adds the thousandths.
- `div(seconds, 60)` is a whole number, and `padStart(2, "0")` makes `07` out of `7`.

## Step 2: laps

```js file stopwatch.an
// The thousandths of a second from `a` to `b`, which comes later.
fn between(a: time, b: time): int {
  return a.secondsUntil(b) * 1000 + (b.millisecond - a.millisecond + 1000) % 1000
}

test "between" {
  let a = try time.parse("2026-03-09 10:00:00.900", "yyyy-MM-dd HH:mm:ss.SSS")
  let b = try time.parse("2026-03-09 10:00:02.100", "yyyy-MM-dd HH:mm:ss.SSS")
  expect(between(a, b) == 1200)
  expect(between(a, a) == 0)
}

// 83000 thousandths of a second become "01:23.0"
fn clock(ms: int): string {
  let tenths = div(ms, 100)
  let seconds = div(tenths, 10)
  return "{"{div(seconds, 60)}".padStart(2, "0")}:{"{seconds % 60}".padStart(2, "0")}.{tenths % 10}"
}

test "clock" {
  expect(clock(83000) == "01:23.0")
  expect(clock(999) == "00:00.9")
}

window Main() {
  state start: time? = null // null: it stands still
  state before = 0 // what was counted until the last stop
  state now = time.now
  computed passed = before + (if start == null { 0 } else { between(start, now) })
  state laps: [int] = []

  timer 50 {
    if start != null { now = time.now }
  }

  fn go() {
    now = time.now
    start = now
  }
  fn stop() {
    if start == null { return }
    now = time.now
    before += between(start, now)
    start = null
  }

  title("Stopwatch")
  size(360, 420)
  heading(clock(passed))
  row {
    if start == null { button("Start", kind: "main", onClick: go) } else { button("Stop", kind: "main", onClick: stop) }
    button("Lap", disabled: start == null, onClick: () => laps.add(passed))
    button("Zero", disabled: start != null || before == 0, onClick: () => {
      before = 0
      laps = []
    })
  }
  list(laps.map((lap) => clock(lap)), label: "Laps")
}
```

A `list` shows texts or objects. `laps` has numbers, so `map` makes texts of them.

## Step 3: a timer that counts down

```js file stopwatch.an
// The thousandths of a second from `a` to `b`, which comes later.
fn between(a: time, b: time): int {
  return a.secondsUntil(b) * 1000 + (b.millisecond - a.millisecond + 1000) % 1000
}

test "between" {
  let a = try time.parse("2026-03-09 10:00:00.900", "yyyy-MM-dd HH:mm:ss.SSS")
  let b = try time.parse("2026-03-09 10:00:02.100", "yyyy-MM-dd HH:mm:ss.SSS")
  expect(between(a, b) == 1200)
  expect(between(a, a) == 0)
}

// 83000 thousandths of a second become "01:23.0"
fn clock(ms: int): string {
  let tenths = div(ms, 100)
  let seconds = div(tenths, 10)
  return "{"{div(seconds, 60)}".padStart(2, "0")}:{"{seconds % 60}".padStart(2, "0")}.{tenths % 10}"
}

test "clock" {
  expect(clock(83000) == "01:23.0")
  expect(clock(999) == "00:00.9")
}

window Main() {
  state start: time? = null // null: it stands still
  state before = 0 // what was counted until the last stop
  state now = time.now
  computed passed = before + (if start == null { 0 } else { between(start, now) })
  state laps: [int] = []
  state minutes = "5"
  state end: time? = null
  computed left = if end == null || now >= end { 0 } else { between(now, end) }

  timer 50 {
    if start == null && end == null { return }
    now = time.now
    if end != null && now >= end {
      end = null
      Done().open()
    }
  }

  fn go() {
    now = time.now
    start = now
  }
  fn stop() {
    if start == null { return }
    now = time.now
    before += between(start, now)
    start = null
  }

  title("Stopwatch")
  size(360, 420)
  tabs {
    tab("Stopwatch") {
      heading(clock(passed))
      row {
        if start == null { button("Start", kind: "main", onClick: go) } else { button("Stop", kind: "main", onClick: stop) }
        button("Lap", disabled: start == null, onClick: () => laps.add(passed))
        button("Zero", disabled: start != null || before == 0, onClick: () => {
          before = 0
          laps = []
        })
      }
      list(laps.map((lap) => clock(lap)), label: "Laps")
    }
    tab("Timer") {
      heading(clock(left))
      input(label: "Minutes", bind: minutes)
      if end == null {
        button("Begin", kind: "main", onClick: () => {
          let count = float.parse(minutes.trim()) catch 0.0
          if count > 0.0 && count <= 600.0 { end = time.now.addSeconds(int(math.round(count * 60.0))) }
        })
      } else { button("Stop the timer", onClick: () => end = null) }
    }
  }
}

window Done() {
  title("The time is over")
  size(320, 140)
  heading("The time is over")
  button("Good", kind: "main", onClick: () => close())
}
```

- Here too, we keep a time: `end`. What is left is the way from `now` to `end`.
- `float.parse` allows `1.5` minutes. A text that is no number gives 0, and then nothing starts.
- When the time is over, `end` becomes `null` **first**. Else the timer would open a new window 20 times a second.

## Common mistakes

| What you see | Why |
|---|---|
| it is slow after an hour | you count ticks |
| many windows open | the state must change before the window opens |

## Try it yourself

- Mark the fastest lap.
- Add three buttons for 3, 5 and 10 minutes.

## What you learned

`timer`, measuring with the clock, `div` and `padStart`, and tabs.

Next: [A clock with alarms](https://asaan.devatstack.com/tutorials/69-alarm-clock).
