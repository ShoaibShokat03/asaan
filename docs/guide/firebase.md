# Firebase

**This needs the next version of Asaan, after 0.9.2.**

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

## Accounts and phones

| Write | What it does |
|---|---|
| `fire.signUp(email, password)`, `fire.signIn(email, password)` | gives the user, with a `ticket` |
| `fire.user(ticket)` | who it is, or `null` |
| `fire.push(phone, "Your order", "It is ready")` | a message to one phone. `phone` is its code from Firebase |

It was tried with a program that acts like Firebase, and not yet with the real one. `push` was not tried at all. Changes that come live are not there yet.
