# Tools of other servers: `servers`

**This needs the next version of Asaan, after 0.9.3.**

Many services have tools for an AI: a calendar, mail, payments, a shop system. They speak *MCP* (Model Context Protocol). The helper of [`ai.start`](chat.md) can use them. You name the server and the tools:

```js check
class User {
  id: int
  email: string
  secret password: string
}
table users of User { id: auto, email: unique, max 200 }

ai.start(
  model: claude("claude-opus-5-6"),
  rules: "You help the people in our office.",
  allow: user,
  use: [],
  servers: [
    mcp("Calendar", address: "https://calendar.example.com/mcp", key: env("CALENDAR_KEY"),
      read: ["list_events"], only: ["add_event"])
  ]
)

page "/login" () allow public { heading("Sign in") }
page "/" () allow user { ai.chat() }
```

The address and the names of the tools are not real. Use those of your service, and write its key into the [`.env` file](env.md).

```text
> Am I free on Monday at 5?
Yes, on Monday there is only the tea with Sara at 3.

> Then add a talk with Ali
Calendar: add_event (title: "Talk with Ali", day: "Monday", hour: 17)?
(yes / no) > yes
  (Calendar: done)
```

## What you write

| Write | What it does |
|---|---|
| `mcp("Calendar", ...)` | Your own name for the server. People see it in the questions |
| `address: "https://..."` | Where it is. Without `https` only on your own computer |
| `key: env("CALENDAR_KEY")` | The key, when the server wants one |
| `read: ["list_events"]` | Tools that only read. They run **without a question** |
| `only: ["add_event"]` | Tools that change something. The person is asked **each time** |

You do not know the names? Write one that you guess, and talk with the helper once. The program then says: `it has no tool "x"; its tools are: list_events, add_event`.

## Strangers stay strangers

- **Only the tools that you name are used.** Others are not even shown to the AI.
- **The question is made by Asaan** from the real values, not by the AI and not by the server. A yes is good for exactly these values, for 10 minutes and for one time.
- **A server cannot give itself more.** When it says "never ask" or "this only reads", nothing changes. When it says that a tool under `read` destroys something, the person is asked too.
- **Who may talk?** With `only`, not everybody: `allow: public` is an error. With `read` alone, a public page is fine.
- An `action` that says `without asking` is an error in this helper, and its `tool`s can only read the database. So a trick in an answer of a server cannot change your data.
- All visitors use the same key, so everybody who may talk sees what this key may see.
- What the AI writes into a tool goes to that server. So put a tool under `read` only when you trust the server with what your helper knows.

## When a server changes its tools

Asaan remembers how each tool looked the first time. When its server changes it later, **the tool is not used**, and the log of your program says so. Somebody must look at it first:

```js check
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }

ai.start(use: [], allow: user, servers: [
  mcp("Mail", address: "https://mail.example.com/mcp", key: env("MAIL_KEY"), read: ["find_mail"])
])

page "/login" () allow public { heading("Sign in") }
page "/" () allow user { ai.chat() }
page "/servers" () allow role("admin") { ai.servers() }
```

`ai.servers()` shows each server, its problems, and for a changed tool the old and the new text, with a button to use the new one. Whoever can open this page can press it, so keep it for admins. With more than one helper: `ai.servers("Office")`. Your own words: `ai.servers(allow: "Use it", changed: "Changed")`.

## Good to know

- New and older servers both work: MCP from 2025-03-26 to 2026-07-28, over HTTP.
- The list of tools is read again every 10 minutes. When a server is down, the talk goes on without it, and the AI says so.
- When the connection breaks after a yes, the AI hears that it is not known if it was done. It is never sent twice by itself.
- A server where each person signs in with an own account does not work yet. It needs a key that you can write into `.env`.
- An [`ai.agent`](agents.md) works alone, so it cannot have `servers`.
- In [`asaan test`](tests.md), nothing is changed on another server.
- To give **your** tools to other assistants, see [Tools for AI assistants](ai-tools.md).
