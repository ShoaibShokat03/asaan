# Firebase

[Firebase](https://firebase.google.com) of Google has accounts, a database (Firestore) and messages for phones. This is for your own server.

```js check
import { Firebase, Collection } from "asaan/firebase"

class Note {
  id: string = ""
  text: string
  stars: int = 0
}

let fire = try Firebase.open(try await file.read("firebase.json"), key: env("FIREBASE_WEB_KEY") ?? "")
let notes = Collection<Note>(fire, "notes")

try await notes.save("first", Note(text: "Salam", stars: 5))
for note in try await notes.all(order: "-stars", limit: 20) { print(note.text) }
```

Get `firebase.json` in the settings of your project, under *Service accounts*. **This file opens everything.** Never put it in `public`, in a phone app or in git.

## Documents

A field `id: string` gets the name of the document.

| Write | What it does |
|---|---|
| `notes.save("first", note)` | saves it under this name |
| `notes.add(note)` | saves it, and gives its new name |
| `notes.one("first")` | the document, or `null` |
| `notes.all(where: { "text": "Salam" }, order: "-stars", limit: 20)` | a list. Without `limit`, at most 100 |
| `notes.remove("first")` | deletes it |

Google takes money for each document that you read, so `all` always has a limit.

## Several changes together: `together`

**This needs the next version of Asaan, after 0.9.3.**

All of them are saved, or none. They can be in different collections:

```
try await fire.together([
  try orders.saving("7", order),
  try carts.removing(user.id),
])
```

At most 500 changes go together. With `ticket: person.ticket`, the rules of Firestore count for that person.

## Copying Firestore into `db`: `each`

**This needs the next version of Asaan, after 0.9.3.**

`each` goes over all documents of a collection, in parts of 300. So you can leave Firestore, or make reports with SQL:

```js check
import { Firebase, Collection } from "asaan/firebase"

class Note {
  id: string = ""
  text: string
}

class SavedNote {
  id: int
  code: string
  text: string
}
table saved_notes of SavedNote {
  id: auto
  code: unique, max 200
}

let fire = try Firebase.open(try await file.read("firebase.json"))
try await Collection<Note>(fire, "notes").each(async (note) => {
  try await db.save<SavedNote>(by: "code", code: note.id, text: note.text)
})
```

You can run it again: `db.save` changes the rows that are there already. Each run reads every document, and Google takes money for that.

## Accounts and phones

| Write | What it does |
|---|---|
| `fire.signUp(email, password)`, `fire.signIn(email, password)` | gives the user, with a `ticket` |
| `fire.user(ticket)` | who it is, or `null` |
| `fire.push(phone, "Your order", "It is ready")` | a message to one phone. `phone` is its code from Firebase |

## New and changed documents: `follow`

```js check
import { Firebase, Collection } from "asaan/firebase"

class Note {
  id: string = ""
  text: string
  changedAt: int
}

let fire = try Firebase.open(try await file.read("firebase.json"))
try await Collection<Note>(fire, "notes").follow("changedAt", async (note) => print(note.text), seconds: 10)
```

- Each document needs a field that gets a higher value with every change, such as the time: `time.now().toMilliseconds()`. Its name comes first.
- `follow` asks Google every 10 seconds, so a change comes a little later. **Each question costs at least one read**: with 10 seconds, that is 8,640 a day.
- It begins with the changes after the start, and does not end. In a website, put it into `every 5 seconds { }`, as for [Supabase](supabase.md#live-changes-follow).
- Firestore does not say here that a document was deleted. Use a field such as `isDeleted` for that.

All this was tried with a program that acts like Firebase, and not yet with the real one.
