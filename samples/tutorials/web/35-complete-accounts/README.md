# 35. Accounts that are complete

People write a wrong email, and people forget passwords. A real website must help with both. You make accounts with an email check, and a way to choose a new password.

Do [Logins, and private notes](https://asaan.devatstack.com/tutorials/9-logins) first. It explains `auth`, `secret` and `allow user`. For the emails, look at [A contact page](https://asaan.devatstack.com/tutorials/31-contact-page).

## Step 1: sign up and sign in

```js website file account.an
class User {
  id: int
  email: string
  secret passwordHash: string
}

table users of User {
  id: auto
  email: unique, max 255
}

page "/signup" () allow public {
  heading("Make an account")
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Make my account")
  }
  link("I have an account", to: "/login")
}

api POST "/signup" (email: string email, password: string min 8) fails allow public limit 10 per hour {
  let address = email.lower()
  if try await db.exists<User>((user) => user.email == address) { fail PublicError("This email has an account already", field: "email") }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: address, passwordHash: hash)
  try await auth.signIn(user, goTo: "/")
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  link("Make an account", to: "/signup")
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

```visit
GET /
303 /login

POST /signup email=Sara@Example.com&password=blue-tea-42
303 /

GET /
200 text/html
Hello sara@example.com

POST /signup email=sara@example.com&password=another-1
400 text/html
This email has an account already
```

- `email.lower()` makes small letters. So `Sara@Example.com` and `sara@example.com` are the same person.
- Asaan saves only a hash of the password. Nobody can read the password, also not you.
- "Wrong email or password" does not say which one was wrong. So a stranger cannot find out who has an account.

## Step 2: does this email belong to the person?

The program sends an address with a secret code. Only a person who can read the email can open it:

```js website file account.an
class User {
  id: int
  email: string
  secret passwordHash: string
  checked: bool = false
}

table users of User {
  id: auto
  email: unique, max 255
}

fn site(): string { return env("SITE") ?? "http://localhost:8080" }

job sendCheck(id: int) retry 3 {
  let user = try await db.one<User>(id)
  if user == null || user.checked { return }
  let code = try await auth.resetCode(user)
  try await email.send(to: user.email, subject: "Is this your email?", text: "Open this address to finish your account:\n{site()}/check?code={code}")
}

page "/signup" () allow public {
  heading("Make an account")
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Make my account")
  }
  link("I have an account", to: "/login")
}

api POST "/signup" (email: string email, password: string min 8) fails allow public limit 10 per hour {
  let address = email.lower()
  if try await db.exists<User>((user) => user.email == address) { fail PublicError("This email has an account already", field: "email") }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: address, passwordHash: hash)
  sendCheck.add(user.id)
  try await auth.signIn(user, goTo: "/")
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  link("Make an account", to: "/signup")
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
  if user.checked { text("Everything is ready.") } else {
    alert("We sent you an email. Open the address in it.", kind: "warning")
    form(to: "/check/again") { button("Send it again", kind: "plain") }
  }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

page "/check" (code: string = "") allow public {
  let person = try await auth.userOfCode(code)
  if person == null { fail PublicError("This address is too old. Sign in, and ask for a new one") }
  try await db.update<User>(person.id, checked: true)
  heading("Thank you")
  text("Your email is checked.")
  link("Go on", to: "/")
}

api POST "/check/again" () fails allow user limit 3 per hour {
  sendCheck.add(user.id)
  goTo("/", flash: "It is on its way")
}
```

Add the settings in a file `.env`, as in [step 4 of the contact page](https://asaan.devatstack.com/tutorials/31-contact-page#step-4-send-yourself-an-email). `SITE` is the address of your website, for the links in the emails:

```text file .env
SITE=http://localhost:8080
EMAIL_HOST=smtp.example.com
EMAIL_PORT=587
EMAIL_USER=shop@example.com
EMAIL_PASSWORD=the-password-of-the-mail-server
EMAIL_FROM=shop@example.com
```

- `auth.resetCode(user)` makes a code for one user. It works for one hour.
- `auth.userOfCode(code)` gives the user back, or `null` when the code is wrong or too old.
- `checked` is `false` at the beginning. Your own rules decide what a person can do before the check. A shop can wait with orders, for example.

**No mail server yet?** Then write this line in `sendCheck`, before `email.send`, only on your own computer:

```text
print("{site()}/check?code={code}")
```

The address is in your terminal, and you can open it. The email itself still fails, and that is fine while you try. In step 3, do the same in `sendReset`, with `/new-password`. **Take these lines away before the website goes online.**

## Step 3: a forgotten password

```js website file account.an
class User {
  id: int
  email: string
  secret passwordHash: string
  checked: bool = false
}

table users of User {
  id: auto
  email: unique, max 255
}

fn site(): string { return env("SITE") ?? "http://localhost:8080" }

job sendCheck(id: int) retry 3 {
  let user = try await db.one<User>(id)
  if user == null || user.checked { return }
  let code = try await auth.resetCode(user)
  try await email.send(to: user.email, subject: "Is this your email?", text: "Open this address to finish your account:\n{site()}/check?code={code}")
}

job sendReset(address: string) retry 3 {
  let user = try await db.one<User>((user) => user.email == address)
  if user == null { return }
  let code = try await auth.resetCode(user)
  try await email.send(to: user.email, subject: "A new password", text: "Choose a new password here:\n{site()}/new-password?code={code}\n\nYou did not ask for it? Then do nothing.")
}

page "/signup" () allow public {
  heading("Make an account")
  form(to: "/signup") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password, at least 8 letters", name: "password", type: "password", required: true)
    button("Make my account")
  }
  link("I have an account", to: "/login")
}

api POST "/signup" (email: string email, password: string min 8) fails allow public limit 10 per hour {
  let address = email.lower()
  if try await db.exists<User>((user) => user.email == address) { fail PublicError("This email has an account already", field: "email") }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: address, passwordHash: hash)
  sendCheck.add(user.id)
  try await auth.signIn(user, goTo: "/")
}

page "/login" () allow public {
  heading("Sign in")
  form(to: "/login") {
    input(label: "Email", name: "email", type: "email", required: true)
    input(label: "Password", name: "password", type: "password", required: true)
    button("Sign in")
  }
  link("Make an account", to: "/signup")
  link("I forgot my password", to: "/forgot")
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
  if user.checked { text("Everything is ready.") } else {
    alert("We sent you an email. Open the address in it.", kind: "warning")
    form(to: "/check/again") { button("Send it again", kind: "plain") }
  }
  form(to: "/logout") { button("Sign out", kind: "plain") }
}

page "/check" (code: string = "") allow public {
  let person = try await auth.userOfCode(code)
  if person == null { fail PublicError("This address is too old. Sign in, and ask for a new one") }
  try await db.update<User>(person.id, checked: true)
  heading("Thank you")
  text("Your email is checked.")
  link("Go on", to: "/")
}

api POST "/check/again" () fails allow user limit 3 per hour {
  sendCheck.add(user.id)
  goTo("/", flash: "It is on its way")
}

page "/forgot" () allow public {
  heading("A new password")
  form(to: "/forgot") {
    input(label: "Your email", name: "email", type: "email", required: true)
    button("Send me an email")
  }
}

api POST "/forgot" (email: string email) fails allow public limit 5 per hour {
  sendReset.add(email.lower())
  goTo("/login", flash: "When we know this address, an email is on its way")
}

page "/new-password" (code: string = "") allow public {
  heading("Choose a new password")
  form(to: "/new-password") {
    raw(html"<input type='hidden' name='code' value='{code}'>")
    input(label: "New password, at least 8 letters", name: "password", type: "password", required: true)
    button("Save it")
  }
}

api POST "/new-password" (code: string, password: string min 8) fails allow public limit 10 per hour {
  let person = try await auth.userOfCode(code)
  if person == null { fail PublicError("This address is too old. Ask for a new email") }
  let hash = try await auth.hash(password)
  try await db.update<User>(person.id, passwordHash: hash, checked: true)
  try await auth.signIn(person, goTo: "/")
}
```

```visit
POST /signup email=ali@example.com&password=green-tea-42
303 /

GET /
200 text/html
We sent you an email

GET /check?code=(the code from the email)
200 text/html
Your email is checked

GET /
200 text/html
Everything is ready.

POST /logout x=1
303 /login

POST /forgot email=ali@example.com
303 /login

GET /new-password?code=(the code from the email)
200 text/html
Choose a new password

POST /new-password code=(the code from the email)&password=black-tea-77
303 /

POST /logout x=1
303 /login

POST /login email=ali@example.com&password=green-tea-42
400 text/html
Wrong email or password

POST /login email=ali@example.com&password=black-tea-77
303 /
```

- After `/forgot`, the answer is always the same, also when nobody has this email. Else the page would tell strangers who has an account.
- The code stops working when the password changes. So an old email in the mailbox is no danger.
- With a new password, all other logins of this person end. That is good when somebody else was in.
- A person who opens the link has shown that the email is theirs. So `checked` becomes `true` too.
- `limit 5 per hour` stops people who want to fill the mailbox of somebody else.

**Never show the code on a page, and never print it in the log of a real website.** Whoever has it can take the account.

## Common mistakes

| What you see | Why |
|---|---|
| the link opens `localhost` on the phone of a visitor | set `SITE=https://your-name.com` on the server |
| "This address is too old" at once | the password was changed after the email, or the link was cut in the email |
| the login is gone after each visit | on a server, browsers keep a login only with [`https`](https://asaan.devatstack.com/guide/https) |

## Try it yourself

- Show the button "Send it again" only when the last email is older than five minutes. Save the time in the user.
- Add a page where a person changes the password with the old one. See [Change the password](https://asaan.devatstack.com/guide/logins#change-the-password).

## What you learned

A check of the email, a new password, codes that work once, and answers that tell strangers nothing.

Next: [A staff side](https://asaan.devatstack.com/tutorials/36-staff-side).
