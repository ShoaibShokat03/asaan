# Tools for AI assistants: `tool`

An AI assistant such as Claude can use your website by itself, when you give it tools. A `tool` looks like an [`api`](api.md), with a sentence that tells the
assistant what it is for:

```js
class Note {
  id: int
  text: string
}
table notes of Note { id: auto }

tool findNotes "Finds notes that contain a word" (word: string max 50): [Note] fails allow public {
  return try await db.all<Note>(sql"select * from notes where text like {"%{word}%"} limit 20")
}

page "/" () allow public { heading("Notes") }
```

The assistant reads the name, the sentence, the inputs and their rules. Then it decides when to call it. So write the sentence well.

- The address is `/mcp`. It speaks *MCP* (Model Context Protocol), which many assistants know.
- To try it on your computer with Claude Code: `claude mcp add --transport http notes http://localhost:3000/mcp`
- Everything that an `api` can do works here: `fails`, `fail PublicError("...")`, `limit`, classes, lists and enums.

## Who may use it

`allow public` means everybody on the internet. For your own data, use `allow token`: the assistant must send a [token](tokens.md) in the header
`Authorization: Bearer ...`. Then `user` is the person of that token. The list of tools itself, with names and sentences, can be read by everybody.

**An assistant can be tricked** by text that it reads somewhere else. So give it only what may go wrong: let it read, and be careful with tools that
delete, pay or send.
