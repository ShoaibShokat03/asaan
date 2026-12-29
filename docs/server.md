# The server part

## Inputs with rules

Write what an input must be after its type. Wrong visits never reach your code.

```js
class Item {
  name: string
  price: decimal
  count: int = 1
}
enum Payment {
  cash
  card(last4: string)
}

api POST "/order" (name: string min 2 max 50, email: string email, items: [Item] min 1 max 20, pay: Payment) allow public {
  print("{name} ordered {items.length} things")
}
```

| Rule | Text | Numbers | Lists |
|---|---|---|---|
| `min 2` | at least 2 letters | at least 2 | at least 2 items |
| `max 50` | at most 50 letters | at most 50 | at most 50 items |
| `email` | an email address | | |

- Text of only spaces counts as missing when it has `min` or `email`.
- `tags: [string] max 5` gets all values with this name: checked boxes, `<select multiple>` and `?tags=a&tags=b`. Nothing sent is an
  empty list. A form or address has at most 1000 values. `sentAll("tags")` gives them back after a mistake.
- Classes, maps and enums with data must come as JSON. Unknown names in the JSON are refused too.
- An address or a form can hold simple values, enums without data, and lists: `?tags=a&tags=b` for `tags: [string]`.
- An empty field of a form is `null` for a type with `?`.

The visitor gets **all** mistakes at once, with status 400:

```json
{"error":"`name` must have at least 2 letters. `pay` is missing","fields":{"name":"This must have at least 2 letters","pay":"This is missing"}}
```

Every problem has this form. `fields` is only there when a field is wrong.

## Show mistakes next to the fields

Use `mistake("field")` and `sent("field")` in the page with the form. After a wrong form, the visitor comes back to
that page, with everything still typed in.

```js
page "/join" () allow public {
  heading("Join")
  raw(html"""
    <form method="post" action="/join">
      <input name="email" value="{sent("email") ?? ""}">
      <p>{mistake("email") ?? ""}</p>
      <p>{mistake() ?? ""}</p>
      <button>Join</button>
    </form>
    """)
}

api POST "/join" (email: string email) fails allow public {
  if email == "ali@example.com" { fail PublicError("This email is already used", field: "email") }
  goTo("/")
}
```

- `mistake()` without a name is a problem that belongs to no field: `fail PublicError("...")`.
- A text longer than the `max` of a table, or a `unique` value that is already used, is also a mistake of the visitor:
  `db.insert` gives 400, and the mistake is at the input with the same name as the field. Without such an input it is in `mistake()`.
- `sent` never gives back passwords, tokens or card numbers. (Names with `pass`, `secret`, `token`, `cvc` or `card`.)
- A page without `mistake` or `sent` does not get the visitor back. Then they see a page with the problem.

## Answers

```js
class Note {
  id: int
  text: string
}

api GET "/notes" (): [Note] allow public {
  return [Note(1, "Buy milk")]
}
api GET "/test" (): json allow public {
  return { "text": "hello", "count": 5, "tags": ["a", "b"] }
}
```

- With a type, such as `[Note]`, the compiler checks that your answer has every field. This is the best way for a real website.
- `json` is for a small object that you write at once after `return`. Its values can have different types. You cannot keep
  such a mixed object in a variable.
- Private fields never go to the visitor.
- An `api` without a type gives nothing back.

| Write | For |
|---|---|
| `return value` | JSON |
| `goTo("/page")` | Another page of this site (status 303) |
| `sendText(text)`, `sendText(text, type: "text/calendar")` | Plain text, or another kind of text. Not HTML: use a page |
| `sendCsv(notes, name: "notes.csv")` | A list of objects as a file for Excel |
| `sendBytes(data, name: "orders.xlsx")` | `bytes` as a file |
| `status(201)` | Another status. Before `fail PublicError(...)`, it is the status of the problem |
| `header("Cache-Control", "max-age=60")` | A header. A line break in a value is refused, so it never makes a second header |

## Files from visitors

```js
page "/photos" () allow public {
  raw(html"""
    <form method="post" action="/photos" enctype="multipart/form-data">
      <input name="title">
      <input type="file" name="photo">
      <p>{mistake("photo") ?? ""}</p>
      <button>Send</button>
    </form>
    """)
}

api POST "/photos" (title: string min 1, photo: Upload max 5 mb only ".jpg .png") fails allow public {
  let file = try await photo.save("uploads")
  print("{title}: {photo.name}, {photo.size} bytes, saved as {file}")
  goTo("/photos")
}

api GET "/photos/{file}" (file: string) allow public {
  sendFile("uploads", file)
}
```

- `only` is always needed: the kinds of files that visitors may send. `only any` allows all.
- `max 5 mb` or `max 200 kb` is the size of one file. Without it, the limit is 5 MB.
- `photo: Upload?` may be left out. `photos: [Upload] max 10 only ".jpg"` takes more than one file.
- `save` makes the folder when it is missing, and gives the file a new random name. Keep that name in the database.
  So nobody can write over another file.
- The form needs `enctype="multipart/form-data"`.

`sendFile(folder, file)` answers with a file. Large files go out in pieces, so they do not fill the memory.
A `file` that comes from a visitor is safe: it can only be a file inside that folder, and never a hidden one such as `.env`.
Pictures, sound, video, PDF and text open in the browser. Everything else is saved by the browser.
With `sendFile("bills", "7.pdf", name: "bill.pdf")` it is always saved, under that name.

## Live messages

The server can send messages to open browsers, for example for a chat.

```js
api GET "/chat/live" () allow public {
  messages.listen("chat")
}
api POST "/chat" (text: string min 1 max 500) allow public limit 30 per minute {
  messages.send("chat", text)
}
```

In the browser: `new EventSource("/chat/live").onmessage = event => show(event.data)`.

- `"chat"` is the name of a room. Everybody who listens to that room gets the message. Use names such as `"user {user.id}"`
  for messages to one person, and write `allow user` on that address.
- A message is text. For an object, send `json.text(value)`.
- Messages are not kept. Who is not listening does not get them, so also save them in the database.
- The login is checked when the connection opens. Signing out does not close it.
- Rooms are in the memory of one program. Two copies of your program do not share them.

## Messages both ways: `socket`

```js part
socket "/chat" (message: string) allow user {
  open { send("Welcome {user.name}") }
  message { sendAll("{user.name}: {message}") }
  close { log.info("Left") }
}
```

This is a WebSocket. The browser keeps one connection open, and both sides can send at any time.

| Part | When it runs |
|---|---|
| `open` | Somebody connects |
| `message` | Their message comes in. `message` is its text |
| `close` | They leave |

- `send(text)` goes to this visitor. `sendAll(text)` goes to everybody who is connected to this address.
- You can leave out `open` and `close`.
- Other websites cannot connect with the login of your visitor.
- Never trust the text: check its length. When you show it, use `textContent` and not `innerHTML`.
- For messages in one direction, live messages (above) are simpler.

In the browser: `new WebSocket(location.origin.replace("http", "ws") + "/chat")`. A complete chat is in `samples/24-chat.an`.

## An answer in parts: `stream`

```js
api GET "/numbers" (): stream allow public {
  for i in 1..1000 { await send("{i}\n") }
}
```

The visitor gets each part at once, so a very long answer does not have to fit in memory. A mistake in the middle can only break
the connection, because the first part is already sent. So check everything before the first `send`.

## Work at fixed times

```js
every 1 hour {
  print("One hour later")
}
```

`every 30 minutes { }` works too (seconds, minutes, hours, days). The first time is one period after the start.
The next one starts after the last one is finished, so they never run twice at the same time. An error is written to the
window of the program, and does not stop the website.

## Jobs: work in the background

A visitor should not wait for slow work, such as sending email. Put it in a `job`:

```js part
job sendWelcome(email: string) retry 3 {
  try await sendEmail(email, "Welcome!")   // your own function
}

api POST "/join" (email: string max 200) allow public {
  sendWelcome.add(email)   // the visitor does not wait
  goTo("/thanks")
}

job cleanUp() every "1 day" {
  try await db.run(sql"delete from visits where old = true")
}
```

- `name.add(...)` puts the work in the queue. The queue is the table `asaan_jobs` in your database, so nothing is lost when the
  program stops. Inside `db.transaction`, the job is only there when everything else is saved too.
- `retry 3` tries again after an error, up to 3 times: after 10 seconds, 1 minute and 5 minutes. From 1 to 20 is possible, and the
  longest wait is 1 hour. Without `retry`, a job is tried once.
- A job that failed for the last time stays in the table with `failed = 1`, and the error is written to the window of the program.
- At most 5 jobs run at the same time in one program, and one job may take 10 minutes. More than one program can share the queue.
- If the program stops in the middle of a job with `retry`, the job starts again later. So write a job so that running it twice does no harm.
- The inputs wait in the database as JSON. A class with a `secret` or `private` field is not possible: give its id. Do not give passwords.
- `every "1 day"` starts the job by itself. The time is kept in the database, so a restart does not begin it again, and a job
  that was missed runs at the next start. It has no inputs. (`every 1 hour { }` without a name keeps its time only in memory.)
- In a `test`, call the job like a function: `try await sendWelcome("ali@example.com")`. Jobs in the queue do not run there.

## Webhooks: messages from other systems

A payment company or GitHub can call your website when something happens. Write a `webhook` for that:

```js part
class Payment {
  orderId: int
  amount: decimal
}

webhook "/payment" (event: Payment) secret env("PAYMENT_SECRET") {
  markPaid.add(event.orderId)   // a job of yours
}
```

The sender shows you a secret. Put it in the file `.env`: `PAYMENT_SECRET=...`. Asaan then does this for you:

- It checks the signature before it reads anything. A false message gets the answer 401, and your code does not run.
- A message that comes twice runs your code once. Asaan remembers messages for 30 days in the table `asaan_webhooks`.
- After an error it forgets the message, so the sender can try again. If the program stopped in the middle, trying again works
  after about a minute and a half. So the same work can still start twice after an error: write it so that this does no harm.
- Without the secret in `.env`, every message is refused, and the program shows a warning when it starts.

| The sender | Write |
|---|---|
| Stripe | `webhook "/stripe" (event: StripeEvent) from stripe secret env("STRIPE_SECRET") { }` |
| GitHub | `webhook "/github" (body: string) from github secret env("GITHUB_SECRET") { }` |
| Another header for the signature | `from "X-Shop-Signature"` |
| Others | nothing: the headers of Standard Webhooks (`webhook-id`, `webhook-signature`), or `X-Signature` |

- The signature is HMAC-SHA256 of the message, as hex or base64. Senders that sign in another way are not possible yet.
- The one input is the whole message. In a class, write only the fields that you need; the others are left out. With `string` you get
  the message as it was sent. The input can be left out: `webhook "/ping" () secret env("KEY") { }`.
- Senders do not wait long. Put slow work in a `job`.
- `fail` works in a webhook, and `limit 60 per minute` too. `allow` is not needed, because the signature decides.
- For other headers: `visitor.header("X-GitHub-Event")`.
- When the sender gives no signed number with its message, two messages with exactly the same text count as one.

## Cookies

```js
api POST "/color" (color: string max 20) allow public {
  cookie.set("color", color, days: 30)
  goTo("/")
}
page "/" () allow public {
  text(cookie.get("color") ?? "no color yet")
}
```

- Without `days`, the browser forgets it when it closes. `cookie.remove("color")` removes it.
- Every cookie is signed. If the visitor changes it, `cookie.get` gives `null`. They can still **read** it, so never put
  a secret in it.
- Scripts cannot read it, and on a real website it is only sent over HTTPS.
- For more than one value, use JSON: `cookie.set("cart", json.text(cart))`. The limit is about 2800 letters.
- Put a long, random `SECRET_KEY` in `.env`. Without it, old cookies stop working when the program starts again.

## The visitor

`visitor.address()` gives the internet address, and `visitor.header("User-Agent")` a header or `null`.

## Limits, and other websites

```js
api POST "/message" (text: string max 500) allow public limit 10 per minute {
  goTo("/")
}
api GET "/prices" (): [int] allow public from any {
  return [1, 2, 3]
}
api POST "/ask" (question: string) allow public from "https://shop.example.com" {
}
```

- `limit 10 per minute` counts for each visitor and each address (`second`, `minute`, `hour`, `day`). After that they get 429.
  The counts are in memory, so they start again with the program.
- `from` allows JavaScript on other websites to use this `api`. Without it, only your own pages can. Your cookies are
  never given to such a call.

## Settings

In the system, or in `.env`:

| Setting | For | Without it |
|---|---|---|
| `SECRET_KEY` | Signs cookies. At least 16 letters | A new one at each start |
| `LOG_REQUESTS=on` | One line for each visit, without what comes after `?` | off |
| `MAX_BODY_MB` | The biggest request without files, 1 to 1000 | 1 |
| `MAX_SECONDS` | The longest time for one answer, 1 to 3600. Live messages have no limit | 30 |
| `CORES` | How many cores the website uses, 1 to 64, or `all`. See [All cores](guide/settings.md#all-cores) | 1 |
| `TRUSTED_PROXY` | The address of the program in front of yours, such as `127.0.0.1` | Nobody is trusted |

`/-health` answers `ok`, for programs that watch if your website is up.

## Stopping

Ctrl+C, or closing the window, stops the website cleanly: it takes no new visitors, finishes the open answers, and ends.

## HTTPS

Asaan can do HTTPS and HTTP/2 itself, with `HTTPS_CERT` and `HTTPS_KEY`: see [HTTPS without another program](guide/https.md).
Or put [Caddy](https://caddyserver.com) in front: it gets the certificate for you.
Its file `Caddyfile` needs only this:

```text
shop.example.com {
  reverse_proxy 127.0.0.1:8080
}
```

Then set `TRUSTED_PROXY=127.0.0.1`, so that `visitor.address()` and `limit` see the visitors and not Caddy.
Leave `HOST` empty, so that nobody can go around it.
