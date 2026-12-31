# Asaan in your editor

You can write Asaan in any program for text, also in Notepad. In an editor such as VS Code you get more: colours, and mistakes while you type.

## VS Code

Asaan brings a small extension. Copy the folder `editor\vscode` of Asaan to this place, and restart VS Code:

```text
%USERPROFILE%\.vscode\extensions\asaan
```

Then open a file that ends in `.an`:

- Mistakes get a red line. Hold the mouse over it to read what is wrong, and how to fix it.
- Hold the mouse over a name to see its type, and the `//` comment above it.
- After a `.`, you see the fields and functions that you can use.
- **F5** runs the file, and can [stop at a line](#stop-and-look-the-debugger).
- **Go to definition** (F12) opens the place where a name is made, also in another file.
- **Format document** puts spaces and lines in the one style of Asaan.

### Stop and look: the debugger

1. Click left of a line number. A red dot appears: the program will stop there.
2. Press **F5**.
3. The program stops at the dot. On the left you see each name and its value, and which function called which.

| Key | |
|---|---|
| F10 | the next line |
| F11 | into the function that is called |
| Shift+F11 | out of this function |
| F5 | go on until the next dot |

Hold the mouse over a name to see its value. When a mistake ends the program, it stops there first, so you can see why.

It works in programs and in websites, for all code that runs on the server. The code of a live screen that runs in the browser does not stop. Tests cannot be
debugged yet.

## Without an editor

Two commands give you the same help in the terminal:

```text
asaan check main.an
asaan format main.an
```

`asaan dev main.an` checks again each time you save, and changes the open page. What you typed stays. It works with every editor. See [Commands](commands.md#see-each-change-at-once-dev).

## Other editors

An editor that knows the *Language Server Protocol* can start `asaan lsp`. Many editors do, such as Neovim, Sublime Text and Zed. Give it the full path of
`asaan.exe`, the command `lsp`, and the ending `.an`. No other settings are needed.

For colours, use the file `editor\vscode\syntaxes\asaan.tmLanguage.json`. Many editors can read this kind of file.

Do you make an editor yourself? `asaan check --json main.an` gives all mistakes as one line of JSON. The details are in
[Asaan in an editor](../editor.md).

## AI tools

A tool such as Claude, Copilot or ChatGPT does not know Asaan well by itself. Tell it once, in the folder of your project:

```text
asaan ai setup
```

This writes the short file `AGENTS.md`. Many AI tools read it by themselves, and `CLAUDE.md` points Claude Code to it. It says which rules are different, and that the tool looks things up with [`asaan guide`](commands.md#the-guide-in-the-terminal-guide), then runs `asaan check` and `asaan test` after each change. A file that you have changed is never overwritten. A new project from `asaan new` has it from the start. **`ai setup` and `guide` need the next version of Asaan, after 0.9.3.**

### The AI tool uses Asaan itself: `asaan mcp`

**This needs the next version of Asaan, after 0.9.3.**

Many AI tools can use other programs as their tools. They speak MCP (Model Context Protocol). Then the AI checks and tests its code by itself, and you see good code sooner. For Claude Code, write once in the folder of your project:

```text
claude mcp add asaan -- asaan mcp
```

Other tools have a file for it, often with this form:

```text
{ "mcpServers": { "asaan": { "command": "asaan", "args": ["mcp"] } } }
```

| Tool | The same as |
|---|---|
| `check`, `fix` | `asaan check`, `asaan check --fix` |
| `test`, `format` | `asaan test`, `asaan format` |
| `guide` | `asaan guide` |
| `map` | [`asaan map`](commands.md#the-whole-project-in-a-few-lines-map) |

- It reads and changes only `.an` files in the folder where it was started.
- It opens no website, and never your database. Tests have their own empty one.
- Values from your `.env` are taken out of all answers. Do not trust this alone: a test is a program, and it can do what every program on your computer can do. So look at tests that an AI wrote.
- A text in your project, such as a comment, can try to give orders to the AI. Look at what it wants to do before you say yes.

This is something else than the address `/mcp` of your website. That one is for the visitors of your website, and has the [tools](ai-tools.md) that you wrote.

Is the AI in a chat, without your files? Then give it the file [AI-GUIDE.md](../../AI-GUIDE.md) first.
