# Asaan

**An easy language for websites, Windows apps and phone apps.** It looks like PHP and JavaScript, checks your types, and becomes one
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

## Learn Asaan

- `asaan learn`: opens the guide and the tutorials in your browser
- `asaan db site.an`: shows the tables of a program in your browser, to look at rows and change them
- **[Learn Asaan on one page](LEARN.md)**: from the first variable to a website with logins
- **[Start here](GUIDE.md)**: install, first program, first website
- **[The complete guide](docs/guide/README.md)**: every feature, one page for each
- **[Samples](samples)**: 33 ready programs
- **[For AI tools](AI-GUIDE.md)**: give this to an AI, so that it can write Asaan

**Tutorials, step by step**

- **The language, from the first line:** [hello world](docs/tutorials/learn-hello-world.md), variables, types, casting, conditions, loops, lists, and on to classes, files and tests. 35 lessons, each with a real example
- **First programs:** [your first program in 10 minutes](docs/tutorials/1-first-program.md), a calculator, notes in a file
- **Websites:** [your first website](docs/tutorials/4-first-website.md), [logins](docs/tutorials/9-logins.md), [a shop](docs/tutorials/7-shop.md), [a blog](docs/tutorials/32-blog.md), a chat, pictures from visitors
- **Windows apps:** [a window with fields and buttons](docs/tutorials/50-window-with-fields.md), a calculator, [a to-do list that stays](docs/tutorials/54-to-do-list.md), a setup for other people
- **Phone apps:** [your first phone screens](docs/tutorials/18-phone-screens.md), a quiz, a photo diary, [a whole business](docs/tutorials/30-tea-house.md) with a website, a server and an app

All of them are in [the list of tutorials](docs/tutorials/README.md).

**Common guide pages**

| Subject | Pages |
|---|---|
| Language | [types](docs/guide/types.md), [functions](docs/guide/functions.md), [classes](docs/guide/classes.md), [lists](docs/guide/lists.md), [errors](docs/guide/errors.md), [packages](docs/guide/packages.md), [input from the keyboard](docs/guide/keyboard.md) |
| Websites | [pages](docs/guide/pages.md), [api](docs/guide/api.md), [forms](docs/guide/forms.md), [design](docs/guide/design.md), [live screens](docs/guide/live-screens.md), [uploads](docs/guide/uploads.md) |
| Data | [database](docs/guide/database.md), [more databases](docs/guide/databases.md), [the database page](docs/guide/database-page.md), [files](docs/guide/files.md), [JSON](docs/guide/json.md), [pictures](docs/guide/images.md), [PDF](docs/guide/pdf.md) |
| Accounts | [logins](docs/guide/logins.md), [two-step login](docs/guide/two-step.md), [tokens](docs/guide/tokens.md), [security](docs/guide/security.md) |
| Coming from | [PHP or JavaScript](docs/guide/words.md), [HTML](docs/guide/from-html.md), [CSS](docs/guide/from-css.md), [JavaScript](docs/guide/from-javascript.md) |
| Help | [error messages](docs/guide/mistakes.md), [commands](docs/guide/commands.md), [your editor](docs/guide/editor.md), [put it online](docs/guide/online.md), [what is new](docs/guide/whats-new.md) |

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
language, pages that open without internet, two-step login, pictures, PDF files, smaller pages with gzip, and `https` with HTTP/2.

It also has any number of inputs, several results, `int | string`, `yield`, your own functions on ready types, `+` and `==` for your own
classes, and packages.

In 0.9.6: a signature in forms, a code for each mistake, and `asaan test` runs only the tests that are needed. Since 0.9.5: apps for Android phones with ready screens, lists from your tables, backup and live data, and speaking with your AI. And since 0.9.4: AI that talks, works and asks first, forms that check themselves, live data on every open page, changes without internet, and tools that help your AI write Asaan. See
[what is new](docs/guide/whats-new.md).

**Not tested yet:** a real mail server with a password, and `https` with a real certificate from Let's Encrypt.
[Linux and macOS](docs/linux.md) are new: you build Asaan there yourself.

## Build it yourself

`gcc` must be in your PATH (MinGW-w64).

```text
build.bat
build\asaan.exe run samples\01-hello.an
powershell -ExecutionPolicy Bypass -File test.ps1
```

## Make a release

```text
powershell -ExecutionPolicy Bypass -File installer\make-release.ps1
```

This makes three files in `dist`: `AsaanSetup.exe`, `update.txt` and `update.txt.sig`. Put **all three** in one GitHub release with the tag `v` and the version, such as
`v0.9.6`, and mark it as the latest release. The **Update** button of every installed Asaan looks there.

It needs the secret key in `%USERPROFILE%\.asaan\release-key.xml`. The key is not in this repository. Copy it to every PC where you make releases, and keep a copy in a
safe place: without it, no installed Asaan accepts an update any more. `installer\test-update.ps1` tests all this with a key of its own.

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
   Databases: SQLite, MySQL, MariaDB and PostgreSQL, all built in.
5. **Screens:** views, state, styling, calling the server from the browser. Samples 8 to 10 run.
6. **Scale:** many users at once, using all processor cores.
7. **Enterprise:** packages, logs, editor support, outside security review.

First real goal, at the end of stage 5: sample 10, a notes website with login, running for real.

## Files

- [GUIDE.md](GUIDE.md): **start here.** Install, first file, run, add code
- [AI-GUIDE.md](AI-GUIDE.md): give this to an AI tool, so that it can write Asaan
- [RULES.md](RULES.md): the language rules
- [samples](samples): 28 programs, from easy to a full web app
- `src`: the compiler, in C. `lexer.c` reads words, `parser.c` builds the program tree,
  `check.c` checks names and types, `html.c` finds where values may go in HTML, `generate.c` writes C code
- `runtime\runtime.h`: code placed inside every finished program. `web.h`, `json.h`, `http.h` and
  `db*.h` are added when a program is a website or uses a database
- `installer`: makes `dist\AsaanSetup.exe`
- `tests` and `test.ps1`: run all tests with `powershell -ExecutionPolicy Bypass -File test.ps1`
- `editor\vscode`: colors for `.an` files in VS Code

## Licence

[MIT](LICENSE): free to use, change, share and sell. Programs that you make with Asaan are yours, see [Licence](LICENSE-PROGRAMS.md).
