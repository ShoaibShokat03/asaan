# Other servers

`http` asks another website or server for something, for example the price of the dollar. This page is for programs that **ask**. To **answer** other
programs, write an [`api`](api.md).

## Get something

```js check
class Rate {
  currency: string
  value: decimal
}

let reply = try await http.get("https://api.example.com/rates", query: { "from": "USD" })
if reply.status != 200 { fail "The server said {reply.status}" }
let rate = try reply.json<Rate>()
print("{rate.currency}: {rate.value}")
```

The address is not real. Use the one that the service gives you.

| | |
|---|---|
| `reply.status` | the number of the answer, such as 200 |
| `reply.text` | the answer as text |
| `reply.bytes` | the answer as [`bytes`](bytes.md), for a picture or a PDF. From the next version, after 0.9.2 |
| `reply.headers.get("content-type")` | one header, or `null`. Write the name in small letters |
| `try reply.json<Rate>()` | the answer as an object of your class. It fails when a field is missing or has another type |

**A status such as 404 or 500 is not an error.** The server did answer. So look at `reply.status`. An error means that there was no answer: no
internet, a wrong address, or too much time.

## Send something

```js check
class Message {
  to: string
  text: string
}

let key = env("SMS_KEY") ?? ""
let reply = try await http.post("https://sms.example.com/send", Message("0300", "Your order is ready"),
  headers: { "Authorization": "Bearer {key}" })
print(reply.status)
```

An object, a list or a map is sent as JSON. Text is sent as it is. Keep keys in the [`.env` file](env.md), never in the code.

## Change and remove

```js check
class Product {
  name: string
  price: decimal
}

let url = "https://api.example.com/products/5"
let reply = try await http.put(url, Product("Pen", 25))
print(reply.status)
try await http.patch(url, Product("Pen", 30)) // from the next version, after 0.9.2
try await http.delete(url)
```

`put` replaces something on the other server. It sends a value in the same way as `post`. `delete` removes something, and sends nothing.

## More settings

| | |
|---|---|
| `query: { "q": "red shoes" }` | is added after the `?`. You do not need to change spaces and special letters |
| `headers: { "Accept": "text/csv" }` | extra headers |
| `timeoutMs: 5000` | the longest wait in milliseconds. Without it, 30 seconds |

## Errors

```js check
let reply = await http.get("https://api.example.com/rates", timeoutMs: 3000) catch err {
  print("No price today: {err.message}")
  return
}
print(reply.text)
```

In a website, always think about what the visitor sees when the other server is down.

## Two servers at once

```js check
let (one, two) = try await all(
  http.get("https://one.example.com"),
  http.get("https://two.example.com")
)
print("{one.status} {two.status}")
```

This takes as long as the slowest of the two. See [Async](async.md#two-things-at-the-same-time).

## What is safe by itself

- For `https`, the certificate of the other server is checked.
- An address that comes from a visitor cannot reach your own computer or your private network. When you want to call such a server, write its name in the
  code: `http.get("http://localhost:9000/{path}")`.

There are `get`, `post`, `put` and `delete`. To send an email, see [Sending email](email.md). When another company calls **your** website, see
[Webhooks](webhooks.md).

To connect to a WebSocket of another server, see [openSocket](tcp.md#a-websocket-of-another-server). Your own website can have [sockets](sockets.md).
