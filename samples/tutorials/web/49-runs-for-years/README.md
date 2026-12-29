# 49. A website that runs for years

Your website is online. Now the other work begins: disks break, programs stop, and somebody writes nonsense into your form. You prepare for it, and then you can sleep.

Do [A finished program, and going online](https://asaan.devatstack.com/tutorials/8-online) first. It explains the server, the name and `https`.

## Step 1: look at it like a stranger

```js website file guests.an
app.zone("+05:00") // the clock of Pakistan

class Guest {
  id: int
  name: string
  at: time
}

table guests of Guest {
  id: auto
  name: max 80
  at: now
}

page "/" () allow public {
  title("Guest book")
  description("Write your name")
  heading("Guest book")
  form(to: "/guest") {
    input(label: "Your name", name: "name", required: true)
    button("I was here")
  }
  for guest in try await db.all<Guest>(sort: "-id", take: 50) { text("{guest.name}, {guest.at.format("d MMMM")}") }
}

api POST "/guest" (name: string min 2 max 80) fails allow public limit 10 per hour {
  try await db.insert<Guest>(name: name.trim())
  goTo("/")
}
```

```visit
GET /
200 text/html
Guest book

POST /guest name=S
400 text/html

POST /guest name=Sara
303 /

GET /
200 text/html
Sara
```

Before you go online, ask for the list of all doors:

```text
asaan routes guests.an
```

Read each line with the word `everybody`, and ask: should everybody really be able to do that? Here it is right. And `limit 10 per hour` stops a program that wants to write a million names.

## Step 2: a copy of the data, each night

A broken program can be built again. Lost data is gone.

```js website file guests.an
app.zone("+05:00") // the clock of Pakistan

class Guest {
  id: int
  name: string
  at: time
}

table guests of Guest {
  id: auto
  name: max 80
  at: now
}

page "/" () allow public {
  title("Guest book")
  description("Write your name")
  heading("Guest book")
  form(to: "/guest") {
    input(label: "Your name", name: "name", required: true)
    button("I was here")
  }
  for guest in try await db.all<Guest>(sort: "-id", take: 50) { text("{guest.name}, {guest.at.format("d MMMM")}") }
}

api POST "/guest" (name: string min 2 max 80) fails allow public limit 10 per hour {
  try await db.insert<Guest>(name: name.trim())
  goTo("/")
}

// A whole copy of the database, while the website runs. The seven newest copies stay.
async fn backup(): string fails {
  try await file.makeFolder("backup")
  let name = "backup/{time.now.format("yyyy-MM-dd-HHmmss")}.db"
  try await db.run(sql"vacuum into {name}")
  let all = (try await file.list("backup")).filter((one) => one.endsWith(".db"))
  for old in all.slice(0, math.max(all.length - 7, 0)) { try await file.remove("backup/{old}") }
  return name
}

job everyNight() every "1 day" {
  let name = try await backup()
  log.info("Saved {name}")
}
```

- `vacuum into` is a command of SQLite. It writes a whole and good copy, while visitors go on writing. Do not copy the file `app.db` by hand while the website runs. The copy can be broken.
- `every "1 day"` keeps its time in the database. A new start of the program does not begin it again.
- Old copies go away after the seventh. Else the disk is full after some months, and then the website stops.
- **A copy on the same disk is only half a copy.** When the disk breaks, both are gone. Take the folder `backup` to another computer, for example with the Task Scheduler of Windows and `robocopy`.

**Try the way back, before you need it.** Stop your website on your own computer, copy a file from `backup` over `app.db`, delete `app.db-wal` and `app.db-shm`, and start it. Is everything there? A copy that you never tried is only a hope.

## Step 3: is it well?

```js website file guests.an
app.zone("+05:00") // the clock of Pakistan

class Guest {
  id: int
  name: string
  at: time
}

table guests of Guest {
  id: auto
  name: max 80
  at: now
}

page "/" () allow public {
  title("Guest book")
  description("Write your name")
  heading("Guest book")
  form(to: "/guest") {
    input(label: "Your name", name: "name", required: true)
    button("I was here")
  }
  for guest in try await db.all<Guest>(sort: "-id", take: 50) { text("{guest.name}, {guest.at.format("d MMMM")}") }
}

api POST "/guest" (name: string min 2 max 80) fails allow public limit 10 per hour {
  try await db.insert<Guest>(name: name.trim())
  goTo("/")
}

// A whole copy of the database, while the website runs. The seven newest copies stay.
async fn backup(): string fails {
  try await file.makeFolder("backup")
  let name = "backup/{time.now.format("yyyy-MM-dd-HHmmss")}.db"
  try await db.run(sql"vacuum into {name}")
  let all = (try await file.list("backup")).filter((one) => one.endsWith(".db"))
  for old in all.slice(0, math.max(all.length - 7, 0)) { try await file.remove("backup/{old}") }
  return name
}

job everyNight() every "1 day" {
  let name = try await backup()
  log.info("Saved {name}")
}

// Other programs can ask here if the website is well.
api GET "/health" () fails allow public {
  let status = await db.status()
  if !status.isConnected {
    status(503)
    fail PublicError("The database does not answer")
  }
  sendText("ok")
}
```

```visit
GET /health
200 text/plain
ok
```

There are free services that open an address every five minutes, and send you an email when it does not say `ok`. So you know it before your visitors tell you.

When something went wrong, ask:

```text
asaan logs guests.an
```

It shows errors and slow pages, and counts those that come often. A visitor who sees "The number of this problem is ..." can tell you this number, and you find it there.

## When SQLite is not enough

SQLite is one file, and it is enough for most websites. Take MySQL or PostgreSQL when several programs or servers need the same data.

```js
db.connect(
  "mysql",
  host: env("DB_HOST"),
  user: env("DB_USER"),
  password: env("DB_PASSWORD"),
  name: env("DB_NAME"),
)
```

Your pages stay the same. But remember two things:

- The rows of `app.db` do not go there by themselves. You need a small program that reads from one and writes to the other. See [More than one database](https://asaan.devatstack.com/guide/databases).
- `vacuum into` is only for SQLite. MySQL has `mysqldump`, and PostgreSQL has `pg_dump`.

## A list for each month

1. Open the newest copy, and look if it is good.
2. Read `asaan logs`.
3. How full is the disk?
4. Is there a new version of Asaan, of Caddy, of Windows?
5. Who has the password of the server? Does each of them still need it?

## Common mistakes

| What you see | Why |
|---|---|
| the website is gone after a new start of the server | the program does not start by itself. See [Keep it running](https://asaan.devatstack.com/guide/online#keep-it-running) |
| the copy is empty | the newest rows were still in `app.db-wal`, and only `app.db` was copied. Use `vacuum into` |

## Try it yourself

- Let the job send you an email when the copy did not work.
- Write a page for you alone that shows the names and the days of all copies.

## What you learned

Looking at all doors, copies that you have tried, a health page, logs, and when to change the database.

You have reached the end of the web tutorials. Look at [all tutorials](https://asaan.devatstack.com/tutorials), or build your own website now.
