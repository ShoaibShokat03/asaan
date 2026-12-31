# Follow a request through several servers

**This needs the next version of Asaan, after 0.9.4.**

A visitor says: "The order page is slow." Your shop asks the server for the stock, and that one asks a database. Which of them is slow? With `app.traces()` you see each request as one picture, through all servers:

```
GET /orders/{id}              shop    412 ms
  select ... from orders      shop      3 ms
  GET stock.example.com       shop    398 ms
    GET /stock/{id}           stock   391 ms
      select ... from stock   stock   388 ms   <- here
```

Write one line in the main file of each server:

```js website check
app.name("Shop")
app.traces()

page "/" () allow public { heading("Welcome") }
```

The pictures are shown by a service of your choice. Asaan sends them in the format of [OpenTelemetry](https://opentelemetry.io) (OTLP over HTTP, with JSON), so every service that takes this format works, and also a program on your own computer, such as Jaeger. The service tells you what to write into `.env`:

```
OTEL_EXPORTER_OTLP_ENDPOINT=https://otlp.example.com
OTEL_EXPORTER_OTLP_HEADERS=Authorization=Bearer%20your-key
```

| Setting | What it does |
|---|---|
| `OTEL_EXPORTER_OTLP_ENDPOINT` | the address of the service. Asaan adds `/v1/traces`. **Without it, nothing is measured or sent**, for example at home |
| `OTEL_EXPORTER_OTLP_HEADERS` | the key, as `name=value,name=value`. Write a space as `%20` |
| `OTEL_SERVICE_NAME` | the name of this server in the pictures. Without it: `app.name` |
| `OTEL_TRACES_SAMPLER_ARG` | `0.1` follows only one of ten requests. For websites with many visitors |
| `OTEL_EXPORTER_OTLP_TRACES_ENDPOINT` | the whole address, when it does not end with `/v1/traces` |

## What is followed

- each visit of a `page` and an `api`, with its status and its time
- each command to a [database](database.md)
- each call of another server with [`http`](http.md), and so also calls of an AI
- each [`job`](jobs.md) and each `every 1 hour { }`

Asaan passes the number of the request on in the header `traceparent`. Other languages know this header too, so a server in Go or Java can be in the same picture.

When something goes wrong, the picture has the value `asaan.problem`. It is the same number that the visitor sees and that is in [`asaan logs`](commands.md#what-went-wrong-logs).

## What is not sent

Values stay with you. The service gets `/orders/{id}` and not `/orders/17`, `where email = ?` and not the email, and only the name of another server, not the address behind it. It does get texts that you write directly into your SQL.

## Good to know

- The visitor never waits for it. Every 5 seconds, Asaan sends what is there.
- When the service is away, your website goes on. Asaan says so once, keeps up to 4096 steps, and tries again.
- A request that reaches you with a `traceparent` belongs to that picture, and the first server decides if it is followed.
- Not followed: files in the folder `public`, [sockets](sockets.md), [streams](streams.md), emails and [Redis](redis.md).
