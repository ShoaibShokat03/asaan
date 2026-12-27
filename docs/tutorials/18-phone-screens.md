# 18. Your first phone screens

You make a small notes app with two screens. It opens in a phone on your computer. This part of Asaan is still being built and comes with the next setup: 0.9.1 does not know `screen` yet. You see the phone only on Windows. You can also put the app on a [real Android phone](../guide/phone-apps.md#on-a-real-phone).

It helps when you know the database. It is in the tutorial about the [notes website](5-notes-website.md).

## Step 1: a screen

Make a file `phone.an`:

```js file phone.an
screen Main() {
  state count = 0

  title("My notes")
  heading("Hello")
  button("Tapped {count} times", onClick: () => count += 1)
}
```

Start it:

```text
asaan dev phone.an
```

A phone opens. Click the button, and the number goes up. Press F2 for a larger phone, F3 to turn it, and F4 for the dark look.

## Step 2: notes that stay

Write this in place of the first code, and save. The phone opens again by itself:

```js file phone.an
class Note {
  id: int
  text: string
}

table notes of Note on phone { id: auto }

screen Main() {
  state word = ""
  state notes = try await db.all<Note>()

  title("My notes")
  input(label: "New note", bind: word)
  button("Save", kind: "main", disabled: word == "", onClick: async () => {
    try await db.insert<Note>(text: word)
    word = ""
    notes = try await db.all<Note>()
  })
  list(notes, row: (n) => n.text, label: "All notes")
}
```

- `on phone` says that this table is on the phone. The app needs no internet for it.
- Close the phone and start it again: your notes are still there.

## Step 3: a second screen

Now a tap on a note opens it, and there you can delete it. Both screens need the list, so it is in an object that they share:

```js file phone.an
class Note {
  id: int
  text: string
}

table notes of Note on phone { id: auto }

class Book {
  var notes: [Note]

  async fn read() fails { this.notes = try await db.all<Note>() }
}

screen Main() {
  state word = ""
  state book = Book(try await db.all<Note>())

  title("My notes")
  input(label: "New note", bind: word)
  button("Save", kind: "main", disabled: word == "", onClick: async () => {
    try await db.insert<Note>(text: word)
    word = ""
    try await book.read()
  })
  list(book.notes, row: (n) => n.text, label: "All notes", onOpen: (n) => Show(n, book).open())
}

screen Show(note: Note, book: Book) {
  title("Note {note.id}")
  heading(note.text)
  button("Delete", onClick: async () => {
    try await db.delete<Note>(note.id)
    try await book.read()
    close()
  })
}
```

- `Show(n, book).open()` opens the second screen. It gets the note, and the object with all notes.
- When one screen changes `book`, the other one shows it too.
- The arrow at the top, Escape and `close()` go back.

## What you learned

| | |
|---|---|
| `screen Main() { }` | the first screen of an app |
| `table notes of Note on phone { }` | data on the phone |
| `Show(n, book).open()` | another screen |

More is in the guide: [Phone apps](../guide/phone-apps.md). This was the last tutorial. The [guide](../guide/README.md) has everything else.
