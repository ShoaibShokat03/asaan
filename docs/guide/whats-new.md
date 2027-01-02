# What is new

## Asaan 0.9.6

One setup gives you the language, the web server, the database, the design and the tools. New in this version:

- The settings of the AI now have the name [`ai.config(...)`](ai.md), so nobody mixes them up with `app.start(...)`. Programs with `ai.start(...)` still work.
- [A signature](forms.md#a-signature-signature) in a form, drawn with a finger, a pen or the mouse: `signature(label: "Sign here", name: "sign")`.
- [Widths of columns](zip-and-excel.md#write-an-excel-file) in an Excel file: `widths: [8, 30]`.
- [`asaan test`](tests.md#only-the-tests-that-are-needed) leaves out the tests that your change cannot affect. `--all` runs all.
- [Every mistake has a code](mistakes.md#codes): `asaan guide A104` explains it.
- [`sound.pause()` and `sound.volume(50)`](browser.md#messages-speaking-and-sound) on a page.
- Repaired, found on a real phone: [`phone.backup()`](phone-saving.md#backup-and-restore) wrote an empty file, and `phone.restore()` did nothing. Build your phone app again to get this. A list in tabs now fills the screen too.

Also new, since 0.9.5:

- **Speak with your app.** People hold a button, speak, and [hear the answer](voice.md).
- **A phone app from a class.** [`records<Book>()`](phone-records.md) makes the list, the details and the form.
- **Ready phone screens.** [Sign in, settings, notices](phone-ready.md) and more, in one line each.
- **Backup on the phone.** People [save their data](phone-saving.md#backup-and-restore) and bring it back.
- **From the code to the phone.** One command, [`asaan phone app.an`](phone-store.md#with-one-command), with a USB cable.
- **Several servers.** [One website on many computers](many-servers.md), with one cache and one pause for all.

Everything else is below, by subject.

## New in 0.9.5

### Large websites and several servers

- [One group in several files](groups.md#one-group-in-several-files): `export group admin "/admin" allow role("admin")`, and `group admin { }` in every file that adds pages.
- [Several servers](many-servers.md): one cache for all of them, `every 1 hour { }` runs on only one, and `asaan pause` closes all. And what happens [when Redis is away](many-servers.md#when-redis-is-away).
- [`app.traces()`](traces.md): follow one request through several servers and their databases, in every service that knows OpenTelemetry.

### Pages and files

- [Components in packages](packages.md#components-for-pages): each package has its own styles, `export style` shares one, and `asaan parts` shows the components of your packages.
- [`notify` in the language of each user](notify.md#in-the-language-of-each-user): `notify(user.id, title: t"Your order is ready")`. For emails and jobs: [`inLanguage(user.id, t"Come soon")`](languages.md#in-the-language-of-another-person).
- [`sendZip("uploads", files, name: "photos.zip")`](zip-and-excel.md#send-many-files-as-one-zip-file): many files or a whole folder as one ZIP file, made while it is sent.
- [Your users sign in with Supabase](supabase.md#your-users-sign-in-with-supabase): `app.tokens(ownerOf)` lets `allow token` take the tickets of another service.
- The right picture size for each screen, now also for [uploads](uploads.md#the-right-size-for-each-screen) (`from: "uploads"`) and [a storage service](storage.md#pictures-in-several-sizes) (`asaan/pictures`), and on Linux and Mac.
- [A text editor and a QR reader](text-editor.md) for your pages: `Editor` from `asaan/editor`, and `QrReader` from `asaan/qr`.

### Phone apps

- [Work on the phone while the app is closed](phone-reminders.md#work-while-the-app-is-closed): `every "1 hour" on phone { }`.
- [New parts for phones](phone-parts.md#days-photos-and-sounds): `cover`, `banner`, `calendar`, `range`, `timeline`, `countdown`, `gallery`, `compare`, `player`, and `list(..., letters: true)`.
- [Backup and restore](phone-saving.md#backup-and-restore) in phone apps: `await phone.backup()` and `await phone.restore()`. [`await phone.listen()`](phone-sensors.md#the-person-speaks) writes what the person says, and [`app.update("https://…/app.json")`](phone-store.md#tell-people-about-a-new-version) tells about a new version.
- [More for phones](phone-sensors.md#speak-undo-and-the-screen): `toast("Deleted", undo: putBack)`, `speak`, a screen that stays on, wide or bright, lines on the icon, texts that other apps share, and a lock.
- [Ready screens for phone apps](phone-ready.md): `SignIn`, `SignUp`, `Settings`, `Notices`, `Welcome` and `About` from `asaan/screens`, `app.login(SignIn(enter))`, and [screens that take a function](phone-ready.md#your-own-ready-screens).
- [`asaan phone app.an`](phone-store.md#with-one-command): from the code to the phone at the USB cable with one command, and `asaan phone check`.
- [`records<Book>()`](phone-records.md): a list, details, a form and delete from a class and its table on the phone. `asaan new shop app` starts an app with it.
- [`live` and `watch` in phone and Windows apps](phone-backend.md#new-rows-come-by-themselves-live): a new row on the server is on every open phone in about a second.
- A `switch` in a phone app can have `onChange`: `switch(label: "News", bind: news, onChange: save)`.
- Repaired: a phone app that calls its own server could not be built.

### The AI speaks

- [`voice: true`](voice.md): hold a button and speak with your AI, and hear the answer. The browser of the person does it, so it costs nothing.
- [`first` and `mood`](voice.md#the-app-speaks-first): the app may say something by itself, when the person allows it, and it answers calmer when somebody is angry. Both are off.

### The language and its speed

- [`import "./orders.an"`](imports.md#pages-in-other-files) for a file that has only pages.
- [`export { Stars } from "./parts/stars.an"`](imports.md#pass-on-names): a file passes on names of other files.
- Functions that only walk through objects, such as a search in a tree, are about a quarter faster.
- Tables of numbers in one list, such as `list[row * width + i]`, are nearly two times faster in long loops.
- `json.parse` reads JSON of more than 16 MB and more than a million values.
- [Very large files, lists and texts](parallel.md#very-large-files-lists-and-texts): Asaan looks first if there is enough memory, and says how much is missing.

## New before 0.9.5

### AI in your program

- [`ai`](ai.md): an AI writes a text, makes an object from a photo or a PDF file, or picks a choice. With a practice AI that needs no key, and a limit for the cost.
- [`openai`, `gemini`, `service` and `local`](ai.md#other-services): choose which AI answers, also a model on your own computer, and a `backup` for when a service is down.
- [`ai.config`](chat.md) and `ai.chat()`: people talk with your app. It uses your tools, shows cards, and asks for a yes. Or in the terminal: `asaan talk shop.an`.
- [`action`](actions.md): nothing is ordered, sent or deleted before the person has said yes, to exactly these values.
- [`task`](tasks.md): work with steps that goes on after a power cut, waits for a yes, and starts at a time, for a new row or for a new file. `ai.work()` shows all of it.
- [`ai.agent`](agents.md): an AI with a goal that finds its own steps, with limits for steps and money, and a yes above a sum.
- [`ai.team`](teams.md): several agents together. A lead gives them work, and you see what each one does and costs.
- [`files: [folder("D:/bills", change: true)]`](ai-system.md): the AI sorts files in the folders that you name. You see the plan first, and `undo 17` brings everything back.
- [`servers: [mcp("Calendar", ...)]`](ai-servers.md): the AI uses tools of other servers. Only those that you name, with a yes before each change, and never a tool that was changed in secret.
- [AI for a company](ai-companies.md): a second person says yes to big sums, limits for companies and departments, answers from your documents, a log that shows every change, and a stop for all.
- [AI for a large company](ai-enterprise.md): the AI works on other computers, `LoginWith` with the login of your company, the log goes to your log system, and `asaan ai rules` shows what the AI was allowed on any day.

### Pages and forms

- [`live orders = try await db.all<Order>()`](live-data.md): every open page shows at once what somebody saved, and only what that visitor may see.
- [Events for every part](events.md): `onHover`, `onMove`, `onSwipe`, `onSeen`, `onReorder`, `onChange` with `wait: 300`, and `shortcut "Ctrl+S" { }` for the whole page.
- [`as: search`](events.md#work-with-one-part-as) gives a part a name: `search.focus()`, `film.play()`, `help.open()`.
- [The window and the browser](browser.md): `window.width`, `window.isOnline`, `address state tab = "all"`, `goBack()`, `onLeavePage { }`, `copy`, `share`, `printPage`, `download`, `notify`, `speak`, `sound.play`, `await phone.place()`, `await camera()` and `await record()`.
- [A `layout` can change too](layout.md#a-menu-a-search-box-or-a-cart): a menu, a search box or a cart with `state`, and it stays on the next page.
- [`offline fn`](offline.md#changes-made-without-internet-offline-fn): a change made without internet is kept in the browser, sent later, and saved only once. When two people changed the same row, the person chooses.
- [`form(order) { }`](forms.md#a-form-for-a-server-fn) sends to a `server fn`: types, rules and messages come from the function. It works without JavaScript too.
- [More for forms](forms.md#rows-that-the-visitor-can-add-rows): `rows` to add and remove, `showWhen`, `step`, drafts, stars, phone, money and codes, pictures before sending, and `form.isValid`.
- [`select` with search](forms.md#choices-with-search-select): objects, groups, several choices, and long lists from the server.
- [More rules](server.md#rules-for-inputs): `length`, `digits`, `letters`, `like "AAA-0000"`, `phone`, `url`, `date`, `time`, `one of`, `step`, `same as`, and [your own with `check`](server.md#a-rule-of-your-own-check).
- [Filters for a shop](data-table.md#filters-above-your-own-cards): `between` for prices and days, how many each choice would find, and your own cards with `show`.
- [Smaller pages](from-javascript.md#what-asaan-sends-to-the-browser): the browser gets only what a page uses. A page with one button needs less than 10 KB of JavaScript.
- [`app.start(ownJavaScript: false)`](without-javascript.md): the program allows no JavaScript of its own. `asaan check --web` shows each place with JavaScript, and the Asaan word for it.
- [`use browser library "./map.js" { }`](browser-libraries.md): a JavaScript library with types. Others use it like a normal part.

### Data and files

- [Tables as models](models.md): `db.users.all()`, `ali.orders()`, `ali.orders.add(total: 500)`, and `db.users.with("orders").all()` for many rows with a few questions.
- [One person in several companies](companies.md#one-person-in-several-companies-member) with `member`, [invitations](companies.md#inviting-people), [the limits of a plan](companies.md#the-limits-of-a-plan), and [an address for each company](companies.md#each-company-at-its-own-address).
- [A bell that changes by itself](notify.md#a-bell-that-changes-by-itself), and [each user chooses](notify.md#each-user-chooses-the-ways) how messages come.
- [`pdf.shrink`](pdf.md#make-a-pdf-file-smaller-pdfshrink) makes a scanned PDF file much smaller, and Asaan reads [GIF pictures](images.md#gif).
- [ZIP files with a password](zip-and-excel.md#a-zip-file-with-a-password): `zip.make("a.zip", files, password: word)`.
- Firestore: [several changes together](firebase.md#several-changes-together-together), and [all documents of a collection](firebase.md#copying-firestore-into-db-each) in parts.

### Notifications on the phone

- [Notifications on the phone](phone-reminders.md#open-the-right-screen) open the right screen, and have buttons, a written answer, a picture, a line for progress, and kinds that a person can switch off.

### The language and its tools

- [`type Percent = int min 0 max 100`](types.md#rules-for-a-type-min-max-and-email): a rule in one place, checked in your code, in forms, in JSON, in the database and in answers of an AI.
- [`first(...)`](async.md#the-first-answer-wins) gives the quickest good answer, and [`within("2 seconds", ...)`](async.md#a-time-limit) is a time limit for any call.
- [Tests with `random` values](tests.md#random-values-random) find the cases that you forgot, and show the smallest one.
- [`use fake clock`](tests.md#without-the-real-clock-files-network-and-email-use-fake), also files, network, email and random: test 31 days in less than a second.
- [`asaan check --fix`](commands.md#simple-mistakes-repair-themselves---fix) repairs simple mistakes, and your editor shows a light bulb.
- [`asaan ai setup`](editor.md#ai-tools): your AI tool knows how to write Asaan. [`asaan guide forms`](commands.md#the-guide-in-the-terminal-guide) is this guide in the terminal, short.
- [`asaan mcp`](editor.md#the-ai-tool-uses-asaan-itself-asaan-mcp): your AI tool checks, tests and looks things up by itself.
- [`asaan map`](commands.md#the-whole-project-in-a-few-lines-map): the whole project in a few lines, and where a function or a field is used.
- [A package may only use what you allow](packages.md#what-a-package-may-use): files, internet, settings, database, programs, email. `asaan allow shop files`.
- [Learn the language](../tutorials/learn-hello-world.md): lessons from hello world to a big project, each with a real example.

### Good to know when you update

- A project with packages goes on working. `asaan check` shows a warning, with the line that [allows](packages.md#what-a-package-may-use) what each package uses.
- AI answers need a key of an AI company, or a model on your own computer. The practice AI for tests needs nothing.

## Everything that is inside

### The language
- Easy to read, and checked before it runs. A mistake shows the place, the reason and [what to write instead](mistakes.md).
- [Types](types.md) that are mostly found by themselves, [`null` that cannot surprise you](null.md), [classes](classes.md), [enums](enums.md), [generics](generics.md) and [one of several types](one-of-several.md).
- [Time and dates](time.md) that are easy to read and write: `time.today`, `start.year`, and `app.zone` for your country.
- [Errors](errors.md) that you cannot forget, and [`async`](async.md) without callbacks.
- [`parallel`](parallel.md) gives heavy work to all cores. [`Big`](numbers.md#numbers-of-any-size-big) has whole numbers of any size.
- A program is one small, fast file. See [the numbers](../speed.md).
- [`int(text)`, `int(text, 0)`](numbers.md#the-short-way-inttext) and the same for `float`, `decimal`, `bool` and [enums](enums.md#a-choice-from-text): a value from text without `catch`.
- [`json(value)` and `json<Product>(text)`](json.md#the-short-way-jsonvalue), `string(value)` and `text.toTime()`.
- [Small functions](ready-functions.md#short-words-for-text): `isEmpty`, `isNumber`, `words`, `average`, `random`, and `round`, `abs`, `min` and `max` without `math`.
- [`bytes`](bytes.md) can be read, changed and built: `data[0]`, `Bytes()`, and numbers with an exact size, such as `data.readUint32(2)`.
- [C libraries](c-libraries.md) without extra C code: `struct`, values that C fills in with `out`, functions that C calls, handles that close by themselves, and `asaan c-header`.

### Websites

- [Pages](pages.md), [forms](forms.md) and [apis](api.md), with [safety](security.md) already switched on.
- [Live screens](live-screens.md): a page changes while it is open, and you write no JavaScript.
- [Design](design.md) with menus, cards, tables and dark mode, ready for phones.
- [`goTo` with values](forms.md#go-to-a-page-with-values-and-say-it-once), [a pager](design.md#next-and-previous-pager), and [installing your website on a phone](offline.md#install-the-website-on-a-phone).
- [`static page`](pages.md#a-page-that-is-made-once-static-page): a page that is made once, and again when its data changes.
- [Logins](logins.md) with roles, [a second step](two-step.md) and [tokens](tokens.md).
- [Sockets](sockets.md) with rooms and users, and `connect(...)` for a page: it connects again by itself, and gets what it missed.
- [`app.spa()`](pages.md#a-single-page-app): a page that was seen opens again at once.
- [Email](email.md), [uploads](uploads.md), [pictures](images.md), [PDF](pdf.md), [jobs](jobs.md) and [several languages](languages.md).
- [Tools for AI assistants](ai-tools.md), and [a page that explains your apis](api.md#a-page-that-explains-your-apis-apidocs).
- [`dataTable`](data-table.md): a table with search, filters, sorting, pages and CSV, made by the database from one line.
- [Your own parts](own-parts.md) can have other parts inside them, take a `style:` and a `class:`, and have an input with a few fixed words.
- [`asaan parts site.an`](own-parts.md#see-all-your-parts-asaan-parts) opens a page with all parts, your own ones too, and the code to copy.
- [Styles](styles.md) reach the pieces of a ready part, know `press`, `focus`, `first` and `dark`, can come from another style, and have more words. Parts can move with `animate` and `appear`.
- [`dropdown`, `tooltip`, `empty`, `dateRange` and `toast`](design.md#small-helpers) for websites.
- [Pictures](own-files.md#fast-pictures) are sent in the size that fits the screen, as WebP when the browser knows it. Programs can [read and write WebP](images.md#webp-the-same-photo-in-a-smaller-file).
- [`markdown`](markdown.md): a blog from a folder of text files, and safe comments with **bold**, lists and links.
- [Login with Google, GitHub, Microsoft and Facebook](outside-logins.md).
- [`before` and `after`](before.md): code that runs around many pages. A [group](groups.md#rules-for-the-whole-group) can have `limit` and `from`, and can be without an address.
- [`asaan pause site.an "Back at 9"`](pause.md): visitors see one page, and you go on looking. `asaan resume` opens the website again, without a restart.

### Database

- SQLite is inside. [MySQL, MariaDB and PostgreSQL](database.md) work with the same code.
- [Find rows without SQL](database.md#find-rows-without-sql). The compiler checks it, and writes the SQL.
- [Rows with their own rows](database.md#rows-with-their-own-rows): an order with its user and its items, in one call.
- [Search, filters and long lists](database.md#search-filters-and-long-lists), [answers that are kept](database.md#keep-an-answer-keep), and [`db.save`, `db.add` and `db.insertAll`](database.md#save-count-and-many-rows).
- [Everything or nothing](database.md#all-or-nothing-dbtransaction) with `db.transaction`, and [several databases](databases.md) in one program.
- [`asaan db`](database-page.md) shows and changes your rows in the browser.
- [`company`](companies.md): rows of one company can never be seen by another. With [`app.companyDatabases()`](companies.md#a-database-for-each-company), each company has its own database.
- [`trash`](trash.md): deleted rows can come back.
- [`history`](history.md): who changed what in a table, and when.
- [`testData { add 50 User }`](test-data.md) and `asaan testdata site.an`: rows to try your website with.
- [`event` and `on`](event-and-on.md): one thing happens, and several jobs follow.

### Files and messages

- [ZIP, Excel and Word files](zip-and-excel.md): `zip.make`, `excel.read<Product>`, `excel.write`, `word.fill`, and `compress` for smaller data.
- [`pdf.read("bill.pdf")`](pdf.md#read-a-pdf-file-pdfread): the text of a PDF file, page by page. `pdf.from(upload.bytes)` for a file of a visitor.
- [`video`](video.md): makes films smaller, and takes a picture or the sound out of them, with the free program FFmpeg.
- [`notify`](notify.md): a message in the page, by email, SMS, WhatsApp and on a phone.
- [`Storage`](storage.md) for files outside your server, also for [large files](storage.md#large-files), [Redis](redis.md), [Supabase](supabase.md) and [Firebase](firebase.md), also with [live changes](supabase.md#live-changes-follow). [`openSocket`](tcp.md#a-websocket-of-another-server) connects to a WebSocket of another server.

### Speed and large websites

- [All cores](parallel.md): `parallel` takes short functions and sends large lists much faster. [`background`](parallel.md#one-job-in-the-background-background) does one heavy job while the program goes on, and [`shared`](parallel.md#one-value-for-all-cores-shared) is a value that all cores can change.
- [Lists of small numbers](lists.md#lists-of-small-numbers), such as `[uint8]`, need up to 8 times less memory. Loops over many `float` numbers work on several at once.
- [`app.memory`](parallel.md#how-much-memory-appmemory) says how much memory a program may use.
- [`asaan profile`](commands.md#what-makes-my-program-slow-profile) shows the slow lines, and [`/-numbers`](live-numbers.md) shows how a live website is doing.
- [Several servers](many-servers.md) for one website: with `SHARED_REDIS` they share live messages, sockets, limits and changes. Your code stays the same.
- `parallel`, `background` and `shared` for phone apps.

### Windows apps

- [Real windows](windows-apps.md) with fields, lists, tables, tabs, menus and timers, and a dark look.
- [Your own icon and name](windows-apps.md#your-own-icon-name-and-version), and a setup for other people.

### Phone apps

- [Phone apps](phone-apps.md): write a `screen`, and see it in a phone on your computer. It has real buttons, lists, charts, tabs and more than 40 other parts.
- [`asaan build apk`](phone-store.md#on-a-real-phone) makes an app for Android phones. `asaan install android` gets the tools with one command. [`asaan build aab`](phone-store.md#in-the-play-store) makes the file for the Play Store.
- Phone apps can use [data on the phone](phone-saving.md#data-on-the-phone), [your server with a login](phone-backend.md#ask-your-server), [the camera and sound](phone-camera.md), [reminders](phone-reminders.md) and [sensors](phone-sensors.md#sensors).
- [A menu at the side](phone-screens.md#a-menu-at-the-side) with `drawer`, for apps with many places.
- [Tutorials](../tutorials/README.md) for websites, Windows apps and phone apps. The ones for phones go from the first screen to a complete business. The guide has ten pages about [phone apps](phone-apps.md).
- A website, its server and the app [in one file](phone-backend.md#a-website-and-an-app-in-one-file).

### Tools

- [`asaan check --web`](commands.md#is-my-website-easy-to-use---web) finds what makes a page slow or hard to use, and [`asaan learn`](commands.md#learn) lets you try code in the browser.
- [An editor](editor.md) that shows mistakes while you type, and a debugger in VS Code.
- [Tests](tests.md), also for [whole pages, forms and logins](tests.md#testing-whole-pages-visit).
- [`asaan dev`](commands.md) shows every change at once, [`asaan routes`](commands.md#all-addresses-routes) shows who may open what, and [`asaan logs`](commands.md#what-went-wrong-logs) what went wrong.
- [Packages](packages.md) from GitHub, and [C libraries](c-libraries.md).
- [Linux and macOS](../linux.md): you build Asaan from the code. Windows apps work on Windows only.
