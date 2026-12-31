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
- Do you want help from an AI while you write your program? That is [`asaan mcp`](editor.md#the-ai-tool-uses-asaan-itself-asaan-mcp), and not this.
- To try it on your computer with Claude Code: `claude mcp add --transport http notes http://localhost:3000/mcp`
- Everything that an `api` can do works here: `fails`, `fail PublicError("...")`, `limit`, classes, lists and enums.

## Forms for AI assistants

A `tool` is for an assistant that works without your page. An assistant **in the browser** can also fill in a form for the visitor, when you say what the form does:

```js website
page "/" () allow public {
  heading("Order")
  form(to: "/order", tool: "Orders bread, to pick up tomorrow") {
    input(label: "Your name", name: "name", required: true)
    button("Order")
  }
}
api POST "/order" (name: string min 1) allow public { goTo("/") }
```

- The assistant reads your sentence and the labels of the inputs. Then it fills in the form.
- **The visitor still presses the button.** Asaan never lets the assistant send a form by itself.
- The rules of your `api` work as always, so a wrong value is refused.
- This is new: Chrome is still trying it out, under the name *WebMCP*, and it can change. In other browsers it does nothing. The form works for people in the same way.

## Who may use it

`allow public` means everybody on the internet. For your own data, use `allow token`: the assistant must send a [token](tokens.md) in the header
`Authorization: Bearer ...`. Then `user` is the person of that token. The list of tools itself, with names and sentences, can be read by everybody.

**An assistant can be tricked** by text that it reads somewhere else. So give it only what may go wrong: let it read, and be careful with tools that
delete, pay or send. For those there is [`action`](actions.md), which asks the person first.
