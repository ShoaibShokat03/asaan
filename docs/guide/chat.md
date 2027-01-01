# Talk with your app: `ai.config` and `ai.chat`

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

ai.config(
  model: practice(),
  rules: "You help customers of a tea shop. Answer shortly.",
  limit: "2 dollars per day",
  userLimit: "20 cents per day"
)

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
page "/" () allow public { ai.chat() }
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
```

`--as 1` talks as the user with the number 1. The orders are real: they go into the database of your program. Write `new` for a new talk, and `exit` to stop.

## What stands in `ai.config`

The name `ai.config` needs the next version of Asaan, after 0.9.5. In 0.9.5, write `ai.start`. Programs with `ai.start` still work later.

It stands in the main file, outside all functions and pages. Write only what you need:

| Write | What it does |
|---|---|
| `model: claude("claude-opus-5-6")` | [The AI](ai.md). Without it, the practice AI answers |
| `rules: "..."` | What the app is for, and how it answers. `"""` for many lines |
| `use: [findTeas, order]` | Only these tools and actions. `use: []` for none. Without `use`, it may use all |
| `limit: "2 dollars per day"` | The most for the whole program, also for `ai.write`. Without it: 1 dollar |
| `userLimit: "20 cents per day"` | The most for one person. Without it: 20 cents. A visitor without a login is counted by address |
| `allow: role("admin")` | [Who may talk](#who-may-talk) |
| `files: [folder("D:/bills")]` | [Files and programs](ai-system.md) of the computer, with a plan and `undo` |
| `servers: [mcp("Calendar", ...)]` | [Tools of other servers](ai-servers.md), such as a calendar |
| `voice: true` | [Speak with it](voice.md), and hear the answers |
| `first: news`, `mood: true` | [The app speaks first](voice.md#the-app-speaks-first), and answers calmer when somebody is angry |

You pay for the answers, not the visitor. So keep the limits.

## Who may talk

The people who may open the page with `ai.chat()`. When it is in a `view`, or on pages with different rules, say it yourself with `allow`.

## More than one helper

Then each one has a name and its own `use`, and the models stand in [`ai.models`](ai.md):

```js check
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }

ai.models(
  smart: claude("claude-opus-5-6"),
  quick: claude("claude-haiku-5-5"),
  limit: "3 dollars per day"
)

ai.config("Shop office",
  rules: "You help the people in the office of a tea shop.",
  allow: role("admin"),
  use: [],
  limit: "1 dollar per day"
)

ai.config("Teacher",
  rules: "You teach children to count. Be kind.",
  model: quick,
  use: [],
  userLimit: "10 cents per day"
)

page "/login" () allow public { heading("Sign in") }
page "/office" () allow role("admin") { ai.chat("Shop office") }
page "/" () allow user {
  ai.chat("Teacher", welcome: "Hello! Shall we count?", placeholder: "Your answer")
}
```

Here `limit` in `ai.config` is only for this helper, and the one in `ai.models` for all together. In the terminal, say the name: `asaan talk shop.an "Teacher"`.

Without a name, the chat has the name of your app from `app.start(name: "Tea House")`. The other texts of `ai.chat`: `send`, `yes`, `no`, `newTalk`, `signIn` and `note`. The `note` tells people that this is an AI. If you change it, still say so.

## Tests

Teach the practice AI what it answers, or which tool it calls:

```text
test "an order needs a yes" {
  ai.practice("the usual", "order \{\"id\": 1, \"count\": 2}")
  let answer = try await visit("/ai/chat", json: { "say": "The usual, please" }, user: ali)
  expect(answer.text.contains("Order 2 Mint tea, Rs 190?"))
}
```

The address is `/ai/chat`. With a name it is `/ai/` and the name in small letters: `/ai/shop-office`. The answer has one line of JSON for each thing that the person sees.

## Good to know

- **Talks are kept** in the folder `ai-log/talks` on your server, for 30 days or until the person presses "New talk". Only this person can open the talk, in the same tab. What people write, and what your tools find, goes to the company of the AI. Tell your users.
- Fields with `secret` are never sent.
- The AI gets the first 10 rows of a list, and the person sees up to 50.
- An AI can be wrong or be tricked. So give it only tools that this person may use, and an `action` for all that changes something.
- With several servers, a talk is only on the one where it started.
