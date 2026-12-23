# Asaan

**An easy language for websites.** It looks like PHP and JavaScript, checks your types, and becomes one
fast program. "Asaan" means "easy" in Urdu. Files end in `.an`.

```js
class Note {
  id: int
  text: string
}
table notes of Note {
  id: auto
  text: max 200
}

page "/" () allow public {
  heading("My notes")
  for note in try await db.all<Note>(sql"select * from notes order by id desc") {
    text(note.text)
  }
  raw(html"<form method='post' action='/add'><input name='text' required><button>Add</button></form>")
}

api POST "/add" (text: string) fails allow public {
  try await db.insert<Note>(text: text)
  goTo("/")
}
```

This is a full website: the web server and the SQLite database are inside. No other files are needed.

## Start

1. Download **AsaanSetup.exe** from the [latest release](https://github.com/ShoaibShokat03/asaan/releases/latest)
   and click **Install**. It is for 64-bit Windows 10 and 11, and does not need an administrator.
2. Save the program above as `notes.an`.
3. Run `asaan run notes.an` in a new terminal, and open http://localhost:8080.

Windows can warn you, because the setup is not signed yet. Then choose **More info > Run anyway**.

**Learn it:** [GUIDE.md](GUIDE.md) is the start. It leads to the [full guide](docs/guide/README.md) and to
[14 tutorials](docs/tutorials/README.md), from the first program to a chat and a shop. Do you use an AI tool? Give it
[AI-GUIDE.md](AI-GUIDE.md).

## Status

**Early version: for learning and trying, not for a real business yet.** Nobody outside has checked its
security.

## What works now

`let`, `var`, functions with default and named inputs, `if`, `while`, `for i in 1..10`,
`int`, `float`, `decimal`, `bool`, `string`, values inside text, tests, clear errors,
checked numbers, lists, maps, `null` checks, classes, interfaces, enums, `match`, constants, `bytes`, types in `< >`, errors that must be
handled, and automatic memory. For websites: `page`, `api`, forms, JSON, safe `html"..."`, and SQLite with
`table`, `sql"..."` and `db`. It also reads and writes files, and a program can have more than one file. It also has logins,
uploads, live screens, background jobs, webhooks, tokens for phone apps, WebSockets, a cache, email, pages in more than one
language, and pages that open without internet.

**Not tested yet:** real MySQL and PostgreSQL servers (SQLite is tested), a real mail server with a password, and Linux or Mac.

## Build it yourself

`gcc` must be in your PATH (MinGW-w64).

```text
build.bat
build\asaan.exe run samples\01-hello.an
powershell -ExecutionPolicy Bypass -File test.ps1
```

## The goal

One language for the whole web app: screens, styling, clicks, server and database.
Easy like PHP, reactive like React, safe by default, and compiled for speed.

## How it works

Browsers only run HTML, CSS, JavaScript and WebAssembly. So the developer writes only
our language, and the compiler (written in C) makes two things from it:

| Part | Becomes |
|---|---|
| Server code | C code, then one fast program with the web server inside |
| Screens and clicks | HTML, CSS and a small amount of JavaScript |

- The server sends ready HTML first, so pages show quickly and search engines can read them.
- After that, only the parts of the screen that changed are updated.
- Server code and secrets are never put in the browser files.
- Plain HTML, CSS and JavaScript still work when someone needs them.

Speed, honestly: server code should get close to C for many tasks, but safety checks
have a cost. Screen code runs at the speed of the browser's JavaScript.

Safety, honestly: the compiler and runtime are written in C, which is not memory safe.
They need heavy automated testing from the first day, and an outside security review
before any company relies on them.

## Stages

1. **Rules:** this folder. Language rules and 10 samples.
2. **Core:** variables, functions, loops, types, clear errors. Samples 1 and 2 run.
3. **Safety:** strings, lists, maps, classes, automatic memory. Samples 3 to 5 run.
4. **Server:** files, JSON, `await`, web server, logins. Samples 6 and 7 run.
   Databases: SQLite, PostgreSQL and MySQL, tested with the same tests.
5. **Screens:** views, state, styling, calling the server from the browser. Samples 8 to 10 run.
6. **Scale:** many users at once, using all processor cores.
7. **Enterprise:** packages, logs, editor support, outside security review.

First real goal, at the end of stage 5: sample 10, a notes website with login, running for real.

## Files

- [GUIDE.md](GUIDE.md): **start here.** Install, first file, run, add code
- [AI-GUIDE.md](AI-GUIDE.md): give this to an AI tool, so that it can write Asaan
- [RULES.md](RULES.md): the language rules
- [samples](samples): 26 programs, from easy to a full web app
- `src`: the compiler, in C. `lexer.c` reads words, `parser.c` builds the program tree,
  `check.c` checks names and types, `html.c` finds where values may go in HTML, `generate.c` writes C code
- `runtime\runtime.h`: code placed inside every finished program. `web.h`, `json.h`, `http.h` and
  `db*.h` are added when a program is a website or uses a database
- `installer`: makes `dist\AsaanSetup.exe`
- `tests` and `test.ps1`: run all tests with `powershell -ExecutionPolicy Bypass -File test.ps1`
- `editor\vscode`: colors for `.an` files in VS Code
