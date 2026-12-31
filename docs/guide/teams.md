# Several agents together: `ai.team`

**This needs the next version of Asaan, after 0.9.3.**

[One agent](agents.md) is the normal way: it is cheaper, faster and easier to understand. Use a team when the work has clear parts that need different tools or rules.

```js website
class Note {
  id: int
  text: string
}
table notes of Note { id: auto }

tool findNotes "Finds notes" (word: string max 100): [Note] fails allow public {
  return try await db.all<Note>((n) => n.text.contains(word), take: 20)
}
action keepNote "Keeps a note" (text: string max 500) fails allow public {
  ask "Keep this note: {text}?"
  try await db.insert<Note>(text: text)
}

ai.agent("Finder", goal: "Find what is known", use: [findNotes], steps: 5, limit: "50 cents per day", allow: public)
ai.agent("Writer", goal: "Write short, friendly notes", use: [keepNote], steps: 5, limit: "50 cents per day", allow: public)
ai.agent("Checker", goal: "Look for mistakes in a text, and name each one", use: [findNotes], steps: 5, limit: "50 cents per day", allow: public)

ai.team("Office",
  goal: "Write a note about the news of this week, and have it checked",
  members: ["Finder", "Writer", "Checker"],
  steps: 10,
  limit: "2 dollars per day",
  allow: public
)

view Start() {
  button("Start", onClick: async () => { await startOffice() catch _ { return } })
}
server fn startOffice() fails allow public { let _work = try await ai.run("Office") }

page "/" () allow public { Start() }
page "/work" () allow public { ai.work() }
```

The team has a lead. The lead gives work to the members, waits, and puts the answers together. Each member is a normal `ai.agent` and can still be started alone.

## The settings

A team has all the settings of [`ai.agent`](agents.md#the-settings), and two more:

| Setting | What it says |
|---|---|
| `members` | the names of its agents |
| `together` | `true`: members work at the same time, when the lead asks several at once. `false`: one after the other. Without it, `true` |

`use` is not needed here: it is for tools of the lead itself.

## What happens, step by step

In [`ai.work()`](tasks.md) you see the team, and below it one row for each piece of work: what it does now, what it did, what it cost, and a button to stop it. `ai.work(work.id)` shows only this team.

- While the members work, the lead waits and costs nothing.
- When a member needs a yes, the question stands in the list. The others go on.
- A member that fails or is stopped does not end the team. The lead hears it, and decides how to go on.
- "Stop" at the lead stops all of them.
- After a restart the team goes on where it was.

## What keeps a team safe

- A member has only its own tools. The lead cannot use them, and a member cannot give work to others.
- All work for the person who started the team, so a team can never do more than this person. When a member is not allowed for everybody who may start the team, the program does not start.
- The `limit` of the team counts for the lead and all members together. The limit of each agent counts too.
- One work of a team has at most 50 pieces, and the lead cannot give the same piece twice. So it always comes to an end.
- What a member says is only data for the lead, not an order.

## Good to know

- Each member costs money of its own, and the lead reads all the answers. Try the same goal with one agent first, and compare the costs in the list.
- A member sees only what the lead writes to it, not the whole goal.
- Good teams: search in several places at once, or one writes and another checks.
- [Tests](agents.md#tests) work with the practice AI. The call of the lead is `give_work \{"member": "Finder", "work": "Find the news"}`.
