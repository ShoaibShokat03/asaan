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

## Other answers

An `api` answers with JSON. For something else, use one of these in the `api`:

| Write | For |
|---|---|
| `goTo("/page")` | another page of this site |
| `sendText(text)`, `sendText(text, type: "text/calendar")` | plain text, or another kind of text. Not HTML: use a page |
| `sendCsv(notes, name: "notes.csv")` | a list of objects as a file for Excel |
| `sendFile("uploads", file)` | a file from a folder. See [Uploads](uploads.md#show-the-files) |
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

## The visitor

`visitor.address()` gives the internet address of the visitor. `visitor.header("User-Agent")` gives a header, or `null`.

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
