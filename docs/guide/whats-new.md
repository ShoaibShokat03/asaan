# What is new

## Asaan 0.9.0

One setup gives you the language, the web server, the database, the design and the tools. This is what is inside.

### The language

- Easy to read, and checked before it runs. A mistake shows the place, the reason and [what to write instead](mistakes.md).
- [Types](types.md) that are mostly found by themselves, [`null` that cannot surprise you](null.md), [classes](classes.md), [enums](enums.md), [generics](generics.md) and [one of several types](one-of-several.md).
- [Errors](errors.md) that you cannot forget, and [`async`](async.md) without callbacks.
- [`parallel`](parallel.md) gives heavy work to all cores. [`Big`](numbers.md#numbers-of-any-size-big) has whole numbers of any size.
- A program is one small, fast file. See [the numbers](../speed.md).

### Websites

- [Pages](pages.md), [forms](forms.md) and [apis](api.md), with [safety](security.md) already switched on.
- [Live screens](live-screens.md): a page changes while it is open, and you write no JavaScript.
- [Design](design.md) with menus, cards, tables and dark mode, ready for phones.
- [`goTo` with values](forms.md#go-to-a-page-with-values-and-say-it-once), [a pager](design.md#next-and-previous-pager), and [installing your website on a phone](offline.md#install-the-website-on-a-phone).
- [Logins](logins.md) with roles, [a second step](two-step.md) and [tokens](tokens.md).
- [Sockets](sockets.md) with rooms and users, and `connect(...)` for a page: it connects again by itself, and gets what it missed.
- [`app.spa()`](pages.md#a-single-page-app): a page that was seen opens again at once.
- [Email](email.md), [uploads](uploads.md), [pictures](images.md), [PDF](pdf.md), [jobs](jobs.md) and [several languages](languages.md).
- [Tools for AI assistants](ai-tools.md), and [a page that explains your apis](api.md#a-page-that-explains-your-apis-apidocs).

### Database

- SQLite is inside. [MySQL, MariaDB and PostgreSQL](database.md) work with the same code.
- [Find rows without SQL](database.md#find-rows-without-sql). The compiler checks it, and writes the SQL.
- [Rows with their own rows](database.md#rows-with-their-own-rows): an order with its user and its items, in one call.
- [Search, filters and long lists](database.md#search-filters-and-long-lists), [answers that are kept](database.md#keep-an-answer-keep), and [`db.save`, `db.add` and `db.insertAll`](database.md#save-count-and-many-rows).
- [Everything or nothing](database.md#all-or-nothing-dbtransaction) with `db.transaction`, and [several databases](databases.md) in one program.
- [`asaan db`](database-page.md) shows and changes your rows in the browser.

### Windows apps

- [Real windows](windows-apps.md) with fields, lists, tables, tabs, menus and timers, and a dark look.
- [Your own icon and name](windows-apps.md#your-own-icon-name-and-version), and a setup for other people.

### Tools

- [An editor](editor.md) that shows mistakes while you type, and a debugger in VS Code.
- [Tests](tests.md), also for [whole pages, forms and logins](tests.md#testing-whole-pages-visit).
- [`asaan dev`](commands.md) shows every change at once, [`asaan routes`](commands.md#all-addresses-routes) shows who may open what, and [`asaan logs`](commands.md#what-went-wrong-logs) what went wrong.
- [Packages](packages.md) from GitHub, and [C libraries](c-libraries.md).
- [Linux and macOS](../linux.md): you build Asaan from the code. Windows apps work on Windows only.
