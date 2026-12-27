# What is new

## Next version

- Asaan has a [licence](../../LICENSE-PROGRAMS.md): MIT. You may use, change, share and sell it. The programs that you make are yours.
- Faster programs, without any change to your code: calculating with `float`, work with many small objects, text, maps and JSON. Websites answer more visitors in the same time. See [the numbers](../speed.md).
- [Windows apps](windows-apps.md): a click on the title of a column sorts a table, `color` and `background`, a dark look that follows Windows, and `timer`.
- A long calculation with `/ 0.0` in it now says "Cannot divide by zero", and not that the result is too big.

## Asaan 0.8.9

- [`asaan learn`](commands.md#learn) opens the real website of Asaan, which is written in Asaan itself.
- Two new tutorials: [your first Windows app](../tutorials/16-windows-app.md), and [how to give it to other people](../tutorials/17-share-your-app.md).

## Asaan 0.8.8

- [Windows apps](windows-apps.md): `window Main() { }` opens a real window, with the buttons and text fields of Windows, lists, tables, tabs, pictures, menus, and choosing a file. They have [their own icon and version](windows-apps.md#your-own-icon-name-and-version), and `asaan build shop.an --installer` makes [a setup](windows-apps.md#a-setup-for-other-people). It is new and still small.
- [`import`](imports.md) works without the ending: `import { total } from "./shop"`. The old way stays right too.

## Asaan 0.8.7

- [`parallel`](parallel.md): heavy work on all cores, in every program: `await parallel(items, work)`.
- [A debugger in VS Code](editor.md#stop-and-look-the-debugger): stop at a line, go on step by step, and see all values. Press F5.
- [`tool`](ai-tools.md): AI assistants can use your website (MCP).
- [`Big`](numbers.md#numbers-of-any-size-big): whole numbers of any size.
- [TCP and UDP](tcp.md) with `asaan/net`.
- [Several values together](return-types.md#keep-several-values-together) can be kept: `[(string, int)]`, and `for (name, price) in list { }`.
- [`asaan db site.an --copy-from old.db`](database-page.md#move-to-another-database) moves the rows of a SQLite file to MySQL or PostgreSQL.
- On Linux and macOS: [C libraries](c-libraries.md), [`program.run`](run-programs.md), and encrypted connections to MySQL and PostgreSQL. They are new there.
- [`app.cores()`](settings.md#all-cores): your website uses all cores of the computer. With 2 cores it answered 1.5 to 1.9 times as many visitors.
- Finished programs sort long lists of numbers almost 2 times as fast, and calculate with `float` a little faster.

## Asaan 0.8.6

- Repaired: websites can be built on Linux and macOS again. Versions 0.6.0 to 0.8.5 could not do it. See [Linux and macOS](../linux.md) for what is tested there.
- `https` inside Asaan (`HTTPS_CERT`, and `asaan dev --https`) is now also made for Linux and macOS, with OpenSSL 3. It is new there, so try it well.
- On Windows, nothing changes in how your programs work.

## Asaan 0.8.5

- Finished programs are faster: JSON about 4 times, and work with many small texts or objects about 1.8 times.
- Websites answer up to 2.5 times as many visitors when 100 come at the same time.
- Repaired: with many visitors, some waited almost a second for the database. Now everyone gets their turn in order.
- SQLite keeps the commands that it used last, so pages with rows are faster.
- The browser gets the files of a page with `state` at the same time, and no empty file any more.

## Asaan 0.8.4

- [`asaan db site.an`](database-page.md) opens the tables of your program in the browser: look, search, change rows, write SQL, and export or import CSV files for Excel.

## Asaan 0.8.3

- [`asaan learn`](commands.md#learn) is now a website at `http://localhost:27226`. It fits phones, tablets and big screens: the list of pages is behind a button on a small screen, and "On this page" is always there.
- `asaan learn --port 27300` uses another port.
- Repaired: the example on its first page had `state` below `heading`, which does not work.
- Tried on real servers: MySQL 8.4, MariaDB 11.4 and PostgreSQL 17.
- Repaired: with MySQL and PostgreSQL, a new `max`, `unique` or `references` for an old column now works. Before, it was not added, and you saw no message. A rule that you take out of the class is taken out of the table too, also when you made it by hand in the database.
- Repaired: with MySQL, a [`change`](database.md#when-you-change-a-class) that fails leaves nothing behind. Before, half of it could stay, and run again.
- Repaired: with PostgreSQL, you can save a text in a date or `uuid` column of an old table.
- `db.version()` and `status().version` give only the version for PostgreSQL, such as `17.12`.

## Asaan 0.8.2

- [`asaan dev`](commands.md#see-each-change-at-once-dev) shows a change of a website in one or two seconds. The page is not loaded again: the text that you typed, your place on the page and each `state` stay. Windows only.
- `asaan run` and `asaan test` start faster on Windows, because only your own code is made again.
- Repaired: `asaan dev` shows the design of a website again, and its buttons work.

## Asaan 0.8.1

- [`let oldShop = Database("mysql", ...)`](databases.md): more than one database. It has all calls of `db`, and you can give it to a function.
- [`await db.status()`](databases.md#is-it-working-status) shows if the database answers, its server, version and error.

## Asaan 0.8.0

- [C libraries](c-libraries.md): `unsafe library "./lib/shapes.dll" { }`. Each call says `unsafe`, because a mistake in C code can stop the whole program. Windows only.
- [Single bits](numbers.md#single-bits) with `&`, `|`, `^`, `~`, `<<` and `>>`, and numbers such as `0xFF` and `0b1010`.
- [`program.run("git", ["log", "-1"])`](run-programs.md) starts another program, without a command line. Windows only.
- [`do { } while tries < 3`](loops.md#at-least-once-do) runs its code at least once.
- [`asaan learn`](commands.md#learn) opens this guide and the tutorials in your browser, with a search. It needs no internet.
- The setup finds a newer version by itself: open **Asaan** in the Start menu, and click **Update**.
- Repaired: [`header("Cache-Control", "max-age=60")`](server.md#other-answers) sends a header again, and is not taken for the HTML tag `header`.
- Repaired: a `menu` in a [`layout`](layout.md) has space at the sides, in line with the page, and does not cover what is above it.
- Repaired: the back button finds your place on the page again, also after a link with `#`.
- Repaired: `print` in a website is written to a [log file](online.md) at once.
- Repaired: `div(7, 2)` divides again, and [tags as functions](html.md#tags-as-functions) no longer lose a part of their HTML.

## Asaan 0.7.4

- [`app.port(3000)`, `app.spa()`, `app.start(...)`](settings.md#the-settings-in-your-code-app) and more settings in your code.
- [`page.head { }`, `page.meta.title("...")` and `page.body { }`](layout.md#the-parts-of-a-page-pagehead-pagemeta-and-pagebody).
- [Tags as functions](html.md#tags-as-functions): `div({class: "card"}, p("Hello"))`.
- [`request.get`, `request.post`, `request.file`](server.md#the-request) and more, also `visitor`, `server`, `db.kind()` and `db.version()`.
- [`photo.save("uploads", replaces: old, type: "jpg", maxWidth: 1200, quality: 80)`](uploads.md#smaller-another-kind-or-in-the-place-of-an-old-file).
- [`err.kind`](database.md#the-kind-of-a-database-error) says why the database refused something.
- [`/llms.txt`](layout.md#ai-assistants-llmstxt) for AI assistants.
- [`state` outside the pages](live-screens.md#state-for-the-whole-website), for all pages, menus and footers. Also `saved state` and `page state`.
- With [`app.spa()`](pages.md#a-single-page-app), a link changes only the parts that are different.

## Asaan 0.7.3

- [`app.singlePage()`](pages.md#a-single-page-app): all links open without loading the whole page again, also in pages without `state`.
- [`computed price = await getPrice(size)`](live-screens.md#an-answer-that-follows-await-in-computed) asks the server by itself, with `isLoading(price)`, `errorOf(price)` and `reload(price)`.
- [`optimistic { }`](live-screens.md#show-it-at-once-optimistic) shows a change at once, and puts it back when the server says no.
- [`onMount { }` and `onDestroy { }`](live-screens.md#when-it-comes-and-goes-onmount-and-ondestroy).
- [`class:`, `attributes:` and `style: done ? finished : open`](design.md#classes-and-attributes-that-change) on every part of the screen.
- `loading("One moment")` shows a small turning circle with a text.

## Asaan 0.7.2

- [`age > 17 ? "adult" : "child"`](choices.md#the-short-form--) chooses between two values.
- [Loops as in PHP and JavaScript](loops.md#loops-as-in-php-and-javascript): `foreach (names as name)`, `for (let i = 0; i < 3; i++)`, `for (const name of names)` and `names.forEach(...)`.
- `count++` and `count--`.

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
