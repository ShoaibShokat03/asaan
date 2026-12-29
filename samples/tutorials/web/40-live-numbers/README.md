# 40. Numbers that move by themselves

A screen on the wall of a shop: how much did we sell today? Nobody should have to load the page again. You make a page that asks the server every three seconds, and draws a chart.

Do [A shopping list that changes at once](https://asaan.devatstack.com/tutorials/10-live-screens) first. It explains `state` and `server fn`.

## Step 1: ask again and again

```js website file numbers.an
app.zone("+05:00") // the clock of Pakistan

class Sale {
  id: int
  item: string
  price: int
  at: time
}

table sales of Sale {
  id: auto
  item: max 60
  at: index, now
}

class Numbers {
  count: int
  total: int
}

server fn getNumbers(): Numbers fails allow public {
  let start = time.today
  return Numbers(count: try await db.count<Sale>((sale) => sale.at >= start), total: try await db.sum<Sale>("price", (sale) => sale.at >= start))
}

page "/" () allow public {
  load now = getNumbers()
  state problem = false

  timer 3000 {
    let fresh = await getNumbers() catch null
    problem = fresh == null
    if fresh != null { now = fresh }
  }

  heading("Today")
  if problem { alert("No connection. The numbers are old.", kind: "warning") }
  row {
    card("Sales") { heading("{now.count}", level: 2) }
    card("Money") { heading("Rs {now.total.format()}", level: 2) }
  }
}

// A cash desk, another website or a phone app sends the sales here.
api POST "/sales" (item: string min 1 max 60, price: int min 1 max 100000) fails allow public {
  try await db.insert<Sale>(item: item, price: price)
}
```

```visit
POST /sales item=Tea&price=95
204

GET /
200 text/html
Rs 95
```

To see the page move, open http://localhost:8080, and send a sale from another terminal:

```powershell
Invoke-RestMethod http://localhost:8080/sales -Method Post -Body @{ item = "Tea"; price = 95 }
```

- `load now` gets the first numbers on the server. So the page is right from its first moment, also for Google.
- `timer 3000` runs every 3000 thousandths of a second in the browser. When the page is closed, it ends by itself.
- `app.zone("+05:00")` says which clock counts. Without it, a website uses the world time, and "today" would begin at five in the morning in Pakistan.
- `db.sum` adds up in the database. The 10,000 sales of the day do not travel to your program.
- The internet can be away for a minute. `catch null` keeps the old numbers, and a line says that they are old. **An old number that looks new is worse than no number.**

## Step 2: a chart

```js website file numbers.an
app.zone("+05:00") // the clock of Pakistan

class Sale {
  id: int
  item: string
  price: int
  at: time
}

table sales of Sale {
  id: auto
  item: max 60
  at: index, now
}

class Numbers {
  count: int
  total: int
  names: [string]
  values: [float]
}

class Part {
  item: string
  total: int
}

server fn getNumbers(): Numbers fails allow public {
  let start = time.today
  let parts = try await db.all<Part>(sql"select item, sum(price) as total from sales where at >= {start} group by item order by total desc limit 6")
  return Numbers(
    count: try await db.count<Sale>((sale) => sale.at >= start),
    total: parts.sum((part) => part.total),
    names: parts.map((part) => part.item),
    values: parts.map((part) => float(part.total)),
  )
}

page "/" () allow public {
  load now = getNumbers()
  state problem = false

  timer 3000 {
    let fresh = await getNumbers() catch null
    problem = fresh == null
    if fresh != null { now = fresh }
  }

  heading("Today")
  if problem { alert("No connection. The numbers are old.", kind: "warning") }
  row {
    card("Sales") { heading("{now.count}", level: 2) }
    card("Money") { heading("Rs {now.total.format()}", level: 2) }
  }
  if now.names.length == 0 { text("No sales yet") }
  else { chart(now.names, now.values, label: "Rupees for each thing") }
}

// A cash desk, another website or a phone app sends the sales here.
api POST "/sales" (item: string min 1 max 60, price: int min 1 max 100000) fails allow public {
  try await db.insert<Sale>(item: item, price: price)
}
```

```visit
POST /sales item=Tea&price=95
204

POST /sales item=Bread&price=300
204

POST /sales item=Tea&price=95
204

GET /
200 text/html
Rs 490
Bread
```

- `group by item` makes one row for each thing, with its sum. The class `Part` has the same two names as the `select`: `item` and `total`.
- `{start}` in `sql"..."` is not put into the text. It goes to the database on its own. So nobody can change your command.
- `at: index` helps the database to find the sales of today quickly.

## Step 3: what happened just now

```js website file numbers.an
app.zone("+05:00") // the clock of Pakistan

class Sale {
  id: int
  item: string
  price: int
  at: time
}

table sales of Sale {
  id: auto
  item: max 60
  at: index, now
}

class Numbers {
  count: int
  total: int
  names: [string]
  values: [float]
  newest: [string]
}

class Part {
  item: string
  total: int
}

server fn getNumbers(): Numbers fails allow public {
  let start = time.today
  let parts = try await db.all<Part>(sql"select item, sum(price) as total from sales where at >= {start} group by item order by total desc limit 6")
  let last = try await db.all<Sale>((sale) => sale.at >= start, sort: "-id", take: 5)
  return Numbers(
    count: try await db.count<Sale>((sale) => sale.at >= start),
    total: parts.sum((part) => part.total),
    names: parts.map((part) => part.item),
    values: parts.map((part) => float(part.total)),
    newest: last.map((sale) => "{sale.at.format("HH:mm:ss")} {sale.item}, Rs {sale.price}"),
  )
}

page "/" () allow public {
  load now = getNumbers()
  state problem = false

  timer 3000 {
    let fresh = await getNumbers() catch null
    problem = fresh == null
    if fresh != null { now = fresh }
  }

  heading("Today")
  if problem { alert("No connection. The numbers are old.", kind: "warning") }
  row {
    card("Sales") { heading("{now.count}", level: 2) }
    card("Money") { heading("Rs {now.total.format()}", level: 2) }
  }
  if now.names.length == 0 { text("No sales yet") }
  else { chart(now.names, now.values, label: "Rupees for each thing") }
  heading("Just now", level: 2)
  for line in now.newest { text(line) }
}

// A cash desk, another website or a phone app sends the sales here.
api POST "/sales" (item: string min 1 max 60, price: int min 1 max 100000) fails allow public {
  try await db.insert<Sale>(item: item, price: price)
}
```

One `server fn` brings everything at once. That is better than three: one question every three seconds, and all numbers are from the same moment.

## Many screens at once

A hundred open pages ask 33 times in a second. Asaan can do that. But the answer is the same for all of them, so work it out once: put it into [`cache.get`](https://asaan.devatstack.com/guide/cache) for a short time.

When each change must be there at once, as in a chat, a [socket](https://asaan.devatstack.com/tutorials/12-chat) is better than a timer.

## Before you put it online

- Everybody can send a sale now. Protect `/sales` with a [token](https://asaan.devatstack.com/tutorials/13-mobile-api).
- Everybody can see your money. Use `allow role("admin")` at the page **and** at the `server fn`. Each of them has its own door.

## Common mistakes

| What you see | Why |
|---|---|
| the numbers stand still, without a message | `catch null` hides the reason. Say it on the page, as here |
| the day begins at a strange hour | `app.zone` is missing, or not the one of your country. See [Which clock?](https://asaan.devatstack.com/guide/time#which-clock) |

## Try it yourself

- Compare with yesterday: `time.today.addDays(-1)`.
- Make the time between two questions longer at night.

## What you learned

`load` with a `timer`, `server fn`, sums in the database, `group by`, a chart, and saying when numbers are old.

Next: [Rooms, and messages for one person](https://asaan.devatstack.com/tutorials/41-rooms).
