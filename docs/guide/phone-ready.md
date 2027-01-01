# Ready screens

Nearly every phone app needs the same screens: sign in, a new account, settings, notices, a welcome and an "About". You get them from `asaan/screens`, and give them your own functions:

```js check
import { About, Hint, SignIn, Welcome } from "asaan/screens"

async fn enter(email: string, password: string) fails {
  if password != "green tea" { fail "Wrong email or password" }
}

screen Main() {
  title("Tea House")
  button("Sign in", kind: "main", onClick: () => SignIn(enter).open())
  button("How it works", onClick: () => Welcome([
    Hint("Choose your tea", "We have 40 kinds.", icon: "star"),
    Hint("We bring it", "In 20 minutes.", icon: "home"),
  ]).open())
  button("About", onClick: () => About("Tea House", version: "1.2", email: "hello@example.com").open())
}
```

![The screen Sign in, with fields for email and password](../../website/public/phone/sign-in.webp)
![The screen Welcome, with the words Choose your tea and the buttons Next and Skip](../../website/public/phone/welcome.webp)

The screens save and send nothing themselves. They only call your functions, and they look like the rest of your app, also in the dark.

| Screen | What it shows |
|---|---|
| `SignIn(work, join:)` | email and password. `join` adds a button for a new account |
| `SignUp(work)` | name, email and the password two times, at least 8 letters (`min: 10` for more) |
| `Settings(dark:, onDark:, news:, onNews:, person:, onSignOut:, about:, version:)` | a dark look, notifications, who is signed in, and "Sign out". What you do not give is not shown |
| `Notices(list, onOpen:, onReadAll:)` | news for this person. New ones have a bell |
| `Welcome(pages, onDone:)` | what your app can do, one page after the other |
| `About(name, version:, about:, email:, web:)` | your app. A tap copies the email address, and `web` is shown as a QR code |

## Sign in

`app.login(...)` says which screen opens when your [server](phone-backend.md#with-a-login) answers that nobody is signed in:

```js check
import { SignIn } from "asaan/screens"

class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
}

table users of User {
  id: auto
  email: unique, max 255
}

app.login(SignIn(enter, join: newAccount))

server fn enter(email: string, password: string) fails allow public {
  let user = try await db.one<User>((user) => user.email == email)
  let right = try await auth.check(password, user?.passwordHash, login: email)
  if user == null || !right { fail PublicError("Wrong email or password") }
  try await auth.signIn(user)
}

server fn newAccount(name: string, email: string, password: string) fails allow public {
  if password.length < 8 { fail PublicError("The password is too short") }
  if try await db.one<User>((user) => user.email == email) != null { fail PublicError("This email has an account already") }
  let user = try await db.insert<User>(name: name, email: email, passwordHash: try await auth.hash(password))
  try await auth.signIn(user)
}

server fn hello(): string allow user { return "Hello {user.name}" }

screen Main() {
  load words = try await hello()
  title("Tea House")
  text(words)
}
```

- When your function fails, the person sees its message and can try again. When it is good, the screen closes, and the screen behind it loads again.
- **Your server must check everything again**, as `newAccount` does here. A person can also call it without your app.
- You write your own `screen Login()` instead when you need something else. Use one of them, not both.

## Settings

Give the screen what is set now, and what happens after a change. What must stay after a restart goes into a [table on the phone](phone-saving.md#settings):

```js check
import { Settings } from "asaan/screens"

class Choice {
  id: int
  name: string
  on: bool
}

table choices of Choice on phone {
  id: auto
  name: unique, max 50
}

async fn isOn(name: string): bool fails { return (try await db.one<Choice>((one) => one.name == name))?.on ?? false }

screen Main() {
  state dark = try await isOn("dark")
  title("My app")
  darkMode(dark)
  button("Settings", icon: "settings", onClick: () => Settings(dark: dark, onDark: async (on) => {
    dark = on
    await db.save<Choice>(by: "name", name: "dark", on: on) catch err { toast("Not saved") }
  }, about: "My app", version: "1.0").open())
}
```

## Notices

```js check
import { Notice, Notices } from "asaan/screens"

screen Main() {
  state news = [
    Notice(1, "Your order is ready", text: "Come and get it", day: "Today"),
    Notice(2, "New: green tea", day: "Monday", isRead: true),
  ]
  title("Tea House")
  button("News", icon: "bell", onClick: () => Notices(news, onOpen: (one) => toast("You read {one.id}")).open())
}
```

![The screen Notices, with two messages and the button Mark all as read](../../website/public/phone/notices.webp)

## Other words, another language

Every word is an input with a normal value: `SignIn(enter, name: "Einloggen", email: "E-Mail", password: "Passwort")`. With [`t"..."`](languages.md) they follow the language of the phone.

## Your own ready screens

A screen can take functions, so you can write such screens yourself, `export` them, and use them in several apps:

```js check
screen Ask(question: string, onYes: fn()) {
  title("A question")
  text(question)
  button("Yes", kind: "main", onClick: () => {
    onYes()
    close()
  })
}

screen Main() {
  state cups = 0
  title("Tea")
  text("{cups} cups")
  button("One more", onClick: () => Ask("One more cup?", onYes: () => cups += 1).open())
}
```

A function that is not always needed is `onYes: fn()? = null`. Then look first: `if onYes != null { onYes() }`.
