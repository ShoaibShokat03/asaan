# Redis

**This needs the next version of Asaan, after 0.9.2.**

[Redis](https://redis.io) keeps small values in memory, and many servers can share them. You need it only with two or more servers. With one server, use the [cache](cache.md) of Asaan.

```js check
import { Redis } from "asaan/redis"

let redis = Redis(env("REDIS_URL") ?? "localhost", start: "shop:")

try await redis.set("greeting", "Salam", seconds: 60)
print((try await redis.get("greeting")) ?? "nothing")
let visits = try await redis.add("visits")
print("{visits} visits")
```

The address looks like `localhost:6379`, or `redis://name:password@host:6379/0`. `start` is put before every key, so two programs can share one Redis.

| Write | What it does |
|---|---|
| `redis.get(key)` | the text, or `null` |
| `redis.set(key, value, seconds: 60)` | keeps it. Without `seconds`, for always |
| `redis.remove(key)` | forgets it |
| `redis.has(key)` | is it there? |
| `redis.add(key, by: 1, seconds: 60)` | adds to a number that all servers share |
| `redis.lock("bills", 60)` | `true` for only one server. For work that must not run two times |
| `redis.run("LPUSH", "jobs", "one")` | any other command. Write the whole key here, `start` is not added |

- Asaan connects at the first use, and again when the connection broke.
- The connection has no encryption. So keep Redis in the same private network as your program, and never open it to the internet.
- To let several servers of one website work together, you do not need this library. See [Several servers](many-servers.md).
