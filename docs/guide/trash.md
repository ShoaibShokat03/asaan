# Undo a delete: `trash`

**This needs the next version of Asaan, after 0.9.2.**

People delete the wrong thing. With `trash`, a deleted row can come back:

```js
class Product {
  id: int
  name: string
  code: string
}

table products of Product {
  id: auto
  code: unique, max 20
  trash: "30 days"
}

async fn show() fails {
  let tea = try await db.insert<Product>(name: "Tea", code: "T1")

  try await db.delete<Product>(tea.id)
  print(try await db.count<Product>())

  try await db.restore<Product>(tea.id)
  print(try await db.count<Product>())
}
try await show()
```

```output
0
1
```

After 30 days, the row is really deleted. The time can be in `seconds`, `minutes`, `hours` or `days`.

| Write | Does |
|---|---|
| `db.delete<Product>(id)` | puts the row in the trash. A condition is possible too, as always |
| `db.trash<Product>()` | gives the rows in the trash, the last deleted one first |
| `db.restore<Product>(id)` | brings the row back with the same id. It gives `1`, or `0` when it is not in the trash |
| `db.deleteForever<Product>(id)` | deletes the row at once, from the table or from the trash |

A page for it:

```js website check
class Product {
  id: int
  name: string
}
table products of Product { id: auto, trash: "30 days" }

page "/trash" () allow role("admin") {
  heading("Trash")
  for product in try await db.trash<Product>() {
    form(to: "/trash/{product.id}/back") {
      text(product.name)
      button("Bring back")
    }
  }
}

api POST "/trash/{id}/back" (id: int) fails allow role("admin") {
  try await db.restore<Product>(id)
  goTo("/trash")
}

class User {
  id: int
  email: string
  secret passwordHash: string
  role: string
}
table users of User { id: auto, email: unique, max 255 }

page "/login" () allow public { heading("Sign in") }
```

## Good to know

- A row in the trash is not in its table any more. So it is in no list, search, count or sum, and not in the rows of another class.
- Rows with `delete together` go to the trash with their row, and come back with it. `db.trash` shows only the row that you deleted.
- A `unique` value is free again after the delete. If another row uses it now, `db.restore` fails with the kind `duplicate`. If the row belonged to a row that is gone, the kind is `reference`.
- Inside `allow user`, a table with an [`owner`](logins.md) gives, restores and deletes only the rows of the visitor, also in the trash.
- The time is fixed when the row is deleted. A new time in the code counts for the next ones.
- `db.run(sql"delete ...")` does not use the trash. The [database page](database-page.md) does, but not its box for SQL.
- `trash` is only for tables in `db`, not for [other databases](databases.md).

## When somebody asks you to delete their data

Then it must really be gone, also from the trash. Use `db.deleteForever`:

```js website check
class User {
  id: int
  email: string
  secret passwordHash: string
}
class Letter {
  id: int
  userId: int
  text: string
}
table users of User { id: auto, email: unique, max 255, trash: "30 days" }
table letters of Letter {
  userId: references users, delete together
  trash: "30 days"
}

api DELETE "/me" () fails allow user {
  try await db.deleteForever<User>(user.id)
  goTo("/")
}
```

Everything with `delete together` goes too, and also the letters of this user that were already in the trash. Without `delete together`, delete those rows first.
Do not forget files, and old [backups](database.md): they still have the row.
