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

This catches a forgotten check. It does not understand every possible SQL command, so read your special ones with care. Normally, all companies are in one database.

## A database for each company

Some companies ask for a database of their own: a mistake can never mix the rows, and you can copy, move or delete the data of one company alone. One line in the main file does it: `app.companyDatabases()`.

- The tables `User` and `Company` stay in `db`, and so do all tables without `company`.
- Every other table with `company` is in the database of its company. For SQLite, that is the file `companies/5.db` beside `app.db`. For MySQL and PostgreSQL, it is `shop_5` beside `shop`.
- Asaan makes this database when the company is used for the first time, and adds new fields to it by itself.
- Your code stays the same: `db.all<Invoice>()` asks the database of the visitor's company.

| Good to know | |
|---|---|
| Numbers | each company has its own, so the first invoice of each one is number 1 |
| `db.transaction` | covers `db` and the databases of the companies. When the computer stops in the very last moment, one of them can be saved and another not |
| One SQL command | can only be about one company, and cannot use a table of `db` too. Ask in two steps |
| Foreign rows | a table of a company cannot refer to a table in `db` in SQL. Save the id, and ask for it |
| `asaan db` and `testData` | show and fill only the tables in `db` |
| MySQL and PostgreSQL | the account of `db` must be allowed to make databases. Else make them yourself |

Your own staff asks one company after the other:

```js website check
app.companyDatabases()
class Company {
  id: int
  name: string
}
table companies of Company { id: auto }
class User {
  id: int
  companyId: int
  email: string
  role: string = "user"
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

page "/all" () allow role("admin") {
  var sum = 0
  for company in try await db.all<Company>(anyCompany: true) {
    sum += try await db.count<Invoice>(sql"company_id = {company.id}", anyCompany: true)
  }
  text("{sum} invoices in all companies")
}
```

Other places for the databases: write the setting `COMPANY_DATABASE` into `.env`, with a `*` for the number of the company, like `sqlite:D:/data/company-*.db`.

**Choose it before you go online.** When you add the line later, the old rows stay in `db`, and Asaan does not move them.
