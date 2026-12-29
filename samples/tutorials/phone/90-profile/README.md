# 90. Your profile, with a photo

Make an account, change your name, take a photo of yourself: almost every app has this. A photo has to go from the phone to the server, and back again.

Do [A shop app with a login](https://asaan.devatstack.com/tutorials/22-shop-app-with-login) and [A photo diary](https://asaan.devatstack.com/tutorials/28-photo-diary) first.

## Step 1: an account in the app

```js file profile.an
app.server("https://myserver.com")

// ---------- The server ----------

class User {
  id: int
  email: string
  secret passwordHash: string
  name: string
}

table users of User {
  id: auto
  email: unique, max 255
  name: max 60
}

// What the app may know about this person.
class Profile {
  email: string
  name: string
}

server fn signUp(name: string, email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  if name.trim() == "" || name.length > 60 { fail PublicError("Write your name") }
  if !clean.contains("@") { fail PublicError("Write your email") }
  if password.length < 8 { fail PublicError("The password needs 8 letters or more") }
  if try await db.exists<User>((user) => user.email == clean) { fail PublicError("This email has an account already") }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: clean, passwordHash: hash, name: name.trim())
  try await auth.signIn(user)
}

server fn signIn(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user)
}

server fn signOut() fails allow user { try await auth.signOut() }

server fn myProfile(): Profile allow user {
  return Profile(user.email, user.name)
}

server fn changeName(name: string) fails allow user {
  if name.trim() == "" || name.length > 60 { fail PublicError("Write your name") }
  try await db.update<User>(user.id, name: name.trim())
}

// ---------- The app ----------

screen Main() {
  load profile = try await myProfile()
  state name = profile.name

  title("My profile")
  text(profile.email)
  input(label: "Name", bind: name)
  button("Save the name", kind: "main", disabled: name.trim() == "", onClick: async () => {
    try await changeName(name)
    toast("Saved")
  })
  button("Sign out", onClick: async () => {
    try await signOut()
    Main().open()
    close()
  })
}

screen Login() {
  state fresh = false
  state name = ""
  state email = ""
  state password = ""

  title(if fresh { "New account" } else { "Sign in" })
  if fresh { input(label: "Name", bind: name) }
  input(label: "Email", type: "email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button(if fresh { "Make my account" } else { "Come in" }, kind: "main", onClick: async () => {
    if fresh { try await signUp(name, email, password) } else { try await signIn(email, password) }
    close()
  })
  button(if fresh { "I have an account" } else { "I am new" }, onClick: () => fresh = !fresh)
}
```

- `myProfile` needs a login. Nobody is signed in, so the screen `Login` opens by itself. After `close()`, `Main` tries again.
- One screen for both: `fresh` says if it is a new account. People often do not know if they have one already.
- `Profile` is a class of its own. The app gets only what it needs, and not the whole `User`.
- The app looks at the inputs to be kind. **The server looks at them to be safe.** Anybody can talk to your server without your app.

## Step 2: the photo

```js file profile.an
app.server("https://myserver.com")
app.start(maxBodyMb: 5)

// ---------- The server ----------

class User {
  id: int
  email: string
  secret passwordHash: string
  name: string
  photo: string = "" // the name of a file
}

table users of User {
  id: auto
  email: unique, max 255
  name: max 60
}

// What the app may know about this person.
class Profile {
  email: string
  name: string
  hasPhoto: bool
}

server fn signUp(name: string, email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  if name.trim() == "" || name.length > 60 { fail PublicError("Write your name") }
  if !clean.contains("@") { fail PublicError("Write your email") }
  if password.length < 8 { fail PublicError("The password needs 8 letters or more") }
  if try await db.exists<User>((user) => user.email == clean) { fail PublicError("This email has an account already") }
  let hash = try await auth.hash(password)
  let user = try await db.insert<User>(email: clean, passwordHash: hash, name: name.trim())
  try await auth.signIn(user)
}

server fn signIn(email: string, password: string) fails allow public {
  let clean = email.trim().lower()
  let user = try await db.one<User>((user) => user.email == clean)
  let right = try await auth.check(password, user?.passwordHash, login: clean)
  if !right || user == null { fail PublicError("Wrong email or password") }
  try await auth.signIn(user)
}

server fn signOut() fails allow user { try await auth.signOut() }

server fn myProfile(): Profile allow user {
  return Profile(user.email, user.name, user.photo != "")
}

server fn changeName(name: string) fails allow user {
  if name.trim() == "" || name.length > 60 { fail PublicError("Write your name") }
  try await db.update<User>(user.id, name: name.trim())
}

server fn changePhoto(photo: string) fails allow user {
  let bytes = base64.toBytes(photo) catch err { fail PublicError("This is not a photo") }
  let picture = await image.from(bytes) catch err { fail PublicError("This is not a photo") }
  try await file.makeFolder("photos")
  let name = "photos/{user.id}-{random.text(12)}.jpg"
  try await picture.crop(300, 300).save(name)
  try await db.update<User>(user.id, photo: name)
  if user.photo != "" { await file.remove(user.photo) catch err { log.error(err.message) } }
}

server fn myPhoto(): string fails allow user {
  if user.photo == "" { return "" }
  return (try await file.readBytes(user.photo)).toBase64()
}

// ---------- The app ----------

// Gets the photo from the server, and puts it into a file on the phone.
async fn getPhoto(profile: Profile): string? fails {
  if !profile.hasPhoto { return null }
  let data = try base64.toBytes(try await myPhoto())
  let name = "me-{random.text(8)}.jpg"
  try await file.writeBytes(name, data)
  return name
}

screen Main() {
  load profile = try await myProfile()
  state photo: string? = try await getPhoto(profile)
  state busy = false

  async fn change(chosen: string?) fails {
    if chosen == null { return }
    let bytes = try await file.readBytes(chosen)
    busy = true
    await changePhoto(bytes.toBase64()) catch err {
      busy = false
      fail err.message
    }
    photo = chosen
    busy = false
    toast("Your photo is new")
  }
  state name = profile.name

  title("My profile")
  let now = photo
  if now == null { icon("user") }
  else { image(now, label: "My photo", width: 40) }
  row {
    button("Take a photo", disabled: busy, onClick: async () => { try await change(await camera()) })
    button("Choose one", disabled: busy, onClick: async () => { try await change(await choosePhoto()) })
  }
  text(profile.email)
  input(label: "Name", bind: name)
  button("Save the name", kind: "main", disabled: name.trim() == "", onClick: async () => {
    try await changeName(name)
    toast("Saved")
  })
  button("Sign out", onClick: async () => {
    try await signOut()
    Main().open()
    close()
  })
}

screen Login() {
  state fresh = false
  state name = ""
  state email = ""
  state password = ""

  title(if fresh { "New account" } else { "Sign in" })
  if fresh { input(label: "Name", bind: name) }
  input(label: "Email", type: "email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button(if fresh { "Make my account" } else { "Come in" }, kind: "main", onClick: async () => {
    if fresh { try await signUp(name, email, password) } else { try await signIn(email, password) }
    close()
  })
  button(if fresh { "I have an account" } else { "I am new" }, onClick: () => fresh = !fresh)
}
```

The way to the server:

1. The camera gives a file. `readBytes` reads it, and `toBase64` makes a text of it, because a `server fn` takes text.
2. `image.from` tries to open it. Only a real picture gets through.
3. `crop(300, 300)` makes it small and square. A small picture loads fast, also with bad internet.
4. The new file is saved first, and then the old one is deleted. If something goes wrong in between, the person still has a photo.

And back: `myPhoto` gives the photo as text, and the app writes it into a file of its own. `image` shows this file.

- `allow user` in `myPhoto` means: only this person gets this photo. It lies in the folder `photos`, and not in `public`. So there is no address where a stranger could find it.
- `maxBodyMb: 5` lets 5 MB in. Normal is 1 MB, and a photo can be more.
- `busy` makes the buttons gray. Sending can take some seconds, and people tap again when nothing happens.

## Before you give it to people

- A forgotten password needs an email, as in [Complete accounts](https://asaan.devatstack.com/tutorials/35-complete-accounts).
- The Play Store wants that people can delete their account in the app. Write a `server fn` that deletes the user and the photo, and ask before, with a `sheet`.

## Common mistakes

| What you see | Why |
|---|---|
| "too large", or a problem with the photo | `maxBodyMb` is missing |
| the photo of the last person after signing out | the old `Main` is still open. Open a new one, and close the old one |

## Try it yourself

- Show the photo in the list of all members, with a second small size.
- Let people take their photo away.

## What you learned

An account in an app, a photo to the server and back, private files, and what the server must check.

Next: [Follow an order](https://asaan.devatstack.com/tutorials/91-follow-an-order).
