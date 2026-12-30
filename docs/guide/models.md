# Tables as models

**This needs the next version of Asaan, after 0.9.3.**

A shop thinks "the orders of Ali", and not "all orders where the user is 5". You can write it like that. You need no extra class: the
`table` lines already say what belongs together.

```js
class User {
  id: int
  name: string
  city: string
}
class Order {
  id: int
  userId: int
  total: int
}
table users of User { id: auto }
table orders of Order {
  id: auto
  userId: references users
}

test "the orders of Ali" {
  let ali = try await db.users.insert(name: "Ali", city: "Lahore")
  try await ali.orders.add(total: 500)
  try await ali.orders.add(total: 50)

  let big = try await ali.orders((o) => o.total > 100, sort: "-id", take: 10)
  print("{big.length} of {try await ali.orders.count()}")

  let buyer = try await big[0].user()
  print(buyer?.name ?? "nobody")
}
```

```tests
1 of 2
Ali
ok    the orders of Ali

1 passed, 0 failed
```

## The table after `db`

| Write | Is the same as |
|---|---|
| `db.users.all()` | `db.all<User>()` |
| `db.users.one(5)` | `db.one<User>(5)` |
| `db.users.all((u) => u.city == "Lahore", sort: "name", take: 20)` | `db.all<User>(...)` |
| `db.users.insert(name: "Ali", city: "Lahore")` | `db.insert<User>(...)` |

- There are `all`, `one`, `count`, `sum`, `average`, `min`, `max`, `exists`, `insert`, `update`, `delete` and also `save`, `add`, `insertAll`, `trash` and `history`. They take the same as in [Database](database.md).
- The name is that of the table. For the table `order_items`, write `db.orderItems`.
- Both ways do the same work, so they are equally fast and safe. Take the one that you like.
- With a [second database](database.md#other-databases): `oldShop.users.all()`.

## From a row to its rows

| Write | Gives |
|---|---|
| `ali.orders()` | a list. It takes a condition, `sort`, `take` and others, like `all` |
| `ali.orders.count()` | a number. Also `one`, `sum`, `average`, `min`, `max` and `exists` |
| `ali.orders.add(total: 500)` | the new row. `userId` is filled in |
| `ali.orders.update(id, total: 5)`, `ali.orders.delete(id)` | how many rows changed. Orders of others are never touched |
| `order.user()` | the other way: one row, or `null` |

- `ali.orders` works because the table `orders` has `userId: references users`. `order.user()` comes from the name `userId`.
- When two fields point to the same table, say which one: `ali.orders(by: "buyerId")`.
- A field or function of your class with this name comes first.
- Rows with an [owner](logins.md) stay protected: a visitor still gets only their own.

## Many rows at once: `with`

This would ask the database 500 times for 500 users:

```js
class User {
  id: int
  name: string
}
class Note {
  id: int
  userId: int
  text: string
}
table users of User { id: auto }
table notes of Note {
  id: auto
  userId: references users
}

test "slow" {
  for u in try await db.users.all() {
    print((try await u.notes()).length)
  }
}
```

Asaan warns you:

```check
Warning: This asks the database once for each `u`
  in hello.an, line 18, column 22

   18 |     print((try await u.notes()).length)
      |                      ^^^^^^^^^

  Help: Read them together, with a few questions: db.users.with("notes").all(). Then use u.notes without ( )

No errors found
```

`with` reads them together, with two questions for any number of users:

```js
class User {
  id: int
  name: string
}
class Note {
  id: int
  userId: int
  text: string
}
table users of User { id: auto }
table notes of Note {
  id: auto
  userId: references users
}

test "fast" {
  let ali = try await db.users.insert(name: "Ali")
  try await db.users.insert(name: "Sara")
  try await ali.notes.add(text: "Buy tea")

  for u in try await db.users.with("notes").all() {
    print("{u.name}: {u.notes.length}")
  }
}
```

```tests
Ali: 1
Sara: 0
ok    fast

1 passed, 0 failed
```

| Write | Reads |
|---|---|
| `db.users.with("orders", "notes").all()` | users with two lists |
| `db.users.with("orders.orderItems").all()` | also the items of each order |
| `db.orders.with("user").all()` | orders, each with its user |
| `db.users.with("ordersCount").all((u) => ..., sort: "-ordersCount")` | only how many |
| `db.users.with("orders").one(5)` | one user with a list |

- Without `with`, `u.orders.length` does not compile. So you never get an empty list by mistake.
- Such a row is still a `User`, and can go to a function that takes a `User`.
- To give rows with their lists to a function, write [a class for them](database.md#rows-with-their-own-rows).
