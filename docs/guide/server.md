# More for pages and apis

This page has the parts of the server that you do not need on the first day: other answers, cookies, limits, and calls from other websites. The first steps are in
[Pages](pages.md) and [Api](api.md).

## Rules for inputs

Write after the type what an input must be. A wrong visit never reaches your code.

```js website
api POST "/order" (name: string min 2 max 50, email: string email, count: int min 1 max 20) allow public {
  print("{name} orders {count}")
}
```

| Rule | Text | Numbers | Lists |
|---|---|---|---|
| `min 2` | at least 2 letters | at least 2 | at least 2 items |
| `max 50` | at most 50 letters | at most 50 | at most 50 items |
| `email` | an email address | | |

More rules:

| Rule | What it allows |
|---|---|
| `pin: string length 6` | exactly 6 letters |
| `pin: string digits length 6` | only 0 to 9, such as `004512` |
| `name: string letters` | letters of any language, without spaces |
| `plate: string like "AAA-0000"` | `A` is any letter, `0` is any digit, everything else as it is: `ABC-1234` |
| `phone: string phone` | a phone number: `+92 300 1234567` |
| `site: string url` | an address with `http://` or `https://` |
| `day: string date from "today" until "2030-12-31"` | a day, as text: `2026-12-31` |
| `hour: string time from "09:00" until "17:30"` | a time of the day, as text: `09:30` |
| `size: string one of ["Small", "Big"]` | only these words. Also for a list: `[string] one of [...]` |
| `price: decimal min 0 step 0.5` | 0, 0.5, 1 and so on. Also for `int` |
| `again: string same as password` | the same as the input `password` |

```js website
server fn book(name: string min 2, plate: string like "AAA-0000", day: string date from "2026-01-01", password: string min 8, again: string same as password) fails allow public {
  print("{name} {plate} {day}")
}

page "/" () allow public {
  form(book) {
    input(label: "Name", name: "name")
    input(label: "Number plate", name: "plate")
    input(label: "Day", name: "day")
    input(label: "Password", name: "password", type: "password")
    input(label: "Password again", name: "again")
    button("Book")
  }
}
```

```visit
POST /_an/call/book name=Sara&plate=AB1&day=2025-02-30&password=longenough&again=other
400 text/html
`plate` must look like AAA-2345
`day` must be a date such as 2026-12-31
`again` must be the same as "Password"
```

A text can have only one of `email`, `url`, `phone`, `letters`, `digits`, `like`, `date`, `time` and `one of`, together with `min` and `max`. They work in a
[type of your own](types.md#rules-for-a-type-min-max-and-email) too: `type Plate = string like "AAA-0000"`.

The visitor gets **all** mistakes at once, with status 400:

```json
{"error":"`name` must have at least 2 letters. `count` is missing","fields":{"name":"This must have at least 2 letters","count":"This is missing"}}
```

- Text of only spaces counts as missing when it has `min` or `email`.
- An empty field of a form is `null` for a type with `?`.
- A form or an address can hold simple values, enums without data, and lists: `?tags=a&tags=b` for `tags: [string]`. See
  [Many values with one name](forms.md#many-values-with-one-name).
- Objects and maps must come as JSON.

To show mistakes next to the fields of a form, see [Forms](forms.md#when-something-is-wrong).

## A rule of your own: `check`

Write a function that takes the value, and gives what is wrong, or `null`:

```js website
fn goodPlate(plate: string): string? {
  return plate.startsWith("X") ? "Plates with X are not allowed" : null
}

server fn save(plate: string min 3 check goodPlate) fails allow public {
  print(plate)
}

page "/" () allow public {
  form(save) {
    input(label: "Number plate", name: "plate")
    button("Save")
  }
}
```

```visit
POST /_an/call/save plate=XYZ
400 text/html
Plates with X are not allowed
```

The function can be `async` and ask the database. Asaan calls it only when all other rules are right.

## Other answers

An `api` answers with JSON. For something else, use one of these in the `api`:

| Write | For |
|---|---|
| `goTo("/page")` | another page of this site |
| `sendText(text)`, `sendText(text, type: "text/calendar")` | plain text, or another kind of text. Not HTML: use a page |
| `sendCsv(notes, name: "notes.csv")` | a list of objects as a file for Excel |
| `sendBytes(data, name: "orders.xlsx")` | [`bytes`](bytes.md) as a file, such as [an Excel file](zip-and-excel.md#in-a-website) |
| `sendFile("uploads", file)` | a file from a folder. See [Uploads](uploads.md#show-the-files) |
| `try sendZip("uploads", files, name: "photos.zip")` | many files, or a whole folder, as [one ZIP file](zip-and-excel.md#send-many-files-as-one-zip-file) |
| `status(201)` | another status number |
| `header("Cache-Control", "max-age=60")` | a header |

```js website
class Note {
  id: int
  text: string
}

api GET "/notes.csv" () allow public {
  sendCsv([Note(1, "Buy milk"), Note(2, "Call Sara")], name: "notes.csv")
}

api GET "/hello.txt" () allow public {
  sendText("Hello")
}

api GET "/notes/{id}" (id: int): Note fails allow public {
  if id != 1 {
    status(404)
    fail PublicError("There is no note {id}")
  }
  header("Cache-Control", "max-age=60")
  return Note(1, "Buy milk")
}
```

`status` before `fail PublicError(...)` is the status of the problem.

In a `page`, `header("Hello")` is also [the HTML tag](html.md). Write the names there to send a header: `header(name: "Vary", value: "Accept")`.
A name with a `-`, such as `Cache-Control`, works without them.

## Cookies

A cookie is a small text that the browser keeps, and sends with each visit.

```js website
api POST "/color" (color: string max 20) allow public {
  cookie.set("color", color, days: 30)
  goTo("/")
}

page "/" () allow public {
  text(cookie.get("color") ?? "no color yet")
}
```

| Write | Does |
|---|---|
| `cookie.set("color", color, days: 30)` | keeps it for 30 days. Without `days`, until the browser closes |
| `cookie.get("color")` | the text, or `null` |
| `cookie.remove("color")` | removes it |

- Asaan signs every cookie. When a visitor changes one, `cookie.get` gives `null`.
- The visitor can still **read** it. So never put a secret in it.
- For more than one value, use JSON: `cookie.set("cart", json.text(cart))`. The limit is about 2800 letters.
- Put a long, random `SECRET_KEY` in [`.env`](env.md). Without it, old cookies stop working when the program starts again.

For logins you do not need cookies yourself. See [Logins](logins.md).

## The request

These work in every `page` and `api`:

| Write | Gives |
|---|---|
| `request.get("page")` | a value from the address, `?page=2`, or `null` |
| `request.post("email")` | a value from a form or from JSON, or `null`. For `POST`, `PUT`, `PATCH` and `DELETE` |
| `request.value("email")` | first looks in the form, then in the address |
| `request.all("colors")` | all values with this name, as a list |
| `request.body()` | the whole form or JSON, as it was sent |
| `try request.file("photo")`, `try request.files("photos")` | [files](uploads.md#files-without-an-input) |
| `request.method()`, `request.path()`, `request.query()`, `request.url()` | `GET`, `/shop`, `page=2`, and the full address |
| `request.given("shop")` | a text from [`before`](before.md#give-something-to-the-page), or `null` |
| `request.header("Accept")`, `request.headers()` | one header or `null`, or all as a list. Cookies and logins are left out of the list |

```js website check
api POST "/contact" () fails allow public {
  let email = request.post("email") ?? ""
  if email == "" { fail PublicError("Please write your email") }
  print(email)
  goTo("/")
}
```

All these values are text. For numbers, dates and rules, inputs are safer and shorter: `api POST "/contact" (email: string email, age: int min 18)`.

## The visitor

| Write | Gives |
|---|---|
| `visitor.address()` | the internet address |
| `visitor.header("User-Agent")` | a header, or `null` |
| `visitor.language()` | the first language of the browser, such as `ur-PK`, or `null` |
| `visitor.host()` | the name of the website that was opened, such as `shop.pk` |
| `visitor.isPhone()` | is it a phone? |
| `visitor.browser()` | such as `Chrome`, `Edge`, `Firefox` or `Safari`, or `null` |
| `visitor.system()` | such as `Windows`, `Android`, `iOS`, `macOS` or `Linux`, or `null` |
| `visitor.cameFrom()` | the page with the link that was followed, or `null`. Many browsers send only the website, or nothing |
| `visitor.isSecure()` | did it come over `https`? |
| `visitor.isAiAgent()` | is it a known AI program, such as ChatGPT or Claude? Programs say this themselves, so never use it to protect something |

`isPhone`, `browser`, `system` and `cameFrom` are what the browser says about itself. That can be missing or wrong, so use them to count or to show something, and never to
protect something.

## The server and the database

| Write | Gives |
|---|---|
| `server.port()` | the port |
| `server.uptime()` | the seconds since the start |
| `server.visits()` | how many requests came since the start |
| `server.connections()` | how many connections are open now |
| `server.system()`, `server.version()` | `Windows`, and the version of Asaan |
| `db.kind()` | `SQLite`, `MySQL` or `PostgreSQL` |
| `try await db.version()` | asks the database for its version. An error means that it does not answer |

```js website check
page "/status" () allow public {
  heading("Status")
  text("{server.system()}, {server.visits()} visits, {server.uptime()} seconds")
  text("{db.kind()} {try await db.version()}")
}
```

In a real website, use `allow role("admin")` for such a page.

## Not too many requests: `limit`

```js website
api POST "/message" (text: string max 500) allow public limit 10 per minute {
  goTo("/")
}
```

It counts for each visitor and each address. You can use `second`, `minute`, `hour` and `day`. When a visitor asks too often, they get the status 429. The
numbers are in the memory of the program, so they begin again when it starts.

## Calls from other websites: `from`

JavaScript on another website cannot use your `api`. When you want that, say from where:

```js website
api GET "/prices" (): [int] allow public from any {
  return [1, 2, 3]
}

api POST "/ask" (question: string) allow public from "https://shop.example.com" {
  print(question)
}
```

Your cookies are never given to such a call. Programs and phone apps are not browsers, so they do not need `from`.

## Live messages

The server can send messages to browsers that are open:

```js website
api GET "/news/live" () allow public {
  messages.listen("news")
}

api POST "/news" (text: string min 1 max 500) allow public limit 30 per minute {
  messages.send("news", text)
}
```

In the browser: `new EventSource("/news/live").onmessage = event => show(event.data)`.

- `"news"` is the name of a room. Everybody who listens to it gets the message.
- Messages are not kept. Who is not listening does not get them.
- This goes one way, from the server to the browser. For both ways, use a [socket](sockets.md).

## Is the website up?

`/-health` answers `ok`. Programs that watch websites can ask this address.

All settings, such as the port and the limits, are in [Settings of a website](settings.md).

Your program can use `https` and HTTP/2 without another web server. See [HTTPS](https.md).
