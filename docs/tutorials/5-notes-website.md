# 5. A notes website with a database

You make a website where people write notes. The notes are kept in a database, so they are still there tomorrow. You learn to use forms and SQLite.

SQLite is a small database that is used by Asaan directly. You install nothing.

## Step 1: a table

Make a new folder for this project, and in it a file `notes.an`:

```js website file notes.an
class Note {
  id: int
  text: string
}

table notes of Note {
  id: auto
  text: max 200
}

page "/" () allow public {
  heading("My notes")
  let notes = try await db.all<Note>(sql"select * from notes order by id desc")
  if notes.length == 0 { text("No notes yet.") }
  for note in notes { text(note.text) }
}
```

Run `asaan run notes.an`, and open http://localhost:8080:

```visit
GET /
200 text/html
<h1>My notes</h1>
<p>No notes yet.</p>
```

In your folder there is now a file `app.db`. This is the database.

- `class Note` says what a note is.
- `table notes of Note` says that notes are saved, in a table with the name `notes`. `id: auto` gives each note its own number.
- `db.all<Note>(...)` asks for a list of notes. The text after `sql` is SQL, the language of databases: take everything from `notes`, and put the newest
  first.
- `try await`: the database takes time, and it can fail.

## Step 2: a form

A form has two parts: the HTML that the visitor sees, and an `api` that receives it. Add both:

```js website file notes.an
class Note {
  id: int
  text: string
}

table notes of Note {
  id: auto
  text: max 200
}

page "/" () allow public {
  heading("My notes")
  raw(html"""
    <form method="post" action="/add">
      <input name="text" placeholder="Write a note" maxlength="200" required>
      <button>Add</button>
    </form>
    """)
  let notes = try await db.all<Note>(sql"select * from notes order by id desc")
  if notes.length == 0 { text("No notes yet.") }
  for note in notes { text(note.text) }
}

api POST "/add" (text: string) fails allow public {
  let clean = text.trim()
  if clean == "" { fail PublicError("Write some text first") }
  if clean.length > 200 { fail PublicError("Use at most 200 letters") }
  try await db.insert<Note>(text: clean)
  goTo("/")
}
```

Stop the program with **Ctrl+C**, run it again, and load the page. Write a note, and press **Add**.

```visit
POST /add text=Buy milk
303 /

POST /add text=<b>Call Sara</b>
303 /

GET /
200 text/html
<p>&lt;b&gt;Call Sara&lt;/b&gt;</p>
<p>Buy milk</p>

POST /add text=
400 text/html
Write some text first
```

- The form sends to `/add`, and `api POST "/add"` receives it. The input `name="text"` becomes `text`.
- The program checks the text again. A visitor could send something without your form.
- `db.insert<Note>(text: clean)` saves a new row. The `id` comes from the database.
- `goTo("/")` shows the page again, now with the new note.
- Try to write `<b>Hi</b>`. It is shown as it is, and does not become bold. Nobody can put harmful code on your page.

Stop the program and start it again. The notes are still there.

## Step 3: done and delete

A note should be done at some time. Add a field `done`. The table in `app.db` does not have it yet. Because the field has a default value, `false`, Asaan adds it
by itself at the next start. Your notes stay.

```js website file notes.an
class Note {
  id: int
  text: string
  done: bool = false
}

table notes of Note {
  id: auto
  text: max 200
}

page "/" () allow public {
  heading("My notes")
  raw(html"""
    <form method="post" action="/add">
      <input name="text" placeholder="Write a note" maxlength="200" required>
      <button>Add</button>
    </form>
    """)
  let notes = try await db.all<Note>(sql"select * from notes order by done, id desc")
  if notes.length == 0 { text("No notes yet.") }
  for note in notes {
    if note.done {
      raw(html"""
        <p><s>{note.text}</s></p>
        <form method="post" action="/delete/{note.id}"><button>Delete</button></form>
        """)
    } else {
      raw(html"""
        <p>{note.text}</p>
        <form method="post" action="/done/{note.id}"><button>Done</button></form>
        """)
    }
  }
}

api POST "/add" (text: string) fails allow public {
  let clean = text.trim()
  if clean == "" { fail PublicError("Write some text first") }
  if clean.length > 200 { fail PublicError("Use at most 200 letters") }
  try await db.insert<Note>(text: clean)
  goTo("/")
}

api POST "/done/{id}" (id: int) fails allow public {
  try await db.run(sql"update notes set done = {true} where id = {id}")
  goTo("/")
}

api POST "/delete/{id}" (id: int) fails allow public {
  try await db.run(sql"delete from notes where id = {id}")
  goTo("/")
}
```

```visit
POST /add text=Buy milk
303 /

POST /add text=Call Sara
303 /

POST /done/1
303 /

GET /
200 text/html
<p>Call Sara</p>
<p><s>Buy milk</s></p>

POST /delete/1
303 /
```

- Each button is a small form, with the number of the note in its address.
- `{id}` stands in the SQL **without quotes**. Asaan sends the value apart from the command, so it can never do harm.
- Never forget the `where`. Without it, `delete from notes` removes all notes.

## Step 4: a search and a page for each note

```js website file notes.an
class Note {
  id: int
  text: string
  done: bool = false
}

table notes of Note {
  id: auto
  text: max 200
}

page "/" (search: string = "") allow public {
  title("My notes")
  heading("My notes")
  raw(html"""
    <form method="get" action="/">
      <input name="search" value="{search}" placeholder="Search">
    </form>
    <form method="post" action="/add">
      <input name="text" placeholder="Write a note" maxlength="200" required>
      <button>Add</button>
    </form>
    """)

  let like = "%{search}%"
  let notes = try await db.all<Note>(sql"select * from notes where text like {like} order by done, id desc limit 100")
  if notes.length == 0 { text("No notes here.") }
  for note in notes {
    link(if note.done { "{note.text} (done)" } else { note.text }, to: "/notes/{note.id}")
  }
}

page "/notes/{id}" (id: int) allow public {
  let note = try await db.one<Note>(sql"select * from notes where id = {id}")
  if note == null { fail PublicError("This note does not exist") }
  heading(note.text)
  if note.done {
    raw(html"<form method='post' action='/delete/{id}'><button>Delete</button></form>")
  } else {
    raw(html"<form method='post' action='/done/{id}'><button>Done</button></form>")
  }
  link("All notes", to: "/")
}

api POST "/add" (text: string) fails allow public {
  let clean = text.trim()
  if clean == "" { fail PublicError("Write some text first") }
  if clean.length > 200 { fail PublicError("Use at most 200 letters") }
  try await db.insert<Note>(text: clean)
  goTo("/")
}

api POST "/done/{id}" (id: int) fails allow public {
  try await db.run(sql"update notes set done = {true} where id = {id}")
  goTo("/")
}

api POST "/delete/{id}" (id: int) fails allow public {
  try await db.run(sql"delete from notes where id = {id}")
  goTo("/")
}

test "notes are saved" {
  let note = try await db.insert<Note>(text: "Buy milk")
  expect(!note.done)
  try await db.run(sql"update notes set done = {true} where id = {note.id}")
  let again = try await db.one<Note>(sql"select * from notes where id = {note.id}")
  expect(again != null && again.done)
}
```

```visit
POST /add text=Buy milk
303 /

POST /add text=Call Sara
303 /

GET /?search=milk
200 text/html
value="milk"
<a href="/notes/1">Buy milk</a>

GET /?search=car
200 text/html
No notes here.

GET /notes/2
200 text/html
<h1>Call Sara</h1>

GET /notes/99
400 text/html
This note does not exist
```

- `db.one` gives one note, or `null`. The program must check it.
- `like` searches a part of the text. The `%` means "anything", and belongs in the value.
- The test uses its own empty database, so it never touches your notes: `asaan test notes.an`.

```tests
ok    notes are saved

1 passed, 0 failed
```

## Try it yourself

- Show how many notes there are. `notes.length` knows it.
- Add a button "Not done" that sets `done` to `{false}`.

## What you know now

Tables, `db.all`, `db.one`, `db.insert`, `db.run`, forms, and going to another page.

Everybody who can open the site sees and changes all notes. That is fine on your own PC. In [tutorial 9](9-logins.md), everybody gets their own notes.

**Next:** [A JSON api](6-json-api.md)
