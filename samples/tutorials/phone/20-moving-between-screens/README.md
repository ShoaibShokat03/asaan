# A trip app with many screens

An app has many screens, and a person must always know the way back. You make an app for trips, with three screens behind each other, and then a menu at the side.

## Step 1: open a screen, and give it something

Make a file `trips.an`:

```js file trips.an
app.name("My trips")

class Trip {
  name: string
  days: int
}

screen Main() {
  let trips = [Trip("Hunza", 7), Trip("Swat", 4)]

  title("My trips")
  for trip in trips {
    item(trip.name, text: "{trip.days} days", icon: "pin", onClick: () => Show(trip).open())
  }
}

screen Show(trip: Trip) {
  title(trip.name)
  heading("{trip.days} days in {trip.name}")
  button("Back to all trips", onClick: () => close())
}
```

- A screen has inputs, like a function: `screen Show(trip: Trip)`.
- `Show(trip).open()` opens it over the first one. The first one stays as it is, also what was written in its fields.
- `close()` goes back. The arrow at the top, the back button of the phone, and Escape on your computer do the same. You write nothing for them.

## Step 2: give something back

A screen has no `return`. To give something back, both screens use **the same object**. One screen changes it, and the other one shows the change:

```js file trips.an
app.name("My trips")

class Trip {
  name: string
  days: int
  var places: [string] = []
}

screen Main() {
  state trips = [Trip("Hunza", 7), Trip("Swat", 4)]

  title("My trips")
  for trip in trips {
    item(trip.name, text: "{trip.places.length} places", icon: "pin", onClick: () => Show(trip).open())
  }
}

screen Show(trip: Trip) {
  title(trip.name)
  if trip.places.length == 0 { text("No places yet") }
  for place in trip.places { item(place, icon: "star") }
  button("Add a place", kind: "main", icon: "plus", onClick: () => AddPlace(trip).open())
}

screen AddPlace(trip: Trip) {
  state name = ""

  title("New place")
  input(label: "Name", bind: name)
  button("Save", kind: "main", disabled: name.trim() == "", onClick: () => {
    trip.places.add(name.trim())
    close()
  })
}
```

Open Hunza, add a place, and go back twice. All three screens know the new place:

1. `Main` gives the trip to `Show`.
2. `Show` gives the same trip to `AddPlace`.
3. `AddPlace` changes it and closes. There is only one trip, so the other screens show it too.

`var` in `var places` says that the list can change later.

## Step 3: the main places of the app

Now the app gets more places: trips, a list of things to pack, ideas and settings. They are not behind each other. The person goes from one to the other at any time, so they stand in `tabs` at the bottom. This is the complete app:

```js file trips.an
app.name("My trips")

class Trip {
  name: string
  days: int
  var places: [string] = []
}

screen Main() {
  state trips = [Trip("Hunza", 7), Trip("Swat", 4)]
  state passport = false
  state shoes = false
  state dark = false

  title("My trips")
  darkMode(dark)
  tabs {
    tab("Trips", icon: "pin") {
      for trip in trips {
        item(trip.name, text: "{trip.places.length} places", icon: "pin", onClick: () => Show(trip).open())
      }
    }
    tab("To pack", icon: "box") {
      checkbox(label: "Passport", bind: passport)
      checkbox(label: "Good shoes", bind: shoes)
    }
    tab("Ideas", icon: "star") {
      for name in ["Skardu", "Chitral", "Gwadar"] {
        item(name, text: "Tap to plan it", icon: "plus", onClick: () => {
          trips.add(Trip(name, 5))
          toast("{name} is in your trips")
        })
      }
    }
    tab("More", icon: "menu") {
      switch(label: "Dark look", bind: dark)
      item("Remove all trips", icon: "trash", onClick: () => trips = [])
    }
  }
}

screen Show(trip: Trip) {
  title(trip.name)
  if trip.places.length == 0 { text("No places yet") }
  for place in trip.places { item(place, icon: "star") }
  button("Add a place", kind: "main", icon: "plus", onClick: () => AddPlace(trip).open())
}

screen AddPlace(trip: Trip) {
  state name = ""

  title("New place")
  input(label: "Name", bind: name)
  button("Save", kind: "main", disabled: name.trim() == "", onClick: () => {
    trip.places.add(name.trim())
    close()
  })
}
```

- What you checked under "To pack" is still there when you come back to it.
- The screens `Show` and `AddPlace` have the arrow and no tabs, so the way back is always clear.
- Three to five tabs are best. More do not fit well.

## Step 4: a menu at the side

**This step needs the next version of Asaan, after 0.9.2.** Until then, `tabs` is the way.

```text
asaan version
```

There are two ways to show the main places of an app:

| | Take it for |
|---|---|
| `tabs` | 3 to 5 places. The person sees all of them, and one tap is enough |
| `drawer` | more places, or also actions like "Sign out". The person opens it with the sign ☰ beside the title |

They are written in the same way, with a `tab` for each place. Make a second file `trips-menu.an`:

```js file trips-menu.an
app.name("My trips")

class Trip {
  name: string
  days: int
  var places: [string] = []
}

screen Main() {
  state trips = [Trip("Hunza", 7), Trip("Swat", 4)]
  state passport = false
  state shoes = false
  state dark = false

  title("My trips")
  darkMode(dark)
  drawer("My trips", text: "{trips.length} trips") {
    tab("Trips", icon: "pin") {
      for trip in trips {
        item(trip.name, text: "{trip.places.length} places", icon: "pin", onClick: () => Show(trip).open())
      }
    }
    tab("To pack", icon: "box") {
      checkbox(label: "Passport", bind: passport)
      checkbox(label: "Good shoes", bind: shoes)
    }
    tab("Ideas", icon: "star") {
      for name in ["Skardu", "Chitral", "Gwadar"] {
        item(name, text: "Tap to plan it", icon: "plus", onClick: () => {
          trips.add(Trip(name, 5))
          toast("{name} is in your trips")
        })
      }
    }
    divider()
    switch(label: "Dark look", bind: dark)
    item("Remove all trips", icon: "trash", onClick: () => trips = [])
  }
}

screen Show(trip: Trip) {
  title(trip.name)
  if trip.places.length == 0 { text("No places yet") }
  for place in trip.places { item(place, icon: "star") }
  button("Add a place", kind: "main", icon: "plus", onClick: () => AddPlace(trip).open())
}

screen AddPlace(trip: Trip) {
  state name = ""

  title("New place")
  input(label: "Name", bind: name)
  button("Save", kind: "main", disabled: name.trim() == "", onClick: () => {
    trip.places.add(name.trim())
    close()
  })
}
```

- Click the sign with three lines at the top. Each `tab` is one row of the menu, and the open one is colored.
- Everything else inside `drawer` is in the menu too, here a line, a switch and a row.
- The menu closes when the person chooses a row or a button, taps beside it, or goes back. A switch leaves it open.

A screen can have `drawer` or `tabs` at the bottom, not both.

## What you learned

| | |
|---|---|
| `Show(trip).open()` | opens a screen, and gives it a value |
| `close()` | goes back |
| the same object in two screens | gives something back |
| `tabs { tab("Trips") { } }` | the main places, 3 to 5 |
| `drawer("My trips") { tab("Trips") { } }` | a menu at the side, for many places |

Next: [An app that reminds you](https://asaan.devatstack.com/tutorials/21-reminder-app).
