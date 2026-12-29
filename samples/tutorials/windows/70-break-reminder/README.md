# 70. Time for a break

Who sits all day gets a bad back. You make a program that counts your work, and then sends you away from the desk for five minutes.

Do [A stopwatch and a timer](https://asaan.devatstack.com/tutorials/68-stopwatch) first.

## Step 1: work, then a window

```js file breaks.an
class Work {
  var minutes: int = 25
  var rest: int = 5
  var done: int = 0
  var next: time? = null // when the next break begins. null: nothing runs
}

fn left(end: time, now: time): string {
  let seconds = math.max(now.secondsUntil(end), 0)
  return "{"{div(seconds, 60)}".padStart(2, "0")}:{"{seconds % 60}".padStart(2, "0")}"
}

test "left" {
  let now = time.of(2026, 3, 9, 10, 0)
  expect(left(now.addSeconds(65), now) == "01:05")
  expect(left(now, now.addSeconds(5)) == "00:00")
}

window Main() {
  state work = Work()
  state now = time.now
  state minutes = "25"

  timer 500 {
    now = time.now
    let next = work.next
    if next == null || now < next { return }
    work.next = null
    work.done += 1
    Break(work).open()
  }

  title("Breaks")
  size(340, 300)
  let next = work.next
  if next == null {
    heading("Ready?")
    input(label: "Minutes of work", bind: minutes)
    button("Begin to work", kind: "main", onClick: () => {
      work.minutes = math.max(int.parse(minutes.trim()) catch 25, 1)
      work.next = time.now.addMinutes(work.minutes)
    })
  } else {
    heading(left(next, now))
    text("until the next break")
    button("Stop", onClick: () => work.next = null)
  }
  text("{work.done} rounds today")
}

window Break(work: Work) {
  title("Time for a break")
  size(420, 200)
  column(background: "#0b5d4e", padding: 6) {
    heading("Stand up")
    text("You have worked for {work.minutes} minutes")
  }
  button("Go on with the work", kind: "main", onClick: () => {
    work.next = time.now.addMinutes(work.minutes)
    close()
  })
}
```

- `Work` is an object that both windows share. When you click "Go on with the work", `Break` writes the next time into it, and `Main` begins to count.
- `let next = work.next` and then `if next == null`: after this check, Asaan knows that `next` is a time.
- `return` in a `timer` ends only this one round. It comes again half a second later.

## Step 2: the break counts too

```js file breaks.an
class Work {
  var minutes: int = 25
  var rest: int = 5
  var done: int = 0
  var next: time? = null // when the next break begins. null: nothing runs
}

fn left(end: time, now: time): string {
  let seconds = math.max(now.secondsUntil(end), 0)
  return "{"{div(seconds, 60)}".padStart(2, "0")}:{"{seconds % 60}".padStart(2, "0")}"
}

test "left" {
  let now = time.of(2026, 3, 9, 10, 0)
  expect(left(now.addSeconds(65), now) == "01:05")
  expect(left(now, now.addSeconds(5)) == "00:00")
}

fn tips(): [string] {
  return ["Look out of the window", "Drink a glass of water", "Walk to the door and back", "Turn your shoulders", "Close your eyes for a moment"]
}

window Main() {
  state work = Work()
  state now = time.now
  state minutes = "25"
  state rest = "5"

  timer 500 {
    now = time.now
    let next = work.next
    if next == null || now < next { return }
    work.next = null
    work.done += 1
    Break(work).open()
  }

  title("Breaks")
  size(340, 300)
  let next = work.next
  if next == null {
    heading("Ready?")
    input(label: "Minutes of work", bind: minutes)
    input(label: "Minutes of rest", bind: rest)
    button("Begin to work", kind: "main", onClick: () => {
      work.minutes = math.max(int.parse(minutes.trim()) catch 25, 1)
      work.rest = math.max(int.parse(rest.trim()) catch 5, 1)
      work.next = time.now.addMinutes(work.minutes)
    })
  } else {
    heading(left(next, now))
    text("until the next break")
    button("Stop", onClick: () => work.next = null)
  }
  text("{work.done} rounds today")
}

window Break(work: Work) {
  state end = time.now.addMinutes(work.rest)
  state now = time.now
  state tip = random.pick(tips()) ?? ""
  computed over = now >= end

  timer 500 { now = time.now }

  title("Time for a break")
  size(420, 220)
  column(background: if over { "#1d4ed8" } else { "#0b5d4e" }, padding: 6) {
    heading(if over { "Back to work" } else { left(end, now) })
    text(tip)
  }
  button(if over { "Go on with the work" } else { "Go on now" }, kind: "main", onClick: () => {
    work.next = time.now.addMinutes(work.minutes)
    close()
  })
}
```

- `Break` has a `state` and a `timer` of its own. They end when the window closes.
- `random.pick` takes one of the tips. Because it is in a `state`, it is chosen once, and does not change all the time.
- After the break, color and text change. But the work does not begin by itself: perhaps you are still in the kitchen.

To try it, write `addSeconds` in place of `addMinutes`. Do not forget to change it back.

## Let it start with Windows

1. Build it: `asaan build breaks.an`.
2. Press the Windows key and R, write `shell:startup`, and press Enter.
3. Put a link to `breaks.exe` into this folder.

## Common mistakes

| What you see | Why |
|---|---|
| the tip changes all the time | it is not in a `state` |
| closing the window of the break stops everything | then no new time is set. Click "Begin to work" again |

## Try it yourself

- After four rounds, make the break 20 minutes long.
- Save the number of rounds for each day, and show a week.

## What you learned

Two windows with one object, a timer in each window, and starting with Windows.

Next: [The weather in a window](https://asaan.devatstack.com/tutorials/71-weather-window).
