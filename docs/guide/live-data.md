# Data that stays new: `live`

Two people have the same page open. One of them saves something, and the other sees it at once, without loading the page again:

```js website
class Order {
  id: int
  text: string
  total: int
}

table orders of Order {
  id: auto
  text: max 100
}

server fn addOrder(text: string, total: int) fails allow public {
  try await db.insert<Order>(text: text, total: total)
}

page "/" () allow public {
  live orders = try await db.all<Order>(sort: "-id", take: 50)
  state problem = ""

  heading("{orders.length} orders")
  button("New order", onClick: async () => {
    await addOrder("Tea", 5) catch err { problem = err.message }
  })
  for o in orders by o.id { text("{o.text}: {o.total}") }
  if problem != "" { alert(problem, kind: "bad") }
}
```

```visit
GET /
200 text/html
0 orders
New order
```

`live` is like [`load`](live-screens.md#data-from-the-start-load): the server gets the value before the page is sent. But then the page follows it. When a row is saved, changed or deleted, every open page has it in less than a second. You write no socket, no message and no JavaScript.

- Only the rows that are new are sent. The others stay as they are, also what the visitor typed.
- Write `by o.id` in the `for`, so that each row keeps its own place on the screen.
- Many changes together are sent once.
- When the connection was lost, the page connects again and gets the newest data.

## Search in it: with a `state`

A `live` line can use a `state` of the same page. When the visitor changes it, the page asks again:

```js website
class Product {
  id: int
  name: string
  stock: int
}

table products of Product {
  id: auto
  name: max 100
}

page "/" () allow public {
  state word = ""
  state most = 10
  live few = try await db.all<Product>((p) => p.name.contains(word) && p.stock <= most, sort: "stock")

  input(label: "Name", bind: word)
  button("Show more", onClick: () => most += 10)
  for p in few by p.id { text("{p.name}: {p.stock}") }
}
```

**A visitor can change every `state` in their browser**, as an input of a page. So a `state` can say what somebody wants to see, and never what they may see. For that, use `user`, [`owner`](logins.md#rows-that-belong-to-someone), [`company`](companies.md) and `allow`.

## Who sees what

After each change, the page runs again on the server, from `allow` to the last line before its first part. So everybody gets only what a new visit would show them now:

- `allow user`, `allow role(...)`, `owner` and `company` count each time. After signing out, nothing more comes.
- When somebody may not see the page any more, their browser opens it again, and shows what a new visit shows, such as the login.
- Fields with `private` or `secret` are never sent.
- What a `db.transaction` takes back is never shown.

It runs for each visitor. Only when Asaan is sure that a page shows the same to everybody, it runs once for all of them: `allow public`, no `cookie`, `request` or `auth`, no `before`, and no companies. So a public page can have thousands of visitors. You do not have to do anything for this.

Because these lines run again, they cannot save, send an email or ask an AI. That does not compile:

```js error
class Visit {
  id: int
  page: string
}

table visits of Visit { id: auto }

page "/" () allow public {
  try await db.insert<Visit>(page: "/")
  live count = try await db.count<Visit>()
  text("{count} visits")
}
```

```error
Error: This would be done again after each change, because the page has `live`
  in hello.an, line 9, column 13

    9 |   try await db.insert<Visit>(page: "/")
      |             ^^^^^^^^^^^^^^^^^^^^^^^^^^^

  Help: Put it in a `server fn`, and call that in `onMount` or in an event.
```

Do that in a `server fn`, and call it in `onMount`.

## Good to know

| | |
|---|---|
| What it follows | the tables that the `live` line itself reads, also in a function that it calls |
| A change by another program | Asaan does not hear of it. Each page looks again by itself every minute |
| Something that is not in a table, such as a file or another website | also only every minute. For something quicker, use a [`timer`](keys-and-timers.md) |
| [More cores](server.md) and [several servers](many-servers.md) | they work together, without a word from you |
| Limits | 16 `live` lines in a page, and 100 open pages from one address (for each core). Others try again later |
| A page that nobody looks at | after a minute it stops following, and has the newest data when the visitor comes back |
| Your own changes | an event may change a `live` value, as a `state`. The next answer of the server replaces it |

`live` can be used only at the top of a `page` or a [`layout`](layout.md#a-menu-a-search-box-or-a-cart), not in a `view`. Give the value to the view. After 0.9.4, it also works in a [screen of a phone app](phone-backend.md#new-rows-come-by-themselves-live) and in a window of a Windows app.

For messages between people, such as a chat or "Ali is typing", use a [socket](sockets.md).

**Next:** [Live screens](live-screens.md) has all the words of a page that changes.
