# Start with Asaan

For version 0.9.6. In ten minutes you install Asaan, run a program, and open your first website.

1. [Install](#1-install)
2. [Your first program](#2-your-first-program)
3. [Your first website](#3-your-first-website)
4. [Where to go next](#4-where-to-go-next)
5. [Update, repair, uninstall](#5-update-repair-uninstall)
6. [What is ready, and what is not](#6-what-is-ready-and-what-is-not)

## 1. Install

You need 64-bit Windows 10 or 11.

1. Download `AsaanSetup.exe` from the [latest release](https://github.com/ShoaibShokat03/asaan/releases/latest).
2. Open it, and click **Install**. Windows can warn you, because the setup is not signed yet. Then choose **More info**, and **Run anyway**.
3. Open a **new** terminal: open the Start menu, type `powershell`, and press **Enter**. Type this:

```text
asaan version
```

You should see `asaan` and a number. If the terminal does not know `asaan`, close it and open a new one.

To read the guide and the tutorials in your browser, type `asaan learn`.

## 2. Your first program

Make a folder and a file. Notepad is fine for writing:

```text
mkdir C:\my-asaan
cd C:\my-asaan
notepad hello.an
```

Write this, and save it. The name of the file must end in `.an`.

```js
let name = "Ali"
let price: decimal = 19.99
let count = 3

print("Hello {name}")
print("{count} books cost {price * decimal(count)}")

for i in 1..count {
  print("Book {i}")
}
```

Run it:

```text
asaan run hello.an
```

```output
Hello Ali
3 books cost 59.97
Book 1
Book 2
Book 3
```

- `let` gives a value a name. `{name}` puts it inside a text.
- `decimal` is the number type for money. It is always exact.
- `for` runs the lines between `{` and `}` once for each number from 1 to 3.

You can also right-click the file and choose **Run with Asaan**. To change the program, save the file and run it again.

Did you make a mistake? Asaan does not run the program. It shows the line, and how to fix it:

```js
let name = "Ali"
print("Hello {nam}")
```

```error
Error: `nam` does not exist here
  in hello.an, line 2, column 15

    2 | print("Hello {nam}")
      |               ^^^

  Help: Did you mean `name`?
```

## 3. Your first website

Make another file, `site.an`. This is a whole website, with a database. You install nothing else.

```js website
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
  raw(html"<form method='post' action='/add'><input name='text' required><button>Add</button></form>")
  for note in try await db.all<Note>(sql"select * from notes order by id desc") {
    text(note.text)
  }
}

api POST "/add" (text: string) fails allow public {
  try await db.insert<Note>(text: text)
  goTo("/")
}
```

Run `asaan run site.an`, and open http://localhost:8080 in your browser. Write a note, and press **Add**. The notes are saved in the file `app.db`,
so they are still there tomorrow. **Ctrl+C** in the terminal stops the website.

```visit
POST /add text=My first note
303 /

GET /
200 text/html
<h1>My notes</h1>
<p>My first note</p>
```

The [notes tutorial](docs/tutorials/5-notes-website.md) builds this step by step, and explains each line.

## 4. Where to go next

| You want to | Read |
|---|---|
| learn the language from the first line, without any knowledge | [Hello world](docs/tutorials/learn-hello-world.md), and the 34 lessons after it |
| learn by making things | [the tutorials](docs/tutorials/README.md) |
| look up one subject | [the complete guide](docs/guide/README.md) |
| compare with PHP or JavaScript | [words side by side](docs/guide/words.md) |
| compare with HTML, CSS and JavaScript | [HTML](docs/guide/from-html.md), [CSS](docs/guide/from-css.md), [JavaScript](docs/guide/from-javascript.md) |
| make a website with accounts | [the tutorial about logins](docs/tutorials/9-logins.md) |
| make an app for Windows | [a window with fields and buttons](docs/tutorials/50-window-with-fields.md) |
| make an app for Android phones | [your first phone screens](docs/tutorials/18-phone-screens.md), and many more tutorials after it |
| get help while you write | [Asaan in your editor](docs/guide/editor.md) |
| understand an error message | [error messages](docs/guide/mistakes.md) |
| know all commands | [commands](docs/guide/commands.md) |
| let an AI tool write Asaan | give it [AI-GUIDE.md](AI-GUIDE.md) |

## 5. Update, repair, uninstall

- **Update:** open **Asaan** in the Start menu, and click **Update**. It gets the newest version from the internet, and checks that it is really from the Asaan project.
  Without internet, open the newer `AsaanSetup.exe`, and click **Install**. Your own files stay. A sample that you changed is kept with `.old` in its name.
- **Repair:** open the setup of the same version again.
- **Uninstall:** open Windows **Settings > Apps**, choose Asaan, and click **Uninstall**. **Keep my files** leaves the files that you made or changed
  in the Asaan folder. **Delete everything** deletes the whole folder. Programs in other folders always stay.

## 6. What is ready, and what is not

| Part | Now |
|---|---|
| The language, files, JSON, tests | Ready to learn and try |
| Websites with SQLite, forms, logins, uploads and live screens | Ready to learn and try |
| Jobs, webhooks, sockets, tokens, email, cache | Ready to learn and try |
| [Running other programs](docs/guide/run-programs.md), [C libraries](docs/guide/c-libraries.md), bits, `do { } while` | New, and the first two only on Windows |
| Two-step login, pictures, PDF files, `defer`, smaller pages with gzip | New in this version |
| [Windows apps](docs/guide/windows-apps.md) | Ready to learn and try |
| [Phone apps](docs/guide/phone-apps.md) | New. They work on Android phones, and not on the iPhone yet |
| MySQL, MariaDB and PostgreSQL | Built in. Tried with real servers: MySQL 8.4, MariaDB 11.4 and PostgreSQL 17 |
| [Linux and macOS](docs/linux.md) | You build Asaan from the code. Tested less often than Windows |

Do not use Asaan for a real business yet: nobody outside has checked its security. The rules of the language are in [RULES.md](RULES.md).
