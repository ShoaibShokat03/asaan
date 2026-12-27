# Phone apps

You write the screens of a phone app with `screen`, and see them in a phone on your computer. The buttons and fields are real ones. There is no browser and no web page inside.

This part is new. The phone on your computer works on Windows, and you make the app for a real Android phone there too, see [On a real phone](#on-a-real-phone). There are no apps for the iPhone yet. Screens can also [ask your server, with a login](#ask-your-server).

```js check
screen Main() {
  title("Counter")
  state count = 0

  heading("Count: {count}")
  button("Add", kind: "main", onClick: () => count += 1)
}
```

Try it with `asaan run counter.an`. With `asaan dev counter.an` the phone opens again after every change.

The app starts with the screen `Main`. When `count` changes, the screen changes by itself, as in a [page](live-screens.md).

## The phone on your computer

| Key | What it does |
|---|---|
| Escape | goes back, like the back button of a phone |
| F2 | a larger phone, and small again |
| F3 | turns the phone |
| F4 | changes between light and dark |

The X of the window closes the whole app.

## The parts

| Write | What it shows |
|---|---|
| `title("Notes")` | the title in the bar at the top. With `large: true` it is large above the parts, and gets small when the person scrolls |
| `text("Hello")`, `heading("Notes", level: 2)` | text |
| `button("Save", icon: "check", onClick: save)` | a button. With `kind: "main"` it has the main color, with `"danger"` red words. The `icon` can be left out |
| `input(label: "Name", bind: name)` | a text field |
| `textarea(label: "Notes", bind: notes)` | a field with many lines |
| `checkbox(label: "Done", bind: done)` | a box to check |
| `switch(label: "News", bind: news)` | on or off |
| `select(label: "Size", options: ["Small", "Big"], bind: size)` | one of several |
| `list(names, onOpen: (name) => show(name))` | a long list. One tap opens a line |
| `item("Ali", text: "Lahore", icon: "user", onClick: open)` | one ready row. Everything after the title can be left out, and `image` shows a picture instead of the icon |
| `card("Tea of the day") { }` | parts together in a thin round frame |
| `stat("Sales", "1,250", change: 12)` | a card with a large number. `change` is in percent: green when it is more, red when it is less. It can be left out |
| `icon("star", color: "#b7791f")` | one of the [icons of Asaan](design.md) |
| `tabs { tab("Home", icon: "home") { } }` | tabs. Directly in the screen they are at the bottom, see below |
| `image("logo.png", label: "Our logo")` | a picture |
| `shimmer { }` | grey shapes of the parts inside, while something is loading |
| `tour([["Save", "Press it to save"]])` | shows a new person around, see below |
| `divider()` | a thin line |
| `column(gap: 2) { }`, `row(gap: 2) { }` | parts below or beside each other |

They work as in a [Windows app](windows-apps.md#the-parts). `size`, `menu`, `table` and `key` do not exist on a phone. When not everything fits, the screen scrolls.

## Icon, first picture and color

```text
app.name("Tea House")
app.icon("logo.png")
app.color("#a63e14")
app.version("1.2.0")
```

- `app.icon` is a .png or .jpg beside your program, best 512 by 512. Asaan makes the round icon of the phone from it, and the first picture that is shown while the app starts. Without it, the icon is the first letter of the name.
- [Dates and times](time.md) use the clock of the phone. `app.zone("+05:00")` chooses another one.
- `app.color` is the main color: main buttons, switches, the open tab, and the first picture. The dark look gets a lighter one by itself. Without it, the color is green.

## Tabs at the bottom

Write `tabs` directly in a screen, and they stand at the bottom, as in most phone apps. What is outside of `tabs` is shown with every tab:

```js check
class Tea {
  name: string
  about: string
}

screen Main() {
  state teas = [Tea("Green tea", "Fresh, from Hunza"), Tea("Kahwa", "With almonds")]
  state orders: [string] = []
  state news = true

  title("Tea House")
  tabs {
    tab("Menu", icon: "cup") {
      card("Tea of the day") {
        text("Kahwa with almonds and honey.")
        button("Order", kind: "main", icon: "cart", onClick: () => orders.add("Kahwa"))
      }
      for tea in teas {
        item(tea.name, text: tea.about, icon: "cup", onClick: () => orders.add(tea.name))
      }
    }
    tab("Orders", icon: "cart") {
      list(orders, text: (o) => "On its way", icon: (o) => "clock", label: "Your orders", empty: "No orders yet")
    }
    tab("Settings", icon: "settings") {
      switch(label: "News from the shop", bind: news)
    }
  }
}
```

- Three to five tabs with one short word are best.
- Inside a `card`, `row` or `column`, `tabs` stand above their parts.
- `list` can have a second `text` and an `icon` for each row, and `empty`: what it says when there is nothing.
- For a few rows take `for` with `item`. For hundreds take `list`: it makes only the rows that can be seen.

## Groups, suggestions and a tour

```js check
class Task {
  text: string
  day: string
}

screen Main() {
  let cities = ["Lahore", "Karachi", "Multan", "Islamabad"]
  state city = ""
  state tasks = [Task("Buy milk", "Today"), Task("Call Sara", "Today"), Task("Pay the rent", "Friday")]

  title("My week", large: true)
  tour([
    ["City", "Write the first letters of your city"],
    ["Add", "Press it for a new task"],
  ])
  row {
    stat("Tasks", "{tasks.length}")
    stat("Done", "80", change: 5)
  }
  input(label: "City", bind: city, suggest: cities)
  button("Add", onClick: () => tasks.add(Task("New task", "Friday")))
  list(tasks, row: (task) => task.text, group: (task) => task.day)
}
```

- **Groups:** `group` gives the title of the group of an item. The titles stay at the top while their rows scroll. Sort the list first, because a title comes each time the group changes.
- **Suggestions:** `suggest` is a list of words. While a person writes, up to six of them that fit are shown below the field. The person can also write something else.
- **Tour:** each step has a title and a text. When the title is the text of a button, field or tab, a frame shows where that part is. The phone shows a tour once. When you change its texts, it comes once more. The phone on your computer shows it at each start, so you can try it.

## Choose, rate and write

```js check
screen Main() {
  state cups = 2
  state sugar = 1
  state stars = 0
  state size = "Small"
  state pay = "Cash"
  state extras: [string] = []
  state words: [string] = []
  state liked = false
  state day = ""

  title("Order tea")
  stepper(label: "Cups", min: 1, max: 9, bind: cups)
  slider(label: "Sugar", max: 5, bind: sugar)
  choice(label: "Size", options: ["Small", "Big"], bind: size)
  radio(label: "Pay with", options: ["Cash", "Card"], bind: pay)
  chips(label: "With", options: ["Milk", "Mint"], bind: extras)
  tags(label: "Notes for the kitchen", bind: words)
  input(label: "Day", type: "date", bind: day)
  rating(label: "How was the last one?", bind: stars)
  like(label: "My favourite shop", bind: liked)
  slideTo("Slide to order", onClick: () => {
    toast("Your order is sent")
    celebrate()
  })
}
```

| Write | What it shows | The `state` is |
|---|---|---|
| `slider(label: "Volume", max: 100, bind: volume)` | a line with a knob. Also `min` and `step` | a whole number |
| `stepper(label: "Cups", min: 1, max: 9, bind: cups)` | a number with less and more. Also `step` | a whole number |
| `rating(label: "How was it?", bind: stars)` | five stars. `max` changes how many | a whole number |
| `choice(label: "Size", options: ["Small", "Big"], bind: size)` | a few options side by side | text |
| `radio(label: "Size", options: ["Small", "Big"], bind: size)` | the options below each other | text |
| `chips(label: "With", options: ["Milk", "Sugar"], bind: extras)` | options, and several can be chosen | a list of text |
| `tags(label: "Words", bind: words)` | words that the person writes. A tap takes one away | a list of text |
| `like(label: "I like it", bind: liked)` | a heart | true or false |
| `input(label: "Day", type: "date", bind: day)` | the calendar of the phone, like `2026-12-31`. With `"time"` its clock, like `09:30`. With `"search"` a field for searching | text |
| `slideTo("Slide to pay", onClick: pay)` | a knob to move to the other end, so nobody does it by accident | |

Two short words for events:

- `toast("Saved")` shows a small text for a moment.
- `celebrate()` lets colored paper fall once, for example after an order. The phone on your computer does not show it.

## Numbers, charts and messages

```js check
screen Main() {
  title("My shop")
  row {
    ring(70, label: "Goal")
    ring(12, label: "Orders", max: 40)
  }
  progress(40, label: "Packed")
  counter(1250, label: "Visitors")
  chart(["May", "June", "July"], [120, 150, 90], label: "Sales")
  spark([3, 5, 4, 8], label: "This week")
  heat([0, 2, 5, 1, 3, 0, 4], label: "Orders each day")
  steps(["Cart", "Address", "Pay"], at: 1)
  bubble("Is it ready?")
  bubble("Yes, come!", mine: true)
  qr("https://example.com", label: "Our website")
}
```

| Write | What it shows |
|---|---|
| `ring(70, label: "Steps")`, `progress(40, label: "Done")` | how much is done, as a ring or a line. It is of 100, or of `max` |
| `counter(1250, label: "Visitors")` | a large number that counts up to its new value |
| `chart(["May", "June"], [120, 150], label: "Sales")` | bars. With `kind: "line"` a line |
| `spark([3, 5, 4, 8], label: "This week")` | a small line without names |
| `heat([0, 2, 5, 1], label: "This month")` | a square for each day, darker when the number is larger |
| `steps(["Cart", "Address", "Pay"], at: 1)` | where the person is. The first step is 0 |
| `badge("New", kind: "good")`, `alert("Saved", kind: "good")` | a small word, or a message in the screen. `kind`: `"info"`, `"good"`, `"warning"` or `"bad"` |
| `done("Order sent")`, `loading("One moment")` | a large check mark, or a turning ring with a text |
| `ticker("Sale today")` | a text that moves sideways |
| `avatar("Sara Khan")`, `avatars(["Sara Khan", "Ali"])` | the first letters of a name in a circle, or its `image`. And several people |
| `bubble("Hello", mine: true)` | a message of a chat. Without `mine` it is from the other person |
| `qr("https://example.com", label: "Our website")` | a QR code |

## Places for parts

```js check
screen Main() {
  state names = ["Sara", "Ali", "Umar"]
  state open = false

  title("Friends")
  refresh(async () => {
    await sleep(500)
    names = ["Sara", "Ali", "Umar"]
  })
  grid(columns: 2) {
    card("Tea") { text("Hot") }
    card("Bread") { text("Fresh") }
  }
  shelf {
    card("One") { text("First") }
    card("Two") { text("Second") }
  }
  accordion("When are you open?") { text("Every day from 9 to 5") }
  list(names, onSwipe: (name) => names = names.filter((n) => n != name))
  button("Filter", onClick: () => open = true)
  sheet("Filter", bind: open) {
    button("Close", onClick: () => open = false)
  }
  button("Add", icon: "plus", floating: true, onClick: () => names.add("Zain"))
}
```

- **`refresh`**: pulling the screen down runs this function, to load again.
- **`grid(columns: 2) { }`** puts parts into columns, and **`shelf { }`** into a row that moves sideways.
- **`accordion("Title") { }`** opens and closes with a tap. With `open: true` it is open at the start.
- **`sheet("Title", bind: open) { }`** comes up from below while `open` is true. When the person sends it away, `open` is false.
- **`onSwipe`** of a `list` runs when a row is moved far to the side. Take the item out of the list there.
- **`floating: true`** keeps a `button` at the bottom, over the parts. It goes away while the keyboard is open, so it does not cover the field.

## Loading and movement

Asaan does these things by itself:

- **A button that waits.** While its `async` function runs, a small ring turns in the button, and more taps do nothing. So nothing is saved or paid twice.
- **A screen that loads.** After about a third of a second, grey shapes with a quiet light show that something comes.
- **Lists.** New rows slide in, and rows that go slide out.
- **Large pictures** are first shown blurry, and then sharp.

For a part of a screen that loads, show `shimmer` with parts that look like the real ones:

```js check
screen Main() {
  state names: [string] = []
  state loading = true

  title("Friends")
  button("Load", onClick: async () => {
    loading = true
    await sleep(2000)
    names = ["Ali", "Sara"]
    loading = false
  })
  if loading {
    shimmer {
      item("A name", icon: "user")
      item("Another name", icon: "user")
    }
  } else {
    for name in names { item(name, icon: "user") }
  }
}
```

A picture can grow into the next screen. Give it the same name with `moves` in both screens:

```text
image(tea.photo, label: tea.name, width: 30, moves: "photo-{tea.name}")   // in the first screen
image(tea.photo, label: tea.name, moves: "photo-{tea.name}")              // in the second screen
```

- When a person chose less movement in the phone, nothing moves, and the grey shapes stand still.
- The phone on your computer shows all these parts, but without movement. There the titles of the groups scroll with the list, the tour has no frame around a part, and a new screen opens when it is ready.

## Notifications and reminders

```js check
screen Main() {
  title("Water")
  state text = ""

  button("Tea is ready", onClick: () => notify("Tea is ready", text: "It is in the kitchen"))

  input(label: "Remind me of", bind: text)
  button("Tomorrow at 9", kind: "main", disabled: text == "", onClick: () => {
    remind(text, at: time.tomorrow.clock(9))
  })
  button("Water every day at 10", onClick: () => remind("Drink water", at: time.today.clock(10), every: "day", name: "water"))
  button("No more water", onClick: () => cancelReminder("water"))
}
```

| Write | What it does |
|---|---|
| `notify("Tea is ready", text: "...")` | shows a notification now |
| `remind("Drink water", at: time.tomorrow.clock(9))` | shows it at this [time](time.md) |
| `remind(..., every: "day")` | shows it again and again: `"hour"`, `"day"`, `"week"`, `"month"` or `"year"` |
| `cancelReminder("Drink water")` | stops it, and takes it away from the list of the phone |

- The phone itself keeps the reminders. They need no internet, no server and no Google, and come also when the app is closed or the phone was off. One that was missed comes when the phone is on again.
- A reminder has one name. Without `name`, its title is the name. A new one with the same name takes the place of the old one, so nothing comes twice.
- The phone asks the person once if the app may show notifications. Asaan does that at the first `notify` or `remind`. After a no, the app shows a message with a button to the settings.
- A tap on a notification opens the app.
- A time that is already over: the reminder comes at once. With `every`, it comes at the next time.
- Some phones stop apps to save battery, or when a person stops the app by force in the settings. Then reminders come again after the app was opened.
- `notify` can also have a `name`. Then a new one takes the place of the old one, for example for a score.
- The phone on your computer shows a small card at the top. It keeps reminders only while the app is open.
- For the Play shop of Google: it allows reminders at the exact minute only in apps whose main work is reminders, alarms or a calendar.

Messages that a server sends to a phone (push) do not exist yet.

## Camera, photos and sound

```js check
app.server("https://myshop.com")
app.start(maxBodyMb: 10)

server fn savePhoto(photo: string) fails allow public {
  let picture = try await image.from(try base64.toBytes(photo))
  try await picture.save("photo.jpg")
}

screen Main() {
  state photo: string? = null

  title("My photo")
  if photo != null { image(photo, label: "My photo") }
  button("Take a photo", icon: "camera", onClick: async () => {
    photo = await camera() ?? photo
  })
  button("Choose a photo", onClick: async () => {
    photo = await choosePhoto() ?? photo
  })
  button("Send", kind: "main", disabled: photo == null, onClick: async () => {
    if photo == null { return }
    let data = try await file.readBytes(photo)
    try await savePhoto(data.toBase64())
    toast("Sent")
  })
}
```

| Write | What it does |
|---|---|
| `await camera()` | opens the camera, and gives the name of the new photo |
| `await choosePhoto()` | lets the person choose one of their photos |
| `await record()` | records with the microphone, until the person presses "Done" |
| `sound.play("done.mp3")` | plays a sound. A new sound takes the place of the old one |
| `sound.stop()` | makes it quiet |

- `camera()`, `choosePhoto()` and `record()` give **`null`** when the person changes their mind, or does not allow it.
- **A photo is a small jpg file.** Its longest side has at most 1600 dots, and it does not tell where it was taken. The name, like `photos/20261228-101500-123.jpg`, works in `image`, in `file.readBytes` and in a table `on phone`. The file stays until you delete it: `try await file.remove(photo)`.
- **To send a photo to your server**, send it as text, as above. One request can have 1 MB, so `maxBodyMb: 10` gives more room. On the server, `image.from` makes sure that it is a picture.
- Take photos and sounds only in events, not directly in the screen.
- **A sound** beside your program goes into the app. It is a `.mp3` or `.wav` file, and its name stands in the code: `sound.play("sounds/done.mp3")`. The file of `record()` can be played too: `sound.play(recording)`.
- When the person goes to another app, the sound stops.
- The camera and photos need no permission. For the microphone the phone asks the person the first time.
- A recording is a `.m4a` file on a phone, and a `.wav` file on your computer. Your computer has no camera here: `camera()` lets you choose a picture.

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

## More than one screen

Open another screen with `.open()`. It gets its inputs like a function:

```js check
class Friend {
  name: string
  city: string
}

screen Main() {
  let friends = [Friend("Ali", "Lahore"), Friend("Sara", "Karachi")]
  title("Friends")
  list(friends, row: (f) => f.name, label: "All", onOpen: (f) => Details(f).open())
}

screen Details(friend: Friend) {
  title(friend.name)
  text("Lives in {friend.city}")
  button("Ready", onClick: () => close())
}
```

The new screen has an arrow at the top. The arrow, Escape and `close()` go back, and the screen before is as you left it.

## Data on the phone

A table with `on phone` is stored on the phone itself. It works without internet, and is still there after a restart:

```js check
class Note {
  id: int
  text: string
}

table notes of Note on phone { id: auto }

screen Main() {
  state word = ""
  state notes = try await db.all<Note>()

  title("Notes")
  input(label: "New note", bind: word)
  button("Save", kind: "main", disabled: word == "", onClick: async () => {
    try await db.insert<Note>(text: word)
    word = ""
    notes = try await db.all<Note>()
  })
  list(notes, row: (n) => n.text, label: "Your notes")
}
```

Everything from [Database](database.md) works there. On your computer the data is in the file `phone.db`, in the folder where you start the app. On a real phone it is inside the app:

- Other apps cannot read it.
- It stays when you install a newer version of your app. New fields and tables are added by themselves, as in [Database](database.md).
- When a person deletes the app, its data is deleted too. There is no copy anywhere else yet.

## A website and an app in one file

`screen` can stand in the same file as `page`, `api` and `server fn`:

```js check
class Post {
  id: int
  title: string
}

class Draft {
  id: int
  title: string
}

table posts of Post { id: auto }
table drafts of Draft on phone { id: auto }

fn nice(title: string): string { return title.trim().upper() }

page "/" () allow public {
  title("Posts")
  for post in try await db.all<Post>() { text(nice(post.title)) }
}

screen Main() {
  state drafts = try await db.all<Draft>()
  title("Drafts")
  for draft in drafts { text(nice(draft.title)) }
}
```

`asaan run` starts the server and shows the phone. They are two programs:

- Functions and classes, like `nice`, can be used by both.
- What only the server uses is not in the app: its pages, its tables, its secrets.
- A table is on the server, or `on phone`. Each side uses only its own.
- When you close the phone, the server still runs.

`asaan build` makes the server. When a file has only screens, it makes a program that shows the phone.

## Ask your server

A `server fn` runs on your server. A screen calls it like any other function:

```js check
class Post {
  id: int
  title: string
}
table posts of Post { id: auto }

app.server("https://myshop.com")

server fn newest(): [Post] allow public {
  return await db.all<Post>(sort: "-id", take: 20) catch []
}

server fn add(title: string) fails allow public {
  if title.trim() == "" { fail PublicError("Write a title") }
  try await db.insert<Post>(title: title)
}

screen Main() {
  load posts = try await newest()
  state title = ""
  title("Posts")
  input(label: "Title", bind: title)
  button("Add", onClick: async () => {
    try await add(title)
    toast("Saved")
  })
  for post in posts { text(post.title) }
}
```

- **`app.server`** is the address of your website. A real phone needs it. With `asaan run` and `asaan dev` the phone on your computer finds the server of the same file by itself.
- The address starts with `https://`. Only to try things in your own network it can be `http://`, like `app.server("http://192.168.1.5:8080")`.
- **A call can always fail**, because a phone loses its connection. So write `try` or `catch`. With `try` the person sees the message. After `catch err`, `err.kind` is `"network"` when there was no answer.
- Asaan never sends a call twice by itself.
- The code of a `server fn` stays on the server. The app has only its name, its inputs and its result.
- Everyone can write to your server, also without your app. So look at the inputs in the `server fn`, not only in the screen.

### With a login

Write `allow user` at each `server fn` that needs a login, and make a screen with the name `Login`:

```js check
class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

class Note {
  id: int
  userId: int
  text: string
}
table notes of Note {
  id: auto
  userId: owner
}

server fn signIn(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user)
}

server fn signOut() fails allow user { try await auth.signOut() }

server fn myNotes(): [string] fails allow user {
  let mine = try await db.all<Note>((note) => note.userId == user.id)
  return mine.map((note) => note.text)
}

screen Main() {
  load notes = try await myNotes()
  title("My notes")
  for note in notes { text(note) }
  button("Sign out", onClick: async () => {
    try await signOut()
    Main().open()
    close()
  })
}

screen Login() {
  state email = ""
  state password = ""
  title("Sign in")
  input(label: "Email", type: "email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button("Sign in", kind: "main", onClick: async () => {
    try await signIn(email, password)
    close()
  })
}
```

- When the server says that nobody is signed in, **`Login` opens by itself**. After `close()`, the screen that could not open tries again.
- When that happens after a tap, the person signs in and taps again.
- To sign out, open a new `Main` and close the old one, as above. Then nothing of the last person stays on the screen.
- The phone keeps the login for the next time, locked with a key of the phone. The phone on your computer forgets it when you close it.
- `allow role("admin")` works too. The server decides, not the app.
- More about accounts: [Logins](logins.md).

## On a real phone

First get the tools for Android apps. You do this only once:

```text
asaan install android
```

It downloads about 180 MB and needs 460 MB on the disk. Asaan sets everything up by itself. It asks if you agree to the [license of Google](https://developer.android.com/studio/terms). When the internet stops in the middle, run it again: what is ready stays ready.

Then make the app:

```text
asaan build apk counter.an
```

This makes `counter.apk`, an app for phones with Android 8 or newer and a 64-bit ARM processor. Most phones have one. Copy the file to the phone and open it there. Android asks once if you allow apps from this place.

All the parts above work on it, and tables with `on phone`, and calls to your server. Asaan tells you when your app uses something that is missing.

You write nothing for these things. Every app has them:

- **Safe areas.** Your parts stay away from the camera, the round corners, the bars of the phone and the keyboard. The field where a person writes stays visible.
- **The right keyboard** for `type: "email"`, `"number"`, `"tel"`, `"url"` and `"password"`.
- **Light or dark**, like the phone, and letters as big as the person chose.
- **Loading and mistakes.** When a new screen needs longer to open, the app shows grey shapes. When it cannot open, the app says why, with a button "Try again".
- **Long lists are fast**, because only the rows that can be seen are made.
- **Tablets:** the parts do not get wider than is good to read.
- **Few permissions:** the app asks for nothing. It can use the internet only when a screen calls your server, the microphone only with `record()`, the place only with `phone.place()`, and the steps only with `sensor("steps", ...)`.
- **Buttons and fields** are big enough for a finger and have names for people who cannot see the screen.

The first app with a table takes one or two minutes longer. The tools are in `%LOCALAPPDATA%\Asaan\android`. To remove them, delete this folder. If you have the tools in another folder, write that folder in the setting `ASAAN_ANDROID`.

- `app.name("Counter")` is the name below the icon. For a new version of your app, make `app.version("1.0.1")` higher.
- What the app prints is in the log of the phone.
- An `.apk` is signed with a key for trying, in `.asaan` in your user folder. It is not for the Play Store.

## In the Play Store

The Play Store wants another file, an `.aab`. First give your app its own id, at the top of your file:

```js
app.id("com.myshop.app")
app.name("My shop")
app.version("1.0.0")

screen Main() { title("Welcome") }
```

Then make your key, only once in your life, and the file:

```text
asaan key
asaan build aab shop.an
```

This makes `shop.aab`. Send it at [play.google.com/console](https://play.google.com/console). You need an account there, which costs money once.

- **The id** can never change after the first time, and no other app in the world may have it. Best is the name of your website turned around. With `app.id`, the `.apk` has this id too.
- **The key** is in the folder `.asaan/play-store` in your user folder: `key.jks`, and its password in `password.txt`. Copy the folder to a safe place, like a USB stick. Do not give it to anyone.
- **For each new version**, write a higher number in `app.version`. The Play Store refuses the same number twice.
- The address in `app.server` must start with `https://`.
- **Reminders** can come some minutes late, because the Play Store allows exact times only for alarm clocks and calendars. A person can allow it in the settings of the phone.
- To try your app before you send it, use `asaan build apk`.
