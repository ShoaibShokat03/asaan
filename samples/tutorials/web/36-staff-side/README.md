# 36. A staff side: who may do what

The owner of a shop sees more than a visitor. You make a part of a website that only admins can open. You learn how the first admin comes, how others get the right, and how to see later who did what.

Do [Logins, and private notes](https://asaan.devatstack.com/tutorials/9-logins) first.

## Step 1: a door that is closed

Make a file `.env` beside your program, with your own email:

```text file .env
ADMIN=owner@example.com
```

```js website file staff.an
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

layout (content: html, title: string) {
  title("{title} - Noor Bakery")
  menu("Noor Bakery") { link("Home", to: "/") }
  section { raw(content) }
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  heading("New here?", level: 2)
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Make an account", kind: "plain")
  }
}

api POST "/signup" (email: string email, password: string min 8) fails allow public limit 10 per hour {
  let address = email.lower()
  let role = if address == env("ADMIN") { "admin" } else { "user" }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: address, passwordHash: hash, role: role)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let address = email.lower()
  let user = try await db.one<User>((user) => user.email == address)
  let right = try await auth.check(password, user?.passwordHash, login: address)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}

page "/" () allow user {
  heading("Hello {user.email}")
  if user.role == "admin" { link("People", to: "/staff/people", kind: "main") }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

group "/staff" allow role("admin") {
  page "/people" () {
    heading("People")
    for person in try await db.all<User>(sort: "email", take: 200) {
      row {
        text(person.email)
        badge(person.role, kind: if person.role == "admin" { "good" } else { "info" })
      }
    }
  }
}
```

```visit
POST /signup email=owner@example.com&password=blue-tea-42
303 /

GET /staff/people
200 text/html
owner@example.com

POST /logout x=1
303 /login

POST /signup email=ali@example.com&password=green-tea-42
303 /

GET /staff/people
403 text/html
```

- `role` is a field of the user. Nobody can send it with the form: `/signup` has no such input.
- **The first admin** is the person with the email in `.env`. Make this account at once when the website is new, before somebody else takes the email.
- `group "/staff" allow role("admin")` puts one rule before everything inside. A page that you add there next year is closed too, also when you forget to think about it.
- `if user.role == "admin"` on the first page only hides the link. The door is the `allow`. Hiding a link protects nothing.

## Step 2: make others an admin

```js website file staff.an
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

layout (content: html, title: string) {
  title("{title} - Noor Bakery")
  menu("Noor Bakery") { link("Home", to: "/") }
  section { raw(content) }
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  heading("New here?", level: 2)
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Make an account", kind: "plain")
  }
}

api POST "/signup" (email: string email, password: string min 8) fails allow public limit 10 per hour {
  let address = email.lower()
  let role = if address == env("ADMIN") { "admin" } else { "user" }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: address, passwordHash: hash, role: role)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let address = email.lower()
  let user = try await db.one<User>((user) => user.email == address)
  let right = try await auth.check(password, user?.passwordHash, login: address)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}

page "/" () allow user {
  heading("Hello {user.email}")
  if user.role == "admin" { link("People", to: "/staff/people", kind: "main") }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

group "/staff" allow role("admin") {
  page "/people" () {
    heading("People")
    for person in try await db.all<User>(sort: "email", take: 200) {
      row {
        text(person.email)
        badge(person.role, kind: if person.role == "admin" { "good" } else { "info" })
        if person.id != user.id {
          form(to: "/staff/role/{person.id}") {
            button(if person.role == "admin" { "Make a normal user" } else { "Make an admin" }, kind: "plain")
          }
        }
      }
    }
  }

  api POST "/role/{id}" (id: int) fails {
    if id == user.id { fail PublicError("You cannot change your own role") }
    let person = try await db.one<User>(id)
    if person == null { fail PublicError("This person is gone") }
    let role = if person.role == "admin" { "user" } else { "admin" }
    try await db.update<User>(id, role: role)
    goTo("/staff/people")
  }
}
```

```visit
POST /signup email=owner@example.com&password=blue-tea-42
303 /

POST /staff/role/1 x=1
400 text/html
You cannot change your own role

POST /logout x=1
303 /login

POST /signup email=ali@example.com&password=green-tea-42
303 /

POST /staff/role/2 x=1
403 text/html
```

- Nobody can change their own role. So there is always one admin left: the last one cannot take the right away from themself.
- Ali tries to become an admin by sending the form without the page. The answer is 403: known, but not allowed.
- The new role counts at the next click. `user` is read from the database for every visit.

## Step 3: who did what?

With more than one admin, somebody asks one day: "Who changed that?"

```js website file staff.an
app.zone("+05:00") // the clock of Pakistan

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

class Action {
  id: int
  who: string
  what: string
  at: time
}

table actions of Action {
  id: auto
  at: now
}

layout (content: html, title: string) {
  title("{title} - Noor Bakery")
  menu("Noor Bakery") { link("Home", to: "/") }
  section { raw(content) }
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  heading("New here?", level: 2)
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Make an account", kind: "plain")
  }
}

api POST "/signup" (email: string email, password: string min 8) fails allow public limit 10 per hour {
  let address = email.lower()
  let role = if address == env("ADMIN") { "admin" } else { "user" }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: address, passwordHash: hash, role: role)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let address = email.lower()
  let user = try await db.one<User>((user) => user.email == address)
  let right = try await auth.check(password, user?.passwordHash, login: address)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}

page "/" () allow user {
  heading("Hello {user.email}")
  if user.role == "admin" { link("People", to: "/staff/people", kind: "main") }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

group "/staff" allow role("admin") {
  page "/people" () {
    heading("People")
    for person in try await db.all<User>(sort: "email", take: 200) {
      row {
        text(person.email)
        badge(person.role, kind: if person.role == "admin" { "good" } else { "info" })
        if person.id != user.id {
          form(to: "/staff/role/{person.id}") {
            button(if person.role == "admin" { "Make a normal user" } else { "Make an admin" }, kind: "plain")
          }
        }
      }
    }
    heading("What happened", level: 2)
    for action in try await db.all<Action>(sort: "-id", take: 50) {
      text("{action.at.format("d MMM, HH:mm")}: {action.who} {action.what}")
    }
  }

  api POST "/role/{id}" (id: int) fails {
    if id == user.id { fail PublicError("You cannot change your own role") }
    let person = try await db.one<User>(id)
    if person == null { fail PublicError("This person is gone") }
    let role = if person.role == "admin" { "user" } else { "admin" }
    try await db.transaction {
      try await db.update<User>(id, role: role)
      try await db.insert<Action>(who: user.email, what: "made {person.email} {role}")
    }
    goTo("/staff/people")
  }
}
```

```visit
POST /signup email=ali@example.com&password=green-tea-42
303 /

POST /logout x=1
303 /login

POST /signup email=owner@example.com&password=blue-tea-42
303 /

POST /staff/role/1 x=1
303 /staff/people

GET /staff/people
200 text/html
owner@example.com made ali@example.com admin
```

- `db.transaction` keeps the two changes together. Either both are saved, or none. So there is never a new role without a line about it.
- The line has the email as a text, not only the `id`. So it can be read also when the person is deleted later.
- `app.zone` sets the clock. Without it, the hours would be in world time.
- No page changes or deletes these lines. That is the point of them.

## Common mistakes

| What you see | Why |
|---|---|
| you are not an admin | the account was made before `ADMIN` was in `.env`. Delete `app.db` while you try, or let another admin change it |
| status 403 | you are signed in, but with the wrong role |
| the page `/login` opens | you are not signed in |

## Try it yourself

- Add a role "writer" that may open `/blog/write`, but not the people.
- Write a line also when somebody signs in with the role `admin`.

## What you learned

Roles, the first admin, `group`, the difference between hiding and closing, and a list of actions.

Next: [Two steps to sign in](https://asaan.devatstack.com/tutorials/37-two-step-login).
