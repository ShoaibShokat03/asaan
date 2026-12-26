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
- **Go to definition** (F12) opens the place where a name is made, also in another file.
- **Format document** puts spaces and lines in the one style of Asaan.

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

A tool such as Claude or ChatGPT does not know Asaan well by itself. Give it the file [AI-GUIDE.md](../../AI-GUIDE.md) first. Then let it run
`asaan check`, and read the messages. They say how to fix the mistake.
