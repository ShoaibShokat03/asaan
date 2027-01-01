# Lists with details and a form

Most apps show rows of a table, and let a person open, add, change and delete them. `records` makes all these screens from your class and its table:

```js check
class Book {
  id: int
  title: string
  pages: int = 100
  isRead: bool = false
  note: string?
}

table books of Book on phone {
  id: auto
  title: max 80
}

screen Main() {
  title("My books")
  records<Book>()
}
```

![The list with three books, and the button New](../../website/public/phone/records-list.webp)
![The form for a new book: title, pages, is read, note, and the button Save](../../website/public/phone/records-form.webp)
![The details of one book, with the buttons Change and Delete](../../website/public/phone/records-details.webp)

This is a complete app. You get:

- the list, the newest row first, with a field for searching when there are more than 7 rows
- the details of a row after a tap
- a form to add and to change a row, with a fitting field for each type
- "Delete", with a question first

A new app with it, and with settings and a dark look: `asaan new shop app`.

## Choose what the list shows

```js check
class Task {
  id: int
  what: string
  day: time
  place: string = ""
}

table tasks of Task on phone { id: auto }

screen Main() {
  title("Tasks")
  records<Task>(title: "what", text: "day", sort: "day", labels: {"what": "What must be done"})
}
```

| Input | What it does |
|---|---|
| `title: "what"` | the field in the first line of each row. Normally the first field with text |
| `text: "day"` | the field in the second line |
| `sort: "day"` | the order. `"-day"` turns it around |
| `labels: {"what": "What must be done"}` | your own words for fields. Normally `isRead` becomes "Is read" |
| `name: "My tasks"` | the name of the list, for people who hear the screen |
| `add: false`, `change: false`, `remove: false` | leaves this button out |
| `words: RecordWords(add: "Neu")` | other words for the buttons and messages, from `asaan/screens` |

`title`, `text` and `sort` are fixed texts, because the screens are made before your app starts.

## What the form asks

| Type of the field | In the form |
|---|---|
| `string` | a line. With `max` above 200 in the table, a larger field |
| `int`, `float`, `decimal` | a number |
| `bool` | a switch |
| `time` | a day |
| an [`enum`](enums.md) | a choice |

- A field with a normal value starts with that value. A field with `?` can stay empty. All others must be filled.
- `max` from the table is checked before saving.
- `secret` fields, lists, objects, and values that are worked out, such as `time.now`, are not in the form. They need a normal value or `?`.

`records` reads up to 1000 rows. For more rows, for rows that belong together, or for data on your [server](phone-backend.md), write the screens yourself: [Add, change, delete, find](phone-saving.md#add-change-delete-find).
