# Two-step login

With two-step login, a password alone is not enough. The visitor also types a code of 6 digits from an app on the phone, such as Google Authenticator.

```js website check
class User {
  id: int
  email: string
  secret passwordHash: string
  secret codeSecret: string? = null
  codeOn: bool = false
}
table users of User {
  id: auto
  email: unique, max 255
}

page "/login" () allow public { heading("Sign in") }

page "/" () allow user { heading("Hello {user.email}, two steps: {user.codeOn}") }

page "/two-step" () allow user {
  if user.codeOn { goTo("/") } else {
    text("Scan this with the app on your phone, and then type the code")
    raw(auth.codeImage(user.codeSecret, name: user.email))
  }
}

api POST "/signup" (email: string, password: string) fails allow public {
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: email, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

api POST "/two-step/start" () fails allow user {
  if user.codeOn { fail PublicError("Two-step login is already on") }
  let secret = auth.newCode()
  try await db.run(sql"update users set code_secret = {secret} where id = {user.id}")
  try await auth.signIn(user, goTo: "/two-step") // a new secret ends all older logins, so sign in again
}

api POST "/two-step/on" (code: string) fails allow user {
  if !(try await auth.checkCode(code, user.codeSecret, login: user.email)) { fail PublicError("Wrong code") }
  try await db.run(sql"update users set code_on = true where id = {user.id}")
  goTo("/")
}

api POST "/login" (email: string, password: string, code: string = "") fails allow public {
  let user = try await db.one<User>(sql"select * from users where email = {email}")
  let right = try await auth.check(password, user?.passwordHash, login: email)
  if !right || user == null { fail PublicError("Wrong email or password") }
  if user.codeOn {
    if !(try await auth.checkCode(code, user.codeSecret, login: user.email)) { fail PublicError("Wrong code") }
  }
  try await auth.signIn(user, goTo: "/")
}
```

1. `auth.newCode()` makes the secret of one user. Save it in a `secret` field.
2. `auth.codeImage(secret, name: user.email)` gives a QR picture of it. Show it with `raw(...)`, only to that user, and only until `codeOn` is true.
3. The user scans the picture and types the first code. Only then set `codeOn`.
4. From then on, `auth.checkCode(code, user.codeSecret, login: user.email)` must be true **before** `auth.signIn`.

- A code works once, for about 30 seconds, and also one step earlier or later. The clock of the server must be right.
- Spaces in the code are allowed. Without a saved secret, the answer is always `false`.
- After 10 wrong codes for one account, it fails with "Too many tries", also for the right code. Then there is one more try every 10 minutes. A restart of the website forgets the count.
- A new secret ends all logins of the user, like a new password. So call `auth.signIn` again after you save it.
- `auth.checkCode` cannot be used inside `db.transaction`.
- Somebody who loses the phone cannot sign in. Decide how you help them before you turn this on.
