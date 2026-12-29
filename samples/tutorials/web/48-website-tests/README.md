# 48. Tests for a website

You change one line, and somewhere else something breaks. A test finds it in a second, before your visitors do. You write tests that open pages, send forms and try to break in.

Do [Logins](https://asaan.devatstack.com/tutorials/9-logins) first.

## Step 1: open a page

```js website file notes.an
class User {
  id: int
  email: string
  secret passwordHash: string
}

table users of User {
  id: auto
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
  text: max 200
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
}

api POST "/login" (email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

page "/" () allow user {
  heading("My notes")
  for note in try await db.all<Note>((note) => note.userId == user.id) { link(note.text, to: "/note/{note.id}") }
  form(to: "/note") {
    input(label: "New note", name: "text")
    button("Save")
  }
}

page "/note/{id}" (id: int) allow user {
  let note = try await db.one<Note>((note) => note.id == id && note.userId == user.id)
  if note == null {
    status(404)
    fail PublicError("There is no such note")
  }
  heading(note.text)
}

api POST "/note" (text: string min 1 max 200) fails allow user {
  try await db.insert<Note>(userId: user.id, text: text)
  goTo("/")
}

// ---------- Tests ----------

test "a stranger comes to the login" {
  expect((try await visit("/")).path == "/login")
}

test "the login page has its fields" {
  let page = try await visit("/login")
  expect(page.status == 200)
  expect(page.text.contains("Password"))
}
```

```visit
GET /
303 /login

GET /login
200 text/html
Password
```

Run it with `asaan test notes.an`:

```text
ok    a stranger comes to the login
ok    the login page has its fields

2 passed, 0 failed
```

- `visit` opens a page, without a browser and without a server.
- `page.path` is where the visitor is at the end. A stranger asks for `/` and lands at `/login`. That is right, so the test wants it.
- `page.text` has only the words that people see.

## Step 2: forms, and somebody who is signed in

```js website file notes.an
class User {
  id: int
  email: string
  secret passwordHash: string
}

table users of User {
  id: auto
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
  text: max 200
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
}

api POST "/login" (email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

page "/" () allow user {
  heading("My notes")
  for note in try await db.all<Note>((note) => note.userId == user.id) { link(note.text, to: "/note/{note.id}") }
  form(to: "/note") {
    input(label: "New note", name: "text")
    button("Save")
  }
}

page "/note/{id}" (id: int) allow user {
  let note = try await db.one<Note>((note) => note.id == id && note.userId == user.id)
  if note == null {
    status(404)
    fail PublicError("There is no such note")
  }
  heading(note.text)
}

api POST "/note" (text: string min 1 max 200) fails allow user {
  try await db.insert<Note>(userId: user.id, text: text)
  goTo("/")
}

// ---------- Tests ----------

test "a stranger comes to the login" {
  expect((try await visit("/")).path == "/login")
}

test "the login page has its fields" {
  let page = try await visit("/login")
  expect(page.status == 200)
  expect(page.text.contains("Password"))
}

async fn person(email: string): User fails {
  let hash = try await auth.hash("seven green cups")
  return try await db.insert<User>(email: email, passwordHash: hash)
}

test "a note is saved" {
  let sara = try await person("sara@example.com")
  let page = try await visit("/note", send: { "text": "Buy milk" }, user: sara)
  expect(page.path == "/")
  expect(page.text.contains("Buy milk"))
}

test "an empty note is refused" {
  let omar = try await person("omar@example.com")
  expect((try await visit("/note", send: { "text": "" }, user: omar)).status == 400)
  expect(try await db.count<Note>((note) => note.userId == omar.id) == 0)
}

test "code in a note stays text" {
  let ali = try await person("ali@example.com")
  let page = try await visit("/note", send: { "text": "<b>hello</b>" }, user: ali)
  expect(page.html.contains("&lt;b&gt;hello"))
}
```

- The tests have an empty database of their own. Your real data is never touched.
- `user: sara` signs her in for this visit.
- `send` is the form. After it, the test looks if the note is on the page.
- The tests share one database, from top to bottom. So each one makes a person of its own, and none depends on another.
- `<b>hello</b>` in a note must stay a text. If it became bold, somebody could put their own code into your page. Asaan takes care of it, and the test makes sure that it stays like that.

## Step 3: try to break in

These tests are the most valuable ones:

```js website file notes.an
class User {
  id: int
  email: string
  secret passwordHash: string
}

table users of User {
  id: auto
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
  text: max 200
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
}

api POST "/login" (email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

page "/" () allow user {
  heading("My notes")
  for note in try await db.all<Note>((note) => note.userId == user.id) { link(note.text, to: "/note/{note.id}") }
  form(to: "/note") {
    input(label: "New note", name: "text")
    button("Save")
  }
}

page "/note/{id}" (id: int) allow user {
  let note = try await db.one<Note>((note) => note.id == id && note.userId == user.id)
  if note == null {
    status(404)
    fail PublicError("There is no such note")
  }
  heading(note.text)
}

api POST "/note" (text: string min 1 max 200) fails allow user {
  try await db.insert<Note>(userId: user.id, text: text)
  goTo("/")
}

// ---------- Tests ----------

test "a stranger comes to the login" {
  expect((try await visit("/")).path == "/login")
}

test "the login page has its fields" {
  let page = try await visit("/login")
  expect(page.status == 200)
  expect(page.text.contains("Password"))
}

async fn person(email: string): User fails {
  let hash = try await auth.hash("seven green cups")
  return try await db.insert<User>(email: email, passwordHash: hash)
}

test "a note is saved" {
  let sara = try await person("sara@example.com")
  let page = try await visit("/note", send: { "text": "Buy milk" }, user: sara)
  expect(page.path == "/")
  expect(page.text.contains("Buy milk"))
}

test "an empty note is refused" {
  let omar = try await person("omar@example.com")
  expect((try await visit("/note", send: { "text": "" }, user: omar)).status == 400)
  expect(try await db.count<Note>((note) => note.userId == omar.id) == 0)
}

test "code in a note stays text" {
  let ali = try await person("ali@example.com")
  let page = try await visit("/note", send: { "text": "<b>hello</b>" }, user: ali)
  expect(page.html.contains("&lt;b&gt;hello"))
}

test "nobody can read the note of somebody else" {
  let zoya = try await person("zoya@example.com")
  let bilal = try await person("bilal@example.com")
  let note = try await db.insert<Note>(userId: zoya.id, text: "A secret")
  expect((try await visit("/note/{note.id}", user: zoya)).status == 200)
  expect((try await visit("/note/{note.id}", user: bilal)).status == 404)
}

test "a wrong password" {
  let hina = try await person("hina@example.com")
  let page = try await visit("/login", send: { "email": "hina@example.com", "password": "wrong" })
  expect(page.status == 400)
  expect((try await visit("/login", send: { "email": hina.email.upper(), "password": "seven green cups" })).path == "/")
}
```

- Bilal knows the address of a note that belongs to Zoya. He must get 404. **For each page with an `{id}`, write a test like this.** It is the most common hole in websites: somebody changes the number in the address.
- To see that the test is good, take `&& note.userId == user.id` out of the page, and run it again. It must fail. A test that never fails says nothing.

## What to test

| Yes | No |
|---|---|
| who may see and change what | that a heading is blue |
| wrong and empty inputs | what Asaan itself does, such as `sort` |
| money and dates | each word on a page. You would change the test all the time |
| each mistake that you had once | |

The parts of a page that move in the browser do not run in `visit`. Try those by hand.

## Common mistakes

| What you see | Why |
|---|---|
| "already used" in a test | two tests make the same person. The database is shared |
| a test is good alone, and bad with the others | it depends on what another one left |

## Try it yourself

- Write a test that a note with 201 letters is refused.
- Add a button that deletes a note. First write the test that Bilal cannot delete a note of Zoya.

## What you learned

`visit`, forms and users in tests, trying to break in, and how to know that a test is good.

Next: [A website that runs for years](https://asaan.devatstack.com/tutorials/49-runs-for-years).
