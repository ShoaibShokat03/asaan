# AI for a company

**This needs the next version of Asaan, after 0.9.3.**

When many people of a company work with an AI, a company wants to know five things: who says yes to big sums, what it costs, what the AI knows, what it did, and how to stop it. This page shows all five in one program:

```js website
class Company {
  id: int
  name: string
}
table companies of Company { id: auto }

class User {
  id: int
  companyId: int
  email: string
  secret password: string
  role: string = "clerk"
  department: string = ""
}
table users of User { id: auto, companyId: company, email: unique, max 200 }

class Bill {
  id: int
  companyId: int
  from: string
  price: decimal
  paid: bool = false
}
table bills of Bill { id: auto, companyId: company }

tool findBills "Finds the bills that are not paid" (): [Bill] fails allow user {
  return try await db.all<Bill>((b) => !b.paid)
}
action payBill "Pays a bill" (id: int) allow user approve by role("boss") above 50000 {
  let bill = try await db.one<Bill>(id)
  if bill == null || bill.paid { fail PublicError("There is no such open bill") }
  ask "Pay Rs {bill.price} to {bill.from}?" amount bill.price
  try await db.update<Bill>((b) => b.id == id, paid: true)
}

ai.start(
  model: claude("claude-opus-5-6"),
  rules: "You help the office with bills and with the rules of the company.",
  use: [findBills, payBill],
  knows: [folder("handbook"), folder("salaries", allow: role("boss"))],
  limit: "50 dollars per day",
  companyLimit: "20 dollars per day",
  departmentLimit: "5 dollars per day"
)

page "/login" () allow public { heading("Sign in") }
page "/" () allow user {
  ai.chat()
  ai.work()
}
page "/stop" () allow role("boss") { StopAndGo() }
view StopAndGo() {
  button("Stop the AI", onClick: async () => { await stopIt() catch _ { return } })
  button("Start it again", onClick: async () => { await startIt() catch _ { return } })
}
server fn stopIt() fails allow role("boss") { try await ai.stop("We look at a mistake") }
server fn startIt() fails allow role("boss") { try await ai.go() }
```

## A second person: `approve by`

`approve by role("boss") above 50000` stands behind `allow`. It works for an [`action`](actions.md) and for a [`task`](tasks.md).

- Up to 50000, the person says yes as always. Above it, **somebody else** with the role `boss` must say yes too.
- The sum is what stands behind `amount` in the question. Without `above`, a second person is always needed.
- After the first yes, nothing happens yet. The question waits in the list of `ai.work()`, for days if needed, also when the program starts again. The person sees "Waits for a second person", and everybody with the role sees the question with "Yes" and "No".
- Nobody can approve what they asked for themselves, also not a boss. With [companies](companies.md), only somebody of the same company can.
- The yes counts for exactly this question and this sum. When the price changes before the work is done, the boss is asked again.
- The work is done with the rights of the first person. When they lose their role in between, it does not happen.
- An [agent](agents.md) needs the second person too. `askAbove` does not change that.

To send the boss a message, add a function: `approve by role("boss") above 50000 tell tellBoss`, with `async fn tellBoss(work: Work) fails { }`. `work.question` is the question and `work.waitsFor` the role.

The address `/actions/payBill` answers with status 202 when a second person is needed.

In a test, say who answers: `try await work.yes(by: boss.id)`.

## Limits: `companyLimit` and `departmentLimit`

They count all that the AI costs in the program on one day: talks, agents, `ai.write` and `ai.read`. Write them in `ai.start`, or in [`ai.models`](ai.md) when you have it.

- `companyLimit` needs a company for each user: `companyId: company` in the table of `User`.
- `departmentLimit` needs the field `department: string` in `User`, or `departmentId: int`. People without a department share one limit.
- The money is taken before the AI is asked, so many people at the same moment cannot pass the limit.
- Work without a signed-in person counts only for `limit`.

## What the AI knows: `knows`

`knows: [folder("handbook")]` lets the AI look into your documents: `.md`, `.txt`, `.pdf` and `.docx`, also in the folders inside. It finds them by words, in every language, and gets the best passages with the name of the file and the page. Nothing is sent to another service, except the passages that the AI reads.

- `folder("salaries", allow: role("boss"))` is only for this role. For others, the AI finds nothing there. `allow: user` is for everybody who is signed in.
- A changed file counts at once. There is nothing to prepare.
- An agent can have `knows` too.
- Hidden files and links are left out. A scanned picture in a PDF has no text, so it cannot be found. The program says so in its window.
- What stands in a document is only data for the AI, also when it looks like an order.
- All companies of the program see the same folders. Do not put a document of one company there when others use the program too.
- At most 3000 documents, and 30 million letters.

## The log: `asaan ai log`

The folder `ai-log` has a line for each thing that the AI did: who, what, when, and what it cost. Questions and answers of a talk are not in it. Each line has a number and a check value, which is made from the line before it. So a line cannot be changed, removed or put in without being seen:

```
asaan ai log site.an
```

It says that the log is good, or which line is not. It also gives you one line to write down at another place, for example in an email to yourself. Later, `asaan ai log site.an "812 3f9a..."` proves that everything up to there is still the same.

Somebody who can change every file on the server could make a whole new log. The line that you wrote down shows that too.

## Stop everything: `ai.stop` and `asaan ai stop`

| Write | What it does |
|---|---|
| `try await ai.stop("We look at a mistake")` | stops all AI of the program, on all servers with the same database. People see the reason |
| `try await ai.go()` | it works again |
| `try await ai.stopped()` | the reason, or `null` |
| `asaan ai stop site.an "Why"` | the same from the terminal of the server. `ai.go()` cannot undo it |
| `asaan ai go site.an` | it works again |

It counts from the next question to the AI and the next tool, and stays after a restart. An answer that is being written comes to its end. The rest of the program goes on. An agent that was at work fails with the reason, and "Try again" goes on later. An agent with `every` does not start until `ai.go()`.

## With several servers

The limits and the log are kept in the folder `ai-log` of each server. So with three servers, each one has its own log and its own limits. `ai.stop`, the work and the second person are in the database, so they count for all.
