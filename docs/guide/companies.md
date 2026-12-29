# Many companies in one website: `company`

**This needs the next version of Asaan, after 0.9.2.**

Many products are sold to companies. Each company has its own people and its own rows, and must never see those of another. Write `company` at the field, and Asaan keeps them apart:

```js check
class Company {
  id: int
  name: string
}
table companies of Company { id: auto }

class User {
  id: int
  companyId: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  companyId: company
}

class Invoice {
  id: int
  companyId: int
  text: string
}
table invoices of Invoice {
  id: auto
  companyId: company
}

page "/login" () allow public { }

page "/" () allow user {
  for invoice in try await db.all<Invoice>() { text(invoice.text) }
}

api POST "/add" (text: string) fails allow user {
  try await db.insert<Invoice>(text: text)
  goTo("/")
}
```

Three things are needed: a class `Company` with a table, a field with `company` in the table of `User`, and one in each table that belongs to a company.

Then, inside `allow user`:

| Write | What it does |
|---|---|
| `db.insert<Invoice>(text: text)` | saves the row for the company of `user`. You do not write `companyId` |
| `db.all<Invoice>()`, `db.one<Invoice>(id)` | only rows of this company |
| `db.update<Invoice>(id, ...)`, `db.delete<Invoice>(id)` | only rows of this company |

When you write SQL yourself, `company_id = {user.companyId}` must be in it. If you forget it, the program does not compile. The names in `cache` and `messages` must have the company in them too, such as `cache.get("prices {user.companyId}")`.

The [trash](trash.md) and the [history](history.md) of a table show only the rows of this company too.

Should your own staff see all companies? Then say so: `db.all<Invoice>(anyCompany: true)`.

A table can have only one of `company` and [`owner`](logins.md#rows-that-belong-to-someone).

This catches a forgotten check. It does not understand every possible SQL command, so read your special ones with care. All companies are in one database. A database for each company is not there yet.
