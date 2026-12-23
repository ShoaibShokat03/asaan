# Waiting, many visitors, and asking other servers

## Two slow things at the same time

```js
async fn price(shop: string): int fails {
  await sleep(500)
  return 20
}

let (a, b) = await all(price("one"), price("two")) catch err {
  print(err.message)
  return
}
print(a + b)
```

- `all` takes two or more calls and waits until all are ready. Here that is half a second, not a whole one.
- Each result gets a name. Write `_` for a result that you do not need: `let (a, _) = ...`
- Write only the calls inside `all`, without `await` or `try`. `try` and `catch` go outside.
- When one call fails, the others stop at their next `await`, and you get that error.
- When you need no results, leave out the names: `await all(save(a), save(b))`
- Two calls in one `all` cannot use the same object when it has `var` fields. Give each its own.

## Pause

```js
await sleep(1000) // milliseconds
```

Other visitors are served during the pause.

## Ask another server

```js
class Weather {
  city: string
  degrees: float
}

async fn weather(city: string): Weather fails {
  let reply = try await http.get("https://example.com/weather", query: {"city": city}, timeoutMs: 5000)
  if reply.status != 200 { fail "The weather server said {reply.status}" }
  return try reply.json<Weather>()
}
```

| Write | What it does |
|---|---|
| `http.get(url)` | Asks for a page |
| `http.post(url, value)` | Sends a value as JSON, or text as it is |
| `http.put(url, value)` | Replaces something on the other server |
| `http.delete(url)` | Removes something there |
| `query: {"city": city}` | Adds `?city=...` to the address, safely |
| `headers: {"X-Key": key}` | Sends extra headers |
| `timeoutMs: 5000` | The longest wait. Without it: 30 seconds |
| `reply.status` | A number such as 200 or 404 |
| `reply.text` | The answer as text |
| `reply.headers.get("content-type")` | One header. Names are in small letters |
| `reply.json<Weather>()` | Makes an object from the answer. It can fail |

- A status such as 404 or 500 is also an answer. Only no answer at all is an error.
- `https` checks the certificate of the other server.
- **Addresses from visitors:** in a page or api, the program cannot reach your own computer or your private
  network when the name of the server comes from a value. When you write the name in the code yourself, as in
  `"http://localhost:9000/{path}"`, it can. If that server sends the request on to another one, that one must
  be public.

## Keep an answer for a while

```js
let top = try await cache.get("top", minutes: 10, () => loadTop())
```

The first time, this runs `loadTop()`. For the next 10 minutes, everybody gets the same answer at once.

- The name `"top"` says which answer it is. For an answer that is different for each person, put the person in the name:
  `"cart {user.id}"`. Otherwise one visitor sees the data of another.
- When the work fails, nothing is kept.
- It is in the memory of one program, and empty after a new start.

## Send an email

```js
try await email.send(to: "ali@example.com", subject: "Hello", text: "Your order is ready")
```

The mail server is in `.env`: `EMAIL_HOST`, `EMAIL_PORT` (587 or 465), `EMAIL_USER`, `EMAIL_PASSWORD` and `EMAIL_FROM`.

- It uses your own mail server. Its address, name and password are settings, never part of the code.
- Sending can take seconds. In a website, do it in a [job](server.md), so the visitor does not wait and a failure is tried again.

## Many visitors

You do not need to write anything for this. While one visitor waits for `sleep`, `http`, a file or the
database, the others are served.

Each visit has its own memory and its own limits. A loop that never ends, a function that calls itself
forever, or a list that eats all memory stops only that visit. That visitor sees "Something went wrong", and
the terminal shows the line in your code.

The limits of one visit are 128 MB of memory, 30 seconds in total, and 5 seconds of work without a pause.

An open `db.transaction` makes others who want to save wait: see [store.md](store.md).

## Settings in `.env`

`PORT`, `HOST`, `DATABASE_URL` and `DATABASE_PASSWORD` can be in the file `.env` next to the program. When the
system also has a value, that one is used.

## Import from the folder above

```js
import { price } from "../shared.an"
```

This works as long as the file is inside the folder of the main file.

## Speed compared with other languages

`tests\speed` holds the same programs in Asaan, Rust, Go, Node.js and PHP. A language that is not on the PC is left out with a message. Nothing is downloaded.

```
powershell -ExecutionPolicy Bypass -File tests\speed\run.ps1 -Size small
powershell -ExecutionPolicy Bypass -File tests\speed\run.ps1 -Part work
```

- `-Size small` only checks that every language gives the same result. It shows no times, because they mean nothing.
- `-Part start`, `work` or `web` measures one part, and `-Part work -Only sort,json` only some of it. Use a quiet PC. The tables also go to `build\speed`.
- The order is random, and each table has the best and the middle of 5 measures (20 for the start time).
- Asaan stops when a whole number gets too big. That check costs time, and it is on in these tests.
