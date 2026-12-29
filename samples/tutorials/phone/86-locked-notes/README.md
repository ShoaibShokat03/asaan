# 86. Notes behind a lock

Your phone lies on the table, and it is open. Some notes should still be only for you. You make an app that asks for the finger, the face or the PIN.

Do [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) first.

## Step 1: ask first

```js file private.an
class Note {
  id: int
  text: string
  at: time
}

table notes of Note on phone {
  id: auto
  text: max 5000
  at: now
}

screen Main() {
  state open = false
  state notes: [Note] = []
  state words = ""

  async fn unlock() fails {
    open = await phone.unlock("Open your notes")
    if open { notes = try await db.all<Note>(sort: "-id") }
  }

  title("My notes")
  if !open {
    icon("lock")
    text("Only you can read them")
    button("Open", kind: "main", onClick: unlock)
  } else {
    textarea(label: "New note", bind: words, rows: 3)
    button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
      try await db.insert<Note>(text: words.trim())
      words = ""
      notes = try await db.all<Note>(sort: "-id")
    })
    for note in notes { card(note.at.format("d MMMM")) { text(note.text) } }
  }
}
```

- `await phone.unlock("...")` shows the question of the phone. It gives `true` when it was right. Your app never sees the finger or the PIN.
- The notes are read from the table only **after** that. Before, they are not on the screen, and not in the values of the screen.

On your computer, a question takes the place of the finger.

## Step 2: lock it again

```js file private.an
class Note {
  id: int
  text: string
  at: time
}

table notes of Note on phone {
  id: auto
  text: max 5000
  at: now
}

screen Main() {
  state open = false
  state notes: [Note] = []
  state words = ""
  state wrong = false

  async fn unlock() fails {
    open = await phone.unlock("Open your notes")
    wrong = !open
    if open { notes = try await db.all<Note>(sort: "-id") }
  }
  fn lock() {
    open = false
    notes = []
    words = ""
  }

  title("My notes")
  if !open {
    icon("lock")
    text("Only you can read them")
    button("Open", kind: "main", onClick: unlock)
    if wrong { alert("That did not work. The phone needs a screen lock: a PIN, a finger or a face.", kind: "warning") }
  } else {
    button("Lock", icon: "lock", onClick: lock)
    textarea(label: "New note", bind: words, rows: 3)
    button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
      try await db.insert<Note>(text: words.trim())
      words = ""
      notes = try await db.all<Note>(sort: "-id")
    })
    for note in notes { card(note.at.format("d MMMM")) { text(note.text) } }
  }
}
```

- `lock` also empties `notes` and `words`. Hiding is not enough: what is gone from the screen should be gone from the screen's memory too.
- `unlock` gives `false` when the person stops, and also when the phone has no screen lock at all. The message says both.

## Step 3: lock by itself

People forget to lock. So the app does it after a minute:

```js file private.an
class Note {
  id: int
  text: string
  at: time
}

table notes of Note on phone {
  id: auto
  text: max 5000
  at: now
}

screen Main() {
  state open = false
  state notes: [Note] = []
  state words = ""
  state wrong = false
  state touched = time.now

  async fn unlock() fails {
    open = await phone.unlock("Open your notes")
    wrong = !open
    if open { notes = try await db.all<Note>(sort: "-id") }
    touched = time.now
  }
  fn lock() {
    open = false
    notes = []
    words = ""
  }

  // Locks by itself after one minute.
  timer 2000 { if open && touched.minutesUntil(time.now) >= 1 { lock() } }

  title("My notes")
  if !open {
    icon("lock")
    text("Only you can read them")
    button("Open", kind: "main", onClick: unlock)
    if wrong { alert("That did not work. The phone needs a screen lock: a PIN, a finger or a face.", kind: "warning") }
  } else {
    button("Lock", icon: "lock", onClick: lock)
    textarea(label: "New note", bind: words, rows: 3)
    button("Save", kind: "main", disabled: words.trim() == "", onClick: async () => {
      try await db.insert<Note>(text: words.trim())
      words = ""
      touched = time.now
      notes = try await db.all<Note>(sort: "-id")
    })
    for note in notes { card(note.at.format("d MMMM")) { text(note.text) } }
  }
}
```

- `touched` is the last moment when something happened. The timer compares it with the clock, as in [the workout timer](https://asaan.devatstack.com/tutorials/83-workout-timer).
- Saving a note counts as "something happened". Only typing does not. So save before you think for a long time.

## What this protects, and what not

- It protects against a person who takes your open phone.
- It does not make the notes unreadable. They are in the storage of the app, as normal text. Somebody with special tools and your unlocked phone can get them.
- **So never write passwords of a bank into it.** For those, there are special programs.
- It is no login. Your server cannot know that a finger was right. For a server, see [A shop app with a login](https://asaan.devatstack.com/tutorials/22-shop-app-with-login).

Say this to the people who use your app. A lock that promises too much is dangerous.

## Common mistakes

| What you see | Why |
|---|---|
| it always says no | the phone has no PIN, finger or face. Turn on a screen lock in the settings of the phone |
| the notes can be seen for a moment at the start | they were read before the question |

## Try it yourself

- Let the person choose after how many minutes it locks.
- Lock only some notes: a field `secret: bool`.

## What you learned

`phone.unlock`, reading only after the question, a lock by time, and being honest about it.

Next: [Where I was](https://asaan.devatstack.com/tutorials/87-places).
