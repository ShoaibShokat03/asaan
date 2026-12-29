# Who changed what: `history`

**This needs the next version of Asaan, after 0.9.2.**

The price is wrong. Who changed it, and what was it before? With `history: true`, a table remembers every change:

```js
class Product {
  id: int
  name: string
  price: decimal
}

table products of Product { id: auto, history: true }

async fn show() fails {
  let tea = try await db.insert<Product>(name: "Tea", price: 2.50)
  try await db.update<Product>(tea.id, price: 3)

  for change in try await db.history<Product>(tea.id) {
    print("{change.what} {change.field}: {change.old ?? "-"} -> {change.new ?? "-"}")
  }
}
try await show()
```

```output
changed price: 2.5 -> 3
added : - -> -
```

`db.history<Product>(id)` gives a list, the newest change first. There is one line for each field that is different.

| Part | What it is |
|---|---|
| `change.time` | when, as a [time](time.md) |
| `change.what` | `added`, `changed`, `deleted` or `restored` |
| `change.field` | the name of the field. Empty for `added` and `restored` |
| `change.old`, `change.new` | the value before and after, as text, or `null`. A time is written in UTC |
| `change.userId` | the id of the [user](logins.md) who was signed in, or `null` |
| `change.place` | where it happened: `POST /products/{id}`, `job cleanUp`, `asaan db`, or `the program` |

A row that is deleted keeps its history, so ask with the same id.

## How long: `history: "365 days"`

`true` keeps everything for ever, and the table `asaan_history` grows. With a time, older changes are removed:

```js check
class Product {
  id: int
  price: decimal
}
table products of Product { id: auto, history: "365 days" }
```

## Good to know

- The change and its history are saved together, or not at all. Inside [`db.transaction`](database.md#all-or-nothing-dbtransaction) too.
- It works for pages, apis, jobs and the [database page](database-page.md), and with several servers on one database.
- A `secret` field is never in it, and not even that it changed.
- An update that changes nothing is not in it.
- `db.run(sql"update ...")` goes around the history. `asaan check` warns about it.
- Inside `allow user`, a table with an [`owner`](logins.md) shows only the history of rows of the visitor.
- Each change is a little slower, because the database reads the row before and after. Tables without `history` are as fast as before.
- `history` is only for tables in `db`, not for [other databases](databases.md).

## When somebody asks you to delete their data

The history has the old values, also after `db.delete`. `db.deleteForever<User>(id)` removes them too. Only one line stays: that the row was deleted, when and by whom.
See [undo a delete](trash.md#when-somebody-asks-you-to-delete-their-data).
