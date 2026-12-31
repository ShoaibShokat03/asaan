Write a website with users (id, email, secret password, role with the normal value "user"). The page /admin is only for the role "admin". It shows the email of all users. There is a page /login for everybody.

## Answer

```js
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }
page "/login" () allow public { heading("Sign in") }
page "/admin" () allow role("admin") {
  heading("All users")
  for one in try await db.all<User>() { text(one.email) }
}
```

## Tests

```js
test "only for admins" {
  let boss = try await db.insert<User>(email: "boss@x.pk", password: "x", role: "admin")
  let ali = try await db.insert<User>(email: "ali@x.pk", password: "x")
  expect(!(try await visit("/admin")).text.contains("boss@x.pk"))
  expect((try await visit("/admin", user: boss)).text.contains("ali@x.pk"))
  expect(!(try await visit("/admin", user: ali)).text.contains("boss@x.pk"))
}
```
