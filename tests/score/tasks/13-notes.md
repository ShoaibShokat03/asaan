Write a website with a database table for notes, with an id and a text of at most 200 letters. The page / shows all notes and a form to add one, with the field `text`. Everybody can use it. The form sends to a `server fn` with the name `addNote`, or to an api with the address /add. After it the visitor sees the page / again. An empty note is refused.

## Answer

```js
class Note {
  id: int
  text: string
}
table notes of Note {
  id: auto
  text: max 200
}
page "/" () allow public {
  heading("Notes")
  for note in try await db.all<Note>() { text(note.text) }
  form(addNote) {
    input(name: "text", label: "New note")
    button("Add")
  }
}
server fn addNote(text: string min 1 max 200) fails allow public {
  try await db.insert<Note>(text: text)
  goTo("/")
}
```

## Tests

```js
test "a note is saved and shown" {
  try await db.insert<Note>(text: "Buy <milk>")
  let page = try await visit("/")
  expect(page.text.contains("Buy <milk>"))
  expect(!page.html.contains("Buy <milk>"))
  expect(page.html.contains("<form"))
  expect(page.html.contains("name=\"text\""))
}
```
