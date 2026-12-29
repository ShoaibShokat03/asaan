# 83. A workout timer

30 seconds of jumping, 10 seconds of rest: the phone counts, and you only listen to your body. You learn to measure time in an app, and why simple counting goes wrong.

Do [A counter that you can feel](https://asaan.devatstack.com/tutorials/78-counter-with-buzz) first.

## Step 1: count the seconds

```js file workout.an
class Part {
  name: string
  seconds: int
}

fn plan(): [Part] {
  return [Part("Jump", 30), Part("Rest", 10), Part("Push-ups", 30), Part("Rest", 10), Part("Plank", 30)]
}

screen Main() {
  state parts = plan()
  state now = 0
  state left = plan()[0].seconds
  state runs = false
  computed over = now >= parts.length

  fn start() {
    runs = true
  }

  timer 1000 {
    if !runs || over { return }
    left -= 1
    if left > 0 { return }
    phone.buzz()
    now += 1
    if now < parts.length {
      left = parts[now].seconds
    } else { runs = false }
  }

  title("Workout")
  if over {
    done("Well done!")
    button("Once more", kind: "main", onClick: () => {
      now = 0
      left = parts[0].seconds
    })
  } else {
    heading(parts[now].name)
    counter(left, label: "Seconds")
    progress(float(now), max: float(parts.length), label: "Part {now + 1} of {parts.length}")
    if now + 1 < parts.length { text("Next: {parts[now + 1].name}") }
    if runs { button("Stop", onClick: () => runs = false) }
    else { button("Start", kind: "main", onClick: start) }
  }
}
```

- `plan()` is the list of parts. The screen only knows where it is: `now`.
- `timer 1000` runs each second. It takes one away, and goes on to the next part at 0.
- `runs` stops and starts everything.

## Step 2: be right

Start the app, and compare it with a clock. After some minutes, it is a little late. A `timer` is not a clock: when the phone is busy, one second becomes longer. And the mistakes add up.

So do not count. Write down **when it is over**, and look at the real clock:

```js file workout.an
class Part {
  name: string
  seconds: int
}

fn plan(): [Part] {
  return [Part("Jump", 30), Part("Rest", 10), Part("Push-ups", 30), Part("Rest", 10), Part("Plank", 30)]
}

// How many seconds are left until `end`. A second that has begun still counts.
fn secondsLeft(end: time, now: time): int {
  return if now >= end { 0 } else { now.secondsUntil(end) + 1 }
}

screen Main() {
  state parts = plan()
  state now = 0
  state left = plan()[0].seconds
  state runs = false
  state end = time.now
  computed over = now >= parts.length

  fn start() {
    runs = true
    end = time.now.addSeconds(left)
  }

  timer 200 {
    if !runs || over { return }
    left = secondsLeft(end, time.now)
    if left > 0 { return }
    phone.buzz()
    now += 1
    if now < parts.length {
      left = parts[now].seconds
      end = time.now.addSeconds(left)
    } else { runs = false }
  }

  title("Workout")
  if over {
    done("Well done!")
    button("Once more", kind: "main", onClick: () => {
      now = 0
      left = parts[0].seconds
    })
  } else {
    heading(parts[now].name)
    counter(left, label: "Seconds")
    progress(float(now), max: float(parts.length), label: "Part {now + 1} of {parts.length}")
    if now + 1 < parts.length { text("Next: {parts[now + 1].name}") }
    if runs { button("Stop", onClick: () => runs = false) }
    else { button("Start", kind: "main", onClick: start) }
  }
}
```

- `end` is the moment when this part is over.
- `now.secondsUntil(end)` counts whole seconds. The one that has just begun counts too, so `+ 1`.
- The timer runs five times in a second now. It only looks at the clock, so it does not matter if one time is late.
- After "Stop", `left` stays. "Start" makes a new `end` from it.

Remember this for every timer, game and clock that you make.

## Step 3: help while you move

```js file workout.an
class Part {
  name: string
  seconds: int
}

fn plan(): [Part] {
  return [Part("Jump", 30), Part("Rest", 10), Part("Push-ups", 30), Part("Rest", 10), Part("Plank", 30)]
}

// How many seconds are left until `end`. A second that has begun still counts.
fn secondsLeft(end: time, now: time): int {
  return if now >= end { 0 } else { now.secondsUntil(end) + 1 }
}

screen Main() {
  state parts = plan()
  state now = 0
  state left = plan()[0].seconds
  state runs = false
  state end = time.now
  computed over = now >= parts.length

  fn start() {
    runs = true
    end = time.now.addSeconds(left)
  }
  fn go(to: int) {
    now = to
    if now < parts.length {
      left = parts[now].seconds
      end = time.now.addSeconds(left)
    } else { runs = false }
  }

  timer 200 {
    if !runs || over { return }
    let before = left
    left = secondsLeft(end, time.now)
    if left < before && left > 0 && left <= 3 { phone.buzz() }
    if left > 0 { return }
    phone.buzz()
    go(now + 1)
    if over { celebrate() }
  }

  title("Workout")
  if over {
    done("Well done!")
    button("Once more", kind: "main", onClick: () => {
      now = 0
      left = parts[0].seconds
    })
  } else {
    heading(parts[now].name)
    counter(left, label: "Seconds")
    progress(float(now), max: float(parts.length), label: "Part {now + 1} of {parts.length}")
    if now + 1 < parts.length { text("Next: {parts[now + 1].name}") }
    if runs { button("Stop", onClick: () => runs = false) }
    else { button("Start", kind: "main", onClick: start) }
    row {
      button("Back", disabled: now == 0, onClick: () => go(now - 1))
      button("Skip", onClick: () => go(now + 1))
    }
  }
}
```

- The phone shakes in the last three seconds, so you can get ready without looking at it.
- `left < before` makes it shake once for each second, and not five times.
- `go` is the only place that changes the part. "Skip", "Back" and the timer all use it.

## Good to know

The timer runs while the app can be seen. When the screen is off, it stands still. But `end` is still right: when you open the app again, it is at the right place, or goes on with the next part. For a signal while the app is closed, take a reminder, as in [An app that reminds you](https://asaan.devatstack.com/tutorials/21-reminder-app).

## Common mistakes

| What you see | Why |
|---|---|
| the app is late after ten minutes | it counts, in place of looking at the clock |
| it shakes all the time | the timer runs five times in a second. Look if the second has changed |

## Try it yourself

- Let the person choose how long each part is.
- Save each finished workout, and show the days, as in [Beads, and days in a row](https://asaan.devatstack.com/tutorials/81-habit-counter).

## What you learned

`timer`, the end time in place of counting, `secondsUntil`, and one function for all changes.

Next: [Voice notes](https://asaan.devatstack.com/tutorials/84-voice-notes).
