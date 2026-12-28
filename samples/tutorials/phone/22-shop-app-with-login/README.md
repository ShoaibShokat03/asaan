# 22. A shop app with a login

The last apps kept everything on the phone. A shop is different: all customers see the same goods, and the shop must get the orders. So this app has a server. The website, the server and the app are in one file.

It helps when you did the tutorial about [logins](https://asaan.devatstack.com/tutorials/9-logins) before.

## Step 1: the app asks the server

Make a file `shop.an`:

```js file shop.an
app.name("Fresh Shop")
app.server("https://myshop.com")

class Product {
  id: int
  name: string
  price: int
}

table products of Product { id: auto }

server fn getProducts(): [Product] fails allow public {
  if try await db.count<Product>() == 0 {
    try await db.insert<Product>(name: "Bread", price: 150)
    try await db.insert<Product>(name: "Honey", price: 900)
  }
  return try await db.all<Product>(sort: "name")
}

page "/" () allow public {
  title("Fresh Shop")
  heading("Fresh Shop")
  for product in try await getProducts() { text("{product.name}: {product.price} rupees") }
}

screen Main() {
  load products = try await getProducts()

  title("Fresh Shop")
  for product in products {
    item(product.name, text: "{product.price} rupees", icon: "cart")
  }
}
```

```text
asaan dev shop.an
```

You get both: the website at http://localhost:8080, and the phone. They show the same goods.

- **`server fn`** runs on your server. The app has only its name, what it needs and what it gives. The code and the table stay on the server.
- **`load`** gets something before the screen opens.
- `app.server` is the address that a real phone uses. On your computer the phone finds your server by itself.

## Step 2: when there is no internet

A phone loses its connection all the time, so each call to the server can fail. Close the server, or turn off the internet of a real phone, and open the app:

- What a screen needs with `load`: the app says that it could not open, with a button **Try again**. You write nothing for it.
- What happens after a tap: with `try`, the person sees the message.
- To do something else, use `catch`:

```text
let orders = await myOrders() catch err {
  toast(if err.kind == "network" { "No internet. Try again later" } else { err.message })
  return
}
```

## Step 3: accounts and orders

Everybody may look at the goods. To order, a person must sign in. This is the complete program:

```js file shop.an
app.name("Fresh Shop")
app.color("#2f6f3e")
app.server("https://myshop.com")

class User {
  id: int
  email: string
  secret passwordHash: string
}

class Product {
  id: int
  name: string
  price: int
}

class Order {
  id: int
  userId: int
  product: string
  price: int
}

table users of User {
  id: auto
  email: unique, max 255
}
table products of Product { id: auto }
table orders of Order {
  id: auto
  userId: owner
}

// ---------- The server ----------

server fn getProducts(): [Product] fails allow public {
  if try await db.count<Product>() == 0 {
    try await db.insert<Product>(name: "Bread", price: 150)
    try await db.insert<Product>(name: "Honey", price: 900)
  }
  return try await db.all<Product>(sort: "name")
}

server fn buy(productId: int) fails allow user {
  let product = try await db.one<Product>(productId)
  if product == null { fail PublicError("We do not have this any more") }
  try await db.insert<Order>(userId: user.id, product: product.name, price: product.price)
}

server fn myOrders(): [Order] fails allow user {
  return try await db.all<Order>((order) => order.userId == user.id, sort: "-id")
}

server fn signUp(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  if !clean.contains("@") { fail PublicError("Write your email") }
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account") }
  let user = try await db.insert<User>(email: clean, passwordHash: hash)
  try await auth.signIn(user)
}

server fn signIn(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user)
}

server fn signOut() fails allow user { try await auth.signOut() }

page "/" () allow public {
  title("Fresh Shop")
  heading("Fresh Shop")
  for product in try await getProducts() { text("{product.name}: {product.price} rupees") }
}

// ---------- The app ----------

screen Main() {
  load products = try await getProducts()

  title("Fresh Shop")
  for product in products {
    item(product.name, text: "{product.price} rupees. Tap to order", icon: "cart", onClick: async () => {
      try await buy(product.id)
      toast("{product.name} is ordered")
    })
  }
  button("My orders", icon: "user", onClick: () => Orders().open())
}

screen Orders() {
  load orders = try await myOrders()

  title("My orders")
  if orders.length == 0 { text("No orders yet") }
  for one in orders { item(one.product, text: "{one.price} rupees", icon: "clock") }
  button("Sign out", onClick: async () => {
    try await signOut()
    close()
  })
}

screen Login() {
  state email = ""
  state password = ""
  state fresh = false

  title(if fresh { "New account" } else { "Sign in" })
  input(label: "Email", type: "email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button(if fresh { "Make my account" } else { "Sign in" }, kind: "main", onClick: async () => {
    if fresh { try await signUp(email, password) } else { try await signIn(email, password) }
    close()
  })
  switch(label: "I am new here", bind: fresh)
}
```

Tap **My orders**. You are not signed in, so the app opens `Login` by itself. Turn on "I am new here", make an account, and your orders open.

- **`allow user`** at a `server fn` means: only for people who are signed in. The server looks at this, not the app. In it, `user` is that person.
- **`screen Login()`** has this name on purpose. It opens each time the server says that nobody is signed in. After `close()`, the screen that needed the login opens.
- When the login was needed for a tap, like an order, the person taps again after it.
- `buy` gets only the number of the product. The price comes from the table. Never take a price from the app: a bad person can send any number to your server.
- A real phone keeps the login for the next time. The phone on your computer forgets it when you close it.

## What you learned

| | |
|---|---|
| `server fn getProducts() allow public` | code on the server that the app can call |
| `load products = try await getProducts()` | what a screen needs before it opens |
| `allow user` | only with a login |
| `screen Login()` | opens by itself when a login is needed |

Putting the server online is in the tutorial [A finished program, and going online](https://asaan.devatstack.com/tutorials/8-online). Next: [Finish your app](https://asaan.devatstack.com/tutorials/23-finish-your-app).
