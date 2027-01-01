# Moving between screens

An app has many screens. A person must always know where they are, and how to go back.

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

- The first screen stays as it is, also what was written in its fields.
- `close()` goes back one screen. On a real phone, the back button does the same. You write nothing for it.
- When the person goes back from `Main`, the app goes away.

## Give something back

A screen has no `return`. Give both screens the same object. When one changes it, the other shows the change:

```js check
class Trip {
  name: string
  var places: [string] = []
}

screen Main() {
  state trip = Trip("Hunza")

  title(trip.name)
  for place in trip.places { item(place, icon: "pin") }
  button("Add a place", kind: "main", onClick: () => AddPlace(trip).open())
}

screen AddPlace(trip: Trip) {
  state name = ""

  title("New place")
  input(label: "Name", bind: name)
  button("Save", kind: "main", disabled: name == "", onClick: () => {
    trip.places.add(name)
    close()
  })
}
```

The field must be `var`, because it changes later. When the rows are in a table, let the object read them again, as in [Your first phone screens](../tutorials/18-phone-screens.md#step-3-a-second-screen).

## Which one for what?

| | Take it for |
|---|---|
| `Details(friend).open()` | going deeper, from a list to one thing. The arrow goes back |
| `tabs` | the 3 to 5 main places of the app |
| `drawer` | more places than five, or also actions like "Sign out" |
| `sheet` | one short question, like "Really delete it?". The screen behind stays |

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

![The app Tea House, with the tabs Menu, Orders and Settings at the bottom](../../website/public/phone/tabs.webp)

- Three to five tabs with one short word are best.
- Inside a `card`, `row` or `column`, `tabs` stand above their parts.
- `list` can have a second `text` and an `icon` for each row, and `empty`: what it says when there is nothing.
- For a few rows take `for` with `item`. For hundreds take `list`: it makes only the rows that can be seen.

## A menu at the side

For more than five places, or for actions like "Sign out", take `drawer` in place of `tabs`. The places are written in the same way:

```js check
screen Main() {
  state news = true
  state orders = ["Kahwa", "Green tea"]

  title("Tea House")
  drawer("Tea House", text: "Mall Road, Lahore") {
    tab("Menu", icon: "cup") { text("Kahwa with almonds") }
    tab("Orders", icon: "cart") {
      for order in orders { item(order, icon: "clock") }
    }
    tab("Our shop", icon: "home") { text("Open from 9 to 11") }
    divider()
    switch(label: "News from the shop", bind: news)
    item("Forget my orders", icon: "trash", onClick: () => orders = [])
  }
}
```

![The open menu at the side, with Menu, Orders, Our shop and a switch](../../website/public/phone/drawer.webp)

- A sign with three lines beside the title opens it. The title and the `text` of the `drawer` are at its top. The `text` can be left out.
- Each `tab` is one row of the menu, and its parts are the screen. Everything else in `drawer` is in the menu itself: rows, buttons, switches, text and lines.
- It closes when the person chooses a row or a button, taps beside it, or goes back.
- Write `drawer` directly in the screen. A screen has `drawer` or `tabs` at the bottom, not both. Inside a `tab` of the menu, `tabs` can be used.
- A screen that was opened with `.open()` shows the arrow to go back, and not the menu.
- When the language of the phone is Urdu or Arabic, it comes from the right side. On your computer, a title in Urdu does that.
- On a real phone the menu lies over the screen. The phone on your computer shows it at the same place, but the screen behind is only dark.

## A part from below

`sheet` is shown while its `state` is true. It is good for a small choice:

```js check
screen Main() {
  state open = false
  state size = "Small"

  title("Tea")
  text("Size: {size}")
  button("Change", onClick: () => open = true)
  sheet("Which size?", bind: open) {
    choice(label: "Size", options: ["Small", "Big"], bind: size)
    button("Ready", kind: "main", onClick: () => open = false)
  }
}
```

![The part from below, with the question Which size?](../../website/public/phone/sheet.webp)

The person can also push it down, or tap beside it. Then `open` is false by itself. The phone on your computer shows it as a card below the other parts.

## The Login screen

A screen with the name `Login` is special. It opens by itself when your server says that nobody is signed in, and after `close()` the person is back where they were. See [With a login](phone-backend.md#with-a-login).

**Step by step:** [A trip app with many screens](../tutorials/20-moving-between-screens.md)
