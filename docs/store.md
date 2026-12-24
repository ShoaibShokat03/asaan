# The database

The examples use these tables:

```js
class Person {
  id: int
  name: string
}
class Bill {
  id: int
  personId: int
  title: string
  price: decimal
  tags: [string] = []
  createdAt: time
}
table people of Person { id: auto }
table bills of Bill {
  id: auto
  personId: references people
  title: max 100
  createdAt: now, index
  unique(personId, title)
}
```

## Everyday commands

```js
let ali = try await db.insert<Person>(name: "Ali")
try await db.insert<Bill>(personId: ali.id, title: "Desk", price: 99.5)

let bill = try await db.one<Bill>(1)                          // by id: a Bill, or null
let all = try await db.all<Bill>()                            // in order of id
let some = try await db.all<Bill>(sql"select * from bills where price > {50} order by id")

let changed = try await db.update<Bill>(1, price: 80)         // 1, or 0 when there is no such row
try await db.update<Bill>(sql"person_id = {ali.id}", tags: ["home"])
try await db.delete<Bill>(1)

let many = try await db.count<Bill>(sql"person_id = {ali.id}")
let total = try await db.sum<Bill>("price")                   // 0 when there are no rows
```

`update` and `delete` always need an id or a condition. For every row, write `sql"1 = 1"`.
A `time` is saved as milliseconds in a number column, so it can be sorted and compared: `sql"created_at >= {time.now().addDays(-7)}"`.
`now` fills a field of type `time`, `string` or `int`. A field that was `int` with `now` can become `time` without other changes.
Values in `{ }` are sent apart from the command, so they can never act as SQL.

## Rows that belong to a user

When a table has an `owner` field (see [login.md](login.md)), every command keeps to the rows of the visitor:

- Without SQL, the owner is added for you inside `allow user`: `db.one<Note>(id)`, `db.update<Note>(id, ...)`,
  `db.delete<Note>(id)`, `db.all<Note>(...)`, `db.count<Note>()` and `db.sum<Note>("price")`. The id of someone
  else's row finds nothing.
- With `sql"..."`, write `user_id = {user.id}` in it. Forgetting it does not compile.
- When everyone may use the rows, add `anyUser: true` as the last value.

## Lists that a visitor sorts

```js
let bills = try await db.all<Bill>(sql"select * from bills where person_id = {id}",
  sort: sort, sortable: ["createdAt", "price"], page: page, size: 20)
```

`sort` is a text such as `price`, or `-price` for the largest first. Any other text gives the first
field of `sortable`. Pages start at 1, and `size` is at most 1000.

## Related rows

Get them with one command, not with one for each row:

```js
let ids = bills.map((b) => b.personId)
let people = try await db.all<Person>(sql"select * from people where id in {ids}")
```

Or read a `join` into a class of its own, with one field for each column:

```js
class Line {
  title: string
  personName: string
}
let lines = try await db.all<Line>(sql"""
  select bills.title, people.name as person_name
  from bills join people on people.id = bills.person_id
""")
```

## Transactions

```js
let bill = try await db.transaction {
  let ali = try await db.insert<Person>(name: "Ali")
  try await db.insert<Bill>(personId: ali.id, title: "Desk", price: 99.5)
}
```

Everything in the block is saved, or nothing. It is undone when a `try` or `fail` leaves the block, or
when the program stops there. The last line can give a value. `return` is not possible inside.

A transaction inside another one joins it. When the inner one fails, the outer one cannot be saved,
even if you `catch` the error.

**Many visitors:** a database command does not hold up the others. Up to 4 commands or transactions run at the
same time, each on its own connection, and the next ones wait for their turn. SQLite lets only one visitor save
at a time. So do slow things, such as `http.get` or `auth.hash`, before the transaction and not inside it.

Calls in `await all(...)` inside the block belong to the same transaction. When a visit
is stopped in the middle, by a mistake, by its time limit or because the connection broke, the transaction is
undone. When a visitor only closes the page, the visit goes on to its end.

## When a class changes

The table follows at the next start:

| Change | What to write in the table |
|---|---|
| New field | Nothing, if it has a default value, `?` or `now` |
| New name | `title: was name` |
| Field is gone, delete its data | `notes: removed` |
| New `index`, `unique`, `max` or `references` | The rule. On MySQL and PostgreSQL, a changed rule on an old column is not noticed |

Anything that could lose data, such as another type, stops the start. Nothing is changed then, and the
message says what to do.

For your own steps, use `change`. Each runs once, in the order of the program, before the tables are
compared. A new database skips them. A step that fails is undone.

```js
change "2026-03 no empty titles" {
  try await db.run(sql"update bills set title = {"?"} where title = ''")
}
```

On MySQL, commands such as `alter table` cannot be undone. That is a rule of MySQL.

## Backup

`try await db.backup("backups/monday.db")` copies an SQLite database while the program works. It never
overwrites a file. For MySQL and PostgreSQL, use `mysqldump` or `pg_dump`.

## Tests

`asaan test` uses a new, empty SQLite database in memory for the file. To fill it, write a normal function
and call it from a test:

```js
async fn seed() fails {
  try await db.insert<Person>(name: "Ali")
}
test "people" {
  try await seed()
  expect(try await db.count<Person>() == 1)
}
```

## Mistakes found while compiling

`sql"select * from bills where personId = {id}"` does not compile: *Did you mean `person_id`?* If you use a
name that is not in a `table`, write it in double quotes: `\"old_table\"`.

## Not tested

MariaDB 10.4 was tried on a real server, with `tests/db/live.c` and with a website. PostgreSQL and TLS were tried only with
a false server that follows the protocol, and MySQL 8 was not tried.
