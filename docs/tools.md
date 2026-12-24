# Tools: new, dev and format

## Start a project

```text
asaan new my-shop
cd my-shop
asaan dev main.an
```

Then open the address that it shows. There are five kinds:

| Command | What you get |
|---|---|
| `asaan new my-shop` | A small website with a database: notes, a page for each note, and an about page |
| `asaan new my-shop login` | A website with accounts, private notes and an admin page |
| `asaan new my-shop api` | An api that answers with JSON |
| `asaan new my-shop program` | A program without a website, with a test |
| `asaan new my-tools package` | A [package](guide/packages.md): code for other programs, with a test and an `asaan.json` |

A name has letters, digits, `-` and `_`. A folder that is already there is never changed.

## Work on it

`asaan dev main.an` runs the program and watches its files: the main file, the files that it imports, `.env` and the
folder `public`. For [packages](guide/packages.md) that come from a folder of this computer, it also watches that folder. After you save, it builds and starts the program again, and the open page loads again by itself.

- With a mistake in the code, the page shows the message and the line. The last good version keeps running.
- The page comes back by itself when the mistake is fixed.
- Ctrl+C stops everything.
- It uses port 8080. When another program has that port, it takes the next free one and says so.
- To choose the port yourself, set `PORT` first: `$env:PORT = 8081`. Then a busy port is an error.
  `asaan run` and the finished program never look for another port.
- `asaan dev --https main.an` uses `https`, with a certificate only for this computer. See [HTTPS](guide/https.md#try-it-at-home).

`asaan run` and `asaan build` never put the reload helper in a program.

## One style

```text
asaan format main.an             Change the file
asaan format --check main.an     Only look. The exit code is 1 when the style is not good
```

You can give more than one file. It changes only spaces and line ends, never what the program does:

- Two spaces for each level, one space around `=`, `+` and others, and at most one empty line.
- `else` goes on the line of the `}` before it.
- Comments and empty lines stay. Text with many lines moves together with the code around it.
- A long line stays long. You decide where a line ends.
- A file with a mistake such as an open bracket is not changed.
