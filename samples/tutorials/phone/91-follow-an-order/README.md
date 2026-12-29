# 91. Order food, and follow it

"Where is my food?" A good app answers before you ask. You make an app with a basket, a page for the kitchen, and a screen that changes by itself.

Do [The Tea House](https://asaan.devatstack.com/tutorials/30-tea-house) and [Orders with their items](https://asaan.devatstack.com/tutorials/39-orders-with-items) first.

## Step 1: a basket, and an order

```js file food.an
app.server("https://myserver.com")

enum Status {
  open
  cooking
  onTheWay
  there
}

class Order {
  id: int
  key: string // the phone keeps it, to ask for this order
  name: string
  street: string
  status: Status = Status.open
}

class Line {
  id: int
  orderId: int
  dish: string
  count: int
  price: int
}

class OrderView extends Order {
  lines: [Line]
}

table orders of Order {
  id: auto
  key: unique, max 40
  name: max 60
  street: max 200
}

table lines of Line {
  id: auto
  orderId: references orders, delete together
  dish: max 100
}

class Dish {
  name: string
  price: int
}

fn dishes(): [Dish] { return [Dish("Biryani", 450), Dish("Daal", 200), Dish("Naan", 40)] }

fn total(lines: [Line]): int { return lines.sum((one) => one.price * one.count) }

fn wordOf(status: Status): string {
  return match status {
    open => "We have your order"
    cooking => "In the kitchen"
    onTheWay => "On the way to you"
    there => "Enjoy your meal"
  }
}

// ---------- The server ----------

server fn sendOrder(name: string, street: string, counts: {string: int}): string fails allow public {
  if name.trim() == "" || name.length > 60 { fail PublicError("Write your name") }
  if street.trim() == "" || street.length > 200 { fail PublicError("Write your street") }
  let wanted = dishes().filter((dish) => (counts[dish.name] ?? 0) > 0)
  if wanted.length == 0 { fail PublicError("Choose something to eat") }
  if wanted.any((dish) => (counts[dish.name] ?? 0) > 20) { fail PublicError("At most 20 of each") }
  let key = random.text(32)
  try await db.transaction {
    let order = try await db.insert<Order>(key: key, name: name.trim(), street: street.trim())
    for dish in wanted { try await db.insert<Line>(orderId: order.id, dish: dish.name, count: counts[dish.name] ?? 0, price: dish.price) }
  }
  return key
}

server fn getOrder(key: string): OrderView fails allow public {
  let order = try await db.one<OrderView>((order) => order.key == key)
  if order == null { fail PublicError("We do not know this order") }
  return order
}

// ---------- The app ----------

screen Main() {
  state counts: {string: int} = {}
  state name = ""
  state street = ""
  state busy = false
  computed sum = dishes().sum((dish) => dish.price * (counts[dish.name] ?? 0))

  title("Food House")
  for dish in dishes() {
    row {
      text("{dish.name}, {dish.price} Rs")
      button("Less", disabled: (counts[dish.name] ?? 0) == 0, onClick: () => counts[dish.name] = (counts[dish.name] ?? 0) - 1)
      text("{counts[dish.name] ?? 0}")
      button("More", onClick: () => counts[dish.name] = (counts[dish.name] ?? 0) + 1)
    }
  }
  heading("{sum} Rs", level: 2)
  input(label: "Your name", bind: name)
  input(label: "Street and house", bind: street)
  button("Order", kind: "main", disabled: busy || sum == 0, onClick: async () => {
    busy = true
    let key = await sendOrder(name, street, counts) catch err {
      busy = false
      fail err.message
    }
    busy = false
    counts = {}
    Follow(key).open()
  })
}

screen Follow(key: string) {
  load first = try await getOrder(key)
  state order = first

  title("Your order")
  heading(wordOf(order.status))
  for line in order.lines { text("{line.count} x {line.dish}, {line.price * line.count} Rs") }
  text("Together: {total(order.lines)} Rs")
}
```

- `counts` is a map: the name of the dish, and how many. `?? 0` is for a dish that nobody has chosen yet.
- **The app does not send a price.** It sends names and numbers, and the server knows the prices. Else somebody could order for 1 rupee.
- The price is saved in the line. Tomorrow it can change, and the old order stays right.
- Nobody needs an account. `sendOrder` gives a secret key, and with it the phone can ask for this one order.

## Step 2: the kitchen, and a screen that follows

Write a word for the kitchen into `.env`:

```text file .env
KITCHEN=made-up-word
```

```js file food.an
app.server("https://myserver.com")

enum Status {
  open
  cooking
  onTheWay
  there
}

class Order {
  id: int
  key: string // the phone keeps it, to ask for this order
  name: string
  street: string
  status: Status = Status.open
}

class Line {
  id: int
  orderId: int
  dish: string
  count: int
  price: int
}

class OrderView extends Order {
  lines: [Line]
}

table orders of Order {
  id: auto
  key: unique, max 40
  name: max 60
  street: max 200
}

table lines of Line {
  id: auto
  orderId: references orders, delete together
  dish: max 100
}

class Dish {
  name: string
  price: int
}

fn dishes(): [Dish] { return [Dish("Biryani", 450), Dish("Daal", 200), Dish("Naan", 40)] }

fn total(lines: [Line]): int { return lines.sum((one) => one.price * one.count) }

fn wordOf(status: Status): string {
  return match status {
    open => "We have your order"
    cooking => "In the kitchen"
    onTheWay => "On the way to you"
    there => "Enjoy your meal"
  }
}

// ---------- The server ----------

server fn sendOrder(name: string, street: string, counts: {string: int}): string fails allow public {
  if name.trim() == "" || name.length > 60 { fail PublicError("Write your name") }
  if street.trim() == "" || street.length > 200 { fail PublicError("Write your street") }
  let wanted = dishes().filter((dish) => (counts[dish.name] ?? 0) > 0)
  if wanted.length == 0 { fail PublicError("Choose something to eat") }
  if wanted.any((dish) => (counts[dish.name] ?? 0) > 20) { fail PublicError("At most 20 of each") }
  let key = random.text(32)
  try await db.transaction {
    let order = try await db.insert<Order>(key: key, name: name.trim(), street: street.trim())
    for dish in wanted { try await db.insert<Line>(orderId: order.id, dish: dish.name, count: counts[dish.name] ?? 0, price: dish.price) }
  }
  return key
}

server fn getOrder(key: string): OrderView fails allow public {
  let order = try await db.one<OrderView>((order) => order.key == key)
  if order == null { fail PublicError("We do not know this order") }
  return order
}

fn after(status: Status): Status {
  return match status {
    open => Status.cooking
    cooking => Status.onTheWay
    onTheWay => Status.there
    there => Status.there
  }
}

page "/kitchen/{word}" (word: string) allow public {
  if word != env("KITCHEN") { fail PublicError("Not found") }
  let orders = try await db.all<OrderView>((order) => order.status != Status.there, sort: "id")
  heading("Kitchen")
  if orders.length == 0 { text("Nothing to do") }
  for order in orders {
    card("{order.id}: {order.name}, {order.street}") {
      for line in order.lines { text("{line.count} x {line.dish}") }
      text(wordOf(order.status))
      form(to: "/kitchen/{word}/{order.id}") { button(wordOf(after(order.status)), kind: "main") }
    }
  }
}

api POST "/kitchen/{word}/{id}" (word: string, id: int) fails allow public {
  if word != env("KITCHEN") { fail PublicError("Not found") }
  let order = try await db.one<Order>(id)
  if order != null { try await db.update<Order>(id, status: after(order.status)) }
  goTo("/kitchen/{word}")
}

// ---------- The app ----------

screen Main() {
  state counts: {string: int} = {}
  state name = ""
  state street = ""
  state busy = false
  computed sum = dishes().sum((dish) => dish.price * (counts[dish.name] ?? 0))

  title("Food House")
  for dish in dishes() {
    row {
      text("{dish.name}, {dish.price} Rs")
      button("Less", disabled: (counts[dish.name] ?? 0) == 0, onClick: () => counts[dish.name] = (counts[dish.name] ?? 0) - 1)
      text("{counts[dish.name] ?? 0}")
      button("More", onClick: () => counts[dish.name] = (counts[dish.name] ?? 0) + 1)
    }
  }
  heading("{sum} Rs", level: 2)
  input(label: "Your name", bind: name)
  input(label: "Street and house", bind: street)
  button("Order", kind: "main", disabled: busy || sum == 0, onClick: async () => {
    busy = true
    let key = await sendOrder(name, street, counts) catch err {
      busy = false
      fail err.message
    }
    busy = false
    counts = {}
    Follow(key).open()
  })
}

screen Follow(key: string) {
  load first = try await getOrder(key)
  state order = first
  state late = false

  timer 5000 {
    if order.status == Status.there { return }
    let next = await getOrder(key) catch null
    late = next == null
    if next == null { return }
    if next.status != order.status { phone.buzz() }
    order = next
  }

  title("Your order")
  heading(wordOf(order.status))
  if late { text("No connection. This is what we knew last") }
  for line in order.lines { text("{line.count} x {line.dish}, {line.price * line.count} Rs") }
  text("Together: {total(order.lines)} Rs")
}
```

Start it with `asaan run food.an`, and order something on the phone. Then open http://localhost:8080/kitchen/made-up-word in the browser, and press the button. After at most five seconds, the phone shakes and shows the new state.

- `after` says what comes next. There is only one way through, and no order can jump back.
- The timer asks only while the food is not there yet. After that, the phone rests.
- `catch null`: in a lift there is no internet. The app keeps what it knew, says so, and asks again five seconds later.
- When the app is closed, it cannot ask. For a message at that moment, a phone needs a service of Google. Asaan does not have that yet.

## Step 3: my orders

```js file food.an
app.server("https://myserver.com")

enum Status {
  open
  cooking
  onTheWay
  there
}

class Order {
  id: int
  key: string // the phone keeps it, to ask for this order
  name: string
  street: string
  status: Status = Status.open
}

class Line {
  id: int
  orderId: int
  dish: string
  count: int
  price: int
}

class OrderView extends Order {
  lines: [Line]
}

table orders of Order {
  id: auto
  key: unique, max 40
  name: max 60
  street: max 200
}

table lines of Line {
  id: auto
  orderId: references orders, delete together
  dish: max 100
}

class Dish {
  name: string
  price: int
}

fn dishes(): [Dish] { return [Dish("Biryani", 450), Dish("Daal", 200), Dish("Naan", 40)] }

fn total(lines: [Line]): int { return lines.sum((one) => one.price * one.count) }

fn wordOf(status: Status): string {
  return match status {
    open => "We have your order"
    cooking => "In the kitchen"
    onTheWay => "On the way to you"
    there => "Enjoy your meal"
  }
}

// ---------- The server ----------

server fn sendOrder(name: string, street: string, counts: {string: int}): string fails allow public {
  if name.trim() == "" || name.length > 60 { fail PublicError("Write your name") }
  if street.trim() == "" || street.length > 200 { fail PublicError("Write your street") }
  let wanted = dishes().filter((dish) => (counts[dish.name] ?? 0) > 0)
  if wanted.length == 0 { fail PublicError("Choose something to eat") }
  if wanted.any((dish) => (counts[dish.name] ?? 0) > 20) { fail PublicError("At most 20 of each") }
  let key = random.text(32)
  try await db.transaction {
    let order = try await db.insert<Order>(key: key, name: name.trim(), street: street.trim())
    for dish in wanted { try await db.insert<Line>(orderId: order.id, dish: dish.name, count: counts[dish.name] ?? 0, price: dish.price) }
  }
  return key
}

server fn getOrder(key: string): OrderView fails allow public {
  let order = try await db.one<OrderView>((order) => order.key == key)
  if order == null { fail PublicError("We do not know this order") }
  return order
}

fn after(status: Status): Status {
  return match status {
    open => Status.cooking
    cooking => Status.onTheWay
    onTheWay => Status.there
    there => Status.there
  }
}

page "/kitchen/{word}" (word: string) allow public {
  if word != env("KITCHEN") { fail PublicError("Not found") }
  let orders = try await db.all<OrderView>((order) => order.status != Status.there, sort: "id")
  heading("Kitchen")
  if orders.length == 0 { text("Nothing to do") }
  for order in orders {
    card("{order.id}: {order.name}, {order.street}") {
      for line in order.lines { text("{line.count} x {line.dish}") }
      text(wordOf(order.status))
      form(to: "/kitchen/{word}/{order.id}") { button(wordOf(after(order.status)), kind: "main") }
    }
  }
}

api POST "/kitchen/{word}/{id}" (word: string, id: int) fails allow public {
  if word != env("KITCHEN") { fail PublicError("Not found") }
  let order = try await db.one<Order>(id)
  if order != null { try await db.update<Order>(id, status: after(order.status)) }
  goTo("/kitchen/{word}")
}

// ---------- The app ----------

class Mine {
  id: int
  key: string
  text: string
}

table mine of Mine on phone {
  id: auto
  key: max 40
}

screen Main() {
  state counts: {string: int} = {}
  state name = ""
  state street = ""
  state busy = false
  computed sum = dishes().sum((dish) => dish.price * (counts[dish.name] ?? 0))
  state old = try await db.all<Mine>(sort: "-id", take: 10)

  title("Food House")
  for dish in dishes() {
    row {
      text("{dish.name}, {dish.price} Rs")
      button("Less", disabled: (counts[dish.name] ?? 0) == 0, onClick: () => counts[dish.name] = (counts[dish.name] ?? 0) - 1)
      text("{counts[dish.name] ?? 0}")
      button("More", onClick: () => counts[dish.name] = (counts[dish.name] ?? 0) + 1)
    }
  }
  heading("{sum} Rs", level: 2)
  input(label: "Your name", bind: name)
  input(label: "Street and house", bind: street)
  button("Order", kind: "main", disabled: busy || sum == 0, onClick: async () => {
    busy = true
    let key = await sendOrder(name, street, counts) catch err {
      busy = false
      fail err.message
    }
    busy = false
    counts = {}
    try await db.insert<Mine>(key: key, text: time.now.format("d MMMM, HH:mm"))
    old = try await db.all<Mine>(sort: "-id", take: 10)
    Follow(key).open()
  })
  if old.length > 0 { heading("My orders", level: 2) }
  for one in old { item(one.text, icon: "clock", onClick: () => Follow(one.key).open()) }
}

screen Follow(key: string) {
  load first = try await getOrder(key)
  state order = first
  state late = false

  timer 5000 {
    if order.status == Status.there { return }
    let next = await getOrder(key) catch null
    late = next == null
    if next == null { return }
    if next.status != order.status { phone.buzz() }
    order = next
  }

  title("Your order")
  heading(wordOf(order.status))
  if late { text("No connection. This is what we knew last") }
  for line in order.lines { text("{line.count} x {line.dish}, {line.price * line.count} Rs") }
  text("Together: {total(order.lines)} Rs")
}
```

The keys stay on the phone. So people find their orders again, without an account. On a new phone they are gone. If that matters, build in a login.

## Common mistakes

| What you see | Why |
|---|---|
| two orders after a bad connection | the person tapped again. [No internet](https://asaan.devatstack.com/tutorials/93-no-internet) shows how to stop that |
| the kitchen says "Not found" | `KITCHEN` is not in `.env`, or the word in the address is another one |

## Try it yourself

- Let people cancel while the state is `open`.
- Show the kitchen how long each order waits.

## What you learned

A map as a basket, prices only on the server, a state that goes one way, and a screen that asks again.

Next: [Thousands of rows](https://asaan.devatstack.com/tutorials/92-thousands-of-rows).
