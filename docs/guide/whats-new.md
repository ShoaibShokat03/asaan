# What is new

## Asaan 0.7.1

- [`db.connect(...)`](database.md#other-databases) chooses the database in your code, with values from the `.env` file.

## Asaan 0.7.0

- [MySQL, MariaDB and PostgreSQL](database.md#other-databases) are built in. No other program or file is needed: write the address in `DATABASE_URL`, and the same code uses that database.
- A program connects again by itself when the database server was restarted, or had ended a connection that nobody used.

## Asaan 0.6.1

- Visitors who ask for a very long [streamed](streams.md) answer and never read it no longer hold up the others.
- The setup has a **Finish** button after install, update and repair.
- Uninstall can delete everything: Asaan, all files in its folder, and what it kept on the computer. Or it keeps your own files.

## Asaan 0.6.0

**The language**

| New | Example | Page |
|---|---|---|
| Any number of inputs | `fn sum(...numbers: int): int` | [Functions](functions.md) |
| Several results | `fn ends(list: [int]): (int, int)` and `let (low, high) = ends(list)` | [Return types](return-types.md) |
| One of several types | `let id: int \| string = 5` | [One of several types](one-of-several.md) |
| Values one by one | `fn count(to: int): each int { yield 1 }` | [Values one by one](one-by-one.md) |
| Your own functions on ready types | `fn string.shout(): string` | [Your own functions](own-methods.md) |
| Signs for your own classes | `fn +(other: Money): Money` | [Signs](signs.md) |
| Another name for an import | `import { total as shopTotal }` | [More than one file](imports.md) |
| Code of others | `asaan add github.com/user/shop` | [Packages](packages.md) |

**Websites**

| New | Example | Page |
|---|---|---|
| `https` and HTTP/2 without another program | `HTTPS_CERT=cert.pem` in `.env` | [HTTPS](https.md) |
| Many values with one name, and checkboxes | `api POST "/save" (tags: [string])` | [Forms](forms.md) |
| Your own tags in the head | `meta("author", "Sara")` | [Layout](layout.md) |
| Urdu, Arabic and other letters in PDF files | `doc.font("fonts/My.ttf")` | [PDF files](pdf.md) |

Programs for 0.5.0 work without changes. `yield` and `each` can still be names of your own.

## Asaan 0.5.0

- `ask` for the keyboard became `input`. See [Asking the person at the keyboard](keyboard.md).
