# 25. A level and a compass

You make a tool for the pocket: it says if a table is level, shakes the phone when it is, and shows where north is.

## Step 1: is it level?

Make a file `level.an`:

```js file level.an
app.name("Level")

screen Main() {
  state tilt = 0
  state turn = 0
  sensor("tilt", bind: tilt)
  sensor("turn", bind: turn)
  computed flat = math.abs(tilt) <= 1 && math.abs(turn) <= 1

  title("Level")
  if flat { done("It is level") } else { heading("Not level yet") }
  text("Up and down: {tilt} degrees")
  text("Left and right: {turn} degrees")
}
```

```text
asaan dev level.an
```

Press **+** and **−** beside "Sensor: tilt" and "Sensor: turn". These are the two directions:

| Sensor | 0 | Other numbers |
|---|---|---|
| `tilt` | the phone lies flat | 90 when it stands |
| `turn` | left and right are at the same height | more than 0: the right side is lower. Less than 0: the left side |

A hand is never quite still. So `flat` allows one degree in each direction, and `math.abs` takes away the minus.

## Step 2: shake, and a compass

This is the complete app:

```js file level.an
app.name("Level and compass")
app.color("#2b4c9b")

fn direction(degrees: int): string {
  let names = ["North", "North-east", "East", "South-east", "South", "South-west", "West", "North-west"]
  return names[div(degrees + 22, 45) % 8]
}

fn advice(turn: int): string {
  if turn > 1 { return "The right side is too low" }
  if turn < -1 { return "The left side is too low" }
  return "Left and right are good"
}

screen Main() {
  state tilt = 0
  state turn = 0
  state way = 0
  state was = false
  state buzz = true
  sensor("tilt", bind: tilt)
  sensor("turn", bind: turn)
  sensor("compass", bind: way)
  computed flat = math.abs(tilt) <= 1 && math.abs(turn) <= 1

  timer 300 {
    if flat && !was && buzz { phone.buzz() }
    was = flat
  }

  title("Level and compass")
  tabs {
    tab("Level", icon: "check") {
      if flat { done("It is level") } else { heading("Not level yet") }
      text(advice(turn))
      row {
        stat("Up and down", "{tilt}°")
        stat("Left and right", "{turn}°")
      }
      switch(label: "Shake the phone when it is level", bind: buzz)
    }
    tab("Compass", icon: "pin") {
      if way < 0 {
        alert("This phone has no compass", kind: "warning")
      } else {
        heading(direction(way))
        ring(float(way), label: "{way} degrees", max: 360)
        text("Hold the phone flat, and away from metal.")
      }
    }
  }
}
```

- **`timer 300`** runs its code about three times a second. It shakes the phone when it gets level. `was` remembers how it was before, so that the phone shakes once, and not all the time.
- `phone.buzz()` works only in a `timer` or an event, not directly in the screen.
- **`compass`** gives 0 for north, 90 for east, 180 for south and 270 for west.
- **`direction`** makes a word from it. There are 8 names, so each one has 45 degrees. North goes from 338 to 22. That is why 22 is added first. `div` divides whole numbers, and `% 8` brings the last part back to north.
- **Some phones have no compass**, often the cheap ones. Then the number is `-1`, and the app says it.

## Try the words

You can try a function without a phone. Put this into another file, together with `direction`, and run it with `asaan run`:

```text
for d in [0, 23, 90, 181, 359] { print("{d} {direction(d)}") }
```

It should print North, North-east, East, South and North.

## What you learned

| | |
|---|---|
| `sensor("tilt", ...)`, `"turn"`, `"compass"` | how the phone is held |
| `timer 300 { }` | looks again and again |
| `phone.buzz()` | shakes the phone |
| `div(a, b)` | divides whole numbers |

Next: [Where does my money go?](https://asaan.devatstack.com/tutorials/26-expenses).
