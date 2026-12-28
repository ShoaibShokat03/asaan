# 24. A step counter

You make an app that counts your steps, keeps them for each day, and draws a chart. You learn how an app reads a sensor of the phone.

It helps when you did [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) before.

## Step 1: read the sensor

Make a file `steps.an`:

```js file steps.an
app.name("My steps")

screen Main() {
  state walked = 0
  sensor("steps", bind: walked)

  title("My steps")
  if walked < 0 {
    alert("This phone cannot count steps, or you did not allow it", kind: "warning")
  } else {
    ring(float(walked), label: "Goal: 5000 steps", max: 5000)
    text("{walked} steps since you opened this screen")
  }
}
```

Start it:

```text
asaan dev steps.an
```

Your computer has no step sensor. So the phone on your computer shows two buttons, **−** and **+**. Press **+** and see the number go up.

- **`sensor("steps", bind: walked)`** puts the number into the `state` `walked`, again and again. It shows nothing itself on a real phone.
- The number begins with 0 when the screen opens.
- **`-1` means: there is no such sensor**, or the person did not allow it. Android asks the person before an app may count steps. Always say what is wrong, as here.
- `ring` shows how much of the goal is done.

## Step 2: keep the steps of each day

The number of the sensor is gone when the app closes. So the steps go into a table on the phone, with one row for each day. This is the complete app:

```js file steps.an
app.name("My steps")
app.color("#0a5c4c")

class Day {
  id: int
  day: string
  steps: int
}

table days of Day on phone {
  id: auto
  day: unique, max 10
}

screen Main() {
  let today = time.today.format("yyyy-MM-dd")
  state saved = try await db.all<Day>(sort: "-day", take: 7)
  state before = (try await db.one<Day>((day) => day.day == time.today.format("yyyy-MM-dd")))?.steps ?? 0
  state walked = 0
  sensor("steps", bind: walked)
  computed total = before + math.max(walked, 0)

  async fn keep() fails {
    before = total
    walked = 0
    try await db.save<Day>(by: "day", day: today, steps: before)
    saved = try await db.all<Day>(sort: "-day", take: 7)
  }

  title("My steps")
  if walked < 0 { alert("This phone cannot count steps, or you did not allow it", kind: "warning") }
  ring(float(total), label: "Goal: 5000 steps", max: 5000)
  counter(total, label: "Steps today")
  if total >= 5000 { done("You did it!") }
  button("Save my walk", kind: "main", icon: "check", disabled: walked <= 0, onClick: async () => {
    try await keep()
    toast("Saved")
  })

  heading("The last days", level: 2)
  if saved.length == 0 {
    text("Nothing saved yet")
  } else {
    let shown = saved.reverse()
    chart(shown.map((day) => day.day.slice(8)), shown.map((day) => float(day.steps)), label: "Steps each day")
    for day in saved { item(day.day, text: "{day.steps} steps", icon: "calendar") }
  }
}
```

- **`day: unique`** says that each day is only once in the table.
- **`db.save<Day>(by: "day", ...)`** changes the row of today, or makes it when it is not there yet.
- `before` has the steps that are saved already. `total` is `before` and what the sensor counted since then. `computed` works it out again by itself after each step.
- After saving, `walked = 0` starts the sensor again from zero. Else the same steps would be counted twice.
- `take: 7` gets at most seven days, the newest first. `reverse()` turns them around for the chart.

## Good to know

- **The app counts only while you see it.** With the phone in your pocket and the screen off, no steps are counted. A counter that runs all day is not possible yet.
- Press "Save my walk" before you close the app.
- The sensor needs very little battery, but the screen that is on needs much.
- After midnight, open the app again, so that a new day begins.

Try it on a real phone, as in [Finish your app](https://asaan.devatstack.com/tutorials/23-finish-your-app). Walk some steps with the phone in your hand.

## What you learned

| | |
|---|---|
| `sensor("steps", bind: walked)` | a sensor puts its number into a `state` |
| `walked < 0` | this phone has no such sensor |
| `walked = 0` | start again from zero |
| `db.save<Day>(by: "day", ...)` | one row for each day |

More is in the guide: [Sensors and the phone](https://asaan.devatstack.com/guide/phone-sensors). Next: [A level and a compass](https://asaan.devatstack.com/tutorials/25-level-and-compass).
