# Logins

With a login, your website knows who the visitor is. Asaan has the difficult parts ready: safe passwords, the login cookie, and a limit on wrong
tries. You write the forms.

A complete website with accounts and private notes is made step by step in The tutorial [Logins, and private notes](../tutorials/9-logins.md).

## The account

Name one class `User`, and give it a table. This is the account of your website:

```js check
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

You never save the password itself. You save a **hash**: a text that is made from the password, and cannot be turned back into it.

`secret` protects a field. It can only go to `auth.check` and to the database. To show it, compare it or copy it does not compile, and JSON
leaves it out.

## Who may come in

Every `page` and `api` says who can use it:

| Write | Who |
|---|---|
| `allow public` | everybody |
| `allow user` | everybody who is signed in |
| `allow role("admin")` | users whose `role` is `"admin"` |
| `allow token` | an app that sends a [token](tokens.md) |

```text
page "/notes" () allow user { heading("Notes of {user.email}") }
page "/admin" () allow role("admin") { heading("Admin") }
```

These lines need the class `User` from above. `user` is the person who is signed in. It is read from the database for every
visit.

What happens to the others:

| | Page | `api` |
|---|---|---|
| Not signed in | goes to `/login` | status 401 |
| Signed in, but the wrong role | status 403 | status 403 |

You write the page `/login` yourself, with `allow public`. After the login, the visitor comes back to the page that they wanted.

In a public page, ask who is there:

```text
let person = try await auth.user()
if person != null { text("Hello {person.email}") }
```

`auth.user()` gives a `User?`. It is `null` for a visitor who is not signed in.

## Sign up, sign in, sign out

```js website
class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

page "/login" () allow public {
  heading("Welcome")
  raw(html"""
    <form method="post" action="/login">
      <input name="email" type="email" aria-label="Email" required>
      <input name="password" type="password" aria-label="Password" required>
      <button>Sign in</button>
      <button formaction="/signup">Make an account</button>
    </form>
    """)
}

page "/" () allow user {
  heading("Hello {user.email}")
  raw(html"<form method='post' action='/logout'><button>Sign out</button></form>")
}

api POST "/signup" (email: string email, password: string) fails allow public {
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

```visit
GET /
303 /login
```

- **`auth.hash(password)`** makes the hash. It refuses a password with fewer than 8 letters, and one that is easy to guess. The visitor sees why.
- **`auth.check(password, hash, login: email)`** says if the password is right. The hash may be `null`. Call it **before** you look if the user
  exists, as above. Then nobody can find out which emails have an account. After too many wrong tries it fails with "Too many tries".
- **`auth.signIn(user, goTo: "/")`** starts the login. `goTo` is the page for visitors who did not want another page first.
- **`auth.signOut()`** ends it. `auth.signOut(everywhere: true)` ends it in all browsers of this user.

In an `api`, `signIn` and `signOut` do not work with GET. Use POST and a form, not a link.

## Rows that belong to someone

Most tables have rows that only their owner may see. Write `owner` at the field with the id of the user:

```text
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

Now the database keeps each user to their own rows. Inside `allow user`:

| Write | What it does |
|---|---|
| `db.insert<Note>(text: text)` | saves the row for `user`. You do not write `userId` |
| `db.all<Note>()` | only the rows of `user` |
| `db.one<Note>(id)` | the row, or `null` when it belongs to someone else |
| `db.update<Note>(id, text: text)` | changes only a row of `user` |
| `db.delete<Note>(id)` | deletes only a row of `user` |

A [condition in normal code](database.md#find-rows-without-sql) also finds only the rows of `user`: `db.all<Note>((note) => note.text.contains(word))`.

When you write SQL yourself, `user_id = {user.id}` must be in it. If you forget it, the program does not compile:

```text
let found = try await db.all<Note>(sql"select * from notes where user_id = {user.id} and text like {"%{word}%"}")
```

Sometimes everybody may see the rows, for example on an admin page. Then say so: `db.all<Note>(anyUser: true)`.

Do all people of one company share the rows? Then use [`company`](companies.md).

This catches a forgotten check. It does not understand every possible SQL command, so read your special ones with care.

## The first admin

Nobody can choose the role `admin` in a form, and that is right. Do not add `role` to the inputs of `/signup`. Put your own email in the
[`.env` file](env.md) instead:

```text
let role = if email == env("ADMIN") { "admin" } else { "user" }
let user = try await db.insert<User>(email: email, passwordHash: hash, role: role)
```

Make your own account at once when the website is new. Asaan does not check that an email address belongs to the visitor.

## Change the password

Save the new hash, and sign in again. All other logins of this user end by themselves:

```text
api POST "/password" (old: string, password: string) fails allow user {
  let right = try await auth.check(old, user.passwordHash, login: user.email)
  if !right { fail PublicError("The old password is wrong") }
  let hash = try await auth.hash(password)
  try await db.update<User>(user.id, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}
```

## A forgotten password

`auth.resetCode(user)` gives a code for one user. It works for one hour, and only until the password changes. `auth.userOfCode(code)` gives that `User`, or
`null` when the code is wrong or too old.

The code must go to the email address of the user. Send it with [`email.send`](email.md), in a [job](jobs.md). Never show the code on the page: then everybody could take every account.

## On a real server

- Browsers keep the login only over `https`, or on `http://localhost`. So the website needs [`https`](https.md), or [Caddy](online.md) in front.
- Set `TRUSTED_PROXIES=1` when exactly one such server is in front. Then the limit on wrong tries counts each visitor alone.
- Asaan makes four tables for itself: `asaan_sessions`, `asaan_user_tokens`, `asaan_keys` and `asaan_codes`. There are no passwords in them.

For accounts of Google, GitHub, Microsoft and Facebook, see [Login with Google](outside-logins.md). There is no code by SMS. For a code from an app on the phone, see [Two-step login](two-step.md).
