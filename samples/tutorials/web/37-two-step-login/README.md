# 37. Two steps to sign in

People use one password on many websites. When one of them loses it, a stranger can open all the others. With a second step, the password alone is not enough: the person also types six digits from their phone.

Do [Logins, and private notes](https://asaan.devatstack.com/tutorials/9-logins) first. You need an app such as Google Authenticator on your phone. It costs nothing.

## Step 1: a normal login

```js website file safe.an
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
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Make an account", kind: "plain")
  }
}

api POST "/signup" (email: string email, password: string min 8) fails allow public limit 10 per hour {
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: email.lower(), passwordHash: hash)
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
  form(to: "/logout") { button("Sign out", kind: "plain") }
}
```

## Step 2: add the phone

```js website file safe.an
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
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: email.lower(), passwordHash: hash)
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
  if user.codeOn { badge("Two steps are on", kind: "good") } else {
    text("A password can be stolen. Add your phone as a second step.")
    form(to: "/two-step/start") { button("Add my phone") }
  }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

page "/two-step" () allow user {
  if user.codeOn { goTo("/") }
  heading("Add your phone")
  text("Scan this picture with an app such as Google Authenticator. Then type the six digits that it shows.")
  raw(auth.codeImage(user.codeSecret, name: user.email))
  form(to: "/two-step/on") {
    input(label: "The six digits", name: "code", required: true)
    button("Turn it on")
  }
}

group "/two-step" allow user {
  api POST "/start" () fails {
    if user.codeOn { fail PublicError("Two steps are on already") }
    let secret = auth.newCode()
    try await db.update<User>(user.id, codeSecret: secret)
    try await auth.signIn(user, goTo: "/two-step") // a new secret ends all logins, so sign in again
  }
  api POST "/on" (code: string) fails {
    let good = try await auth.checkCode(code, user.codeSecret, login: user.email)
    if !good { fail PublicError("This code is wrong. Wait for the next one", field: "code") }
    try await db.update<User>(user.id, codeOn: true)
    goTo("/", flash: "Two steps are on")
  }
}
```

```visit
POST /signup email=sara@example.com&password=blue-tea-42
303 /

POST /two-step/start x=1
303 /two-step

GET /two-step
200 text/html
Scan this picture

POST /two-step/on code=000000
400 text/html
This code is wrong

POST /two-step/on code=(the code from the phone)
303 /

GET /
200 text/html
Two steps are on
```

How does the phone know the digits? The picture has a secret in it. Your server and the phone both know this secret now, and both work out the digits from it and from the time. So the phone needs no internet.

- `auth.newCode()` makes the secret. The field is `secret`, so it can never land on a page by accident.
- `auth.codeImage` makes the picture. Show it only to this one person, and only until the second step is on.
- **Do not turn it on before the first right code.** Perhaps the scan did not work. Then the person would be locked out.
- A new secret ends all logins of this person. So the program signs in again directly after it.

## Step 3: ask for it

```js website file safe.an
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

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    input(label: "Code from your phone, if you have one", name: "code")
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
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: email.lower(), passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

api POST "/login" (email: string, password: string, code: string = "") fails allow public {
  let address = email.lower()
  let user = try await db.one<User>((user) => user.email == address)
  let right = try await auth.check(password, user?.passwordHash, login: address)
  if !right || user == null { fail PublicError("Wrong email or password") }
  if user.codeOn {
    let good = try await auth.checkCode(code, user.codeSecret, login: address)
    if !good { fail PublicError("Type the code from your phone", field: "code") }
  }
  try await auth.signIn(user, goTo: "/")
}

api POST "/logout" () fails allow public {
  try await auth.signOut()
  goTo("/login")
}

page "/" () allow user {
  heading("Hello {user.email}")
  if user.codeOn { badge("Two steps are on", kind: "good") } else {
    text("A password can be stolen. Add your phone as a second step.")
    form(to: "/two-step/start") { button("Add my phone") }
  }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

page "/two-step" () allow user {
  if user.codeOn { goTo("/") }
  heading("Add your phone")
  text("Scan this picture with an app such as Google Authenticator. Then type the six digits that it shows.")
  raw(auth.codeImage(user.codeSecret, name: user.email))
  form(to: "/two-step/on") {
    input(label: "The six digits", name: "code", required: true)
    button("Turn it on")
  }
}

group "/two-step" allow user {
  api POST "/start" () fails {
    if user.codeOn { fail PublicError("Two steps are on already") }
    let secret = auth.newCode()
    try await db.update<User>(user.id, codeSecret: secret)
    try await auth.signIn(user, goTo: "/two-step") // a new secret ends all logins, so sign in again
  }
  api POST "/on" (code: string) fails {
    let good = try await auth.checkCode(code, user.codeSecret, login: user.email)
    if !good { fail PublicError("This code is wrong. Wait for the next one", field: "code") }
    try await db.update<User>(user.id, codeOn: true)
    goTo("/", flash: "Two steps are on")
  }
  api POST "/off" (password: string) fails {
    let right = try await auth.check(password, user.passwordHash, login: user.email)
    if !right { fail PublicError("Wrong password") }
    try await db.update<User>(user.id, codeOn: false)
    goTo("/", flash: "Two steps are off")
  }
}
```

```visit
POST /signup email=sara@example.com&password=blue-tea-42
303 /

POST /two-step/start x=1
303 /two-step

POST /two-step/on code=(the code from the phone)
303 /

POST /logout x=1
303 /login

POST /login email=sara@example.com&password=blue-tea-42
400 text/html
Type the code from your phone

POST /login email=sara@example.com&password=blue-tea-42&code=(the code from the phone)
303 /

POST /two-step/off password=wrong-one
400 text/html
Wrong password

POST /two-step/off password=blue-tea-42
303 /
```

- First the password, then the code. The message about the code comes only after the right password. So a stranger does not learn who has a second step.
- Each code works once, and only for about 30 seconds.
- Turning it off needs the password again. Else somebody at your open computer could do it.

## When the phone is lost

Think about this before you use it for real people. Without the phone, the person cannot come in. An admin can turn it off, after a check that it is really this person: `db.update<User>(id, codeOn: false)`. Ask for something that a stranger does not know.

## Common mistakes

| What you see | Why |
|---|---|
| the code is always wrong | the clock of the server or of the phone is wrong. Turn on the automatic time |
| "Too many tries" | ten wrong codes. After that, there is one try every ten minutes |
| the second code is wrong too | each code works only once. Wait for the next one |

## Try it yourself

- Ask only admins for a second step: `if user.role == "admin" && !user.codeOn { goTo("/two-step") }`.
- Send an email when the second step is turned off, as in [A contact page](https://asaan.devatstack.com/tutorials/31-contact-page).

## What you learned

A secret on two devices, codes from the time, and when to turn a protection on and off.

Next: [A shop with a cart](https://asaan.devatstack.com/tutorials/38-shop-with-cart).
