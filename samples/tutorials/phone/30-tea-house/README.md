# 30. Tea House, the whole thing

The last tutorial puts everything together. One file makes a complete business:

- a **website** with the menu
- a **page for the staff**, with the orders that wait
- a **server** with a database and accounts
- a **phone app** with tabs, orders, favourites on the phone, and a reminder

You know all the parts already. New is only how they work together.

## Step 1: who works here?

Make a new folder with a file `.env`:

```text file .env
STAFF=staff@example.com
```

The account with this email is the staff. It is not in the program, so that nobody can read it there, and you can change it without a new version.

## Step 2: the program

Make a file `teahouse.an`:

```js file teahouse.an
app.name("Tea House")
app.color("#a63e14")
app.server("https://myserver.com")

// ---------- What is saved ----------

class User {
  id: int
  email: string
  secret passwordHash: string
  role: string = "guest"
}
class Tea {
  id: int
  name: string
  about: string
  price: int
}
class Order {
  id: int
  userId: int
  tea: string
  cups: int
  price: int
  ready: bool
}
class Favourite {
  id: int
  tea: string
}

table users of User {
  id: auto
  email: unique, max 255
}
table teas of Tea { id: auto }
table orders of Order {
  id: auto
  userId: owner
}
table favourites of Favourite on phone {
  id: auto
  tea: unique, max 100
}

// ---------- Accounts: for the website and the app ----------

server fn signUp(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  if !clean.contains("@") { fail PublicError("Write your email") }
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account") }
  let role = if clean == env("STAFF") { "staff" } else { "guest" }
  let user = try await db.insert<User>(email: clean, passwordHash: hash, role: role)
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

// ---------- The tea and the orders ----------

server fn getTeas(): [Tea] fails allow public {
  if try await db.count<Tea>() == 0 {
    try await db.insert<Tea>(name: "Kahwa", about: "With almonds", price: 120)
    try await db.insert<Tea>(name: "Green tea", about: "Fresh, from Hunza", price: 80)
    try await db.insert<Tea>(name: "Doodh patti", about: "Strong, with milk", price: 90)
  }
  return try await db.all<Tea>(sort: "name")
}

server fn sendOrder(teaId: int, cups: int) fails allow user {
  let tea = try await db.one<Tea>(teaId)
  if tea == null { fail PublicError("We do not have this tea any more") }
  if cups < 1 || cups > 9 { fail PublicError("Order 1 to 9 cups") }
  try await db.insert<Order>(userId: user.id, tea: tea.name, cups: cups, price: tea.price * cups, ready: false)
}

server fn myOrders(): [Order] fails allow user {
  return try await db.all<Order>((order) => order.userId == user.id, sort: "-id", take: 20)
}

server fn openOrders(): [Order] fails allow role("staff") {
  return try await db.all<Order>((order) => order.ready == false, sort: "id")
}

server fn setReady(id: int) fails allow role("staff") {
  try await db.update<Order>(id, ready: true)
}

// ---------- The website ----------

page "/" () allow public {
  title("Tea House")
  heading("Tea House")
  text("Mall Road, Lahore. Open every day from 9 to 11.")
  for tea in try await getTeas() {
    card(tea.name) { text("{tea.about}, {tea.price} rupees") }
  }
}

page "/login" () allow public {
  state email = ""
  state password = ""
  state problem = ""

  title("Sign in")
  heading("Sign in")
  if problem != "" { alert(problem, kind: "bad") }
  input(label: "Email", type: "email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button("Sign in", kind: "main", onClick: async () => {
    await signIn(email, password) catch err {
      problem = err.message
      return
    }
    goTo("/staff")
  })
}

page "/staff" () allow role("staff") {
  state orders = try await openOrders()

  async fn look() { orders = await openOrders() catch orders }
  timer 10000 { await look() }

  title("Orders")
  heading("Orders")
  if orders.length == 0 { text("Everything is ready") }
  for order in orders {
    card("{order.cups} x {order.tea}") {
      button("Ready", kind: "main", onClick: async () => {
        await setReady(order.id) catch err { return }
        await look()
      })
    }
  }
}

// ---------- The app ----------

screen Main() {
  load teas = try await getTeas()
  state favourites = try await db.all<Favourite>()
  state chosen: Tea? = null
  state cups = 1
  state open = false

  title("Tea House")
  tabs {
    tab("Menu", icon: "cup") {
      for tea in teas {
        item(tea.name, text: "{tea.about}, {tea.price} rupees", icon: if favourites.any((one) => one.tea == tea.name) { "heart" } else { "cup" }, onClick: () => {
          chosen = tea
          cups = 1
          open = true
        })
      }
    }
    tab("Tea time", icon: "clock") {
      text("The app can remind you every day at 5.")
      button("Remind me", kind: "main", onClick: () => {
        remind("Tea time", at: time.today.clock(17), every: "day", text: "Your tea is waiting", name: "tea")
        toast("Every day at 5")
      })
      button("No more reminders", onClick: () => {
        cancelReminder("tea")
        toast("No more reminders")
      })
    }
    tab("Me", icon: "user") {
      button("My orders", icon: "cart", onClick: () => Orders().open())
      button("Sign out", onClick: async () => {
        try await signOut()
        toast("You are signed out")
      })
    }
  }

  sheet(chosen?.name ?? "Tea", bind: open) {
    stepper(label: "Cups", min: 1, max: 9, bind: cups)
    text("Together: {cups * (chosen?.price ?? 0)} rupees")
    button("Order now", kind: "main", icon: "cart", onClick: async () => {
      if chosen == null { return }
      try await sendOrder(chosen.id, cups)
      open = false
      toast("Your order is sent")
      celebrate()
    })
    button("My favourite", icon: "heart", onClick: async () => {
      if chosen == null { return }
      try await db.save<Favourite>(by: "tea", tea: chosen.name)
      favourites = try await db.all<Favourite>()
      open = false
    })
  }
}

screen Orders() {
  load first = try await myOrders()
  state orders = first

  title("My orders")
  refresh(async () => { orders = try await myOrders() })
  if orders.length == 0 { text("No orders yet") }
  for order in orders {
    item("{order.cups} x {order.tea}", text: if order.ready { "Ready for you" } else { "We are making it" }, icon: if order.ready { "check" } else { "clock" })
  }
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

```text
asaan dev teahouse.an
```

## Step 3: use it as a guest

1. In the phone, tap **Kahwa**, choose the cups, and press **Order now**.
2. Nobody is signed in, so `Login` opens. Turn on "I am new here", and make an account.
3. You are back in the menu. Press **Order now** again: the order goes to the server.
4. Tap a tea again, and choose **My favourite**. It gets a heart. This is saved only on this phone.
5. Under **Me**, open **My orders**. It says "We are making it".

## Step 4: use it as the staff

1. In the phone, sign out under **Me**. Tap **My orders**, and make a second account with the email `staff@example.com`.
2. In the browser, open http://localhost:8080/staff. The website asks for a login: use the same account.
3. You see the order of the guest. Press **Ready**.
4. When the guest opens **My orders** again, it says "Ready for you".

Sign in with the first account, and open `/staff`: it is not allowed. The server decides this, with `allow role("staff")`.

## How the parts work together

| Part | It uses |
|---|---|
| website `/` | `getTeas` |
| app, tab "Menu" | `getTeas`, `sendOrder`, and `Favourite` on the phone |
| app, "My orders" | `myOrders`: only the own orders |
| website `/staff` | `openOrders`, `setReady`: only the staff |

- **The same `server fn` works for the website and for the app.** You write each rule once.
- **The price comes from the table**, never from the app.
- The staff page asks for new orders every 10 seconds, with `timer`.
- The reminder at 5 needs no server. The phone keeps it.

**Before real people use it:** make the account of the staff first, before others can use the website. Else somebody else could take this email. More is in [The first admin](https://asaan.devatstack.com/guide/logins#the-first-admin).

## Step 5: make it yours

- Give it a picture, a color and an id, as in [Finish your app](https://asaan.devatstack.com/tutorials/23-finish-your-app).
- Put the server online, as in [A finished program, and going online](https://asaan.devatstack.com/tutorials/8-online).
- Add a photo to each tea, a page where the staff changes the prices, or a table number.
- When the app gets more than five places, take a [menu at the side](https://asaan.devatstack.com/guide/phone-screens#a-menu-at-the-side). It needs the next version of Asaan.

## You did it

You made a program, websites, a Windows app and phone apps, all in one language. This was the last tutorial. The [guide](https://asaan.devatstack.com/guide) has everything else.

Did you make something with Asaan, or was something not clear? [Tell us](https://github.com/ShoaibShokat03/asaan/issues).
