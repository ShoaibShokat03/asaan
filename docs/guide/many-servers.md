# Several servers for one website

One server is enough for most websites. Use [all cores](settings.md#all-cores) first. When you still need more, or when the website must go on while one computer is off, run the same program on several computers, with a load balancer before them.

Your code stays the same. Write this into `.env` on every server:

```
DATABASE_URL=postgres://shop:password@10.0.0.5/shop
SECRET_KEY=a long text that nobody can guess
SHARED_REDIS=redis://10.0.0.6:6379
```

- All three must be the same on every server.
- The database must be PostgreSQL or MySQL. SQLite is a file on one computer.
- `SHARED_REDIS` needs [Redis](https://redis.io) 5 or newer, or Valkey. With a password: `redis://name:password@10.0.0.6:6379`. Write `@` in a password as `%40`.

## What works together

| What | With several servers |
|---|---|
| [Logins](logins.md) | a visitor is signed in on all of them |
| [Live messages](live-screens.md) and [sockets](sockets.md) | reach the visitors of all servers |
| `online`, `onlineCount`, `isOnline` | count the visitors of all servers |
| `limit 5 per minute`, wrong passwords | are counted together |
| [`cache.get`](cache.md) | one server makes the value, and the others take it |
| `cache.remove`, `cache.clear` | remove the value on all servers |
| `static page`, `keep` | are made again on all servers after a change |
| The mistakes of a [form](forms.md) | are shown, whichever server answers next |
| [Jobs](jobs.md) | run once, not once on each server |
| [`every 1 hour { }`](jobs.md#at-fixed-times-every) | runs on one server each time |
| [`asaan pause`](pause.md) | closes and opens all servers |

Files that visitors upload are on the disk of one server. Keep them in a [storage service](storage.md).

## The cache of all servers

**This needs the next version of Asaan, after 0.9.4.**

```js website check
async fn loadPrices(): [string] {
  await sleep(2000) // slow work
  return ["Tea 2.50", "Cake 4.00"]
}

page "/" () allow public {
  let prices = try await cache.get("prices", minutes: 10, () => loadPrices())
  for price in prices { text(price) }
}
```

Ten servers and a thousand visitors: `loadPrices` runs once. The others wait for it, and then all have the same answer.

- When the server that works on it goes off, another one takes over after some seconds.
- A server that starts finds the values that are already there.
- `cache.remove("prices")` while the value is being made: it is not kept, because it can already be old.
- A value of more than 2 MB does not go to the others. Each server makes its own.
- A server waits at most 10 seconds for the value of another one. Then it makes its own.
- After you change your program, it makes new values. It never reads those of the program before.

## Work at fixed times

**This needs the next version of Asaan, after 0.9.4.**

`every 1 hour { }` runs on one of the servers, and never on two at the same time. If this server is off, another one does it the next time.

For work that must not be lost, such as sending bills, use [`job ... every "1 day"`](jobs.md#at-fixed-times-every). It keeps its time in the database.

## One pause for all

**This needs the next version of Asaan, after 0.9.4.**

```text
asaan pause site.an "Back at 9 o'clock"
asaan resume site.an
```

Type it on any one server. All of them follow within about three seconds, and `asaan resume` can be typed on another one. The [secret address](pause.md#look-at-it-yourself) works on all of them.

- Each server writes the file `app.pause` into its folder. So it stays closed after a restart, and while Redis is away. It needs the right to write there.
- A server that was off meanwhile follows at its next start, within a second or two.

## When Redis is away

The website goes on. Each server then works alone, says so in its output, and once more when Redis is back:

| What | While Redis is away | When it is back |
|---|---|---|
| Live messages, sockets | reach only the visitors of the same server | pages connect again by themselves, so they show what is true now |
| Limits | count on each server | count together |
| `cache.get` | each server makes its own value | old values are forgotten, and new ones are shared |
| `every` | runs on **each** server | runs on one |
| `asaan pause`, `asaan resume` | only the server where you type it. A closed one stays closed | the others follow |
| `job`, logins | no change, because they are in the database | |

## Which server is slow?

[`app.traces()`](traces.md) shows each request as one picture, through all servers and their databases.

## Good to know

- The connection has no encryption, and the values of `cache.get` can be read in Redis. Keep Redis in the same private network as your servers, and never open it to the internet.
- Every message has a mark that only somebody with the `SECRET_KEY` can make. A server ignores all others.
- Two websites with another `SECRET_KEY` can share one Redis.
- While you put a new version on the servers one by one, sockets of the old and the new version do not hear each other, and each version has its own values in `cache`. Live messages do.
- 64 copies on other servers can be counted. With `cores: 8`, that is 8 more servers.
