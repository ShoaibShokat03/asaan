# The Asaan guide

This is the complete guide to Asaan 0.9.5: one page for each subject. Many parts are new, and nobody has used them for long. So try them well before you trust them.

**New to programming?** [Learn the language](../tutorials/learn-hello-world.md) first, step by step, from hello world to the end. Come back here when you want to know more.

**Do you like to read this in your browser?** Type `asaan learn`. See [Commands](commands.md#learn).

**You know PHP or JavaScript?** Start with the [words side by side](words.md).

What changed in this version: [What is new](whats-new.md).

## The language

1. [Names and values](names.md): `let`, `var`, comments
2. [Types](types.md): all types, and how to change one to another
3. [Text](text.md)
4. [Numbers and decimal](numbers.md): calculating, money, bits
5. [Choices](choices.md): `if`, `else`, conditions
6. [Loops](loops.md): `for`, `while`, `do`
7. [Functions](functions.md)
   - [Your own functions on text, numbers and lists](own-methods.md): `name.shout()`
8. [Return types](return-types.md)
9. [Lists](lists.md)
10. [Maps](maps.md)
11. [Sets](sets.md): each value only once
12. [Null](null.md): when there is nothing
13. [Classes](classes.md)
    - [Signs for your own classes](signs.md): `+`, `==`, `<`
14. [Copies, and taking values apart](copies.md): `with`, `...`
15. [Interfaces](interfaces.md), and `is`
16. [Enums and `match`](enums.md)
17. [One of several types](one-of-several.md): `int | string`
18. [One function or class for many types](generics.md): `<T>`
19. [Errors](errors.md): `fail`, `try`, `catch`
20. [Values one by one](one-by-one.md): `each`, `yield`
21. [Async](async.md): `await`

## Programs

1. [Ready functions](ready-functions.md): text, numbers, lists, random, CSV
2. [Asking the person at the keyboard](keyboard.md): `input`
3. [Files](files.md), and raw data: [`bytes`](bytes.md)
   - [ZIP, Excel and Word files](zip-and-excel.md)
4. [JSON](json.md)
5. [Dates and time](time.md)
6. [Other servers](http.md): `http.get`
7. [More than one file](imports.md): `import`, `export`
   - [Packages](packages.md): use code of others
8. [Settings and secrets](env.md): `env`
9. [Tests](tests.md)
10. [Commands](commands.md)
11. [Asaan in your editor](editor.md)
12. [Running other programs](run-programs.md): `program.run`
13. [C libraries](c-libraries.md): `unsafe`
14. [All cores](parallel.md): `parallel`
15. [TCP and UDP](tcp.md): other kinds of servers and devices
16. [Windows apps](windows-apps.md): `window`, with real buttons and fields

## Phone apps

1. [Phone apps](phone-apps.md): the first screen, and which page shows what
2. [Parts of a phone screen](phone-parts.md): buttons, fields, lists, charts
3. [Moving between screens](phone-screens.md): open, close, tabs
4. [Ready screens](phone-ready.md): sign in, settings, notices, welcome, about
5. [Lists with details and a form](phone-records.md): `records`, from a table
6. [The look of an app](phone-look.md): color, icon, dark, Urdu
7. [Saving on the phone](phone-saving.md): tables without internet
8. [Notifications and reminders](phone-reminders.md)
9. [Camera, photos and sound](phone-camera.md)
10. [Sensors and the phone](phone-sensors.md): steps, compass, place, sharing
11. [A server for your app](phone-backend.md): accounts, and data for every phone
12. [On a phone, and in the store](phone-store.md): .apk, the Play Store

## Websites

The first steps:

1. [Pages](pages.md)
2. [Design](design.md): cards, colours, dark mode
   - [More about styles](styles.md): pieces, movement, one style from another
   - [Your own parts](own-parts.md): `view`
3. [One layout for all pages](layout.md), and search engines
4. [Forms](forms.md)
5. [Database](database.md), and [more than one](databases.md)
   - [Tables as models](models.md): `db.users.all()`, `ali.orders()`, `with("orders")`
   - [Undo a delete](trash.md): `trash`
   - [Who changed what](history.md): `history`
   - [Test data](test-data.md): `testData`
   - [A table with search, filters and pages](data-table.md): `dataTable`
   - [The database page](database-page.md): see and change the rows in your browser
6. [Api](api.md), and [what each return type sends](api.md#what-each-return-type-sends)
7. [Logins](logins.md)
   - [Login with Google, GitHub and others](outside-logins.md)
   - [Many companies in one website](companies.md): `company`
8. [Live screens](live-screens.md): pages that change while they are open
   - [Events](events.md): mouse, finger, keys and scrolling, and work with one part
   - [The window and the browser](browser.md): size, address, copy, print, place, camera and sound
   - [Without JavaScript of your own](without-javascript.md)
   - [Text editor and QR reader](text-editor.md)
   - [JavaScript libraries](browser-libraries.md): `use browser library`
   - [Data that stays new](live-data.md): `live`
9. [Security](security.md)
10. [Putting a website online](online.md)

When you need more:

1. [HTML](html.md)
2. [Pictures, CSS and JavaScript files](own-files.md)
   - [Pages from text files](markdown.md): `markdown`, for a blog
3. [Uploads](uploads.md), [making pictures smaller](images.md), and [films and sounds](video.md)
   - [Files outside your server](storage.md): `Storage`
4. [Other answers, cookies and limits](server.md)
5. [Groups](groups.md): many pages with the same rule
   - [Before and after each page](before.md): `before`, `after`
6. [Keys, dragging and timers](keys-and-timers.md)
7. [More than one language](languages.md)
8. [On a phone, and without internet](offline.md)
9. [Settings of a website](settings.md)
10. [HTTPS without another program](https.md)
11. [How is my website doing?](live-numbers.md): `/-numbers`
12. [Closing a website for a moment](pause.md): `asaan pause`

Work with others, and in the background:

1. [Jobs](jobs.md), and [events in your program](event-and-on.md): `event`, `on`
2. [Webhooks](webhooks.md)
3. [Sending email](email.md)
   - [PDF files](pdf.md)
   - [Messages for your users](notify.md): `notify`
4. [Cache](cache.md)
   - [Several servers](many-servers.md) for one website, and [Redis](redis.md) for your own values
   - [Follow a request through several servers](traces.md) with OpenTelemetry
5. [Tokens](tokens.md): logins for phone apps
   - [Two-step login](two-step.md): a code from the phone, after the password
6. [Sockets](sockets.md): a chat
7. [Streams](streams.md): a long answer in pieces
8. [Tools for AI assistants](ai-tools.md): `tool`
9. [Answers from an AI](ai.md): `ai.write`, `ai.read` and `ai.choose`
10. [Nothing happens without a yes](actions.md): `action`
11. [Talk with your app](chat.md): `ai.config`, `ai.chat` and `asaan talk`, and [speak with it](voice.md): `voice`, `first` and `mood`
12. [Work with files](ai-system.md): folders and programs for the AI, a plan, and `undo`
13. [Work with steps](tasks.md): `task`, and the list `ai.work`
14. [An AI with a goal](agents.md): `ai.agent`, and [several together](teams.md): `ai.team`
15. [AI for a company](ai-companies.md): a second person, limits, documents, the log and a stop for all
16. [AI for a large company](ai-enterprise.md): other computers, the login of the company, and rules with versions
17. [Tools of other servers](ai-servers.md): a calendar or mail for the AI, with `servers`
18. [Supabase](supabase.md)
19. [Firebase](firebase.md)

## Coming from HTML, CSS and JavaScript

1. [Coming from HTML](from-html.md)
2. [Coming from CSS](from-css.md)
3. [Coming from JavaScript](from-javascript.md)

## Help

- [Error messages and how to fix them](mistakes.md)
- [PHP and JavaScript words, side by side](words.md)

## How the examples look

Most examples are whole programs. Save one as `hello.an`, and run `asaan run hello.an`. The box after it shows the result.

For websites, a box like this shows what you can visit and what comes back:

```text
GET /hello/Ali           the method and the address
200 text/html            the status, and the kind of the answer
<p>Hello Ali</p>         a part of the page, or the whole JSON
```

`POST /add text=Milk` means that a form sent this data. The status 200 is good, 303 leads to another page, 400 and 404 are mistakes of
the visitor, and 500 is a problem in the program.

## Licence

Asaan is free under the MIT licence, and the programs that you make are yours. See [Licence](../../LICENSE-PROGRAMS.md).

## What is not ready

- PostgreSQL and MySQL 8 are built in, but nobody has used them with a real server yet. MariaDB was tried.
- Asaan is made for Windows. [Linux and macOS](../linux.md) are new and early: you build Asaan there yourself, `https` inside Asaan does not
  work there, and some tests still fail.
- [C libraries](c-libraries.md) and [`program.run`](run-programs.md) are new, and most of all on Linux and macOS.
- `https` and HTTP/2 inside Asaan are new. For a real website, a program such as Caddy in front is still the safer choice.
- Nobody outside the project has checked the security. **Do not use Asaan for a real business yet.** See [Security](security.md#do-not-use-it-for-this-yet).
