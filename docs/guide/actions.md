# Nothing happens without a yes: `action`

**This needs the next version of Asaan, after 0.9.3.**

An `action` changes, orders, sends or deletes something. Before that, it asks the person, by itself:

```js website
class User {
  id: int
  email: string
  secret password: string
}
table users of User { id: auto, email: unique, max 200 }

class Tea {
  id: int
  name: string
  price: int
}
table teas of Tea { id: auto }

class Order {
  id: int
  tea: string
  count: int
}
table orders of Order { id: auto }

action order "Orders a tea" (id: int, count: int min 1) fails allow user {
  let tea = try await db.one<Tea>(sql"select * from teas where id = {id}")
  if tea == null { fail PublicError("There is no such tea") }
  ask "Order {count} {tea.name} for Rs {tea.price * count}?"
  try await db.insert<Order>(tea: tea.name, count: count)
}

page "/" () allow public { heading("Tea shop") }
```

Everything before `ask` only reads what the question needs. Everything after it happens when the person has said yes.

- Before `ask` there can only be `let` and `if`. The database refuses changes there.
- Without `ask`, the question is made from your sentence and the inputs.
- An action without danger can say so: `action like "Likes a tea" (id: int) allow user without asking { }`
- It has `allow`, `limit` and rules for inputs, like an [`api`](api.md).

## The yes is exact

The address is `/actions/order`. The first call answers with status 428, and with the question and a ticket:

```json
{ "ask": "Order 2 Mint tea for Rs 190?", "yes": "AbC..." }
```

Show the question. When the person says yes, send the same values again, with the ticket in the header `Asaan-Yes`. The yes counts only

- for the same action with **exactly the same values**,
- for the same person,
- for the same question. When the price has changed in between, it is another question, so the person is asked again,
- once, and for 10 minutes.

Everything else gets status 409, and nothing happens.

With several servers, the same server must get both calls. If another one gets the yes, it asks again.

For big sums, [a second person](ai-companies.md#a-second-person-approve-by) can be needed too: `approve by role("boss") above 50000`.

## AI assistants from outside

A program such as Claude can use the [tools](ai-tools.md) of your website. It gets an `action` only when that says `without asking`: an AI must never say yes for a person.

## The log

The folder `ai-log` has a file for each day. Each step of an action is a line: asked, yes, refused, done or failed, with the person and the values. Values
with a name such as `password` or `token` are written as `hidden`. [`asaan ai log`](ai-companies.md#the-log-asaan-ai-log) shows if somebody changed it.

## Tests

`visit` sends the yes with `yes:`:

```js
class Order {
  id: int
  tea: string
}
table orders of Order { id: auto }

action order "Orders a tea" (tea: string) allow public {
  ask "Order {tea}?"
  try await db.insert<Order>(tea: tea)
}

test "an order needs a yes" {
  let first = try await visit("/actions/order", json: { "tea": "Mint" })
  expect(first.status == 428)
  expect(try await db.count<Order>() == 0)
  let yes = (try json.read(first.text))["yes"].text ?? ""
  let second = try await visit("/actions/order", json: { "tea": "Mint" }, yes: yes)
  expect(second.status == 204)
  expect(try await db.count<Order>() == 1)
}
```
