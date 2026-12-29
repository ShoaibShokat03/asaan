# Voice notes

Sometimes your hands are full. You press once, speak, and find it again later. You learn to use the microphone, to play sound, and to keep files and rows together.

Do [A trip app with many screens](https://asaan.devatstack.com/tutorials/20-moving-between-screens) first.

## Step 1: record and play

```js file voice.an
class Note {
  id: int
  title: string
  file: string
  at: time
}

table notes of Note on phone {
  id: auto
  title: max 80
  at: now
}

screen Main() {
  state notes = try await db.all<Note>(sort: "-id")

  async fn add() fails {
    let made = await record()
    if made == null { return }
    try await db.insert<Note>(title: "Note", file: made)
    notes = try await db.all<Note>(sort: "-id")
  }

  title("Voice notes")
  button("Record", kind: "main", onClick: add)
  if notes.length == 0 { text("Nothing yet") }
  for note in notes {
    item(note.title, text: note.at.format("d MMMM, HH:mm"), icon: "bell", onClick: () => sound.play(note.file))
  }
}
```

- `await record()` records until the person presses "Done". Then it gives the name of the file. It gives `null` when the person changed their mind, or did not allow the microphone.
- The phone asks for the microphone only once, the first time.
- The table keeps the **name** of the file. The sound itself is beside it, inside the app.
- `sound.play` plays it. A second sound takes the place of the first.

On your computer, it records with the microphone of the computer.

## Step 2: a name for each note

A list of ten "Note" helps nobody. So the app asks for a name directly after recording:

```js file voice.an
class Note {
  id: int
  title: string
  file: string
  at: time
}

table notes of Note on phone {
  id: auto
  title: max 80
  at: now
}

// Both screens have this object. So a change in one is seen in the other.
class Box { var notes: [Note] }

screen Main() {
  state box = Box(try await db.all<Note>(sort: "-id"))

  async fn add() fails {
    let made = await record()
    if made == null { return }
    let note = try await db.insert<Note>(title: "Note", file: made)
    box.notes = try await db.all<Note>(sort: "-id")
    Details(box, note).open()
  }

  title("Voice notes")
  button("Record", kind: "main", onClick: add)
  if box.notes.length == 0 { text("Nothing yet") }
  for note in box.notes {
    item(note.title, text: note.at.format("d MMMM, HH:mm"), icon: "bell", onClick: () => Details(box, note).open())
  }
}

screen Details(box: Box, note: Note) {
  state name = note.title

  title("Note")
  text(note.at.format("d MMMM yyyy, HH:mm"))
  row {
    button("Play", kind: "main", icon: "bell", onClick: () => sound.play(note.file))
    button("Stop", onClick: () => sound.stop())
  }
  input(label: "What is it about?", bind: name)
  button("Save the name", disabled: name.trim() == "" || name == note.title, onClick: async () => {
    try await db.update<Note>(note.id, title: name.trim())
    box.notes = try await db.all<Note>(sort: "-id")
    close()
  })
}
```

- `Details(box, note).open()` opens after recording, and also after a tap in the list. One screen for both.
- `Box` is an object that both screens have. After "Save the name", the second screen reads the list again, and the first one shows it.
- The note is saved **before** the name is asked. When the phone rings in this moment, the recording is not lost.

## Step 3: find and delete

```js file voice.an
class Note {
  id: int
  title: string
  file: string
  at: time
}

table notes of Note on phone {
  id: auto
  title: max 80
  at: now
}

// Both screens have this object. So a change in one is seen in the other.
class Box { var notes: [Note] }

screen Main() {
  state box = Box(try await db.all<Note>(sort: "-id"))
  state word = ""

  async fn add() fails {
    let made = await record()
    if made == null { return }
    let note = try await db.insert<Note>(title: "Note", file: made)
    box.notes = try await db.all<Note>(sort: "-id")
    Details(box, note).open()
  }

  title("Voice notes")
  button("Record", kind: "main", onClick: add)
  if box.notes.length == 0 { text("Nothing yet") }
  if box.notes.length > 5 { input(label: "Search", type: "search", bind: word) }
  for note in box.notes.filter((note) => note.title.lower().contains(word.trim().lower())) {
    item(note.title, text: note.at.format("d MMMM, HH:mm"), icon: "bell", onClick: () => Details(box, note).open())
  }
}

screen Details(box: Box, note: Note) {
  state name = note.title
  state sure = false

  title("Note")
  text(note.at.format("d MMMM yyyy, HH:mm"))
  row {
    button("Play", kind: "main", icon: "bell", onClick: () => sound.play(note.file))
    button("Stop", onClick: () => sound.stop())
  }
  input(label: "What is it about?", bind: name)
  button("Save the name", disabled: name.trim() == "" || name == note.title, onClick: async () => {
    try await db.update<Note>(note.id, title: name.trim())
    box.notes = try await db.all<Note>(sort: "-id")
    close()
  })
  button("Delete", kind: "danger", icon: "trash", onClick: () => sure = true)
  sheet("Really delete it?", bind: sure) {
    button("Yes, delete it", kind: "danger", onClick: async () => {
      sound.stop()
      try await db.delete<Note>(note.id)
      if await file.exists(note.file) { try await file.remove(note.file) }
      box.notes = try await db.all<Note>(sort: "-id")
      close()
    })
  }
}
```

- Delete both: the row, and the file. Else the phone fills with sounds that nobody can find.
- First the row. When the app is closed in the middle, a forgotten file is better than a note that cannot be played.
- The search appears only with more than five notes. A small list needs no search.

## Common mistakes

| What you see | Why |
|---|---|
| nothing is recorded | the person said no to the microphone. It can be changed in the settings of the phone |
| the sound stops | the person went to another app. That is how phones work |

## Try it yourself

- Send a note to your server, like the photos in [A photo diary](https://asaan.devatstack.com/tutorials/28-photo-diary).
- Mark a note as done, and hide it.

## What you learned

`record`, `sound.play`, files that belong to rows, and saving first.

Next: [A QR maker](https://asaan.devatstack.com/tutorials/85-qr-maker).
