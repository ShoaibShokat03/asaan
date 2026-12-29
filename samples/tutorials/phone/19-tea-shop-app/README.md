# A tea shop app

You make a real looking app for a small tea shop: a menu, an order, and tabs at the bottom. You need no design for it. It helps when you did [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) before.

## Step 1: the menu

Make a file `tea.an`:

```js file tea.an
app.name("Tea House")
app.color("#a63e14")

class Tea {
  name: string
  about: string
  price: int
}

screen Main() {
  let teas = [Tea("Kahwa", "With almonds", 120), Tea("Green tea", "Fresh, from Hunza", 80), Tea("Doodh patti", "Strong, with milk", 90)]

  title("Tea House", large: true)
  card("Tea of the day") {
    text("Kahwa with almonds and honey")
    badge("Only today", kind: "good")
  }
  for tea in teas {
    item(tea.name, text: "{tea.about}, {tea.price} rupees", icon: "cup")
  }
}
```

Start it:

```text
asaan dev tea.an
```

- `card` puts parts together in a thin frame.
- `badge` is a small word. Its `kind` gives the color: `"info"`, `"good"`, `"warning"` or `"bad"`.
- `item` is one ready row, with an [icon](https://asaan.devatstack.com/guide/design).
- `app.color` is the color of the whole app. The dark look gets a lighter one by itself. Press F4 to see it.

## Step 2: an order

A tap on a tea now opens a small part from below, where the person chooses how many cups:

```js file tea.an
app.name("Tea House")
app.color("#a63e14")

class Tea {
  name: string
  about: string
  price: int
}

screen Main() {
  state teas = [Tea("Kahwa", "With almonds", 120), Tea("Green tea", "Fresh, from Hunza", 80), Tea("Doodh patti", "Strong, with milk", 90)]
  state orders: [string] = []
  state chosen = teas[0]
  state cups = 1
  state open = false

  title("Tea House", large: true)
  for tea in teas {
    item(tea.name, text: "{tea.about}, {tea.price} rupees", icon: "cup", onClick: () => {
      chosen = tea
      cups = 1
      open = true
    })
  }
  text("Orders: {orders.length}")

  sheet("Your order", bind: open) {
    heading(chosen.name, level: 2)
    stepper(label: "Cups", min: 1, max: 9, bind: cups)
    text("Together: {cups * chosen.price} rupees")
    button("Order now", kind: "main", icon: "cart", onClick: () => {
      orders.add("{cups} x {chosen.name}")
      open = false
      toast("Your order is sent")
    })
  }
}
```

- `teas` is a `state` now, so that `chosen` can begin with the first one.
- `sheet` is shown while `open` is true. To open it, write `open = true`. When the person sends it away, `open` is false again by itself.
- `stepper` is a number with less and more.
- `toast` shows a few words for a moment, and then they go.

On a real phone the sheet comes up over the screen. The phone on your computer shows it as a card below the other parts, so scroll down to see it.

## Step 3: tabs, and the finished app

The orders get their own place. This is the complete app:

```js file tea.an
app.name("Tea House")
app.color("#a63e14")

class Tea {
  name: string
  about: string
  price: int
}

class Order {
  tea: string
  cups: int
  price: int
}

screen Main() {
  state teas = [Tea("Kahwa", "With almonds", 120), Tea("Green tea", "Fresh, from Hunza", 80), Tea("Doodh patti", "Strong, with milk", 90)]
  state orders: [Order] = []
  state chosen = teas[0]
  state cups = 1
  state open = false
  state news = true

  title("Tea House")
  tabs {
    tab("Menu", icon: "cup") {
      card("Tea of the day") {
        text("Kahwa with almonds and honey")
        badge("Only today", kind: "good")
      }
      for tea in teas {
        item(tea.name, text: "{tea.about}, {tea.price} rupees", icon: "cup", onClick: () => {
          chosen = tea
          cups = 1
          open = true
        })
      }
      if orders.length > 0 {
        button("The same again", icon: "plus", floating: true, onClick: () => {
          orders.add(orders[orders.length - 1])
          toast("Ordered again")
        })
      }
    }
    tab("Orders", icon: "cart") {
      if orders.length == 0 {
        text("No orders yet. Choose a tea in the menu.")
      } else {
        grid(columns: 2) {
          stat("Orders", "{orders.length}")
          stat("Rupees", "{orders.map((o) => o.price).sum()}")
        }
        for order in orders {
          item("{order.cups} x {order.tea}", text: "{order.price} rupees", icon: "clock")
        }
      }
    }
    tab("Shop", icon: "home") {
      heading("Tea House", level: 2)
      text("Mall Road, Lahore. Open every day from 9 to 11.")
      switch(label: "Tell me about new teas", bind: news)
    }
  }

  sheet("Your order", bind: open) {
    heading(chosen.name, level: 2)
    stepper(label: "Cups", min: 1, max: 9, bind: cups)
    text("Together: {cups * chosen.price} rupees")
    button("Order now", kind: "main", icon: "cart", onClick: () => {
      orders.add(Order(chosen.name, cups, cups * chosen.price))
      open = false
      toast("Your order is sent")
      celebrate()
    })
  }
}
```

- `tabs` directly in the screen stand at the bottom. Three to five are best.
- `floating: true` keeps a button at the bottom, over the other parts.
- `grid(columns: 2)` puts parts beside each other in columns.
- `celebrate()` lets colored paper fall on a real phone.

The phone on your computer draws some parts more simply: a `badge` has no color, the columns of a `grid` stand below each other, and a `floating` button scrolls with the page. On a [real phone](https://asaan.devatstack.com/tutorials/23-finish-your-app) they look right.

The orders are gone when you close the app. In [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) you saw how a table `on phone` keeps them.

## What you learned

| | |
|---|---|
| `card`, `item`, `badge`, `stat` | ready parts that look good |
| `sheet("Your order", bind: open) { }` | a part from below, for one question |
| `tabs { tab("Menu", icon: "cup") { } }` | the main places of an app |
| `button(..., floating: true)` | a button that always stays |
| `toast("...")` | a few words for a moment |

Next: [A trip app with many screens](https://asaan.devatstack.com/tutorials/20-moving-between-screens).
