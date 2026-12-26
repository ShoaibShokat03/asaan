# Database

A database keeps your data on the disk, and finds it fast. SQLite is ready to use: you install nothing, and the data is in one file,
`app.db`, in the folder where you run the program.

```js website
class Note {
  id: int
  text: string
  done: bool = false
}

table notes of Note {
  id: auto
  text: max 200
}

page "/" () allow public {
  heading("Notes")
  for note in try await db.all<Note>(sql"select * from notes order by id desc") {
    text(note.text)
  }
}

api POST "/add" (text: string) fails allow public {
  try await db.insert<Note>(text: text)
  goTo("/")
}
```

```visit
POST /add text=Buy milk
303 /

POST /add text=Call Sara
303 /

GET /
200 text/html
<p>Call Sara</p>
<p>Buy milk</p>
```

## A table

The class says which fields there are. The `table` says how they are saved. Asaan makes the table in the database when the program
starts.

| Write | Meaning |
|---|---|
| `id: auto` | the database gives each row its own number: 1, 2, 3. Every table needs exactly one, and it is an `int` |
| `text: max 200` | at most 200 characters. Only for text |
| `email: unique, max 255` | no two rows can have the same. Text needs a `max` of at most 768 |
| `userId: references users` | the id of a row in the table `users`. The database refuses an id that does not exist |

- Only fields with something special need a line. The others are saved too.
- A text that is longer than `max` is refused. The visitor sees which input is too long, with status 400.
- Fields can be `string`, `int`, `float`, `decimal`, `bool` and [`time`](time.md), also with `?`. Enums, lists, maps and objects can be saved too: lists,
  maps and objects are kept as JSON. Private fields and `bytes` cannot be saved.
- In the database, `createdAt` is called `created_at`. Use that name in SQL.
- A class has one table.

## The four calls

| Write | Gives |
|---|---|
| `db.insert<Note>(text: "x")` | adds a row, and gives it back with its new `id` |
| `db.all<Note>(sql"...")` | a list of all rows that were found |
| `db.one<Note>(sql"...")` | one row, or `null`. More than one row is an error |
| `db.run(sql"...")` | nothing. For your own commands |

All of them take time and can fail, so write `try await` in front, or `await ... catch`.

```js
class User {
  id: int
  email: string
  city: string?
  createdAt: string = "today"
}
table users of User {
  id: auto
  email: unique, max 100
}

test "all calls" {
  let ali = try await db.insert<User>(email: "ali@example.com", city: "Lahore")
  try await db.insert<User>(email: "sara@example.com")
  print("{ali.id} {ali.email} {ali.createdAt}")

  let users = try await db.all<User>(sql"select * from users order by email")
  print(users.map((user) => user.email))

  let name = "sara@example.com"
  let sara = try await db.one<User>(sql"select * from users where email = {name}")
  print(sara?.city ?? "no city")

  try await db.run(sql"update users set city = {"Karachi"} where email = {name}")
  try await db.run(sql"delete from users where id = {ali.id}")
  let left = try await db.all<User>(sql"select * from users")
  print("{left.length} {left[0].city ?? ""}")

  await db.insert<User>(email: name) catch err { print(err.message) }
}
```

```tests
1 ali@example.com today
["ali@example.com", "sara@example.com"]
no city
1 Karachi
This value already exists, and it must be unique
ok    all calls

1 passed, 0 failed
```

`db.insert` takes the names of the fields. A field with a default or with `?` can be left out, and the `auto` field must be left out.

## Shorter ways, without much SQL

For simple things you need no whole command:

```js check
class Bill {
  id: int
  title: string
  price: decimal
}
table bills of Bill { id: auto }

test "short ways" {
  try await db.insert<Bill>(title: "Desk", price: 99.5)
  try await db.insert<Bill>(title: "Lamp", price: 20)

  let first = try await db.one<Bill>(1)
  print(first?.title ?? "nothing")

  let changed = try await db.update<Bill>(1, price: 80)
  print("{changed} changed")

  print(try await db.count<Bill>())
  print(try await db.sum<Bill>("price"))
  try await db.delete<Bill>(2)
  print((try await db.all<Bill>()).length)
}
```

| Write | Does |
|---|---|
| `db.one<Bill>(1)` | the row with this id, or `null` |
| `db.all<Bill>()` | all rows |
| `db.update<Bill>(1, price: 80)` | changes this row. Gives 1, or 0 when there is no such row |
| `db.delete<Bill>(1)` | removes this row |
| `db.count<Bill>()` | how many rows |
| `db.sum<Bill>("price")` | the exact sum. It is 0 when there are no rows |

Instead of an id, you can give a condition: `db.delete<Bill>(sql"price < {10}")`. `update` and `delete` always need an id or a condition. So you never change
the whole table by accident.

For long lists with pages and a choice of the order: `db.all<Bill>(sql"select * from bills", sort: sort, sortable: ["title", "price"], page: page, size: 20)`. The
`sort` can come from a visitor: only the fields in `sortable` are used. `-price` means the biggest first.

## SQL in short

SQL is the language of databases. These lines are enough for most websites:

```text
select * from notes                                all rows
select * from notes where done = {false}           only some rows
select * from notes order by id desc limit 10      the last 10
select * from notes where text like {like}         search
update notes set done = {true} where id = {id}     change
delete from notes where id = {id}                  remove
```

An `update` or `delete` without `where` does not compile, because it would change **every** row. When you want that, write `where 1 = 1`.

## Values are always safe

Put values in with `{ }`, **without quotes**. They are sent to the database apart from the command. So text from a visitor can never act
as SQL. This attack is called SQL injection, and it is not possible here.

```js
class Note {
  id: int
  text: string
}
table notes of Note { id: auto }

async fn find(word: string): [Note] fails {
  return try await db.all<Note>(sql"select * from notes where text = '{word}'")
}
```

```error
Error: A value in SQL must not have quotes around it
  in hello.an, line 8, column 72

    8 |   return try await db.all<Note>(sql"select * from notes where text = '{word}'")
      |                                                                        ^^^^

  Help: Remove the quotes around { }. For `like`, put the % in the value.
```

Plain text is refused too: `db.all<Note>("select ...")` does not work, only `sql"..."`.

For a search with `like`, put the `%` in the value. It stands for "anything":

```js
class Note {
  id: int
  text: string
}
table notes of Note { id: auto }

test "search" {
  for text in ["Buy milk", "Milk is white", "Call Sara"] { try await db.insert<Note>(text: text) }
  let word = "milk"
  let like = "%{word}%"
  let found = try await db.all<Note>(sql"select * from notes where text like {like}")
  print(found.length)
}
```

```tests
2
ok    search

1 passed, 0 failed
```

Names of tables and columns cannot be values. Choose between two commands with `if`.

## Count, and other results

The class says what a row looks like. It does not need a table. The names after `as` must be the names of its fields:

```js
class Order {
  id: int
  city: string
  price: decimal
}
table orders of Order { id: auto }

class CityCount {
  city: string
  count: int
}

test "count" {
  try await db.insert<Order>(city: "Lahore", price: 2.50)
  try await db.insert<Order>(city: "Lahore", price: 3)
  try await db.insert<Order>(city: "Karachi", price: 1)

  let rows = try await db.all<CityCount>(sql"select city, count(*) as count from orders group by city order by city")
  for row in rows { print("{row.city}: {row.count}") }

  var total: decimal = 0
  for order in try await db.all<Order>(sql"select * from orders") { total += order.price }
  print(total)
}
```

```tests
Karachi: 1
Lahore: 2
6.5
ok    count

1 passed, 0 failed
```

`count` works in SQL. For sums of `decimal`, use `db.sum`, or add them up in the program, as here. With `sum(...)` in SQL, SQLite would calculate with numbers that
are not exact, so Asaan refuses such a result.

A `select` must give every field of the class. `select id from notes` does not fit a `Note` that also has `text`.

## What can go wrong

```js
class User {
  id: int
  name: string
}
table users of User {
  id: auto
  name: max 5
}

class Order {
  id: int
  userId: int
}
table orders of Order {
  id: auto
  userId: references users
}

test "errors" {
  try await db.insert<User>(name: "Ali")
  try await db.insert<User>(name: "Sara")
  await db.insert<User>(name: "A long name") catch err { print(err.message) }
  await db.insert<Order>(userId: 99) catch err { print(err.message) }
}

test "more than one row" {
  let _one = try await db.one<User>(sql"select * from users")
}

test "a field is missing" {
  let _all = try await db.all<User>(sql"select id from users")
}

test "a transaction" {
  try await db.run(sql"begin")
}
```

```tests
Field `name` can have at most 5 characters
This row points to a row that does not exist, or other rows still point to it
ok    errors
  line 27: stopped with an error: This command found more than one row. Use `db.all`, or add `limit 1`
FAIL  more than one row
  line 31: stopped with an error: The result has no column `name`, but User needs it. Add it to the `select`
FAIL  a field is missing
  line 35: stopped with an error: Use `db.transaction`, not `begin`
FAIL  a transaction

1 passed, 3 failed
```

### The kind of a database error

`err.kind` says what went wrong, so that you can choose what to do:

| `err.kind` | When |
|---|---|
| `"duplicate"` | a `unique` value is already there |
| `"reference"` | it points to a row that does not exist, or other rows still point to it |
| `"missing"` | a value that is needed is not there |
| `"refused"` | too long, or not allowed by the table |
| `"busy"` | another program changes the same data. Trying again can help |
| `"noConnection"` | the database does not answer |
| `"server"` | all others |

```js check
class Member {
  id: int
  email: string
}
table members of Member {
  id: auto
  email: unique, max 200
}

async fn join(email: string) fails {
  await db.insert<Member>(email: email) catch err {
    if err.kind == "duplicate" { fail PublicError("This email is already used") }
    fail err.message
  }
}
```

## All or nothing: `db.transaction`

Sometimes two changes belong together: an order, and its bill. When the second one fails, the first one must not stay. Put them in a `db.transaction`:

```js check
class Order {
  id: int
  customer: string
}
class Bill {
  id: int
  orderId: int
  price: decimal
}
table orders of Order { id: auto }
table bills of Bill {
  id: auto
  orderId: references orders
}

async fn save(customer: string, price: decimal) fails {
  try await db.transaction {
    let order = try await db.insert<Order>(customer: customer)
    if price <= 0 { fail "The price is wrong" }
    try await db.insert<Bill>(orderId: order.id, price: price)
  }
}

await save("Ali", 0) catch err { print(err.message) }
```

- When a `try` or `fail` leaves the block, or the program stops there, nothing of it is saved.
- The last line can give a value: `let order = try await db.transaction { ... }`. `return` is not possible inside.
- Do slow things, such as `http.get`, before it and not inside. SQLite lets only one visitor save at a time.

## When you change a class

The table follows by itself at the next start:

| Change | What to write in the `table` |
|---|---|
| a new field | nothing, when it has a default value, `?` or `now` |
| a new name for a field | `title: was name` |
| a field is gone, and its data too | `notes: removed` |
| a new `index`, `unique`, `max` or `references` | the rule |

When data could be lost, for example with another type, the program does not start. Nothing is changed then, and the message says what to do.

For your own steps, use `change`. Each one runs once, before the tables are compared:

```js check
class Note {
  id: int
  title: string
}
table notes of Note { id: auto }

change "2026-03 no empty titles" {
  try await db.run(sql"update notes set title = {"?"} where title = ''")
}
```

- A step that fails leaves nothing behind, and the program does not start.
- With SQLite and PostgreSQL, the steps before it are undone too. With MySQL and MariaDB they stay, and do not run again. There, a step that changes a table itself, with `alter table`, cannot be undone.

Make a copy of your data first.

## Where the data is

- `DATABASE_URL` chooses another file, such as `sqlite:data/shop.db`. See [Settings](settings.md).
- Next to `app.db` you can see `app.db-wal` and `app.db-shm`. They belong to it. Never delete or copy only one of them while the program runs.
- `try await db.backup("backups/monday.db")` makes a copy, also while the program works. It never overwrites a file.
- [Tests](tests.md#testing-the-database) use their own empty database.

## Other databases

Your program can also use a database server: MySQL, MariaDB or PostgreSQL. Asaan speaks to it by itself, so you install nothing extra. The code of your program stays the same.

1. Make an empty database, for example `shop` in phpMyAdmin or pgAdmin.
2. Write its details in the file `.env`, next to your program. You choose the names. Never share this file:

```ini
DB_HOST=127.0.0.1
DB_USER=root
DB_PASSWORD=
DB_NAME=shop
```

3. Connect in the main file, on a line of its own, outside of functions:

```js
db.connect(
  "mysql",
  host: env("DB_HOST"),
  user: env("DB_USER"),
  password: env("DB_PASSWORD"),
  name: env("DB_NAME"),
)
```

4. Start the program. It connects and makes the tables.

- The first value is `"mysql"`, `"mariadb"` or `"postgres"`. There are also `port:` and `ca:`, the certificate file of the server. Without `host:` it is this computer.
- The program connects once, when it starts, and stops with a message when that does not work. You never connect in a page or close anything.
- A password as plain text in the code is refused. [Tests](tests.md#testing-the-database) do not use this database.
- For a second database, see [More than one database](databases.md). `await db.status()` shows [if the connection works](databases.md#is-it-working-status).

One whole address is possible too: `db.connect(env("SHOP_DB"))`. Or write no `db.connect` at all, and put the address in the setting `DATABASE_URL`. When there are both, `db.connect` wins.

| Database | Address |
|---|---|
| SQLite, a file (normal) | `sqlite:app.db` |
| MySQL 8.0.16 or newer, MariaDB 10.3 or newer (also in XAMPP) | `mysql://user@host/name` |
| PostgreSQL 10 or newer | `postgres://user@host/name` |

- With `DATABASE_URL`, write the password in a line of its own: `DATABASE_PASSWORD=...`.
- Another port: `mysql://user@host:3307/name`.
- For a server on another computer, the connection is always encrypted (TLS), and its certificate is checked. When the server has a certificate of its own, add its file: `?ca=server.pem`. On Linux and macOS this is new.
- The rows of `app.db` are not copied to the server by themselves.
- In MySQL and PostgreSQL, `like` sees a difference between `Milk` and `milk`. This finds both, in every database: `where lower(text) like lower({like})`.

MySQL 8.4, MariaDB 11.4 and PostgreSQL 17 were tried on real servers on the same computer. Encrypted connections were tried on Linux with a real MySQL and PostgreSQL, and on Windows only with a small test server, so try those well there before you trust your data to them.

## Limits

- `begin` and `commit` in SQL are refused. Use `db.transaction`.
- [`bytes`](files.md#files-that-are-not-text) are not possible in a field: save them in a file.
- Rows that belong to one user are explained in [Logins](logins.md#rows-that-belong-to-someone).

## Common mistakes

| You wrote | Write this |
|---|---|
| `where name = '{name}'` | `where name = {name}` |
| `db.all(sql"...")` | `db.all<Note>(sql"...")` |
| `db.insert<Note>("Buy milk")` | `db.insert<Note>(text: "Buy milk")` |
| `where createdAt = ...` | `where created_at = ...` |
| `let note = db.one<Note>(...)` | `let note = try await db.one<Note>(...)` |
