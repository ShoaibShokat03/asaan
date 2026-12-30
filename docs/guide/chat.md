# Talk with your app: `ai app` and `chat`

**This needs the next version of Asaan, after 0.9.3.**

People write what they want, and your app does it. You say what the app is for, and which of your functions it may use:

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
  teaId: int
  count: int
}
table orders of Order { id: auto }

ai models { smart: practice() }

ai app "Tea Shop" {
  rules "You help customers of a tea shop. Answer shortly."
  limit 20 cents per user per day
}

tool findTeas "Finds teas by a word" (word: string max 50): [Tea] fails allow public show TeaCard {
  return try await db.all<Tea>(search: word, in: ["name"])
}

action order "Orders a tea" (id: int, count: int min 1) fails allow user {
  let tea = try await db.one<Tea>(sql"select * from teas where id = {id}")
  if tea == null { fail PublicError("There is no such tea") }
  ask "Order {count} {tea.name}, Rs {tea.price * count}?"
  try await db.insert<Order>(teaId: id, count: count)
}

view TeaCard(tea: Tea) { card(tea.name) { text("Rs {tea.price}") } }

page "/login" () allow public { heading("Sign in") }
page "/" () allow public { chat("Tea Shop") }
```

- A [`tool`](ai-tools.md) finds something. With `show TeaCard` the person sees a card for each row, made by your own `view`. So names and prices come from your database, and not from the AI.
- An [`action`](actions.md) changes something. The page shows its question with **Yes** and **No**, and before the yes nothing happens. The AI cannot say yes.
- Both have `allow`, and it counts here too. Here everybody can look for teas. For an order, the page asks the person to sign in, and then the talk goes on.

`practice()` is the practice AI. It needs no key and knows nothing: it finds a tool by its words, such as "find mint" or "order two". For real answers write `claude("claude-opus-5-6")` and [your key](ai.md).

## In the terminal: `asaan talk`

Try it without a website:

```text
asaan talk shop.an
asaan talk shop.an --as 1
asaan talk shop.an "Tea Shop"
```

`--as 1` talks as the user with the number 1. The orders are real: they go into the database of your program. Write `new` for a new talk, and `exit` to stop.

## What stands in `ai app`

| Write | What it does |
|---|---|
| `rules "..."` | What the app is for, and how it answers. `"""` for many lines |
| `use findTeas, order` | Only these tools and actions. `use nothing` for none. With one `ai app` you can leave it out: then it may use all |
| `model quick` | Another model from `ai models` |
| `limit 20 cents per user per day` | The most for one person. Without this line it is 20 cents. A visitor without a login is counted by address |
| `system { files "D:/bills" read, change }` | [Files and programs](ai-system.md) of the computer, with a plan and `undo` |
| `limit 2 dollars per day` | The most for this app. The limit in `ai models` counts too, for everything together |

You pay for the answers, not the visitor. So keep the limits.

## Who may talk

The people who may open the page with the `chat`. When `chat` is in a `view`, or on pages with different rules, write it yourself:

```js check
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }

ai app "Shop office" allow role("admin") {
  rules "You help the people in the office of a tea shop."
  use nothing
  limit 1 dollar per day
}

ai app "Teacher" {
  rules "You teach children to count. Be kind."
  use nothing
  limit 10 cents per user per day
}

page "/login" () allow public { heading("Sign in") }
page "/office" () allow role("admin") { chat("Shop office") }
page "/" () allow user {
  chat("Teacher", welcome: "Hello! Shall we count?", placeholder: "Your answer")
}
```

The other texts of `chat`: `send`, `yes`, `no`, `newTalk`, `signIn` and `note`. The `note` tells people that this is an AI. If you change it, still say so.

## Tests

Teach the practice AI what it answers, or which tool it calls:

```text
test "an order needs a yes" {
  ai.practice("the usual", "order \{\"id\": 1, \"count\": 2}")
  let answer = try await visit("/ai/tea-shop", json: { "say": "The usual, please" }, user: ali)
  expect(answer.text.contains("Order 2 Mint tea, Rs 190?"))
}
```

The address is `/ai/` and the name in small letters. The answer has one line of JSON for each thing that the person sees.

## Good to know

- **Talks are kept** in the folder `ai-log/talks` on your server, for 30 days or until the person presses "New talk". Only this person can open the talk, in the same tab. What people write, and what your tools find, goes to the company of the AI. Tell your users.
- Fields with `secret` are never sent.
- The AI gets the first 10 rows of a list, and the person sees up to 50.
- An AI can be wrong or be tricked. So give it only tools that this person may use, and an `action` for all that changes something.
- With several servers, a talk is only on the one where it started.
