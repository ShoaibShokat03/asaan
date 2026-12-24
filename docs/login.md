# Logins

A complete website with accounts, private notes and an admin page is in `samples/12-private-notes.an`.

## The account

Name one class `User` and give it a table. That is the account of your website.

```js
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
```

A `secret` field can only go to `auth.check` and to the database. Showing it, comparing it or copying it does not
compile, and it is left out of JSON.

## Who can use a page or an api

```js
page "/notes" () allow user { heading("Notes of {user.email}") }
page "/admin" () allow role("admin") { heading("Admin") }
api GET "/api/me" (): User allow user { return user }
```

- Inside them, `user` is the signed-in `User`, read from the database for this visit.
- A visitor who is not signed in goes from a page to `/login`, which you write yourself with `allow public`.
  An `api` answers 401. A wrong role gives 403.
- In an `allow public` page or api, `try await auth.user()` gives the `User`, or `null`.

## Sign up, sign in, sign out

```js
api POST "/signup" (email: string, password: string) fails allow public {
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: email, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let user = try await db.one<User>(sql"select * from users where email = {email}")
  let right = try await auth.check(password, user?.passwordHash, login: email)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}
```

- `auth.hash` refuses passwords that are shorter than 8 letters or easy to guess, with a message for the visitor.
- `auth.check` also takes `null` for the hash, and then needs the same time. So call it before you look whether the user
  exists, as above. After too many wrong tries it fails with "Too many tries", also for the right password.
- `goTo` in `auth.signIn` is where to go when the visitor did not come from another page. Leave it out in an api for
  programs.
- `auth.signOut(everywhere: true)` ends the sessions in all browsers of this user.
- `signIn` and `signOut` work only in an `api` that is not GET.

## Mobile apps and other programs: tokens

A browser remembers a login with a cookie. An app gets a token instead, keeps it, and sends it with every call.

```js
api POST "/token" (email: string, password: string): string fails allow public limit 10 per minute {
  return try await auth.token(email, password, days: 30)
}
api GET "/me" (): User allow token { return user }
```

- `auth.token` checks the password, with the same limit on wrong tries as `auth.check`. A wrong email or password fails with a
  message for the visitor.
- The app sends the header `Authorization: Bearer <token>`. Without a good token, it gets 401.
- With `allow token`, `user` works as with `allow user`, also for tables with an `owner`.
- A token is as secret as a password: use `https`, and never put it in an address.

A complete example is in `samples/25-tokens-api.an`.

## One rule for many pages

```js
group "/admin" allow role("admin") {
  page "/orders" () { heading("Orders") }
  page "/people" () { heading("People") }
}
```

These are the pages `/admin/orders` and `/admin/people`. The rule is written once, so you cannot forget it on one page. Inside the
group, `allow` is left out.

## Rows that belong to someone

Write `owner` at the field that holds the id of the user:

```js
class Note {
  id: int
  userId: int
  text: string
}
table notes of Note {
  id: auto
  userId: owner
}
```

- `db.insert<Note>(text: text)` inside `allow user` gives the row to `user`.
- Every other command on `notes` must have `user_id = {user.id}` after `where`. Forgetting it does not compile:

```js
try await db.run(sql"delete from notes where id = {id} and user_id = {user.id}")
```

- When everyone may use the rows, say so: `db.all<Note>(sql"select * from notes", anyUser: true)`.

This catches a forgotten check. It does not understand all of SQL, so still read your more special commands with care.

## A new password

Save the new hash and sign in again. All other sessions of this user end by themselves:

```js
api POST "/password" (old: string, password: string) fails allow user {
  if !(try await auth.check(old, user.passwordHash, login: user.email)) { fail PublicError("The old password is wrong") }
  let hash = try await auth.hash(password)
  try await db.run(sql"update users set password_hash = {hash} where id = {user.id}")
  try await auth.signIn(user, goTo: "/")
}
```

For a forgotten password, `auth.resetCode(user)` gives a code that works for one hour, and only until the password
changes. Send it to the email address of the user, and never show it. `auth.userOfCode(code)` gives the `User`, or `null`:

```js
let user = try await auth.userOfCode(code)
if user == null { fail PublicError("This link is too old. Ask for a new one") }
```

## On a real server

- Browsers keep the login cookies only over HTTPS, or on `http://localhost`. See [HTTPS](guide/https.md)
  and [Going online](guide/online.md).
- Set `TRUSTED_PROXIES=1` when exactly one such server is in front. Then the limit on wrong tries counts each visitor.
- Asaan makes its own tables `asaan_sessions`, `asaan_user_tokens`, `asaan_keys` and `asaan_codes`. They hold no passwords and no usable cookies.
