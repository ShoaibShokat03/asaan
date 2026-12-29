# Logins, and private notes

You make a website where people have an account. Everybody sees only their own notes.

You should know how forms and tables work. See [A notes website with a database](https://asaan.devatstack.com/tutorials/5-notes-website).

## Step 1: the account

Make a new folder, and in it a file `private.an`:

```js website file private.an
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
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  heading("New here?", level: 2)
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Make an account")
  }
}
```

Run it with `asaan run private.an`, and open http://localhost:8080/login. You see two forms. They do nothing for now.

- The class must have the name `User`. Then Asaan knows that this is the account.
- `email: unique` means that two people cannot have the same email.
- You never save the password. You save a **hash**: a text that is made from the password, and cannot be turned back into it. `secret` makes sure that nobody ever sees
  it.

## Step 2: sign up, sign in, sign out

Add this at the end of the file:

```js website file private.an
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
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  heading("New here?", level: 2)
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Make an account")
  }
}

api POST "/signup" (email: string email, password: string) fails allow public {
  let clean = email.trim().lower()
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account") }
  let user = try await db.insert<User>(email: clean, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}

page "/" () allow user {
  heading("Hello {user.email}")
  form(to: "/logout") { button("Sign out", kind: "plain") }
}
```

Open http://localhost:8080. You are not signed in, so you come to `/login`. Make an account, and you see your email.

- **`allow user`** means: only people who are signed in. In this page, `user` is that person.
- `auth.hash` makes the hash. It refuses a password with fewer than 8 letters.
- `auth.check` says if the password is right. Call it before you look if there is such a user, as here. Then nobody can find out who has an account.
- `auth.signIn` starts the login, and goes to the page that the visitor wanted.
- The message is the same for a wrong email and a wrong password. This is on purpose.

## Step 3: private notes

Now the notes. This is the complete program:

```js website file private.an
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
  text: max 500
}

// ---------- Accounts ----------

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
    input(label: "Password", name: "password", type: "password", required: true)
    button("Make an account")
  }
}

api POST "/signup" (email: string email, password: string) fails allow public {
  let clean = email.trim().lower()
  let hash = try await auth.hash(password)
  let old = try await db.one<User>((user) => user.email == clean)
  if old != null { fail PublicError("This email already has an account") }
  let user = try await db.insert<User>(email: clean, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}

// ---------- Notes ----------

page "/" () allow user {
  heading("Notes of {user.email}")
  form(to: "/notes") {
    input(label: "New note", name: "text", required: true)
    button("Add")
  }
  for note in try await db.all<Note>() {
    card(note.text) {
      form(to: "/notes/{note.id}/delete") { button("Delete", kind: "danger") }
    }
  }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

api POST "/notes" (text: string min 1 max 500) fails allow user {
  try await db.insert<Note>(text: text)
  goTo("/")
}

api POST "/notes/{id}/delete" (id: int) fails allow user {
  try await db.delete<Note>(id)
  goTo("/")
}
```

Write a note. Then open the site in a private window of your browser, and make a second account. The second person does not see the first note.

The secret is one word in the table: **`userId: owner`**.

- `db.insert` saves the note for the person who is signed in. You do not write `userId`.
- `db.all<Note>()` gives only the notes of this person.
- `db.delete<Note>(id)` deletes nothing when the note belongs to somebody else. So nobody can delete a note by changing the number in the address.

If you write your own SQL and forget whose notes you want, the program does not compile.

## Try it yourself

- Show how many notes there are: `try await db.count<Note>()`.
- Add a page to change a note. `db.update<Note>(id, text: text)` changes only a note of the user.
- Add an admin page with `allow role("admin")`. See [The first admin](https://asaan.devatstack.com/guide/logins#the-first-admin).

## What you know now

| Word | It means |
|---|---|
| `User` | the class of the account |
| `secret` | a field that nobody can see |
| `allow user`, `user` | only people who signed in, and who it is |
| `auth.hash`, `auth.check` | safe passwords |
| `auth.signIn`, `auth.signOut` | start and end a login |
| `owner` | each row belongs to one user |

On a real website, logins need `https`. The tutorial [A finished program, and going online](https://asaan.devatstack.com/tutorials/8-online) shows how. Everything about logins is in the guide: [Logins](https://asaan.devatstack.com/guide/logins).

**Next:** [Live screens](https://asaan.devatstack.com/tutorials/10-live-screens)
