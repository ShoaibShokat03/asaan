# Asaan in an editor

An editor needs only the program `asaan`. There are three ways to use it, from simple to complete.

## 1. Errors as JSON

`asaan check --json main.an` writes one line of JSON:

```json
{"version":1,"ok":false,"errors":[{"file":"main.an","line":2,"column":7,"endLine":2,"endColumn":12,"message":"`frist` does not exist here","help":"Did you mean `first`?"}],"warnings":[]}
```

| Part | Meaning |
|---|---|
| `version` | 1. New parts can be added without a new number. A changed part gets a new number |
| `ok` | `true` when there are no errors. Then `errors` is empty |
| `file` | The path of the file. An error can be in an imported file |
| `line`, `column` | Where it starts, counted from 1. Columns count characters, so an emoji is 1 |
| `endLine`, `endColumn` | Just after the last character |
| `message`, `help` | Plain text. `help` is `null` when there is none |

Two more parts are there when they are known:

| Part | Meaning |
|---|---|
| `code` | A fixed code, such as `A104`. `asaan guide A104` explains it. Every error has one. `A199` is for the rare ones, and explains nothing more |
| `repair` | `line`, `column`, `endLine`, `endColumn`, the `old` text, the `new` text, and `sure`. When `sure` is `false`, ask the person first |

`warnings` has the same parts as `errors`, for example for a name that is never used. A program with only warnings can run,
so `ok` is `true`. When there are errors, `warnings` is empty.

The exit code is 0 without errors and 1 with errors. It is 2 when the file cannot be read, and then the problem is
plain text on stderr. There are at most 20 errors. A mistake such as an open bracket stops the reading, so it is alone.

## 2. Formatting

`asaan format main.an` changes the file. To format text that is not saved yet, use the language server.

## 3. The language server

`asaan lsp` talks the Language Server Protocol over stdin and stdout, so most editors can use it without extra code.

| Request | What it gives |
|---|---|
| `initialize`, `initialized`, `shutdown`, `exit` | As in the protocol. No settings are needed |
| `textDocument/didOpen`, `didChange`, `didSave`, `didClose` | Always send the whole text (`change: 1`) |
| `textDocument/publishDiagnostics` | Sent after every open and change, also with an empty list |
| `textDocument/hover` | The type or first line of a name, and the `//` comment above it, as Markdown |
| `textDocument/definition` | One place, or `null`. Also in imported files |
| `textDocument/completion` | A list. Ask again after a `.`: it then gives only fields and functions of that value |
| `textDocument/codeAction` | The repairs of the mistakes in this part of the file, for the light bulb |
| `textDocument/formatting` | One change for the whole text, or an empty list |

- Lines and characters are counted from 0, in UTF-16, as JavaScript does.
- One message is answered at a time, in order. Nothing is written to stdout except messages.
- When there is an `asaan.json` in the folder of the file, or above it, that is the folder of the program. Without it, it is the folder of the file.
- Imports are read from the open files first, and then from the disk. A file that is not saved yet cannot import.
- Warnings have severity 2, and errors have severity 1. Warnings are shown only when the open file has no errors.
- A mistake in an imported file is shown at the `import` line, and at its own line in its own file, also when that file
  is not open.
- A wrong message gets an error answer. The server ends with code 1 when the size of a message is wrong or above 64 MB.

A small client in JavaScript, enough to see errors:

```js
const { spawn } = require('child_process')
const server = spawn('C:/full/path/asaan.exe', ['lsp'])
const send = message => {
  const body = Buffer.from(JSON.stringify({ jsonrpc: '2.0', ...message }))
  server.stdin.write(`Content-Length: ${body.length}\r\n\r\n`)
  server.stdin.write(body)
}
send({ id: 1, method: 'initialize', params: { capabilities: {} } })
send({ method: 'initialized', params: {} })
send({ method: 'textDocument/didOpen', params: { textDocument: { uri: 'file:///C:/shop/main.an', languageId: 'asaan', version: 1, text: 'print(nme)' } } })
```

`editor\vscode\extension.js` is a complete client in one small file, and `debug.js` next to it is the debugger. Its class `Server` works in every Node or
Electron editor. Start `asaan` with its full path: Windows also looks in the current folder, and a project from
someone else could have its own `asaan.exe` there.

## Colors

`editor\vscode\syntaxes\asaan.tmLanguage.json` is a TextMate grammar. VS Code and many others can read it.

## VS Code

Copy `editor\vscode` to `%USERPROFILE%\.vscode\extensions\asaan` and restart VS Code.
