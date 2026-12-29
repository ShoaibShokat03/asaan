# Several servers for one website

**This needs the next version of Asaan, after 0.9.2.**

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
| `cache.remove`, `cache.clear` | remove the value on all servers |
| `static page`, `keep` | are made again on all servers after a change |
| The mistakes of a [form](forms.md) | are shown, whichever server answers next |
| [Jobs](jobs.md) | run once, not once on each server |

Each server keeps its own values in `cache`. So `cache.get` can run its function once on each server.

Files that visitors upload are on the disk of one server. Keep them in a [storage service](storage.md). `asaan pause` holds one server.

## When Redis is away

The website goes on. Each server then works alone: a live message reaches only the visitors of the same server, and limits count on each server. It says so in its output, and once more when Redis is back. Live pages then connect again by themselves, so they show what is true now.

## Good to know

- The connection has no encryption. Keep Redis in the same private network as your servers, and never open it to the internet.
- Every message has a mark that only somebody with the `SECRET_KEY` can make. A server ignores all others.
- Two websites with another `SECRET_KEY` can share one Redis.
- While you put a new version on the servers one by one, sockets of the old and the new version do not hear each other. Live messages do.
- 64 copies on other servers can be counted. With `cores: 8`, that is 8 more servers.
