# On a phone, and without internet

## Install the website on a phone

People can keep your website on their phone like an app, with its own picture and without the bar of the browser. Put a square picture, best 512 x 512, in the folder `public`:

```js file shop.an
app.start(name: "My shop", install: "icon.png")
```

On Android, Chrome then offers to install it. On an iPhone, people choose **Share** and then **Add to Home Screen**. It needs [`https`](online.md). For an iPhone, the picture must be a `.png`.
This is still your website, not an app from a store.

## A page that opens without internet

On a train or in the mountains, the internet can be gone. Choose the pages that must open anyway:

```js website check
offline "/notes"

page "/notes" () allow public {
  heading("Phone numbers for help")
  text("Doctor: 1122")
}
```

- The visitor must open your website once with internet. The browser then keeps the page.
- With internet, the visitor gets the new page. Without it, they see the last one.
- It only works for pages with `allow public`. A private page would stay on the computer, also after the user signs out.
- A form cannot send anything without internet. A call to a `server fn` fails with `network`, so use `catch`. For changes that must not get lost, use [`offline fn`](#changes-made-without-internet-offline-fn).
- It needs [`https`](online.md), or `localhost`.

## Changes made without internet: `offline fn`

**This needs the next version of Asaan, after 0.9.3.**

A driver writes down a delivery where the phone has no internet. With `offline fn` in place of `server fn`, the browser keeps the change and sends it later:

```js website check
class Note {
  id: int
  text: string
}
table notes of Note { id: auto }

offline fn addNote(text: string) fails allow public {
  if text.trim() == "" { fail PublicError("Write something first") }
  try await db.insert<Note>(text: text)
}

offline fn saveNote(note: Note) fails allow public {
  try await db.update<Note>(note.id, text: note.text)
}

page "/" () allow public {
  live notes = try await db.all<Note>()
  state word = ""
  state problem = ""
  title("Notes")
  input(label: "New note", bind: word)
  button("Add", onClick: async () => {
    await addNote(word) catch err { problem = err.message }
    word = ""
  })
  text(problem)
  for note in notes {
    row {
      text(note.text)
      button("Make it loud", onClick: async () => {
        await saveNote(note with { text: "{note.text}!" }) catch err { problem = err.message }
      })
    }
  }
}

app.start()
```

- **With internet** it works like a `server fn`. `catch` gets the mistakes that the server finds.
- **Without internet** the call is good, and the page goes on. A small box says how many changes are not sent yet. They stay in the browser, also when the page or the browser is closed.
- **When the internet is back**, they are sent by themselves, in their order, from any page of your website.
- **Each change is saved only once**, also when the answer of the server got lost on its way and the browser sends it again.
- **When the server refuses it later**, the box shows the message, with the buttons **Send again** and **Remove**.

### When two people changed the same row

Take the whole row as an input, as `saveNote(note: Note)` does. The server then looks if the row is still as this visitor saw it. When somebody else changed it in the meantime, nothing is saved yet:
the box shows both, field by field, and the person chooses **Keep mine** or **Keep the other**. This also happens with internet, when two people have the same page open.

With only an `id` as input, such as `finish(id: int)`, nobody is asked, and the last change counts.

### Good to know

- All that an `offline fn` does with `db` is [all or nothing](database.md#all-or-nothing-dbtransaction). Send emails and call other services from a [`job`](jobs.md), not directly.
- It gives nothing back, takes no files, and takes one row of a table. It cannot be used in `form(...)` or go to another page.
- A change is kept for the person who made it. When somebody else signs in on this computer, it waits until the first person is back. It stays readable in the browser until then, so do not use it for secrets.
- After 30 days a change is not sent by itself any more, and the box says so.
- The visitor must have the page open, or it must be one of the [pages that open without internet](#a-page-that-opens-without-internet).
- In Windows and phone apps, an `offline fn` works like a `server fn` for now: without internet it fails with `network`.
