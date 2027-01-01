# Sensors and the phone

A phone knows how it is held, how light it is, and where it is. An app can use that, and it can share, print and lock.

## Sensors

`sensor` puts a number into a `state`, again and again. It shows nothing itself:

```js check
screen Main() {
  state walked = 0
  state light = 0
  sensor("steps", bind: walked)
  sensor("light", bind: light)

  title("Walk")
  ring(float(walked), label: "Steps", max: 5000)
  if light >= 0 && light < 10 { text("It is dark here") }
}
```

| Write | The number |
|---|---|
| `sensor("steps", ...)` | the steps since the screen opened |
| `sensor("shake", ...)` | how many times the phone was shaken |
| `sensor("light", ...)` | the light: about 5 at night, 300 in a room, more than 10000 in the sun |
| `sensor("near", ...)` | 1 when something is close to the screen, like an ear. Else 0 |
| `sensor("tilt", ...)` | 0 when the phone lies flat, 90 when it stands |
| `sensor("turn", ...)` | 0 when it is level, more to the right, less than 0 to the left |
| `sensor("compass", ...)` | 0 is north, 90 east, 180 south, 270 west |

- **Not every phone has every sensor.** Then the number is `-1`. The same when the person does not allow the steps. `tilt` and `turn` can really be `-1` too, but almost every phone has them.
- A sensor works only while its screen can be seen. So `steps` does not count while the phone is in a pocket with the screen off.
- To start again from zero, write `walked = 0` in an event.
- On your computer two buttons change the number.

- To keep the steps of each day, save them in a table. See [A step counter](../tutorials/24-step-counter.md).
- The sensors need little battery. The screen that is on needs much.

## An example for each sensor

### Shake: the next one

`shake` goes up by one each time. Here it chooses a sentence:

```js check
screen Main() {
  let words = ["Start small", "Ask when you do not know", "Rest is work too"]
  state shakes = 0
  sensor("shake", bind: shakes)

  title("A good word")
  heading(words[math.max(shakes, 0) % words.length])
  text("Shake the phone for the next one")
}
```

`math.max(shakes, 0)` makes 0 from the `-1` of a phone without this sensor.

### Light: is it too dark to read?

The numbers go from 0 to more than 10000:

```js check
screen Main() {
  state light = 0
  sensor("light", bind: light)

  title("Reading lamp")
  if light < 0 { text("This phone cannot measure light") }
  else if light < 50 { alert("Too dark to read. Turn on a lamp", kind: "warning") }
  else { alert("Good light", kind: "good") }
}
```

### Near: count push-ups

Put the phone on the floor below you. Each time you come close, it counts one:

```js check
screen Main() {
  state near = 0
  state was = 0
  state count = 0
  sensor("near", bind: near)

  timer 200 {
    if near == 1 && was == 0 { count += 1 }
    was = near
  }

  title("Push-ups")
  counter(count, label: "Done")
  button("Start again", onClick: () => count = 0)
}
```

`was` remembers how it was before. So one time close counts once.

### Tilt and turn: is the table level?

Both are 0 when the phone lies flat:

```js check
screen Main() {
  state tilt = 0
  state turn = 0
  sensor("tilt", bind: tilt)
  sensor("turn", bind: turn)

  title("Level")
  if math.abs(tilt) <= 1 && math.abs(turn) <= 1 { done("It is level") }
  else { text("{tilt} degrees up and down, {turn} to the side") }
}
```

### Compass: where is north?

The number is in degrees, from 0 to 359:

```js check
fn direction(degrees: int): string {
  let names = ["North", "East", "South", "West"]
  return names[div(degrees + 45, 90) % 4]
}

screen Main() {
  state way = 0
  sensor("compass", bind: way)

  title("Compass")
  if way < 0 { text("This phone has no compass") } else { heading(direction(way)) }
}
```

Hold the phone flat, and away from metal. Many cheap phones have no compass.

## Copy, share, print, place and unlock

```js check
screen Main() {
  state city = "Not known yet"
  state open = false

  title("My shop")
  text(city)
  button("Copy the number", onClick: () => copy("0300 1234567"))
  button("Share", onClick: () => share("Look at this shop: https://example.com"))
  button("Print the bill", onClick: () => printPage("Bill 12", text: "Tea: 100\nBread: 50"))
  button("Buzz", onClick: () => phone.buzz())
  button("Where am I?", onClick: async () => {
    let place = await phone.place()
    if place == null { return }
    city = "{place.latitude}, {place.longitude}"
  })
  button("Open my notes", onClick: async () => {
    open = await phone.unlock("Open your notes")
  })
  if open { text("Only you can read this") }
}
```

| Write | What it does |
|---|---|
| `copy(text)` | the person can paste the text in any app |
| `share(text)` | shows the apps that can send the text |
| `printPage(title, text: ...)` | opens the printing of the phone. It can also save a PDF |
| `phone.buzz()` | shakes the phone for a moment |
| `await phone.place()` | gives where the phone is, or `null` |
| `await phone.unlock(why)` | asks for the finger, the face or the PIN. `true` when it was right |

- Use them only in events, not directly in the screen.
- **`phone.place()`** has `latitude`, `longitude`, and `within`: so many meters it can be wrong. It needs up to 25 seconds, longer inside a house. It gives `null` when the person does not allow it, when the location is off, or when nothing is found.
- **`phone.unlock`** gives `false` when the person stops, or when the phone has no screen lock. It hides something on the screen of this phone. It is not a login: your server cannot know about it.
- The phone asks the person before it gives the place, the first time.
- On your computer the place is always Lahore, and a question takes the place of the finger. `share` and `printPage` write the text where `asaan run` was started.

## Speak, undo, and the screen

**This needs the next version of Asaan, after 0.9.4.**

```js check
screen Main() {
  state names = ["Milk", "Bread"]
  state last = ""

  title("Shopping")
  for name in names {
    item(name, icon: "trash", onClick: () => {
      last = name
      names = names.filter((n) => n != name)
      toast("{name} deleted", undo: () => names = [...names, last])
    })
  }
  button("Read it to me", onClick: () => speak(names.join(", ")))
  button("Cook", onClick: () => Cook().open())
}

screen Cook() {
  title("Tea")
  phone.stayOn(true)
  phone.turned(true)
  phone.light(100)
  text("Boil the water, and wait three minutes.")
}
```

| Write | Where | What it does |
|---|---|---|
| `toast(text, undo: putBack)` | in an event | a text with the button "Undo" for a few seconds. `button: "Put back"` is your own word |
| `speak(text)` | in an event | the phone reads the text aloud. A new text takes the place of the old one |
| `await phone.savingPower()` | in an event | `true` when the phone saves battery. Then do less |
| `await phone.listen()` | in an event | the person speaks, and you get the text. `null` when nothing was heard |
| `phone.stayOn(true)` | in the screen | the phone does not go dark while this screen is open |
| `phone.turned(true)` | in the screen | this screen is wide, as for a film |
| `phone.light(100)` | in the screen | how bright this screen is, from 1 to 100. `0` is the phone's own light |

The last three count for one screen only. They can use a `state`, like `phone.stayOn(playing)`. On your computer, only `phone.turned` can be seen.

### The person speaks

```js check
screen Main() {
  state words = ""

  title("Shopping")
  input("What do you need?", bind: words)
  button("Say it", onClick: async () => {
    words = await phone.listen() ?? words
  })
}
```

The phone shows its own window for speaking, in the language of the phone. So your app needs no permission for the microphone. The phone can send the voice to its maker to understand it. A few phones cannot listen: then the phone says so, and you get `null`. On your computer, a question takes the place of the voice.

## The icon, texts from other apps, and a lock

**This needs the next version of Asaan, after 0.9.4.** Write these lines outside the screens:

```js check
app.shortcut("New note", open: Write())
app.takeShared(Write())
app.lock(after: "5 minutes")

screen Main() {
  title("Notes")
  button("New", onClick: () => Write().open())
}

screen Write(shared: string = "") {
  state words = shared
  title("New note")
  input("Text", bind: words)
}
```

- **`app.shortcut`** is a line that comes when the person presses the icon of the app for a while. At most 4.
- **`app.takeShared`** puts your app in the list that other apps show for "Share". The text is in `shared`. It comes from another app, so show it first, and save it only when the person says so. On your computer, press F6: it takes the text that you copied last.
- **`app.lock`** covers the app until the finger, the face or the PIN of the phone was right: at the start, and when the person was away for longer. `app.lock()` asks each time. A phone without a screen lock opens the app at once. It is not a login. On your computer it does nothing.

**Step by step:** [A step counter](../tutorials/24-step-counter.md), and [a level and a compass](../tutorials/25-level-and-compass.md)
