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

More about `allow`: [Logins](logins.md#who-may-come-in).
