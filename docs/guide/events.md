# Events: `event` and `on`

**This needs the next version of Asaan, after 0.9.2.**

One thing happens, and other things must follow. An order is paid: send the bill, tell the shop, count the points. With an `event`, the place where it happens does not need to know what follows.

```js website
event OrderPaid(id: int, email: string)

on OrderPaid { print("Send the bill of order {id} to {email}") }
on OrderPaid { print("Tell the shop about order {id}") }

page "/paid" () allow public {
  OrderPaid(7, "sara@example.com")
  heading("Thank you")
}
```

```visit
GET /paid
200 text/html
<h1>Thank you</h1>
```

- `event` has a name, and inputs with their types, as a function has. It has no `{ }`.
- `on` says what must happen then. It can use the inputs of the event. There can be as many `on` as you like.
- `OrderPaid(7, "sara@example.com")` says that it happened. It needs no `try` and no `await`.

`asaan check shop.an` shows who listens to each event, and warns when nobody does:

```text
OrderPaid:
  shop.an, line 3, print
  shop.an, line 4, print
```

## In the background, or at once: `now`

Each `on` is a [job](jobs.md). So the visitor does not wait, no work is lost when the program stops, and one that goes wrong does not stop the others.
As with a job, `retry 3` tries again after an error.

For something that must be ready before the page goes on, write `now`:

```js website
event OrderPaid(id: int)

on OrderPaid now { print("Take order {id} out of the list") }
on OrderPaid retry 3 { print("Send the bill of order {id}") }

page "/paid" () allow public {
  OrderPaid(7)
  heading("Thank you")
}
```

The ones with `now` run one after the other, as they are written. An error in one is shown in the window of your program, and the rest goes on.

A program without pages has no jobs, so there each `on` needs `now`.

## With the database

Inside [`db.transaction`](database.md#all-or-nothing-dbtransaction), an `on` only runs when everything else is saved too:

```js website check
class Order {
  id: int
  paid: bool
}
table orders of Order { id: auto }

event OrderPaid(id: int)
on OrderPaid { print("Send the bill of order {id}") }

api POST "/pay/{id}" (id: int) fails allow public {
  try await db.transaction {
    try await db.update<Order>(id, paid: true)
    OrderPaid(id)
  }
  goTo("/")
}
```

An `on` with `now` runs inside the transaction. What it changes in the database is undone too when the rest fails.

## In other files

Write `export` before the event, and import it like a function. An `on` needs no `export`:

```js file orders.an
export event OrderPaid(id: int)

on OrderPaid { print("Order {id} is paid") }
page "/" () allow public { text("My shop") }
```

```js
import { OrderPaid } from "./orders.an"
on OrderPaid { print("Give points for order {id}") }

page "/points" () allow public { text("Points") }
```

The program must import something from the file with the `on`, as for [pages in other files](imports.md#pages-in-other-files).

## Rules

- An event cannot start itself again, also not through a function, a job or another event. That would never end, so `asaan check` refuses it.
- The inputs wait in the database. An object with a `secret` or `private` field is not possible: give its id. With `now` it is, because nothing is saved.
- Visitors cannot start an event. The page or api decides that, with its `allow`.
- In a [test](tests.md), each `on` runs at once, so you can check what it did.
- A screen of a phone app, or a button in the browser, asks a `server fn` to say that it happened.
