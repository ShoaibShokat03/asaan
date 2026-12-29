# 38. A shop with a cart

You make a shop where people put things into a cart, and order them together. The hard part is not the page. It is to be right when two people buy the last tea pot in the same second.

You need to know [forms and tables](https://asaan.devatstack.com/tutorials/5-notes-website).

## Step 1: the products

```js website file shop.an
class Product {
  id: int
  name: string
  price: int
  stock: int
}

table products of Product { id: auto }

async fn fill() fails {
  if (try await db.count<Product>()) > 0 { return }
  try await db.insert<Product>(name: "Green tea", price: 450, stock: 10)
  try await db.insert<Product>(name: "Black tea", price: 380, stock: 3)
  try await db.insert<Product>(name: "Tea pot", price: 2200, stock: 1)
}

page "/" () allow public {
  try await fill()
  heading("Tea shop")
  grid(columns: 3) {
    for product in try await db.all<Product>() {
      card(product.name) {
        text("Rs {product.price}")
      }
    }
  }
}
```

Prices are whole rupees here, so `int` is enough. With cents, take `decimal`.

## Step 2: the cart

A visitor has no account. So the browser remembers the cart, in a cookie:

```js website file shop.an
class Product {
  id: int
  name: string
  price: int
  stock: int
}

table products of Product { id: auto }

async fn fill() fails {
  if (try await db.count<Product>()) > 0 { return }
  try await db.insert<Product>(name: "Green tea", price: 450, stock: 10)
  try await db.insert<Product>(name: "Black tea", price: 380, stock: 3)
  try await db.insert<Product>(name: "Tea pot", price: 2200, stock: 1)
}

// The cart is a cookie: the id of a product, and how many.
fn cartOf(text: string?): {string: int} {
  let all = json.parse<{string: int}>(text ?? "\{\}") catch null
  return all ?? {}
}

class Line {
  product: Product
  count: int
}

// Names and prices always come from the table, never from the cookie.
async fn lines(cart: {string: int}): [Line] fails {
  let ids = cart.keys().map((key) => int.parse(key) catch 0)
  let products = try await db.all<Product>((product) => ids.contains(product.id))
  return products.map((product) => Line(product, cart["{product.id}"] ?? 1))
}

page "/" () allow public {
  try await fill()
  heading("Tea shop")
  link("Cart ({cartOf(cookie.get("cart")).values().sum()})", to: "/cart")
  grid(columns: 3) {
    for product in try await db.all<Product>() {
      card(product.name) {
        text("Rs {product.price}")
        if product.stock == 0 { badge("Sold out", kind: "bad") } else {
          form(to: "/cart/add/{product.id}") { button("Put into the cart") }
        }
      }
    }
  }
}

api POST "/cart/add/{id}" (id: int) fails allow public {
  let product = try await db.one<Product>(id)
  if product == null { fail PublicError("We do not have this") }
  var now = cartOf(cookie.get("cart"))
  let count = (now["{id}"] ?? 0) + 1
  if count > product.stock { fail PublicError("We have only {product.stock} of {product.name}") }
  now["{id}"] = count
  cookie.set("cart", json.text(now), days: 30)
  goTo("/cart")
}

api POST "/cart/remove/{id}" (id: int) allow public {
  var now = cartOf(cookie.get("cart"))
  now.remove("{id}")
  cookie.set("cart", json.text(now), days: 30)
  goTo("/cart")
}

page "/cart" () allow public {
  heading("Your cart")
  let all = try await lines(cartOf(cookie.get("cart")))
  if all.length == 0 { text("It is empty.") }
  for line in all {
    row {
      text("{line.count} x {line.product.name}: Rs {line.count * line.product.price}")
      form(to: "/cart/remove/{line.product.id}") { button("Remove", kind: "plain") }
    }
  }
  if all.length > 0 {
    heading("Rs {all.sum((line) => line.count * line.product.price)}", level: 2)
  }
  link("Look for more", to: "/")
}
```

```visit
GET /
200 text/html
Green tea

POST /cart/add/1 x=1
303 /cart

POST /cart/add/1 x=1
303 /cart

GET /cart
200 text/html
2 x Green tea: Rs 900

POST /cart/add/3 x=1
303 /cart

POST /cart/add/3 x=1
400 text/html
We have only 1 of Tea pot
```

- The cookie has only the ids and how many, as JSON: `{"1":2}`. **Names and prices are not in it.** They come fresh from the table. So nobody sees an old price, and nobody can bring their own.
- `cartOf` gives an empty cart when there is no cookie, or a strange one.
- `lines` asks for all products of the cart with one question to the database: `ids.contains(product.id)`.
- Without a `SECRET_KEY` in the file `.env`, all carts are empty after a new start of the server. See [settings](https://asaan.devatstack.com/guide/env).

## Step 3: the order

```js website file shop.an
class Product {
  id: int
  name: string
  price: int
  stock: int
}

table products of Product { id: auto }

class Order {
  id: int
  name: string
  address: string
  total: int
  at: time
}

class Item {
  id: int
  orderId: int
  name: string
  price: int
  count: int
}

table orders of Order {
  id: auto
  name: max 80
  address: max 300
  at: now
}

table items of Item {
  id: auto
  orderId: references orders, delete together
}

async fn fill() fails {
  if (try await db.count<Product>()) > 0 { return }
  try await db.insert<Product>(name: "Green tea", price: 450, stock: 10)
  try await db.insert<Product>(name: "Black tea", price: 380, stock: 3)
  try await db.insert<Product>(name: "Tea pot", price: 2200, stock: 1)
}

// The cart is a cookie: the id of a product, and how many.
fn cartOf(text: string?): {string: int} {
  let all = json.parse<{string: int}>(text ?? "\{\}") catch null
  return all ?? {}
}

class Line {
  product: Product
  count: int
}

// Names and prices always come from the table, never from the cookie.
async fn lines(cart: {string: int}): [Line] fails {
  let ids = cart.keys().map((key) => int.parse(key) catch 0)
  let products = try await db.all<Product>((product) => ids.contains(product.id))
  return products.map((product) => Line(product, cart["{product.id}"] ?? 1))
}

page "/" () allow public {
  try await fill()
  heading("Tea shop")
  link("Cart ({cartOf(cookie.get("cart")).values().sum()})", to: "/cart")
  grid(columns: 3) {
    for product in try await db.all<Product>() {
      card(product.name) {
        text("Rs {product.price}")
        if product.stock == 0 { badge("Sold out", kind: "bad") } else {
          form(to: "/cart/add/{product.id}") { button("Put into the cart") }
        }
      }
    }
  }
}

api POST "/cart/add/{id}" (id: int) fails allow public {
  let product = try await db.one<Product>(id)
  if product == null { fail PublicError("We do not have this") }
  var now = cartOf(cookie.get("cart"))
  let count = (now["{id}"] ?? 0) + 1
  if count > product.stock { fail PublicError("We have only {product.stock} of {product.name}") }
  now["{id}"] = count
  cookie.set("cart", json.text(now), days: 30)
  goTo("/cart")
}

api POST "/cart/remove/{id}" (id: int) allow public {
  var now = cartOf(cookie.get("cart"))
  now.remove("{id}")
  cookie.set("cart", json.text(now), days: 30)
  goTo("/cart")
}

page "/cart" () allow public {
  heading("Your cart")
  let all = try await lines(cartOf(cookie.get("cart")))
  if all.length == 0 { text("It is empty.") }
  for line in all {
    row {
      text("{line.count} x {line.product.name}: Rs {line.count * line.product.price}")
      form(to: "/cart/remove/{line.product.id}") { button("Remove", kind: "plain") }
    }
  }
  if all.length > 0 {
    heading("Rs {all.sum((line) => line.count * line.product.price)}", level: 2)
    form(to: "/order") {
      input(label: "Your name", name: "name", required: true)
      textarea(label: "Your address", name: "address", rows: 3)
      button("Order now")
    }
  }
  link("Look for more", to: "/")
}

api POST "/order" (name: string min 2 max 80, address: string min 10 max 300) fails allow public limit 10 per hour {
  let all = try await lines(cartOf(cookie.get("cart")))
  if all.length == 0 { fail PublicError("Your cart is empty") }
  let order = try await db.transaction {
    let order = try await db.insert<Order>(name: name, address: address, total: all.sum((line) => line.count * line.product.price))
    for line in all {
      let product = line.product
      let taken = try await db.update<Product>((p) => p.id == product.id && p.stock == product.stock, stock: product.stock - line.count)
      if taken == 0 || line.count > product.stock { fail PublicError("{product.name} was sold a moment ago. Look at your cart again") }
      try await db.insert<Item>(orderId: order.id, name: product.name, price: product.price, count: line.count)
    }
    order
  }
  cookie.remove("cart")
  goTo("/thanks", flash: "Order {order.id}: Rs {order.total}")
}

page "/thanks" () allow public {
  heading("Thank you!")
  link("Back to the shop", to: "/")
}
```

```visit
GET /
200 text/html

POST /cart/add/1 x=1
303 /cart

POST /cart/add/3 x=1
303 /cart

POST /order name=Sara&address=12 Mall Road, Lahore
303 /thanks

GET /thanks
200 text/html
Order 1: Rs 2650

GET /
200 text/html
Sold out

GET /cart
200 text/html
It is empty

POST /order name=Sara&address=12 Mall Road, Lahore
400 text/html
Your cart is empty
```

An order is four changes: a new order, its items, and less in the stock for each product. If the program stops in the middle, nothing may stay half done. That is what `db.transaction` is for: **all, or nothing**. When something inside fails, everything before it is taken back.

And two people at once? Look at this line:

```text
db.update<Product>((p) => p.id == product.id && p.stock == product.stock, stock: ...)
```

It changes the stock only when it is still the same as a moment ago. `update` says how many rows it changed. When it is 0, somebody else was faster. Then the order fails with a good message, and the stock is still right.

The items keep the name and the price of this day. When the tea costs more next month, the old bill must not change.

## Before you take real money

Nobody pays here yet. A payment company calls your server when the money is there. [Jobs and webhooks](https://asaan.devatstack.com/tutorials/14-jobs-and-webhooks) shows how.

## Common mistakes

| What you see | Why |
|---|---|
| the stock is -1 | somebody used `stock - 1` without the check in the condition |
| an order without items | the changes were not in one transaction. Asaan warns you about it |
| the price in the form is sent back | never believe a price from the browser. Read it from the table |

## Try it yourself

- Let the visitor write how many, with an input `type: "number"`.
- Show all orders on a page for the staff, with [roles](https://asaan.devatstack.com/tutorials/36-staff-side). The next tutorial makes that list.

## What you learned

A cart in a cookie, prices only from the table, `db.transaction`, and a stock that stays right.

Next: [Orders with their items](https://asaan.devatstack.com/tutorials/39-orders-with-items).
