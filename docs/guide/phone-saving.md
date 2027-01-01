# Saving on the phone

What an app must remember goes into a table. A table `on phone` is inside the app, and needs no internet and no server.

## Which one for what?

| | How long it stays | Take it for |
|---|---|---|
| `state` | until the screen closes | what a person writes or chooses now |
| `table ... on phone` | until the app is deleted | lists, settings, and things that must work without internet |
| a table on your [server](phone-backend.md) | always | data for several phones, or that must not be lost |

The `saved state` of a [website](live-screens.md) does not work in an app yet. For settings, use a table with one row, see [below](#settings).

## Data on the phone

A table with `on phone` is stored on the phone itself. It works without internet, and is still there after a restart:

```js check
class Note {
  id: int
  text: string
}

table notes of Note on phone { id: auto }

screen Main() {
  state word = ""
  state notes = try await db.all<Note>()

  title("Notes")
  input(label: "New note", bind: word)
  button("Save", kind: "main", disabled: word == "", onClick: async () => {
    try await db.insert<Note>(text: word)
    word = ""
    notes = try await db.all<Note>()
  })
  list(notes, row: (n) => n.text, label: "Your notes")
}
```

Everything from [Database](database.md) works there. On your computer the data is in the file `phone.db`, in the folder where you start the app. On a real phone it is inside the app:

- Other apps cannot read it.
- It stays when you install a newer version of your app. New fields and tables are added by themselves, as in [Database](database.md).
- When a person deletes the app, its data is deleted too. There is no copy anywhere else yet.

## Add, change, delete, find

This app does all of it:

```js check
class Book {
  id: int
  title: string
  pages: int
  done: bool
}

table books of Book on phone { id: auto }

screen Main() {
  state word = ""
  state books = try await db.all<Book>(sort: "title")
  state chosen: Book? = null
  state open = false
  state count = try await db.count<Book>()

  async fn look() fails {
    books = try await db.all<Book>(search: word, in: ["title"], sort: "title", take: 50)
    count = try await db.count<Book>()
  }

  title("My books")
  text("{count} books")
  input(label: "Title", bind: word)
  row {
    button("Find", icon: "search", onClick: async () => { try await look() })
    button("Add", icon: "plus", disabled: word.trim() == "", onClick: async () => {
      try await db.insert<Book>(title: word.trim(), pages: 100, done: false)
      word = ""
      try await look()
    })
  }
  for book in books {
    card(book.title) {
      text(if book.done { "I have read it" } else { "{book.pages} pages to read" })
      row {
        button("Read", disabled: book.done, onClick: async () => {
          try await db.update<Book>(book.id, done: true)
          try await look()
        })
        button("Delete", kind: "danger", onClick: () => {
          chosen = book
          open = true
        })
      }
    }
  }
  sheet("Really delete it?", bind: open) {
    button("Yes, delete it", kind: "danger", onClick: async () => {
      if chosen == null { return }
      try await db.delete<Book>(chosen.id)
      open = false
      try await look()
    })
  }
}
```

| I want to | Write |
|---|---|
| add a row | `try await db.insert<Book>(title: "Bread", pages: 90, done: false)` |
| change a row | `try await db.update<Book>(book.id, done: true)` |
| add it, or change it when it is there | `try await db.save<Day>(by: "day", ...)`. The field `day` must be `unique` |
| delete a row | `try await db.delete<Book>(book.id)` |
| get some | `try await db.all<Book>((book) => book.pages > 200)` |
| put them in order | `sort: "title"`, or `sort: "-id"` for the newest first |
| get only the first ones | `take: 50` |
| find a word | `search: word, in: ["title"]` |
| count, or add up | `try await db.count<Book>()`, `try await db.sum<Book>("pages")` |

Everything else is in [Database](database.md). It works the same on the phone and on the server.

- After a change, read the rows again, as `look` does here. The screen changes only when its `state` changes.
- Get only what you show. With thousands of rows, `take` keeps the app fast.

## Settings

A table with one row keeps the settings:

```js check
class Settings {
  id: int
  name: string
  value: string
}

table settings of Settings on phone {
  id: auto
  name: unique, max 50
}

async fn setting(name: string, normal: string): string fails {
  return (try await db.one<Settings>((one) => one.name == name))?.value ?? normal
}

async fn keep(name: string, value: string) fails {
  try await db.save<Settings>(by: "name", name: name, value: value)
}

screen Main() {
  state city = try await setting("city", normal: "Lahore")

  title("Settings")
  choice(label: "City", options: ["Lahore", "Karachi", "Multan"], bind: city)
  button("Save", kind: "main", onClick: async () => {
    try await keep("city", value: city)
    toast("Saved")
  })
}
```

## A new version of your app

People keep their rows when they install a newer version. What happens when you change the class:

- **A new field** is added by itself, when it has a normal value like `done: bool = false`, or a type like `string?`. Old rows have this value, or `null`.
- **A field that you take away**, a new name or another type: read [When you change a class](database.md#when-you-change-a-class) before you give the new version to people. Try it with an old `phone.db` first.

## Photos and other files

The table keeps only the name of a photo. The file is beside it, inside the app. When you delete the row, delete the file too: `try await file.remove(entry.photo)`. See [Camera, photos and sound](phone-camera.md).

## Do not lose it

There is no copy of the phone data anywhere else. When the phone is lost, or the app is deleted, the rows are gone. Let the person make a [backup](#backup-and-restore). If the rows are important, also send them to your server too. The [photo diary](../tutorials/28-photo-diary.md) shows a way: each row has a field `sent`, so the app knows what the server has already.

### Backup and restore

**This needs the next version of Asaan, after 0.9.4.**

```js check
class Note {
  id: int
  text: string
}

table notes of Note on phone { id: auto }

screen Main() {
  live notes = try await db.all<Note>()

  title("My notes")
  text("{notes.length} notes")
  button("Save a backup", onClick: async () => {
    if await phone.backup() { toast("Saved") }
  })
  button("Put a backup back", onClick: async () => {
    if !await confirm("All notes in the app go away, and the notes of the backup come. Go on?") { return }
    if await phone.restore() { toast("Your notes are back") }
  })
}
```

- **`await phone.backup()`** asks where the file goes: into the downloads, or into the cloud of the person. In the file are all tables of the app, and its photos and sounds.
- **`await phone.restore()`** asks for such a file. **The rows in the app go away**, and those of the file come. So ask first, as above. A photo that is still in the app stays as it is.
- Both give `false` when the person stops, or when it did not work. Then the phone says why.
- It is all or nothing: a wrong or broken file changes nothing.
- A backup of an old version of your app fits into a new one. New fields get their normal value. A new field without a normal value and without `?` cannot: then nothing changes.
- `live` lines show the new rows at once. Other rows come when the screen opens again.
- The file is not locked. Who has it can read it, so the person must keep it in a safe place.
- On your computer, the same two lines ask for a file with the window of Windows.

**Never keep a password or a secret key in a table on the phone.** A person with the right tools can read it. For a login you need nothing: the [phone keeps it](phone-backend.md#with-a-login), locked.

**Step by step:** [Where does my money go?](../tutorials/26-expenses.md)
