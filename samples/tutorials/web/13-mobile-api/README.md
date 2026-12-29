# An api for a phone app

You make the server part of an app for notes. The app can be made with anything, such as Flutter or Kotlin. It talks to your api with JSON.

A browser keeps a login in a cookie. An app uses a **token**: a long secret text that says who somebody is.

You should have done [A JSON api](https://asaan.devatstack.com/tutorials/6-json-api) and [Logins](https://asaan.devatstack.com/tutorials/9-logins).

## Step 1: make an account

Make a file `app.an`:

```js website file app.an
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  name: max 50
  email: unique, max 255
}

api POST "/api/signup" (name: string min 1 max 50, email: string email, password: string): User fails allow public limit 10 per hour {
  let clean = email.trim().lower()
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account", field: "email") }
  return try await db.insert<User>(name: name.trim(), email: clean, passwordHash: hash)
}
```

Run it with `asaan run app.an`. In a second terminal, do what the app would do:

```text
curl.exe -d "name=Ali" -d "email=ali@example.com" -d "password=blue-river-42" http://localhost:8080/api/signup
```

The answer is the new user as JSON. The hash of the password is not in it, because the field is `secret`.

## Step 2: get a token

Add these two:

```js website check file app.an
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  name: max 50
  email: unique, max 255
}

api POST "/api/signup" (name: string min 1 max 50, email: string email, password: string): User fails allow public limit 10 per hour {
  let clean = email.trim().lower()
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account", field: "email") }
  return try await db.insert<User>(name: name.trim(), email: clean, passwordHash: hash)
}

api POST "/api/token" (email: string, password: string): string fails allow public {
  return try await auth.token(email.trim().lower(), password, days: 30)
}

api GET "/api/me" (): User allow token {
  return user
}
```

Ask for a token:

```text
curl.exe -d "email=ali@example.com" -d "password=blue-river-42" http://localhost:8080/api/token
```

The answer is a long text in quotes. Copy it without the quotes, and send it in a header:

```text
curl.exe -H "Authorization: Bearer PUT-THE-TOKEN-HERE" http://localhost:8080/api/me
```

You see your own account. Try it again with a wrong token: the status is 401.

- `auth.token` checks the password. The token works for 30 days.
- `allow token` means: only with a good token. `user` is the person.

## Step 3: the notes, and signing out

This is the complete program:

```js website check file app.an
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  name: max 50
  email: unique, max 255
}

class Note {
  id: int
  userId: int
  text: string
}
table notes of Note {
  id: auto
  userId: owner
  text: max 500
}

// ---------- Accounts ----------

api POST "/api/signup" (name: string min 1 max 50, email: string email, password: string): User fails allow public limit 10 per hour {
  let clean = email.trim().lower()
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account", field: "email") }
  return try await db.insert<User>(name: name.trim(), email: clean, passwordHash: hash)
}

api POST "/api/token" (email: string, password: string): string fails allow public {
  return try await auth.token(email.trim().lower(), password, days: 30)
}

api DELETE "/api/token" () fails allow token {
  try await auth.endToken()
}

api GET "/api/me" (): User allow token {
  return user
}

// ---------- Notes ----------

api GET "/api/notes" (): [Note] fails allow token {
  return try await db.all<Note>()
}

api POST "/api/notes" (text: string min 1 max 500): Note fails allow token {
  return try await db.insert<Note>(text: text)
}

api DELETE "/api/notes/{id}" (id: int) fails allow token {
  let deleted = try await db.delete<Note>(id)
  if deleted == 0 {
    status(404)
    fail PublicError("There is no note {id}")
  }
}
```

Because of `userId: owner`, each user sees and deletes only their own notes.

| The app wants to | It sends |
|---|---|
| see the notes | `GET /api/notes` |
| add one | `POST /api/notes` with `{"text":"Buy milk"}` |
| delete one | `DELETE /api/notes/5` |
| sign out | `DELETE /api/token` |

Each of them needs the header `Authorization: Bearer ...`.

## In the app

- Send the password only once, to get the token. Never save the password.
- Keep the token in the safe store of the phone: Keychain on an iPhone, Keystore on Android.
- With the status 401, show the login again.
- Use only `https` addresses. See the tutorial [A finished program, and going online](https://asaan.devatstack.com/tutorials/8-online).

## Try it yourself

- Add `api PUT "/api/notes/{id}"` to change a note, with `db.update<Note>(id, text: text)`.
- Let the app ask for 20 notes at a time, with `page: int = 1` as an input.

## What you know now

| Word | It means |
|---|---|
| `auth.token(email, password, days: 30)` | checks the password and makes a token |
| `allow token` | only with a good token |
| `auth.endToken()` | the token stops working |

More is in the guide: [Tokens](https://asaan.devatstack.com/guide/tokens).

**Next:** [Jobs and webhooks](https://asaan.devatstack.com/tutorials/14-jobs-and-webhooks)
