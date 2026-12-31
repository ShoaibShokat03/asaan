# AI for a large company

**This needs the next version of Asaan, after 0.9.3.**

This page goes on after [AI for a company](ai-companies.md): the AI works on other computers, people sign in with the login of the company, the log goes to its log system, and you can see what the AI was allowed on any day.

## The AI works on other computers

One program in the office, and a small one on each other computer. In the office:

```js website
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }

ai.start("Office",
  model: claude("claude-opus-5-6"),
  rules: "You look after the computers of our shops.",
  computers: true,
  use: [],
  allow: role("admin")
)

page "/login" () allow public { heading("Sign in") }
page "/" () allow role("admin") {
  ai.chat("Office")
  ai.computers("Office")
}
```

On the computer in the shop, a program of its own, `shop.an`:

```js check
ai.computer("Shop PC",
  server: "https://office.example.com",
  files: [folder("C:/shop/export", change: true), folder("C:/shop/bills")],
  programs: ["git"],
  computer: true
)
```

Start it with `asaan run shop.an`. It shows a code with 12 letters. Write a name and this code into the list of `ai.computers("Office")` within an hour. After that it connects by itself, also after a restart.

Now you can ask in the office: "How much free space do the shops have?" or "Pack the exports of last month on all computers".

- **No open door.** The small program calls the office. Nobody can call it, so no port is open in the shop.
- **What is allowed stands on that computer**, in `shop.an`. The office cannot give itself more. The settings are those of [Work with files](ai-system.md): only these folders, only these programs.
- **A yes shows the plan of every computer.** The computer makes the plan itself, and does only this plan. When something has changed there since, it does not happen.
- **First one, then three, then the rest.** When a computer has a problem, it stops there, and says on which ones nothing was done.
- **Remove** in the list counts in less than a second.
- Each computer keeps its own log and its own `undo`. `asaan ai stop shop.an "Why"` on that computer stops it there, whatever the office says.
- When the connection breaks, an order is never done twice by itself. The AI hears that it is not known, and has to look first.

The key of a computer is in its file `ai-log/computer-key`. Whoever has this file can act as this computer, but can do nothing in the office. Whoever controls the office program can do on each computer what its own file allows, so allow only what is needed.

`ai.computers("Office", name: "Name", code: "Code", add: "Add", remove: "Remove")` changes the words on the page.

## The login of the company

`LoginWith` from [other logins](outside-logins.md) can use the login of your company, such as Microsoft Entra, Okta, Auth0 or Keycloak. The new part is `company`:

```js check
import { LoginWith } from "asaan/login"

class User {
  id: int
  email: string
  secret password: string
  role: string = "clerk"
}
table users of User { id: auto, email: unique, max 200 }

fn office(): LoginWith {
  return LoginWith("https://login.microsoftonline.com/11111111-2222-3333-4444-555555555555/v2.0",
    id: env("OFFICE_ID"), secret: env("OFFICE_SECRET"), back: "/login/office/done", company: ["shop.com"])
}

page "/login" () allow public { html"<a href='/login/office'>Sign in with your work account</a>" }
page "/" () allow user { text("Hello {user.email}") }

api GET "/login/office" () fails allow public { try await office().start() }
api GET "/login/office/done" (code: string = "", state: string = "") fails allow public {
  let person = try await office().finish(code, state)
  let role = if person.isIn("Finance") { "finance" } else { "clerk" }
  var account = try await db.one<User>((u) => u.email == person.email)
  if account == null { account = try await db.insert<User>(email: person.email, password: "", role: role) }
  if account != null {
    try await db.update<User>((u) => u.id == account.id, role: role)
    try await auth.signIn(account, goTo: "/")
  }
}
```

- The address is the one of **your own company** at the service. Addresses for everybody, such as `/common/`, are refused.
- `company: ["shop.com"]` are the ends of your email addresses. Nobody else gets in.
- `person.groups` are the groups and roles that the service sends, and `person.isIn("Finance")` looks for one. Turn on the groups for your app at the service. Some services send the number of a group, and not its name.
- With the code above, the role follows the group at each sign-in. Somebody who leaves the company cannot sign in again, but stays signed in until then. To end it at once, remove the person in your own users too.

It uses OpenID Connect. SAML is not possible. It was tried with a program that acts like such a service, and not yet with a real one.

## The log goes to your log system

```js check
ai.log(to: "https://logs.example.com/in", key: env("LOG_KEY"), keep: "2 years", talks: "90 days")

page "/" () allow public { heading("Office") }
```

| Setting | What it does |
|---|---|
| `to`, `key` | once a minute, the new lines of `ai-log` go there: `POST` with one JSON in each line, and the header `Authorization: Bearer ...` |
| `keep` | older days are removed. With `to`, only after they were sent. Without it, everything stays |
| `talks` | how long the talks of people are kept. Without it, 30 days |

When the log system is away, the lines wait. After a power cut, a line can come twice. Each line has its number in `n`, so your system can see that.

For a table program: `asaan ai export site.an log.csv --from 2027-01-01 --to 2027-01-31`. With a name that ends with `.jsonl`, you get the lines as they are.

## What was the AI allowed on 3 May?

Each time the program starts with other rules, it keeps them with a number: every `ai.start`, `ai.agent`, `ai.models`, `tool`, `action` and `task`, as you wrote it.

| Write | What you see |
|---|---|
| `asaan ai rules site.an` | all versions, with day and time |
| `asaan ai rules site.an 2027-05-03` | what counted on this day |
| `asaan ai rules site.an 3 4` | what changed from version 3 to 4 |

The check value of each version is in the [log](ai-companies.md#the-log-asaan-ai-log), so a changed file is seen. Functions that an action calls are not in it: keep your code in git for that.
