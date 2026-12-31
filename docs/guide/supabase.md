# Supabase

[Supabase](https://supabase.com) is a ready server with a database, accounts and files. Asaan can use all three.

```js check
import { Supabase, Rows } from "asaan/supabase"

class Product {
  id: int
  name: string
  price: int
}

let supa = Supabase(env("SUPABASE_URL") ?? "", env("SUPABASE_KEY") ?? "")
let products = Rows<Product>(supa, "products")

for product in try await products.all(where: { "city": "Lahore" }, order: "price.desc", limit: 20) {
  print("{product.name}: {product.price}")
}
```

You find the address and the key in the settings of your project. Write them in [`.env`](env.md).

**The `service_role` key opens everything.** Use it only on your own server, and never in a phone app. For visitors, use the `anon` key and switch on *Row Level Security* in Supabase. Then `supa.as(ticket)` works with the rights of one visitor.

## Rows

| Write | What it does |
|---|---|
| `products.all(where: {...}, order: "price.desc", limit: 20, skip: 40)` | a list. Without `limit`, at most 100 |
| `products.one({ "id": "7" })` | the first one, or `null` |
| `products.insert(Product(7, "Tea", 450))` | saves it, and gives the row |
| `products.update({ "id": "7" }, { "price": "500" })` | changes these rows |
| `products.remove({ "id": "7" })` | deletes these rows |
| `supa.call("total_sales", { "city": "Lahore" })` | a function in the database, as [`Json`](json.md) |

The fields of the class have the names of the columns.

## Accounts and files

| Write | What it does |
|---|---|
| `supa.signUp(email, password)`, `supa.signIn(email, password)` | gives the user, with a `ticket` |
| `supa.user(ticket)` | who it is, or `null` |
| `supa.again(newTicket)` | a fresh ticket, when the old one ends |
| `supa.signOut(ticket)` | ends it |
| `supa.saveFile("photos/1.jpg", data, type: "image/jpeg")` | keeps a file. The first part is the bucket |
| `supa.readFile(name)`, `supa.removeFile(name)`, `supa.linkFile(name, minutes: 10)` | reads, deletes, and a link for a short time |

## Your users sign in with Supabase

**This needs the next version of Asaan, after 0.9.4.**

Keep the accounts at Supabase, and use [`allow user`](logins.md#who-may-come-in) and [`allow token`](tokens.md) as always. Each person also gets a row in your own table, with their number at Supabase:

```js website check
import { Supabase, SupabaseUser } from "asaan/supabase"

class User {
  id: int
  supabaseId: string
  email: string
  role: string = "user"
}
table users of User {
  id: auto
  supabaseId: unique, max 60
}

fn supa(): Supabase { return Supabase(env("SUPABASE_URL") ?? "", env("SUPABASE_KEY") ?? "") }

// The row of this person. The first time, it is made
async fn accountOf(person: SupabaseUser): User fails {
  let known = try await db.one<User>(sql"select * from users where supabase_id = {person.id}")
  return known ?? try await db.insert<User>(supabaseId: person.id, email: person.email)
}

// For apps: whose ticket is this?
async fn ownerOf(ticket: string): User? fails {
  let person = try await supa().user(ticket)
  if person == null { return null }
  return try await accountOf(person)
}
app.tokens(ownerOf)

api GET "/me" (): User allow token { return user }

// For pages: a form asks for the password, and Supabase checks it
api POST "/sign-in" (email: string, password: string) fails allow public limit 10 per minute {
  let person = try await supa().signIn(email, password)
  try await auth.signIn(try await accountOf(person), goTo: "/")
}

page "/login" () allow public {
  html"""
    <form method="post" action="/sign-in">
      <input name="email" type="email" required>
      <input name="password" type="password" required>
      <button>Sign in</button>
    </form>
  """
}

page "/" () allow user { text("Hello {user.email}") }
```

- **Pages** use `allow user`. After `auth.signIn`, the browser has a login of your website, as with every other login. Supabase is asked only once.
- **Apps**, and pages with the JavaScript of Supabase, use `allow token`. They send the ticket of Supabase: `Authorization: Bearer the-ticket`.
- `app.tokens(ownerOf)` names your function. It gets the ticket and gives the `User`, or `null` when the ticket is wrong. Then the answer is 401. Tokens of [`auth.token`](tokens.md) still work too.
- The answer of `ownerOf` counts for one minute, so your website does not ask Supabase for every request. The row in `users` is read each time.
- When Supabase cannot be reached, the answer is an error (500) and not 401. So an app does not throw away a good ticket.
- Find people by `supabaseId`, and not by the email. An email can change, and it is only proven when `person.emailIsSure` is true and Supabase asks people to confirm it.
- When you block somebody at Supabase, their ticket ends within a minute. A browser that is signed in stays signed in: delete the row in `users`, or give it a role that may do nothing.

`app.tokens` works with every service that gives tickets, when your function can ask it whose ticket it is.

## Live changes: `follow`

`products.follow(...)` calls your function each time a row changes in Supabase, no matter which program changed it. Here all open pages follow at once:

```js check
import { Supabase, Rows } from "asaan/supabase"

class Product {
  id: int
  name: string
  price: int
}

server fn products(): [Product] fails allow public {
  let supa = Supabase(env("SUPABASE_URL") ?? "", env("SUPABASE_KEY") ?? "")
  return try await Rows<Product>(supa, "products").all(order: "name")
}

socket "/changes" (message: string) allow public {
  open { join("products") }
  message { }
}

every 5 seconds {
  let supa = Supabase(env("SUPABASE_URL") ?? "", env("SUPABASE_KEY") ?? "")
  try await Rows<Product>(supa, "products").follow(async (change) => sendTo("products", "new"))
}

page "/" () allow public {
  load all = products()
  async fn again() {
    all = await products() catch err { return }
  }
  let line = connect("/changes", onMessage: (text) => again(), onMissed: () => again())

  for product in all { text("{product.name}: {product.price}") }
}
```

- `change.kind` is `"insert"`, `"update"`, `"delete"` or `"missed"`. `change.row` is the new row, or `null`. `change.id` is its `id`.
- `follow` does not end. When the connection breaks, it connects again and gives `"missed"`: read the rows again then.
- It fails when Supabase says no. `every 5 seconds` starts it again, and never twice at the same time.
- `follow(work, where: { "city": "Lahore" })` gives only these rows.
- Keep the work short. While it runs, the next change waits.

Supabase sends changes only of tables that you choose. Write this once in its SQL editor: `alter publication supabase_realtime add table products;`. With *Row Level Security*, the key must also be allowed to read the rows, or nothing comes and nobody tells you.

It was tried with a program that acts like Supabase, and not yet with the real one.
