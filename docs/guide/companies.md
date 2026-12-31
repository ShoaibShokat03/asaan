# Many companies in one website: `company`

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

Files and jobs need the company too:

- When the visitor chooses the file, put the company into its folder: `sendFile("bills/{user.companyId}", "{id}.pdf")`. Without it, Asaan gives a warning, because `/bills/8` could be the bill of another company.
- In a [job](jobs.md) nobody is signed in. So give it the id of the company, and use it in the SQL: `sql"company_id = {companyId}", anyCompany: true`. Without it, the program does not compile.

This catches a forgotten check. It does not understand every possible SQL command, so read your special ones with care. Normally, all companies are in one database.

## One person in several companies: `member`

**This needs the next version of Asaan, after 0.9.3.**

An accountant works for five shops, and each shop wants to invite its own people. Then a table says who is in which company. Write `member` at the field with the user:

```js website check
class Company {
  id: int
  name: string
  maxInvoices: int? = 100
}
table companies of Company { id: auto }

class User {
  id: int
  companyId: int = 0
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  companyId: company
  email: unique, max 255
}

class Member {
  id: int
  userId: int
  companyId: int
  role: string = "user"
}
table members of Member {
  id: auto
  userId: member
  companyId: company
  unique(userId, companyId)
}

class Invoice {
  id: int
  companyId: int
  text: string
}
table invoices of Invoice {
  id: auto
  companyId: company limit maxInvoices
}

page "/login" () allow public { }

page "/" () fails allow user {
  for company in try await auth.companies() {
    form(choose) {
      input(name: "id", value: "{company.id}", type: "hidden")
      button(company.name)
    }
  }
}

server fn choose(id: int) fails allow user {
  try await auth.switchCompany(id)
  goTo("/invoices")
}

server fn start(name: string min 2) fails allow user {
  var id = 0
  try await db.transaction {
    let company = try await db.insert<Company>(name: name)
    try await db.insert<Member>(userId: user.id, companyId: company.id, role: "admin")
    id = company.id
  }
  try await auth.switchCompany(id)
  goTo("/invoices")
}

page "/invoices" () allow member {
  for invoice in try await db.all<Invoice>() { text(invoice.text) }
}

page "/people" () allow member("admin") {
  for member in try await db.all<Member>() {
    let person = try await db.one<User>(member.userId, anyCompany: true)
    text("{person?.email ?? ""}: {member.role}")
  }
}

server fn remove(id: int) fails allow member("admin") {
  try await db.delete<Member>(id)
  goTo("/people")
}
```

`user.companyId` is now the company that this person has chosen, or 0 for none. Everything above stays the same: `db.all<Invoice>()` gives the rows of that company.

| Write | What it does |
|---|---|
| `allow member` | only people who have chosen a company and are in it |
| `allow member("admin")` | only those with this role **in this company** |
| `auth.companies()` | the companies of this person |
| `auth.member()` | the row of this person in the chosen company, or `null` |
| `auth.switchCompany(id)` | chooses another company. It fails when the person is not in it |

Asaan looks into the table of members at each visit. So who is removed can see nothing any more from that moment, also when they are still signed in.

`allow role("admin")` still asks for the role in `User`. That is for you, the owner of the whole website. The admin of one customer is only an admin in their own company.

## Inviting people

```
server fn invite(email: string email) fails allow member("admin") {
  let code = try await auth.invite(email, role: "user")
  try await email.send(to: email, subject: "Come to our company", text: "https://myapp.com/join?code={code}")
}

page "/join" (code: string) allow user {
  form(join) {
    input(name: "code", value: code, type: "hidden")
    button("Join")
  }
}

server fn join(code: string) fails allow user {
  try await auth.join(code)
  goTo("/")
}
```

- An invitation works once, for 7 days, and only for the person with that email address. Check the address when somebody makes an account, such as with a code by email. Else anybody could make an account with the address of another person.
- A new invitation for the same address takes the place of the old one.
- The database has only a fingerprint of the code, so nobody can read it there.
- Other fields of `Member` must be able to be `null`, because Asaan makes this row.

## The limits of a plan

`companyId: company limit maxInvoices` lets each company have only as many rows as the number `maxInvoices` in its `Company`. One more fails with "Your company has reached its limit of 100", and the visitor sees that sentence. `null` is no limit.

- When a company pays for more: `db.update<Company>(id, maxInvoices: 1000, anyCompany: true)`.
- At the table of members, it is the number of people. `auth.join` counts too.
- It counts when a row is added. A company that already has more keeps its rows.

## Each company at its own address

`app.companyAddress("myapp.com")` in the main file, and `address: string` in `Company` with `address: unique, max 100` in its table:

| Address of the company | It is at |
|---|---|
| `ali` | `ali.myapp.com`, and `ali.localhost` on your own computer |
| `shop.com` | `shop.com`, an address that belongs to the customer |

```
page "/" () fails allow public {
  let company = try await auth.companyOfAddress()
  heading(company?.name ?? "Our product")
}
```

- `auth.companyOfAddress()` gives the company of the address, or `null`, also for visitors who are not signed in.
- At the address of a company, `user.companyId` is that company, or 0 for people who are not in it.
- Each address has its own login, because browsers keep the cookies apart. So a person signs in once at each of them.
- All these addresses must lead to your server, and each needs a certificate for `https`. You do that where you bought the name and in the program in front of your website. Asaan does not do it.
- Do not let customers type any address by themselves, because the name of another company could be taken away. Look at it first.

## A database for each company

Some companies ask for a database of their own: a mistake can never mix the rows, and you can copy, move or delete the data of one company alone. One line in the main file does it: `app.companyDatabases()`.

- The tables `User` and `Company` and the one with `member` stay in `db`, and so do all tables without `company`.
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
