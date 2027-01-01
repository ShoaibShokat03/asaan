# Asaan for AI tools

Give this page to an AI tool (Claude, ChatGPT, Copilot) before you ask it to write Asaan code.
Asaan is a typed language for websites. Files end in `.an`. Version 0.9.5.

With a terminal: `asaan guide forms` shows one topic, `asaan guide "send email"` searches, `asaan check --fix main.an` repairs simple mistakes, `asaan map main.an` shows the whole project in a few lines, `asaan map main.an Order.total` where a name is used, `asaan mcp` gives all this to AI tools, and `asaan ai setup` writes a short `AGENTS.md`.

## Rules that are different from JavaScript and PHP

- Code runs from top to bottom. No `;`. Use `print(...)`, not `echo` or `console.log`.
- `let` never changes, `var` can. Text only uses `"..."`. Put values in with `"{name}"`; write `\{` for a real bracket.
  Text is never joined with `+`.
- Types: `string`, `int`, `decimal` (money), `float`, `bool`, `[T]`, `{string: T}`, and `T?` when it can be `null`.
- Fixed values: `const taxRate: decimal = 0.17` outside functions, or `export const`. Only plain values, no calls. Inside functions use `let`.
- `match`: for an enum, one line for each choice and no `else`: `match pay { cash => "..."  card(last4) => "..." }`. For numbers and text,
  `else` is required: `match status { 200 => "OK"  400..499 => "..."  500, 503 => "..."  else => "..." }`. Each line of it on its own line, no `case`.
- Number types never mix: use `decimal(n)`, `float(n)`, `int(x)`, `string` text `"{n}"`. `div(a, b)` divides whole numbers.
- Conditions must be `bool`. No brackets are needed: `if a > 1 && b { }`. There is no `===`. `ready ? 1 : 2` works. `x++` is a statement, not a value.
- `for i in 1..3 { }` counts 1, 2, 3. `for x in list { }`, `for i, x in list { }`, `for key, value in map { }`. Also accepted, but not the normal style: `foreach (list as x)`, `for (let i = 0; i < 3; i++)`, `for (const x of list)`, `list.forEach(...)`.
- `do { tries++ } while tries < 3` runs at least once. A name made inside the `{ }` cannot be used in its condition. No `until`.
- Bits, only for `int`: `& | ^ ~ << >>`, `0xFF`, `0b1010`. `a & b == 0` means `(a & b) == 0`. No `|=`, `<<=`, `>>>` or `0o17`. For `bool` use `&&` and `||`.
- Functions: `fn add(a: int, b: int = 1): int { return a + b }`. They cannot see names outside them, except `const`. Name an input with `b: 2`.
- Short functions: `list.map((x) => x * 2)`.
- `map[key]` and `list.get(i)` can be `null`. Use `?? other`, or check `if x != null { }` first.
- Classes: fields are written `name: string` or `var stock: int = 0`, one on each line. Make one with `Product(name: "Book")`, without `new`. Use `this.name`.
- Errors: `fn f(): int fails { ... fail "message" }`. A call needs `try f()` (inside a function that `fails`),
  `f() catch 0`, or `f() catch err { print(err.message)  return }`.
  For more lines: `try { let a = f()  g(a) } catch err { print(err.message) }`. No `try` before the calls inside, no `( )`, no `finally`.
- Own errors: `error OutOfStock { left: int }`, then `fail OutOfStock("Not enough", left: 2)`. In `catch err`:
  `if err is OutOfStock { print(err.left) }`. `is` also works for classes: `if shape is Circle { }`. There is no `is not`: write `!(a is B)`.
- Types in < >: `fn firstOr<T>(items: [T], other: T): T`, `class Page<T> { items: [T] }`, `Page<string>(["a"])`, limit `<T: Shape>`. Only on `fn` and `class`.
- Copies: `user with { age: 31 }`, `[...a, ...b]`, `items[1..3]` (includes 3). Take apart: `let { name, age } = user`. No `{ ...user }`.
- Any number of inputs, only as the last input of a `fn`: `fn sum(...numbers: int): int`. Call it `sum(1, 2)` or `sum(1, ...list)`.
- Several results, 2 to 5: `fn minMax(list: [int]): (int, int) { return (1, 9) }`, then `let (low, high) = minMax(list)`, `_` skips one. Also kept: `let list: [(string, int)] = [("tea", 3)]`, `for (name, price) in list { }`. Not in an `api` or table.
  With errors: `let (a, b) = try f()` or `f() catch (0, 0)`. Not a type for fields, lists, inputs or `api`: make a class.
- `Set([1, 2])` with the type `Set<int>`: `add`, `has`, `length`. `for i in 0..100 step 5 { }`. `1_000_000`. `type UserId = int`. Also `type Percent = int min 0 max 100`, `type Name = string min 2 max 50`, `type Mail = string email`; checked for written values and for forms, JSON and the database; for other values `try Percent.from(n)`; `percent + 1` is an `int` again.
- In a class: `get area: int { return ... }` (read as `box.area`), `static fn make(): Box { }` (called as `Box.make()`).
- Your own functions on ready types, at the top of a file: `fn string.shout(): string { return "{this.upper()}!" }`, `fn [int].total(): int { }`.
  Called as `name.shout()`. From another file: `export fn`, then `import { shout } from "./text.an"`.
- Signs in a class: `fn +(other: Money): Money { }`, also `- * / %`, `==`, `<` and `fn -(): Money`. Never write `!=`, `>`, `<=`, `>=` or `+=`: they
  follow. Write `price * 2`, not `2 * price`.
- In an enum: functions after the choices, `Size.all`, and in `match` a condition: `card(name) if name != "" => ...`, with a line for the rest.
- One of several types: `let id: int | string = 5`, also `int | string | null`. Take it out with `if id is int { }`, or `match id { int => id + 1  string => id.length }`
  with a line for each type and no `else`. Members: numbers, `bool`, `string`, enums, classes, one list. Not for a column of a table.
- Values one by one: `fn count(to: int): each int { var i = 1  while i <= to { yield i  i += 1 } }`, only used as `for n in count(5) { }` or `count(100).take(5)`.
  With errors: `each int fails` and `for n in try count(5) { }`. It is not a value or a list, and there is no `next()`.
- JSON without a class: `let data = try json.read(text)`, then `data["user"]["name"].text ?? ""`. Words after the program: `program.args`.
- Time. Read a part without brackets: `time.now`, `time.today`, `time.tomorrow`, `time.yesterday`, `time.year` (of now), `start.year month day hour minute second dayName shortDay monthName shortMonth date clock weekday dayOfYear weekOfYear daysInMonth quarter`.
  Set a part with a number, and save the result: `start = start.day(1).hour(9)`, `start.date(2026, 12, 31)`, `start.clock(9, 30)`. Make: `time.of(2026, 1, 31, hour: 9)`, `try time.parse("31/12/2026", "dd/MM/yyyy")`.
  `addDays(7)` (Seconds to Years, also Weeks), `start.daysUntil(end)` (also months, years), `startOfWeek`, `endOfMonth`, `isToday`, `isPast`, `isWeekend`, `isSameDay(other)`, `ago` ("5 minutes ago"), `format("dd MMM yyyy, HH:mm")`.
  The clock is UTC, on a phone the clock of the phone. Choose once at the top: `app.zone("+05:00")`.
- Waiting together: `let (a, b) = try await all(f(), g())`. Also `try await first(f(), g())` (first good answer, same type, only for reading) and `try await within("2 seconds", f())` (fixed text; milliseconds, seconds, minutes, hours). Inside write only the calls, without `await` or `try`.
- All cores, for heavy calculating: `let results = await parallel(items, work)`. `work` is a `fn` with one input. Also a short function: `parallel(items, (n) => n * 2)`; one heavy job next to the program: `let job = background(() => work())`, then `await job` (`try await` when it can fail), `job.isDone`, `job.stop()`; and one value that all cores may change: `let total = shared(0)`, `total.change((n) => n + 1)`, `total.value`. The work gets copies, so it cannot change an object or a `var` around it. For waiting work, use `all`.
- `int(text)`, `float(text)`, `decimal(text)`, `bool(text)`, `Color(text)` for an enum: a wrong text stops the program, and `catch` does not see it. For text from a person give a second value: `int(text, 0)`, `Color(text, Color.red)`. Also `string(value)`, `json(value)`, `json<T>(text)`, `json<[T]>(text, [])`, `text.toTime()` (`time?`), `isEmpty()` of text, list, map and set, `text.isNumber()`, `.first()`, `.last()`, `.words()`, `list.average()` and `list.random()` (`null` when empty), `round(x, 2)`, `abs(x)`, `min(a, b)`, `max(a, b)`.
- Whole numbers of any size: `import { Big } from "asaan/big"`, `Big.of(5)`, `try Big.parse(text)`, `+ - * / %`, `.power(n)`, `.text()`.
- TCP and UDP: `import { connect, listen, openUdp, Connection } from "asaan/net"`, `try await c.write(text)`, `try await c.readLine()`, `try await server.serve(talk)`.
- Another program (server only): `let result = try await program.run("git", ["log", "-1"], folder: "site", timeoutMs: 10000)`, then `result.code`,
  `result.text`, `result.errors` (type `ProgramResult`). The name is text in the code, the words are a list, never one command line. No `.bat` or `.cmd`. A code
  that is not 0 is no error. Refuse a word of a visitor that starts with `-`.
- C libraries (server only, only when the user asks for one): `unsafe library "./lib/shapes.dll" { handle Shape  fn area(width: int32, height: int32): int32 }`,
  each `fn` and `handle` on its own line, then `unsafe area(3, 4)`. Types: `int8` to `int64`, `uint8` to `uint64`, `float32`, `float64`, `bool`, `string`, `string?`,
  `bytes` and a `handle`. No pointers and no `unsafe { }`. Export a normal function around it, and keep a handle in a `private` field.
  Also: `string16` (UTF-16 text of Windows), `[float32]` (an array of numbers), `struct Point { x: int32 }` (used as a class with `var` fields; a field left out is 0),
  `in p: Point` (`const Point *`), `out p: Point` (C fills it in; it is not an input of the call, but comes back: `let (ok, p) = unsafe GetCursorPos()`), `var data: bytes` (C changes your `var`),
  sizes for `out`, fields and results: `string(32)`, `bytes(length)`, `[float32](16)`, a function that C calls: `each: fn(window: Window, extra: int64): bool`, and `handle Shape closed by shape_close`.
  `asaan c-header shapes.h` writes these lines from a header file.
- Raw data: type `bytes`, `try await file.readBytes(path)`, `try await file.writeBytes(path, data)`, `data.length`, `"text".toBytes()`,
  `try data.toText()`. Not in JSON, the database or the browser.
- Bytes work like a list of 0 to 255: `var d = Bytes()`, `Bytes(100)`, `Bytes([1, 2])`, `d[0]`, `d[0] = 5`, `d[0..3]`, `for b in d { }`, `d.slice(0, 4)`, `d.indexOf(part)`, `d.startsWith(part)`, `d.toHex()`, `d.toList()`, `d.addBytes(part)`, `d.addText("x")`.
  Exact sizes: `readX(position)`, `addX(value)` and `setX(position, value)`, where X is Int8, Uint8, Int16, Uint16, Int32, Uint32, Int64, Uint64, Float32 or Float64. Small part first; `big: true` for the other order (not for 8 bits). What does not fit stops the program.
- Files: `try await file.read(path)`, `file.write(path, text)`, `file.append`, `file.list(path)`, `file.remove`, `file.makeFolder`;
  `await file.exists(path)` without `try`. JSON: `json.text(value)`, `try json.parse<T>(text)`. Settings: `env("NAME")` gives `string?`.
- HTTPS is only settings, no code: `HTTPS_CERT` and `HTTPS_KEY` (PEM files) in `.env`, `HTTP_PORT=80` sends people from http. Try it with `asaan dev --https site.an`.
- Messages to users (`asaan/notify`): `notify(user.id, title:, text:, link:, email:, sms:, whatsapp:, phone:)`; SMS and WhatsApp need settings in `.env`, see docs/guide/notify.md. Put a `limit` on an `api` that sends SMS.
- Changes in Supabase: `every 5 seconds { try await Rows<Product>(supa, "products").follow(async (change) => sendTo("products", "new")) }`. A WebSocket of another server: `openSocket("wss://...")` of `asaan/net`.
- `asaan parts site.an` shows the person all own and ready parts of a page with their code. Do not write an own page for that.
- To look at the saved rows and change them, the person types `asaan db site.an`: it opens the tables in their browser. Do not write an own page only for that.
- More files: `export fn ...` in one file, `import { total } from "./shop.an"` at the top of the other. The path starts with `./` or `../`. The ending `.an` may be left out: `"./shop"`.
  Another name: `import { total as shopTotal }`, not for a `table`.
  Pass on names of another file: `export { Star, Badge as Tag } from "./parts/star.an"`, at the top. This file can use them too.
  Only the main file has code outside functions.
- Packages: `asaan add github.com/user/shop`, then `import { total } from "shop"` (no `./`, no `.an`). `asaan.json` lists them, `asaan install`
  gets them again. Never edit the folder `packages`, and never write a `sha256` yourself. A package has no `page`, `api`, `job` or `table`.
  npm packages do not work. "The package `shop` uses files, but ..." means that the user has not allowed it: tell the user why it is needed, and let
  the user run `asaan allow shop files`. Never write `"may"` yourself.
- Background work: `job sendWelcome(email: string) retry 3 { }`, started with `sendWelcome.add(email)` without `await` or `try`.
  By itself: `job cleanUp() every "1 day" { }`. Never call a job directly, except in a `test`.
- Events: `event OrderPaid(id: int)`, any number of `on OrderPaid { try sendBill(id) }` (each is a job, `retry 3` is possible; the inputs have the names of the event), and `OrderPaid(7)` without `try`.
  `on OrderPaid now { }` runs before the next line, and is the only kind without a website. An event may not start itself again. Other files: `export event`, and import its name.
- Messages from other systems: `webhook "/pay" (event: Payment) secret env("PAY_SECRET") { markPaid.add(event.orderId) }`, with `from stripe`
  or `from github` before `secret`. No `allow`, no `fails`, no result. Never check a signature yourself.
- Read the keyboard, only in a terminal program: `let name = input("Your name? ")`; a number: `int.parse(input("Age? ")) catch 0`. In a `page`, `input(label: "Email", name: "email")` is a text box of a form. There is no `ask`.
- `defer print("done")` runs when the function ends, also after an error. A `fn` can be inside a `fn`. A function with code in an `interface` is ready for every class that has it.
- PDF: `let doc = Pdf("Bill")`, `doc.heading(text)`, `doc.text(text, bold: true, align: "right")`, `doc.table(["Name"], [["Pen"]])`, `try await doc.save("a.pdf")`; in an `api`: `try sendPdf(doc, name: "a.pdf")`. Urdu, Arabic and most other letters just work; own font for the text after it: `try await doc.font("fonts/My.ttf")` (only `.ttf`). Not Hindi.
- Read PDF: `let pages = try await pdf.read("bill.pdf")` or `pdf.from(upload.bytes, max: "20 mb")` gives `[string]`, one text for each page: lines with `\n`, table cells with `\t`. No passwords, no text in scanned pictures. Make one with `Pdf("Title")`.
- Smaller PDF: `try await pdf.shrink("scan.pdf", to: "small.pdf", maxSide: 1600, quality: 70)`: big pictures inside get fewer dots, text and links stay.
- Tickets of another service, such as Supabase, in `allow token`: `app.tokens(ownerOf)` with `async fn ownerOf(ticket: string): User? fails`.
- Picture sizes: `image("/photos/{file}", label: "", from: "uploads")` when an `api` answers with `sendFile("uploads", file)`; in a storage, `Pictures(files())` of `asaan/pictures` with `save`, `link`, `links`, `remove`, and `image(..., sizes: photos().links(name))`.
- In an `api`: `try sendZip("uploads", files, name: "photos.zip")` sends many files as one ZIP file while it is made.
- `asaan test shop.an` leaves out tests that passed and that no change can affect. `--all` runs all: use it before you say that the work is done.
- Excel widths: `excel.write("a.xlsx", orders, widths: [8, 0, 40])`, 0 is automatic. A signature in a form: `signature(label: "Sign here", name: "sign")`, which sends a PNG as a `data:` text, or the written name. Sound on a page: `sound.play("/a.mp3")`, `sound.pause()`, `sound.play()`, `sound.volume(50)`, `sound.stop()`. `asaan guide A104` explains the code of a mistake.
- ZIP, Excel, Word: `text.compress()` and `try data.expand(max: "50 mb")`; `try await zip.make("a.zip", ["folder", "b.txt"])`, `zip.list(path)`, `zip.read(path, name)` (bytes), `zip.open(path, to: "folder", max: "500 mb", maxFiles: 10000)`, and `password: word` as the last input of make, read and open (AES-256); `try await excel.read<Product>("a.xlsx", sheet: "Prices")` (first row = names of the fields), `excel.from<Product>(upload.bytes)`, `excel.rows(path)`, `excel.sheets(path)`, `excel.write("a.xlsx", products)` or with sheets `excel.write("a.xlsx", orders: orders, products: products)`, `try excel.toBytes(products)` without `await`; `word.read(path)`, `word.fill("letter.docx", {"name": "Ali"}, to: "ali.docx")` fills `{name}`. In an `api`: `sendBytes(data, name: "a.xlsx")`. Only `.xlsx` and `.docx`, and those not with a password.
- Pictures: `let p = try await image.read("a.jpg")` or `image.from(bytes)`, `p.fit(800, 600)`, `p.crop(200, 200)`, `try await p.save("b.jpg", quality: 80)`. Files: jpg, png, webp (`quality: 100` keeps every dot). gif only to read, its first picture.
- AI answers: `try await ai.write("Thank {name}", most: 50 words)`, `try await ai.read<Bill>(photo)` (string, bytes or Picture; class, list or enum; use `T?` for what can be missing), `try await ai.choose<Mood>(message)`. Top of the main file: `ai.config(model: claude("claude-opus-5-6"), limit: "1 dollar per day")`, key `ANTHROPIC_API_KEY` in `.env`. Several models: `ai.models(smart: claude("claude-opus-5-6"), quick: claude("claude-haiku-5-5"), limit: "3 dollars per day")`, then `use: quick`. Other services: `openai("gpt-5", price: "1.25 in, 10 out")` (key `OPENAI_API_KEY`), `gemini("gemini-2.5-flash", price: "0.30 in, 2.50 out")` (`GEMINI_API_KEY`), `service("name", address: "https://ai.example.com/v1", key: env("OTHER_KEY"), price: "1 in, 2 out")`; `price` is needed: dollars for a million tokens. On the own computer, free and without a key: `local("llama3.2")`. In `ai.models`, the model named `backup` answers when a service is down; `local` never falls back to a service. Without a model and in `asaan test` a practice AI answers; teach it with `ai.practice("word in the question", "answer")`.
- `action order "Orders a tea" (id: int) fails allow user { let tea = ...; ask "Order {tea.name}?"; try await db.insert... }` (each on its own line): only `let` and `if` before `ask`. Address `/actions/order`: first 428 with `ask` and `yes`, then the same values with the header `Asaan-Yes`. In tests: `visit(..., yes: ticket)`. `without asking` after `allow` for harmless ones.
- Talk with the app, in the main file: `ai.config(model: claude("claude-opus-5-6"), rules: "You help customers.", limit: "2 dollars per day", userLimit: "20 cents per day")`, then `page "/" () allow public { ai.chat() }`. Also `use: [findTeas, order]` (without it all tools, `use: []` for none), and `allow: role("admin")`; without `allow` it is for those who can open the page with `ai.chat`. Several helpers: `ai.config("Shop", use: [findTeas])` each with a name and `use`, `model: quick` from `ai.models`, then `ai.chat("Shop")`. A tool can show cards: `tool findTeas "..." (word: string): [Tea] fails allow public show TeaCard { }` with `view TeaCard(tea: Tea) { }` without `state`. In the terminal: `asaan talk shop.an --as 1`. Address in tests: `/ai/chat`, or `/ai/shop`. Teach the practice AI a call: `ai.practice("two mint", "order \{\"id\": 1, \"count\": 2}")`. There is no `ai app`, `ai models { }` or `chat("...")`.
- Files for the AI, in `ai.config`: `files: [folder("D:/bills", change: true), folder("D:/archive")], programs: ["git"], computer: true`. Never with `allow: public`. The person sees the plan and says yes; `undo 17` takes it back. Shells, `python` and `node` need `anything("python", why: "the reason")`. With these, a `tool` cannot change the database, so write an `action`.
- Tools of other MCP servers, in `ai.config`: `servers: [mcp("Calendar", address: "https://calendar.example.com/mcp", key: env("CALENDAR_KEY"), read: ["list_events"], only: ["add_event"])]`. `read` runs without a question, `only` asks the person each time and never goes with `allow: public`. `page "/servers" () allow role("admin") { ai.servers() }` shows changed tools and allows them. Not in `ai.agent`.
- Speak with it, in `ai.config`: `voice: true` or `voice: { language: "ur", speed: 1.1, style: "calm", speak: true, onlyHere: true }` (style: friendly, calm, happy, serious; no gender, age or wake word). The browser listens and speaks; a yes to an action is still a click. `first: news` with `async fn news(user: User?): string? fails` in the same file (or without `user`): the app speaks first, only when the person has switched it on, at most 3 times a day. `mood: true`: calmer answers when somebody is angry. All three are off without these words.
- Work with steps: `task monthReport "Makes the monthly report" (month: int) retry 3 allow role("admin") { step "Collect" { let total = ... } step "Send" { ask "Send Rs {total}?"; try await email.send(...) } }` (each `step` and statement on its own line). Only `step` in the `{ }`. A `let` of a step can be used in later steps, a `var` or `bytes` cannot. No `return` in a step, no result type. Start: `let work = try await monthReport.start(3)`. Options before the `{`: `every "1 day"`, `when row Order` with the input `(id: int)`, `when file "D:/bills/new"` with `(path: string)`, `as "robot@shop.com"` (needed for these three in a program with logins), `tell tellBoss` with `async fn tellBoss(work: Work) fails`. `page "/work" () allow role("admin") { ai.work() }` shows the list with Yes and No. In tests: `try await work.yes()`.
- An AI with a goal, in the main file: `ai.agent("Buyer", goal: "Keep the stock above 20", use: [findStock, buy], steps: 10, limit: "1 dollar per day", allow: role("admin"))`. `use`, `steps`, `limit` and `allow` are needed. Also `rules`, `every: "1 day"`, `when: row(Order)`, `when: file("D:/bills/new")`, `as: "robot@shop.com"`, `tell: tellBoss`, `model: smart`, `askAbove: 5000` (then the action says its sum: `ask "Buy it for {total}?" amount total`). Start: `try await ai.run("Buyer")`. Its tools can only read, and all changes are an `action`.
- Several agents together: `ai.team("Office", goal: "Write the news", members: ["Finder", "Writer"], steps: 10, limit: "2 dollars per day", allow: role("admin"))`. The members are names of `ai.agent`, not of teams. Also all other settings of `ai.agent`, and `together: false` for one after the other. `ai.run("Office")` starts it, `ai.work(work.id)` shows it. One agent is the normal way.
- AI for a company: `action pay "Pays" (id: int) allow user approve by role("boss") above 50000 { ...; ask "Pay {sum}?" amount sum; ... }`: above the sum somebody else with that role must say yes too, in `ai.work()`; also for a `task`; in tests `try await work.yes(by: boss.id)`. In `ai.config` or `ai.models`: `companyLimit: "20 dollars per day"` (needs `companyId: company` in `User`), `departmentLimit: "5 dollars per day"` (needs `department: string`). In `ai.config` and `ai.agent`: `knows: [folder("handbook"), folder("salaries", allow: role("boss"))]` lets the AI search .md, .txt, .pdf and .docx. `try await ai.stop("reason")`, `ai.go()`, `ai.stopped()`; `asaan ai stop site.an "reason"`, `asaan ai go site.an`, `asaan ai log site.an`.
- AI for a large company: `ai.config("Office", computers: true, use: [], allow: role("admin"))` with `ai.computers("Office")` on a page, and on each other computer a program with only `ai.computer("Shop PC", server: "https://office.example.com", files: [folder("C:/export", change: true)], programs: ["git"], computer: true)`. `ai.log(to: "https://logs.example.com/in", key: env("LOG_KEY"), keep: "2 years", talks: "90 days")`. Login of a company: `LoginWith("https://login.microsoftonline.com/ID/v2.0", id: ..., secret: ..., back: "/login/office/done", company: ["shop.com"])`, then `person.isIn("Finance")`. `asaan ai export site.an log.csv`, `asaan ai rules site.an 2027-05-03`.
- Films (needs FFmpeg on the computer): `try await video.convert("a.mov", to: "a.mp4", height: 720, onProgress: (percent) => print(percent))` (.mp4, .webm), `video.picture("a.mp4", second: 3)` gives a `Picture`, `video.sound("a.mp4", to: "a.mp3")`, `video.read(path)` gives `width`, `height`, `seconds`, `hasSound`. In a website do it in a `job`.
- Two-step login: `auth.newCode()`, `raw(auth.codeImage(secret, name: user.email))`, `try await auth.checkCode(code, user.codeSecret, login: user.email)`.
- Tests: `test "name" { expect(a == b) }`.
- `test "name" (orders: random [Order]) { }` runs 100 times with random values that follow the rules of their types, and shows the smallest failing values; `asaan test shop.an --again 48213` repeats them. `use fake clock, fake files, fake network, fake email, fake random` inside a test: `clock.forward("31 days")`, `clock.set(time)`, `network.answer(url, text, status: 200, after: "3 seconds")`, `network.stop(url)`, `network.asked(url)`, `email.sent(address)`, `email.last()`. All of this only works in a `test`.

## Websites

```js
class Task {
  id: int
  title: string
}
table tasks of Task {
  id: auto
  title: max 100
}

page "/" () allow public {
  heading("Tasks")
  let tasks = try await db.all<Task>(sql"select * from tasks order by id")
  for task in tasks { text(task.title) }
  raw(html"""<form method="post" action="/add"><input name="title"><button>Add</button></form>""")
}

api POST "/add" (title: string) fails allow public {
  try await db.insert<Task>(title: title)
  goTo("/")
}
```

- Every `page` and `api` needs `allow public`, `allow user` or `allow role("admin")`. With the last two, `user` is the signed-in `User`.
- Logins: a class `User` with a table and `secret passwordHash: string`, then `auth.hash`, `auth.check`, `auth.signIn`, `auth.signOut`.
- Apps and programs: `return try await auth.token(email, password, days: 30)`, then `api GET "/me" (): User allow token { return user }`.
- `static page "/prices" () allow public { }` is made once and kept until a table that it read changes. With the time in it: `allow public every "10 minutes"`. `remake("/prices")` makes it again. Nothing of one visitor in it: no `user`, cookies or forms.
- One rule for many: `group "/admin" allow role("admin") { page "/orders" () { } }`. No `allow` inside.
- `group "/api" allow user limit 100 per minute from "https://shop.example.com" { }`, and a group for rules only: `group allow role("admin") { }`. An inner group may only be stricter.
- One group in several files: `export group admin "/admin" allow role("admin")` in one file, then `import { admin } from "./admin.an"` and `group admin { page "/orders" () { } }` in the others. A file with only pages: `import "./orders.an"` in the main file.
- Middleware: `before "/admin/*" (request) { if request.header("X-Key") == null { goTo("/") } }`, `before (request) { }` for all, `after (request) { log.info("Done", status: request.status()) }`. In a group without an address. It stops the visit with `goTo`, `fail PublicError(...)`, `status(403)` or `sendText(...)`, else the page opens. `request.give("shop", "12")`, and in the page `request.given("shop")`. `allow` is still needed.
- WebSocket: `socket "/chat" (message: string) allow user { open { send("Hi") } message { sendAll(message) } close { } }`.
- Rooms: more inputs come once, from the address: `socket "/chat" (message: string, room: string) allow user { open { join(room) } message { sendTo(room, message) } }`. Also `leave`, `sendToOthers(room, x)`, `sendToUser(id, x)`, `online(room): [int]`, `onlineCount(room)`, `isOnline(id)`, `closeUser(id)`, `reconnected()`. Outside a socket, with more than one: `socket: "/chat"`.
- In a page: `let chat = connect("/chat", room: "sales", onMessage: (text) => all.add(text))`, then `chat.send("Hi")`, `chat.isConnected`, `chat.close()`. It connects again by itself. Objects: `onMessage: (p: Price) => ...`.
- A tool for AI assistants, at `/mcp`: `tool findNotes "Finds notes by a word" (word: string max 50): [Note] allow token { }`.
- An answer in parts: `api GET "/numbers" (): stream allow public { await send("1") }`.
- `try await email.send(to: a, subject: b, text: c)`, `try await http.put(url, value)`, `try await http.delete(url)`,
  `try await cache.get("top", minutes: 10, () => loadTop())`.
- Ready libraries: `import { LoginWith } from "asaan/login"` (Google, GitHub, Microsoft, Facebook), `{ Storage } from "asaan/storage"` (S3; large files from and to the disk: `files.saveFile(name, path)`, `files.readFile(name, to: path)`), `{ Redis } from "asaan/redis"`, `{ Supabase, Rows } from "asaan/supabase"`, `{ Firebase, Collection } from "asaan/firebase"`, `{ notify, messagesFor, Bell } from "asaan/notify"`. Read the page of each in `docs/guide` first.
- Messages: `live count = try await newMessages(user.id)` is a bell that changes by itself; `try await chooseWays(user.id, email: true, sms: false)` and `messageWays(user.id)` for what each user wants.
- Firestore: `try await fire.together([try notes.saving(id, note), try carts.removing(id)])` saves all or none (at most 500); `try await notes.each(work)` goes over a whole collection in parts.
- Several servers for one website: the same `DATABASE_URL` (PostgreSQL or MySQL), `SECRET_KEY` and `SHARED_REDIS=redis://host:6379` in `.env` of each. No code changes: `cache.get`, `every`, `asaan pause`, limits and live messages then count for all servers together, see `docs/guide/many-servers.md`.
- Which server is slow: `app.traces()` in the main file, and `OTEL_EXPORTER_OTLP_ENDPOINT` and `OTEL_EXPORTER_OTLP_HEADERS` in `.env`. It takes no values.
- Page parts: `title`, `heading`, `text`, `link("Text", to: "/path")`, `raw(html"...")`.
- In `<head>`: `description(text)`, `canonical(path)`, `shareImage(path)`, `jsonLd(object)`, `meta("og:type", "article")`,
  `headLink("alternate", to: "/ur", language: "ur")`. No `<head>`, no `http-equiv`.
- Settings, once, outside pages: `app.start(port: 3000, spa: true, name: "Shop", cores: "all", maxConnections: 5000, dbConnections: 8, apiDocs: "/docs", install: "icon.png")`. `.env` comes first.
- Go to a page with values: `goTo("/shop", tag: ["red"], page: 2, flash: "Saved")`. `flash` is shown once. An object: `page "/thanks" (flash order: Order?) ...`.
- Next and previous: `pager(page: page, size: 20, count: count)` under a list with the same `page:` and `size:`.
- `dataTable<Product>((p) => p.stock > 0, columns: ["name", "price", "change"], titles: { price: "Price in rupees" }, cells: { change: (p) => link("Change", to: "/edit/{p.id}") }, search: ["name"], filter: ["brand"], sortable: ["name"], hideable: ["price"], sort: "-price", size: 20, choose: { "Delete": "/products/delete" }, csv: true, empty: "No products yet")`
- Filters for a shop: `dataTable<Product>(search: ["name"], filter: ["brand", "inStock"], between: ["price", "createdAt"], sortable: ["price"], show: (p) => card { heading(p.name) })`. `between` is for numbers and `time`. With `show`, `columns` is not needed.
  directly in a `page` without `state` or events. Only `columns` is needed. `choose` posts the ids to an `api POST` with one `[int]` input. `owner` and `company` rows stay apart; `anyUser: true` and `anyCompany: true` go around it. A second table on the page needs `name: "orders"`. No `await` in a cell.
- Test a page: `let page = try await visit("/save", send: { "name": "Tea" }, user: sara)`, then `page.status`, `page.text`, `page.html`, `page.path`. Also `json:`, `token:`, `method:`.
- `asaan routes site.an`: all addresses and who may use them. `asaan logs site.an`: errors and slow pages.
- `asaan pause site.an "Back at 9"` shows visitors one page with status 503, and jobs wait. `asaan resume site.an` opens it again. Own page: `page 503 (message: string) allow public { }`.
- Trash: a line `trash: "30 days"` in a table. Then `db.delete<Product>(id)` can be undone: `try await db.restore<Product>(id)` (1, or 0 when it is not there), `try await db.trash<Product>()` is a list, `try await db.deleteForever<Product>(id)` for a user who wants their data gone.
- History: a line `history: true` (or `history: "365 days"`) in a table. `for c in try await db.history<Product>(id) { }`: `c.time`, `c.what` (added, changed, deleted, restored), `c.field`, `c.old` and `c.new` (`string?`), `c.userId` (`int?`), `c.place`. Change such a table with `db.update`, never with `db.run(sql"...")`.
- Test data: `testData { add 50 User` + new line + `add 200 Product (price: decimal(random.int(1, 500))) }` once in the main file, then `asaan testdata site.an`. Asaan makes up the fields that are not given. Add the rows that others point to first. In a test: `try await testData()`.
- Markdown: `let post = try await markdown.read("posts/{name}.md")` gives 404 for a wrong name. `post.title`, `post.date` (time or null), `post.values["author"]`, `post.name`, `raw(post.html)`. `try await markdown.all("posts")`: newest first. Text of a visitor, always safe: `raw(markdown.toHtml(comment))`. In a `static page` it needs `every "10 minutes"`.
- Optional names: `page.head { page.title("A") page.meta.author("B") }` (one a line) and `page.body { }`.
- Tags as functions: `div({class: "a"}, p("Hi"), ul(names.map((n) => li(n))))` gives `html`, and is shown on its own line of a page.
- Without inputs: `request.get("q")`, `request.post("email")`, `request.all("tags")` (text or null), `try request.file("photo", only: ".jpg .png", maxMb: 5)`, `try request.files("docs")`.
- `try await photo.save("uploads", replaces: old, type: "jpg", maxWidth: 1200, quality: 80)`; `name: "7.jpg"` writes over; `compress: true` makes `.gz`.
- `server.port()`, `server.visits()`, `visitor.isAiAgent()`, `db.kind()`, `try await db.version()`. Database `err.kind`: `duplicate`, `reference`, `missing`, `refused`, `busy`, `noConnection`.
- Many values with one name (checkboxes, `<select multiple>`, `?tag=a&tag=b`): a list input, `tags: [string] max 5`. Nothing sent is `[]`.
  The ready part: `checkboxes(label: "Extras", name: "extras", options: ["Milk", "Sugar"])`. After a mistake: `sentAll("extras")`.
- Inputs come from `{name}` in the path, then from `?name=` (page, `api GET`) or from the form or JSON (other methods).
- A second database, at the top of a file: `let oldShop = Database("mysql", host: env("OLD_HOST"), user: ..., password: ..., name: ...)`. It has the same calls as `db`. `Database` is a type, and `db` is a value of it. A table that exists there: `table orders of Order in oldShop { id: auto }`. `let s = await db.status()` never fails: `s.isConnected`, `s.error`, `s.version`.
- Database: `db.all<T>`, `db.one<T>` (gives `T?`), `db.run`, `db.insert<T>(field: value)`. Always `try await`.
- Easier: `db.tasks.all(...)`, `db.tasks.one(id)`, `db.tasks.insert(...)` with the name of the table. From one row: `ali.orders((o) => o.total > 100)`, `ali.orders.count()`, `ali.orders.add(total: 5)`, `order.user()` (gives `User?`), all with `try await`; they come from `userId: references users`. For many rows never ask in a loop: `db.users.with("orders", "orders.orderItems").all()`, then `u.orders` without `( )`.
- Conditions in normal code: `db.all<Task>((t) => !t.done && t.title.contains(word), sort: "-id", take: 20)`. Also for `one`, `exists`, `count`, `sum`, `average`, `min`, `max`, `update` and `delete`. Use `sql"..."` only for groups and calculations.
- Rows of other tables: `class OrderView extends Order { user: User  items: [ItemView]  itemsCount: int }` (one field on each line), then `db.all<OrderView>((o) => o.user.city == "Lahore")`. Also `search: "word", in: ["title"]`, `filter: { ... }`, `after: id`, `keep: 10` (minutes).
- `db.save<T>(by: "code", ...)` inserts or changes, `db.add<T>(id, stock: -1)` counts safely, `db.insertAll(list)` saves many.
- Rows of one person: `userId: owner` in the table. Rows of one company: `companyId: company`, with a class `Company` with a table, and `companyId: company` in the table of `User`. Inside `allow user`, the database adds the condition and fills in the field. SQL of your own needs `user_id = {user.id}` or `company_id = {user.companyId}`. To see all: `anyUser: true`, `anyCompany: true`. `app.companyDatabases()` in the main file gives each company its own database; then one SQL command is about one company only.
- One person in several companies: `class Member { id: int, userId: int, companyId: int, role: string = "user" }` with `table members of Member { id: auto, userId: member, companyId: company, unique(userId, companyId) }`, and `companyId: int = 0` in `User`. Then `allow member`, `allow member("admin")` (the role in the chosen company; `allow role` is for the owner of the website), `auth.companies()`, `auth.member()`, `auth.switchCompany(id)`, `auth.invite(email, role: "user")` gives a code, `auth.join(code)`. Limit of a plan: `companyId: company limit maxInvoices` with `maxInvoices: int` in `Company`. `app.companyAddress("myapp.com")` with a unique `address` in `Company`: `auth.companyOfAddress()` gives the `Company?` of ali.myapp.com.
- Changes that belong together go into `try await db.transaction { ... }`.
- Never put quotes around a value in `sql"..."`: write `where name = {name}`.
- A field `createdAt` is the column `created_at`.
- `fail PublicError("...")` shows the message to the visitor. `fail "..."` stays private.

## Pages that react

```js
page "/" () allow public {
  state count = 0
  state word = ""
  timer 1000 { count += 1 }
  text("{count}")
  button("Start again", onClick: () => count = 0)
  input("Search", bind: word, onKey: (key) => { if key == "Enter" { count = 0 } })
}
```

- More for `form(save)`: rows to add and remove are `rows("items") { input(label: "Name", name: "name") }` with `items: [Item] min 1` and a class `Item`; fields shown sometimes are `showWhen("kind", is: "company") { }` (their inputs are `string?`); a long form is `step("You") { }` and `step("Your work") { }`; `form(save, draft: true, askToLeave: true)`; `rating(...)`, `stepper(...)`, `tags(...)`, `input(..., type: "phone", country: "PK")`, `type: "money"`, `type: "code"`. Do not write JavaScript for these.
- The best form: `form(order) { input(label: "Email", name: "email") button("Order") }` with `server fn order(email: string email, count: int min 1) fails allow public { ... goTo("/thanks") }`. Do not write `type`, `required`, `min` or enum `options`: they come from the function. Every input of the function needs a field with the same `name`. A mistake at a field: `fail PublicError("Taken", field: "email")`. Own words: `message:` at the field, `done: "Saved"` at the form. Works without JavaScript.
- Rules after a type: `min 2 max 50`, `length 6`, `step 5`, `email`, `url`, `phone`, `letters`, `digits`, `like "AAA-0000"`, `date from "today"`, `time until "17:30"`, `one of ["a", "b"]`, `again: string same as password`, `check goodPlate` with `fn goodPlate(plate: string): string? { return bad ? "Why" : null }`.
- `select(label:, name:, options: products, text: (p) => p.name, value: (p) => p.id, group:, detail:, picture:, off:, search: true, many: true, add: true, chosen: id)`. `options` can be the name of a `server fn find(word: string, page: int): [Product]`; its other inputs are fields of the same form.
- `state`, `computed`, `load`, `watch`, `timer` and `fn` come first in a `page` or `view`. Call a `server fn` with `await` and `catch`.
- Shared state, outside pages: `state cart: [Item] = []` (all pages and views use it by name), `saved state` (the browser keeps it), `page state` (only the parts of one page). Fixed first value. Not in `api` or `server fn`.
- A `layout` can have its own `state`, `live` and events; they stay on the next page. Inside an `if` or a part that changes, show the page with `raw(content)` alone.
- `app.start(spa: true)` outside pages: links change pages without loading everything again, also without `state`.
- `live orders = try await db.all<Order>(sort: "-id")` at the top of a `page`: as `load`, and every open page follows each change of these tables. Rights count again each time. It may use a `state` (for what somebody wants to see, never for what they may see). Lines before the first part run again, so they cannot save, email or ask an AI.
- `computed price = await getPrice(size)` asks a `server fn` and is null until the answer. Use `isLoading(price)`, `errorOf(price)` (`""` when well) and `reload(price)`. No `catch`.
- `optimistic { likes += 1  await like() } catch err { }` (one statement a line) in an `async fn` puts changes before the first `await` back when it fails.
- `onMount { }` and `onDestroy { }` in a page or view, with the first lines.
- On every part: `class: "a b"`, `style: done ? finished : open`, `attributes: {"data-id": id}`.
- Events of every part: `onClick`, `onDoubleClick`, `onRightClick`, `onPress`, `onMove`, `onRelease` with `(x, y, held)`, `onLongPress` with `(x, y)`, `onKey` with `(key, held)`, `onSwipe` with `(way)`, `onPaste` with `(text)`, `onScroll` with `(x, y)`, `onReorder` with `(from, to)`, and without values `onHover`, `onLeave`, `onFocus`, `onBlur`, `onChange` (needs `bind`), `onSeen`, `onLoad`, `onError`, `onPlay`, `onPause`, `onEnd`. The function may take fewer values. `wait: 300`, `most: 200` and `only: true` stand beside them.
- The browser, on websites: `window.width`, `.height`, `.isDark`, `.language`, `.isOnline`, `.isActive` work like a `state`. `address state tab = "all"` at the top of a page keeps a value in the address. In events: `copy(text)`, `share(text)`, `printPage()`, `download("a.csv", text: lines)`, `goBack()`, `goTo("/help", newTab: true)`, `notify("Tea", text: "ready")`, `speak(text)`, `sound.play("/a.mp3")`, `await phone.place()`, `await camera()`, `await record()`. The last three give `null` when it is not allowed. `onLeavePage { }` runs before the visitor leaves.
- Text editor and QR reader: `import { Editor, LiveEditor } from "asaan/editor"`, in a form `Editor(name: "body", label: "Text", value: "", required: true)`, with a state `LiveEditor(label: "Text", value: note, onChange: (t) => { note = t })`. The text is Markdown: show it with `raw(markdown.toHtml(text))`. `import { QrReader } from "asaan/qr"`: `QrReader(onRead: (code) => { found = code })`.
- A ready JavaScript library (one ES module file): `use browser library "./map.js" { fn showMap(place: Part, latitude: float, onPick: fn(string)) }` at the top of the file, then in a view `onMount { showMap(place, 31.5, onPick) }` and `box(height: 60, as: place) { }`.
- Do not write `script(js"...")`: `asaan check file.an --web` shows the Asaan word for it. `app.start(ownJavaScript: false)` forbids it.
- `shortcut "Ctrl+S" { save() }` at the top of a page. `input("Search", bind: word, as: search)`, then in an event `search.focus()`. Never write JavaScript for these.
- Drag and drop: `box(draggable: item.id, onDrop: (id) => move(id)) { }`.
- Languages: `translate "ur" { "Welcome" => "خوش آمدید" }` outside pages, `language("ur")` in the page, `t"Welcome"` for the text. For another person than the visitor (emails, jobs): `await inLanguage(user.id, t"Welcome")`, or `inLanguage("ur", t"Welcome")`; the `t"..."` must stand inside it. `notify(id, title: t"...")` uses the language of who gets it.
- `offline "/notes"` outside pages: that page also opens without internet.
- `offline fn save(note: Note) fails allow user { ... }` is a `server fn` whose change the browser keeps without internet, sends later and saves once. No result, no file, one row at most, not in `form`. Take the whole row: then the person is asked when somebody else changed it too. Call it with `await save(note) catch err { ... }`.
- Own part with parts inside: `view Panel(title: string, content: parts, buttons: parts?) { box { heading(title)  content()  if buttons != null { row { buttons() } } } }` (one part a line), used as `Panel("Orders") { text("x")  buttons { button("All") } }`. With one outer part it also takes `style:` and `class:`.
- An input with fixed words, only in a `view`: `size: "small" | "big" = "small"`.
- In a `style`: pieces `title { }`, `image { }`; moments `hover`, `press`, `focus`, `disabled`, `first`, `last`, `even`, `dark`, each with `{ }`; `style sale from card { }`; `style: [card, sale]`, where the later one wins. Pieces: card title image; section title text; hero title text image buttons; menu name links; tabs title openTitle content; accordion title content; dialog box title content; dropdown button box; tooltip box; empty title text icon; input, textarea, select and dateRange label field; radio and checkboxes label choices; alert icon text; table label head rows cells; pager buttons text.
- More look words: `lineHeight: 1.5`, `letterSpacing: 5`, `lines: 2`, `opacity: 80`, `background` with `backgroundTo`, `borderTop` (Bottom, Start, End), `radiusTopStart` (TopEnd, BottomStart, BottomEnd), `font: "/brand.woff2"`, `underline`, `italic`, `grow`, `sticky`, `over: "topEnd"`, `width: "50%"`.
- Movement: `animate: "up"` (fade, up, down, start, end, grow, shake) when it comes and goes, `appear: "up"` when scrolled to, `time: 300`, `soft: true`.
- `dropdown("Options") { link(...) }`, `tooltip("Hint") { icon("info") }`, `empty("No orders yet", text: "...", icon: "cart") { }`, `dateRange(label: "Your stay", name: "stay")` sends `stayFrom` and `stayTo` (`bind:` takes a `[string]`), and `toast("Saved")` in an event. Websites only; phones have `toast` too.

## Phone apps

A phone in a window on Windows (`asaan run`). `asaan install android` gets the tools for real Android apps, once. `asaan phone file.an` puts the app on the phone at the USB cable and shows what it prints; `asaan phone check` says what is missing. `asaan build aab file.an` makes the file for the Play Store: it needs `app.id("com.myshop.app")`, and a key made once with `asaan key`. `asaan build apk file.an` makes an .apk, also with tables `on phone`. Safe areas, the keyboard, light and dark, loading and "Try again" work by themselves. No iPhone app yet. `screen` can stand beside `page`, `api` and `server fn` in one file. A screen calls a `server fn` with `try await` (it can always fail), and cannot read a server table itself.

```js
class Note {
  id: int
  text: string
}
table notes of Note on phone { id: auto }

screen Main() {
  state notes = try await db.all<Note>()
  title("Notes")
  list(notes, row: (n) => n.text, label: "All", onOpen: (n) => Show(n).open())
}

screen Show(note: Note) {
  title("Note")
  text(note.text)
  button("Back", onClick: () => close())
}
```

- Only on a phone: `switch(label: "News", bind: news)`, `card("Title") { }`, `icon("star")`, `item("Ali", text: "Lahore", icon: "user", onClick: open)` (or `image:`), `icon:` on `button` and `tab`, and in `list`: `text: (x) => ...`, `icon: (x) => "user"`, `empty: "Nothing yet"`.
- Also only on a phone: `title("Notes", large: true)`, `stat("Sales", "1,250", change: 12)` (percent), `list(items, group: (x) => x.day)` (sort first), `input(..., suggest: ["Lahore", "Multan"])`, `shimmer { item("Name") }` for grey shapes while loading, `image(..., moves: "photo-{id}")` with the same name in two screens, `tour([["Save", "Press it to save"]])` shown once. A button whose `async` onClick runs shows that by itself and ignores more taps.
- More parts only on a phone. With `bind`: `slider(label:, min:, max:, step:, bind:)`, `stepper(...)` the same, `rating(label:, max:, bind:)` (int); `choice` and `radio(label:, options:, bind:)` (string); `chips(label:, options:, bind:)`, `tags(label:, bind:)` ([string]); `like(label:, bind:)` (bool); `input` with `type: "date"` (2026-12-31), `"time"` (09:30), `"search"`. To look at: `ring(70, label:, max:)`, `progress(40, label:, max:)`, `counter(12, label:)`, `chart(names, values, label:, kind: "bar"|"line")`, `spark(values, label:)`, `heat(values, label:)`, `steps(names, at: 1)`, `badge` and `alert("Saved", kind: "info"|"good"|"warning"|"bad")`, `done("Sent")`, `loading("One moment")`, `ticker("Sale")`, `avatar("Sara Khan", image:)`, `avatars(names)`, `bubble("Hello", mine: true)`, `qr("https://...", label:)`. Places: `grid(columns: 2) { }`, `shelf { }`, `accordion("Title", open: true) { }`, `sheet("Title", bind: open) { }`. Actions: `slideTo("Slide to pay", onClick: pay)`, `refresh(reload)`, `list(items, onSwipe: (x) => ...)`, `button("Add", floating: true, onClick: add)`.
- More parts of a phone: `cover("a.jpg", label:, title:, text:)`, `banner("Title", text:, button:, icon:, onClick:)` (button and onClick together), `calendar(label:, marks: ["2027-02-14"], bind: day)` (string), `range(label:, min:, max:, step:, bind: price)` ([int] with two numbers), `timeline(names, times:)`, `countdown(until, label:)` (time), `gallery(photos, label:)`, `compare(before, after, label:)`, `player("song.mp3", label:)`, `list(items, letters: true)`.
- Only in events of a phone app: `toast("Saved")` shows a short text, `celebrate()` lets colored paper fall.
- Server: `app.server("https://myshop.com")` is needed for a real phone (http only in the own network). `load notes = try await myNotes()`. With `allow user`, `screen Login()` opens by itself when nobody is signed in; it calls a `server fn` with `auth.signIn(user)` and then `close()`. No `allow` on a screen. `err.kind`: `"network"`, `"signedOut"`, `"notAllowed"`, `"badInput"`, `"public"`, `"server"`.
- `live orders = try await getOrders(word)` at the top of a `screen` or `window` follows the tables that this `server fn` reads (it may only read), or tables of the app. `watch orders { toast("New") }` runs after each new value of a `state`, `load`, `live` or `computed`.
- Camera and sound, only in events of a phone app: `let photo = await camera()`, `await choosePhoto()`, `await record()` give the name of a new file, or `null`. Show it with `image(photo, label: "...")`. Send it to a `server fn` as text: `(try await file.readBytes(photo)).toBase64()`, with `app.start(maxBodyMb: 10)`; there `try await image.from(try base64.toBytes(text))`. `sound.play("done.mp3")` (mp3 or wav beside the program, or a recording), `sound.stop()`.
- The rest of the phone, only in events: `copy(text)`, `share(text)`, `printPage("Bill", text: "...")`, `phone.buzz()`, `let place = await phone.place()` (`null`, or `latitude`, `longitude` and `within` in meters), `if await phone.unlock("Open your notes") { }` (bool; not a login). Directly in a screen: `sensor("steps", bind: walked)` puts an int into a `state`; kinds: `steps`, `shake`, `light`, `near` (0 or 1), `tilt`, `turn`, `compass`; -1 when the phone does not have it.
- Notifications, only in events: `notify("Tea is ready", text: "...")`, `remind("Drink water", at: time.tomorrow.clock(9), every: "day", name: "water")`, `cancelReminder("water")`. `every`: hour, day, week, month or year. Also `open: Details(3)` (a screen with only int, string, bool and time inputs), `buttons: ["Done", "Later"]` and `reply: "Your answer"` (both need `open` and a screen with `answer: string = ""`), `kind: "Orders"`, `quiet: true`, `image: "tea.jpg"`, `progress: 40`, and `await phone.canNotify()`. No push from a server yet.
- Phone. In events: `toast("Deleted", undo: putBack, button: "Undo")`, `speak(text)`, `await phone.savingPower()`. Directly in a screen: `phone.stayOn(true)`, `phone.turned(true)`, `phone.light(80)` (1 to 100, 0 is the own light). Outside the screens: `app.shortcut("New note", open: Write())` (at most 4), `app.takeShared(Save())` (the screen has `shared: string = ""`), `app.lock(after: "5 minutes")`, and `every "1 hour" on phone { }` (15 minutes or more, also while the app is closed, no screen; use `notify`).
- Phone, only in events: `if await phone.backup() { }` and `if await phone.restore() { }` (bool; the phone asks for the file; restore replaces all rows of the tables `on phone`, so ask with `confirm` first), `let words = await phone.listen()` (`string?`, speech to text). Outside the screens: `app.update("https://myshop.com/app.json")`, a file with `{"version": "1.3", "url": "https://...", "text": "..."}`; not for the Play Store.
- `records<Note>()` directly in a `screen` shows a table `on phone`: list with search, details, a form to add and change, delete. Inputs: `title: "text"`, `text: "day"`, `sort: "-id"` (fixed names of fields), `labels: {"text": "Your note"}`, `name:`, `add:`, `change:`, `remove:` (bool), `words: RecordWords(add: "Neu")` from `asaan/screens`. Fields of the form: string, numbers, bool, time, enum; others need a normal value or `?`. `asaan new shop app` makes an app with it.
- Ready screens: `import { SignIn, SignUp, Settings, Notices, Notice, Welcome, Hint, About } from "asaan/screens"`. `SignIn(enter, join: newAccount).open()` with `async fn enter(email: string, password: string) fails` and `newAccount(name, email, password)`; `app.login(SignIn(enter))` opens it when nobody is signed in (then no own `screen Login()`). `Settings(dark: dark, onDark: (on) => dark = on, person: "Sara", onSignOut: leave)`, `Notices(list, onOpen: read, onReadAll: allRead)` with `Notice(id, title, text:, day:, isRead:)`, `Welcome([Hint(title, text, icon:)], onDone: seen)`, `About("Tea", version: "1.0")`. Your own screens can take functions too: `screen Ask(onYes: fn())`. `switch(..., onChange: save)` works in a phone app.
- `tabs` directly in a screen are at the bottom. `drawer("Shop", text: "Lahore") { tab("Home", icon: "home") { } divider() item("Sign out", icon: "logout", onClick: leave) }` (each on its own line) is a side menu: each `tab` is a place, the rest is in the menu. Directly in the screen, never together with bottom `tabs`. Look: `app.icon("logo.png")`, `app.color("#0a5c4c")`.
- Parts: the ones of a Windows app, and `divider()`. No `size`, `menu`, `table` and `key`.
- A program has `screen` or `window`, not both.

## Windows apps

Only on Windows, and never together with `page` or `api`. Real windows, no HTML:

```js
window Main() {
  load notes = file.read("notes.txt")
  state word = ""
  title("Notes")
  size(400, 300)
  text(notes)
  row {
    input(label: "Word", bind: word)
    button("Save", kind: "main", onClick: async () => {
      try await file.write("notes.txt", word)
      await message("Saved")
    })
  }
  button("About", onClick: () => About("Asaan").open())
}

window About(name: string) {
  text("Made with {name}")
  button("Close", onClick: () => close())
}
```

- Parts: `column`, `row`, `text`, `heading`, `button`, `input`, `textarea`, `checkbox`, `select`, `list`, `table`, `tabs { tab("A") { } }`, `image`, `menu`, and own `view`s without `state`. Fields need `bind`. Looks: only `gap`, `padding`, `width`, `color: "#b42318"` of a text, heading or button, and `background` of a row or column.
- `state chosen: Item? = null` and `table(["Name", "Price"], items, row: (i) => [i.name, "{i.price}"], bind: chosen, onOpen: (i) => Edit(i).open())`. `list(items, row: (i) => i.name, bind: chosen)`; a list of text needs no `row`. A click on a column title sorts a table; `sort: false` turns it off.
- `image("logo.png", label: "Our logo", width: 50)`: png or jpg, beside the main file.
- `menu("File") { button("Save", key: "Ctrl+S", onClick: save)  divider() }`, one part a line. Also `checkbox` and `menu` inside.
- `let path = await chooseFile("txt")` and `await chooseSaveFile("notes.txt")` give a path, or null.
- `timer 1000 { seconds += 1 }` runs every second. The app is dark when Windows is; `darkMode(dark)` with a `state` decides it.
- Clicks use files, `db` and `http` directly. A failing `try` shows its message. `if await confirm("Sure?") { }` asks.
- The code runs again after each change, so keep objects in `state`, not in `let`. `state`, `computed`, `load` and `fn` come first.
- Share values between windows with an object that has `var` fields.
- `app.name("My shop")`, `app.version("1.0.0")`, `app.icon("logo.png")`, `app.maker("Sara")`: fixed texts, at the top of the file. `asaan build shop.an --installer` also makes a setup.

Check the result with `asaan check file.an`. The errors say how to fix each mistake.
