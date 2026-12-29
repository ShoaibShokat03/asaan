# 39. Orders with their items

In a database, one thing is often in three tables: the customer, the order, and the items of the order. On the page, you want them together. You make the list that the staff of a shop looks at all day.

You need to know [tables](https://asaan.devatstack.com/tutorials/5-notes-website). The shop itself is in [the tutorial before](https://asaan.devatstack.com/tutorials/38-shop-with-cart).

## Step 1: three tables, one list

```js website file orders.an
enum Status {
  open
  packed
  sent
}

class Customer {
  id: int
  name: string
  city: string
}
class Order {
  id: int
  customerId: int
  status: Status = Status.open
  at: time
}
class Item {
  id: int
  orderId: int
  name: string
  price: decimal
  count: int
}

table customers of Customer { id: auto }
table orders of Order {
  id: auto
  customerId: references customers
  at: now
}
table items of Item {
  id: auto
  orderId: references orders, delete together
}

// An order with everything around it. Only for reading.
class OrderView extends Order {
  customer: Customer
  items: [Item]
}

fn total(order: OrderView): decimal { return order.items.sum((item) => item.price * decimal(item.count)) }

async fn fill() fails {
  if (try await db.count<Customer>()) > 0 { return }
  try await db.transaction {
    let sara = try await db.insert<Customer>(name: "Sara Khan", city: "Lahore")
    let ali = try await db.insert<Customer>(name: "Ali Raza", city: "Multan")
    let first = try await db.insert<Order>(customerId: sara.id)
    try await db.insert<Item>(orderId: first.id, name: "Green tea", price: 4.50, count: 2)
    try await db.insert<Item>(orderId: first.id, name: "Tea pot", price: 22, count: 1)
    let second = try await db.insert<Order>(customerId: ali.id)
    try await db.insert<Item>(orderId: second.id, name: "Black tea", price: 3.80, count: 5)
  }
}

page "/" () allow public {
  try await fill()
  heading("Orders")
  let orders = try await db.all<OrderView>(sort: "-id", take: 50)
  for order in orders {
    card("Order {order.id}: {order.customer.name}, {order.customer.city}") {
      for item in order.items { text("{item.count} x {item.name}") }
      text(total(order).money("$"))
    }
  }
}
```

```visit
GET /
200 text/html
Order 1: Sara Khan, Lahore
2 x Green tea
$31.00
```

- `customerId: references customers` means: this number is the `id` of a customer. The database refuses an order of a customer who does not exist.
- `class OrderView extends Order` is an order with more fields. `customer: Customer` is the row that `customerId` points to. `items: [Item]` are all items that point to this order.
- You wrote no SQL, and there is no loop that asks for each order. Asaan reads everything with a few questions, also for hundreds of orders.
- Save with `Order`, read with `OrderView`.

**Why three tables?** When Sara moves to another city, you change one row. With the city in each order, you would have to find all of them.

## Step 2: filters, and a page for each order

```js website file orders.an
app.zone("+05:00") // the clock of Pakistan

enum Status {
  open
  packed
  sent
}

class Customer {
  id: int
  name: string
  city: string
}
class Order {
  id: int
  customerId: int
  status: Status = Status.open
  at: time
}
class Item {
  id: int
  orderId: int
  name: string
  price: decimal
  count: int
}

table customers of Customer { id: auto }
table orders of Order {
  id: auto
  customerId: references customers
  at: now
}
table items of Item {
  id: auto
  orderId: references orders, delete together
}

// An order with everything around it. Only for reading.
class OrderView extends Order {
  customer: Customer
  items: [Item]
  itemsCount: int
}

fn total(order: OrderView): decimal { return order.items.sum((item) => item.price * decimal(item.count)) }

async fn fill() fails {
  if (try await db.count<Customer>()) > 0 { return }
  try await db.transaction {
    let sara = try await db.insert<Customer>(name: "Sara Khan", city: "Lahore")
    let ali = try await db.insert<Customer>(name: "Ali Raza", city: "Multan")
    let first = try await db.insert<Order>(customerId: sara.id)
    try await db.insert<Item>(orderId: first.id, name: "Green tea", price: 4.50, count: 2)
    try await db.insert<Item>(orderId: first.id, name: "Tea pot", price: 22, count: 1)
    let second = try await db.insert<Order>(customerId: ali.id)
    try await db.insert<Item>(orderId: second.id, name: "Black tea", price: 3.80, count: 5)
  }
}

page "/" (status: Status? = null, city: string = "") allow public {
  try await fill()
  heading("Orders")
  row {
    link("All", to: "/")
    for one in [Status.open, Status.packed, Status.sent] { link("{one}", to: "/?status={one}") }
  }
  let orders = try await db.all<OrderView>((order) => (status == null || order.status == status) && (city == "" || order.customer.city == city), sort: "-id", take: 50)
  if orders.length == 0 { text("No orders here") }
  for order in orders {
    card("Order {order.id}: {order.customer.name}, {order.customer.city}") {
      text("{order.itemsCount} kinds, {order.status}")
      text(total(order).money("$"))
      link("Open", to: "/orders/{order.id}")
    }
  }
}

page "/orders/{id}" (id: int) allow public {
  let order = try await db.one<OrderView>(id)
  if order == null {
    status(404)
    heading("There is no order {id}")
    return
  }
  heading("Order {order.id}")
  badge("{order.status}")
  text("{order.customer.name}, {order.customer.city}, {order.at.format("d MMMM yyyy")}")
  table(["Item", "Price", "How many", "Together"], order.items.map((item) => [item.name, item.price.money("$"), "{item.count}", (item.price * decimal(item.count)).money("$")]))
  heading(total(order).money("$"), level: 2)
  link("All orders", to: "/")
}
```

```visit
GET /?status=open&city=Multan
200 text/html
Ali Raza

GET /?status=sent
200 text/html
No orders here

GET /?status=lost
400 text/html

GET /orders/1
200 text/html
Tea pot
$22.00

GET /orders/99
404 text/html
There is no order 99
```

- `Status` is an `enum`. It has only these three values. An address with `status=lost` is refused, before your code runs.
- The condition looks into the customer too: `order.customer.city == city`. The database does the work.
- `app.zone("+05:00")` is the clock of your country, for the date of the order.
- `itemsCount` counts the items without reading them.

## Step 3: the way of an order

```js website file orders.an
app.zone("+05:00") // the clock of Pakistan

enum Status {
  open
  packed
  sent
}

class Customer {
  id: int
  name: string
  city: string
}
class Order {
  id: int
  customerId: int
  status: Status = Status.open
  at: time
}
class Item {
  id: int
  orderId: int
  name: string
  price: decimal
  count: int
}

table customers of Customer { id: auto }
table orders of Order {
  id: auto
  customerId: references customers
  at: now
}
table items of Item {
  id: auto
  orderId: references orders, delete together
}

// An order with everything around it. Only for reading.
class OrderView extends Order {
  customer: Customer
  items: [Item]
  itemsCount: int
}

fn total(order: OrderView): decimal { return order.items.sum((item) => item.price * decimal(item.count)) }

async fn fill() fails {
  if (try await db.count<Customer>()) > 0 { return }
  try await db.transaction {
    let sara = try await db.insert<Customer>(name: "Sara Khan", city: "Lahore")
    let ali = try await db.insert<Customer>(name: "Ali Raza", city: "Multan")
    let first = try await db.insert<Order>(customerId: sara.id)
    try await db.insert<Item>(orderId: first.id, name: "Green tea", price: 4.50, count: 2)
    try await db.insert<Item>(orderId: first.id, name: "Tea pot", price: 22, count: 1)
    let second = try await db.insert<Order>(customerId: ali.id)
    try await db.insert<Item>(orderId: second.id, name: "Black tea", price: 3.80, count: 5)
  }
}

page "/" (status: Status? = null, city: string = "") allow public {
  try await fill()
  heading("Orders")
  row {
    link("All", to: "/")
    for one in [Status.open, Status.packed, Status.sent] { link("{one}", to: "/?status={one}") }
  }
  let orders = try await db.all<OrderView>((order) => (status == null || order.status == status) && (city == "" || order.customer.city == city), sort: "-id", take: 50)
  if orders.length == 0 { text("No orders here") }
  for order in orders {
    card("Order {order.id}: {order.customer.name}, {order.customer.city}") {
      text("{order.itemsCount} kinds, {order.status}")
      text(total(order).money("$"))
      link("Open", to: "/orders/{order.id}")
    }
  }
}

page "/orders/{id}" (id: int) allow public {
  let order = try await db.one<OrderView>(id)
  if order == null {
    status(404)
    heading("There is no order {id}")
    return
  }
  heading("Order {order.id}")
  badge("{order.status}")
  text("{order.customer.name}, {order.customer.city}, {order.at.format("d MMMM yyyy")}")
  table(["Item", "Price", "How many", "Together"], order.items.map((item) => [item.name, item.price.money("$"), "{item.count}", (item.price * decimal(item.count)).money("$")]))
  heading(total(order).money("$"), level: 2)
  let next = after(order.status)
  if next != null { form(to: "/orders/{id}/next") { button("It is {next}") } }
  if order.status == Status.open { form(to: "/orders/{id}/delete") { button("Delete", kind: "danger") } }
  link("All orders", to: "/")
}

fn after(status: Status): Status? {
  return match status {
    open => Status.packed
    packed => Status.sent
    sent => null
  }
}

api POST "/orders/{id}/next" (id: int) fails allow public {
  let order = try await db.one<Order>(id)
  if order == null { fail PublicError("This order is gone") }
  let next = after(order.status)
  if next != null { try await db.update<Order>(id, status: next) }
  goTo("/orders/{id}")
}

api POST "/orders/{id}/delete" (id: int) fails allow public {
  let gone = try await db.delete<Order>((order) => order.id == id && order.status == Status.open)
  if gone == 0 { fail PublicError("Only an open order can be deleted") }
  goTo("/", flash: "Order {id} and its items are deleted")
}
```

```visit
GET /
200 text/html

POST /orders/1/next x=1
303 /orders/1

GET /orders/1
200 text/html
It is sent

POST /orders/1/delete x=1
400 text/html
Only an open order can be deleted

POST /orders/2/delete x=1
303 /

GET /
200 text/html
Order 2 and its items are deleted
```

- `after` knows the way: open, packed, sent. `match` must have an answer for each value. When you add a value to the `enum`, Asaan shows you every place that must know it.
- `delete together` at the table deletes the items with their order. Without it, the database would refuse to delete an order that has items.
- The rule "only an open order" is in the condition of `db.delete`. So it is also true when somebody else sends the order in the same second.

These pages are open to everybody here. For a real shop, put them into a [group for admins](https://asaan.devatstack.com/tutorials/36-staff-side).

## Common mistakes

| What you see | Why |
|---|---|
| you cannot save an `OrderView` | save with the class of the table: `db.update<Order>(...)` |
| a field stays empty | the name must fit: `customerId` belongs to `customer`, and the table `items` to `items` |
| the page is slow with many orders | use `take`, or `page` and `size`, as in [Search, filters and pages](https://asaan.devatstack.com/tutorials/33-search-and-filters) |

## Try it yourself

- Show the customers, with `ordersCount: int` and `latestOrder: Order?`.
- Let the staff search for a name: `order.customer.name.contains(word)`.

## What you learned

`references`, a class that `extends` another, rows with their own rows, `enum`, `match` and `delete together`.

Next: [Numbers that move by themselves](https://asaan.devatstack.com/tutorials/40-live-numbers).
