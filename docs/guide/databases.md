# More than one database

`db` is the main database of your program. For another one, such as the database of an old shop, make a `Database`:

```js
let oldShop = Database(
  "mysql",
  host: env("OLD_HOST"),
  user: env("OLD_USER"),
  password: env("OLD_PASSWORD"),
  name: "shop",
)

class Order {
  id: int
  city: string
  price: decimal
}

table orders of Order in oldShop {
  id: auto
}

page "/" () allow public {
  let orders = try await oldShop.all<Order>(sql"select * from orders order by id desc limit 20")
  heading("Old orders")
  for order in orders { text("{order.city}: {order.price}") }
}
```

- Write it at the top of a file, outside of `{ }`. The values are the same as in [`db.connect`](database.md#other-databases).
- A whole address is possible too: `Database("sqlite:old.db")` or `Database(env("OLD_SHOP"))`.
- You never open or close it. It connects when you use it for the first time, and shares a few connections between all visitors.
- You can make as many as you need. Other files can use one after `export let oldShop = Database(...)` and an [import](imports.md).

## What it can do

Everything that [`db`](database.md) can do, with its own name in front:

| You write | What it does |
|---|---|
| `try await oldShop.all<Order>(sql"...")` | gives a list |
| `try await oldShop.one<Order>(5)` | gives one row, or `null` |
| `try await oldShop.insert<Order>(city: "Lahore", price: 5)` | adds a row |
| `try await oldShop.update<Order>(5, price: 6)` | changes a row |
| `try await oldShop.delete<Order>(5)` | deletes a row |
| `try await oldShop.count<Order>()`, `sum<Order>("price")` | counts, adds up |
| `try await oldShop.run(sql"...")` | your own command |
| `try await oldShop.transaction { }` | all or nothing |
| `await oldShop.status()` | everything about the connection |
| `oldShop.kind()` | `SQLite`, `MySQL` or `PostgreSQL` |

## Its tables

`table orders of Order in oldShop { id: auto }` says that the table is in `oldShop`.

- Asaan never makes or changes a table there. The table must exist, with a column for each field of the class.
- `table notes of Note { }`, without `in`, is in `db` as always.
- To read with your own SQL, a class is enough. You need no `table`.
- A date column that another program made, such as `datetime` or `timestamp`, is a `string` in your class: `made: string` gives `2026-02-28 23:59:58`. A field with the type `time` does not fit it.
- Logins, jobs and webhooks are always in `db`.

## Is it working? `status`

```js
let oldShop = Database("mysql", host: env("OLD_HOST"), user: env("OLD_USER"), password: env("OLD_PASSWORD"), name: "shop")

let status = await oldShop.status()
if status.isConnected {
  print("{status.kind} {status.version} answers in {status.ping} ms")
} else {
  print("It does not work: {status.error}")
}
```

`status` asks the server, and never fails. `await db.status()` works too.

| Field | What it is |
|---|---|
| `isConnected` | `true` when the database answers |
| `error` | why it does not work, or `""` |
| `kind`, `version` | such as `MySQL` and `8.0.36` |
| `host`, `port` | the server. `""` and `0` for SQLite |
| `name`, `user` | the database, or the file of SQLite, and who signs in |
| `ping` | how long the answer took, in milliseconds |
| `connections` | how many connections are open now |

The password is not in it. Show these details only to yourself, for example on a page with `allow role("admin")`.

## When it is down

Your program also starts when `oldShop` does not work. Only the calls to `oldShop` fail, and the next call tries to connect again:

```js
let oldShop = Database("mysql", host: env("OLD_HOST"), user: env("OLD_USER"), password: env("OLD_PASSWORD"), name: "shop")

await oldShop.run(sql"update orders set seen = 1 where id = 5") catch err {
  if err.kind == "noConnection" { print("The old shop is closed now") } else { print(err.message) }
}
```

The message starts with the name of the database. All kinds are in [The kind of a database error](database.md#the-kind-of-a-database-error).

## Give a database to a function

`Database` is a type, and `db` is a value of it. So one function works for every database:

```js
let oldShop = Database("sqlite:old.db")

class Order {
  id: int
  city: string
}

table orders of Order { id: auto }

async fn countOrders(shop: Database): int fails {
  return try await shop.count<Order>()
}

let here = try await countOrders(db)
let there = try await countOrders(oldShop)
print("{here} here, {there} in the old shop")
```

A field of a class can hold one too: `base: Database`.

## Copy rows from one to the other

```js
let oldShop = Database("sqlite:old.db")

class Order {
  id: int
  city: string
}

table orders of Order { id: auto }

let old = try await oldShop.all<Order>()
try await db.transaction {
  for order in old { try await db.insert<Order>(city: order.city) }
}
```

A transaction protects one database. So inside `db.transaction` you can read from `oldShop`, but changing it is an error.

## Good to know

- An SQLite file must exist. Only `db` makes a new file.
- In [tests](tests.md#testing-the-database), each `Database` is empty and in memory, with your tables. A test never touches the real one.
- `oldShop.backup("copy.db")` is only for SQLite.
- A [package](packages.md) cannot make a `Database`. It can take yours as an input.
- Two SQLite databases were tried together, and a MySQL server that is down. A second database on a real MySQL or PostgreSQL server was not tried yet.
