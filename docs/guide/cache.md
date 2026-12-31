# Cache: keep an answer for a while

Some work is slow, and the answer is the same for many visitors. Do it once, and keep the answer for some minutes:

```js website check
class Product {
  id: int
  name: string
  sold: int
}
table products of Product { id: auto }

async fn loadTop(): [Product] fails {
  return try await db.all<Product>(sql"select * from products order by sold desc limit 10")
}

page "/" () allow public {
  let top = try await cache.get("top", minutes: 10, () => loadTop())
  heading("Our best products")
  for product in top { text(product.name) }
}
```

The first visitor waits for `loadTop`. For the next 10 minutes, everybody gets the same answer at once.

| Write | Does |
|---|---|
| `try await cache.get("top", minutes: 10, () => loadTop())` | gives the kept answer, or gets a new one |
| `cache.remove("top")` | forgets this answer. Do this after a change |
| `cache.clear()` | forgets everything |

- `"top"` is a name that you choose. For different answers, use different names: `"product {id}"`.
- **Never keep private data of one user under a name that all users share.** Write the id in the name: `"notes {user.id}"`.
- When the work fails, nothing is kept.
- The answers are in the memory of the program. They are gone when it stops.
- With [more cores](settings.md#all-cores), each copy of your website has its own cache. `cache.remove` and `cache.clear` work for all of them.
- With `SHARED_REDIS`, all copies on [all servers](many-servers.md#the-cache-of-all-servers) share one cache, and it stays after a restart. This needs the next version of Asaan, after 0.9.4.
- Do not start with a cache. A page with a good `sql` command is often fast enough.
