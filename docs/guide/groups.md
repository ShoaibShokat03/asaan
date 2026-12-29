# Groups: many pages with the same start

Pages that belong together often have the same start of the address, and the same rule for who may come in. Write both once:

```js website check
class User {
  id: int
  email: string
  secret passwordHash: string
  role: string = "user"
}
table users of User {
  id: auto
  email: unique, max 255
}

page "/login" () allow public { title("Sign in") }
group "/admin" allow role("admin") {
  page "/orders" () { title("Orders") }
  page "/people" () { title("People") }
  api POST "/clean" () { print("Cleaning") }
}
```

- The addresses are `/admin/orders`, `/admin/people` and `/admin/clean`.
- `allow` of the group counts for everything inside. So you cannot forget it on a new page.

## Rules for the whole group

**This needs the next version of Asaan, after 0.9.2.** Until then, write `limit` and `from` on each `api`.

```js website check
class User {
  id: int
  email: string
  secret passwordHash: string
  role: string = "user"
}
table users of User {
  id: auto
  email: unique, max 255
}

page "/login" () allow public { title("Sign in") }
group "/api" allow user limit 100 per minute {
  before (request) { print("A visit to {request.path()}") }
  api GET "/orders" (): [int] { return [1, 2] }

  group allow role("admin") {
    api DELETE "/orders/{id}" (id: int) { print("Deleted {id}") }
  }
}
```

- `limit 100 per minute`: all addresses in the group count together, for each visitor. An `api` can have its own `limit` too. Then both count.
- `from "https://shop.example.com"`: which other websites may use every `api` in the group. Pages do not change. See [Other websites](server.md#calls-from-other-websites-from).
- [`before` and `after`](before.md) run around everything in the group.
- A group can be without an address. Then it is only for the rules: the address above is `/api/orders/{id}`.
- An inner group can have its own `allow`, but only a stricter one: `allow user` inside `allow public`, or `allow role("admin")` inside
  `allow user`. Without `allow` it has the rule of the outer group.

More about `allow`: [Logins](logins.md#who-may-come-in).
