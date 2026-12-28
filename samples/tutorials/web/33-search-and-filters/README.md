# 33. Search, filters and pages of a list

A list of 20 things is easy to read. A list of 2000 is not. You make a book list with a search, filters, an order, and buttons for the next page.

You need to know [tables of the database](https://asaan.devatstack.com/tutorials/5-notes-website).

## Step 1: a search

```js website file books.an
class Book {
  id: int
  title: string
  writer: string
  kind: string
  price: int
}

table books of Book {
  id: auto
  title: max 120
  writer: max 80
  kind: index, max 30
}

// Makes 60 books when the table is empty, so that there is something to find.
async fn fill() fails {
  if (try await db.count<Book>()) > 0 { return }
  let names = ["Rain in Lahore", "The small cook", "Stars for beginners", "A house of tea", "Why birds sing"]
  let writers = ["Sara Khan", "Ali Raza", "Hina Aslam"]
  let all = ["Story", "Cooking", "Science"]
  for i in 0..59 {
    try await db.insert<Book>(title: "{names[i % 5]} {div(i, 5) + 1}", writer: writers[i % 3], kind: all[i % 3], price: 300 + i % 7 * 150)
  }
}

page "/" (word: string = "") allow public {
  try await fill()
  heading("Books")
  raw(html"""
    <form method="get" action="/">
      <label>Title or writer <input name="word" type="search" value="{word}"></label>
      <button>Search</button>
    </form>
    """)
  let books = try await db.all<Book>(search: word, in: ["title", "writer"], take: 20)
  if books.length == 0 { text("Nothing found. Try another word.") }
  table(["Title", "Writer", "Kind", "Price"], books.map((book) => [book.title, book.writer, book.kind, "Rs {book.price}"]))
}
```

```visit
GET /?word=rain
200 text/html
Rain in Lahore 1

GET /?word=zzz
200 text/html
Nothing found
```

- `fill` makes 60 books, only when the table is empty. So you have something to look for. `div(i, 5)` divides without a rest.
- A search only reads. So the form uses `method="get"`, and the word goes into the address: `/?word=rain`. People can save this address, or send it to a friend.
- `search: word, in: ["title", "writer"]` looks in both fields. An empty word finds everything.
- The word stays in the field, because of `value="{word}"`.

## Step 2: filters and an order

```js website file books.an
class Book {
  id: int
  title: string
  writer: string
  kind: string
  price: int
}

table books of Book {
  id: auto
  title: max 120
  writer: max 80
  kind: index, max 30
}

const kinds = ["Story", "Science", "Cooking"]
const orders = { "New": "-id", "Cheap": "price", "Name": "title" }

// Makes 60 books when the table is empty, so that there is something to find.
async fn fill() fails {
  if (try await db.count<Book>()) > 0 { return }
  let names = ["Rain in Lahore", "The small cook", "Stars for beginners", "A house of tea", "Why birds sing"]
  let writers = ["Sara Khan", "Ali Raza", "Hina Aslam"]
  let all = ["Story", "Cooking", "Science"]
  for i in 0..59 {
    try await db.insert<Book>(title: "{names[i % 5]} {div(i, 5) + 1}", writer: writers[i % 3], kind: all[i % 3], price: 300 + i % 7 * 150)
  }
}

page "/" (word: string = "", kind: [string] = [], order: string = "New") allow public {
  try await fill()
  heading("Books")
  raw(html"""
    <form method="get" action="/">
      <label>Title or writer <input name="word" type="search" value="{word}"></label>
      <p>{kinds.map((one) => html"<label><input type='checkbox' name='kind' value='{one}' checked={kind.contains(one)}> {one}</label> ")}</p>
      <label>Order <select name="order">{orders.keys().map((one) => html"<option selected={one == order}>{one}</option>")}</select></label>
      <button>Search</button>
    </form>
    """)
  let sort = orders[order] ?? "-id"
  let books = try await db.all<Book>(search: word, in: ["title", "writer"], filter: { kind: kind }, sort: sort, sortable: ["id", "price", "title"], take: 20)
  if books.length == 0 { text("Nothing found. Try another word.") }
  table(["Title", "Writer", "Kind", "Price"], books.map((book) => [book.title, book.writer, book.kind, "Rs {book.price}"]))
}
```

```visit
GET /?kind=Science&order=Cheap
200 text/html
Stars for beginners
```

- Checkboxes with the same `name` make a list. The input is `kind: [string]`.
- `filter: { kind: kind }` finds books with **one** of these kinds. An empty list means: no filter.
- The visitor sends the word "Cheap", and the program looks in `orders` what it means. `sortable` names the fields that may be used. So a visitor can never sort by a field that you did not think of.
- `checked={...}` and `selected={...}` appear in the HTML only when the value is true.

## Step 3: ten on each page

```js website file books.an
class Book {
  id: int
  title: string
  writer: string
  kind: string
  price: int
}

table books of Book {
  id: auto
  title: max 120
  writer: max 80
  kind: index, max 30
}

const kinds = ["Story", "Science", "Cooking"]
const orders = { "New": "-id", "Cheap": "price", "Name": "title" }

// Makes 60 books when the table is empty, so that there is something to find.
async fn fill() fails {
  if (try await db.count<Book>()) > 0 { return }
  let names = ["Rain in Lahore", "The small cook", "Stars for beginners", "A house of tea", "Why birds sing"]
  let writers = ["Sara Khan", "Ali Raza", "Hina Aslam"]
  let all = ["Story", "Cooking", "Science"]
  for i in 0..59 {
    try await db.insert<Book>(title: "{names[i % 5]} {div(i, 5) + 1}", writer: writers[i % 3], kind: all[i % 3], price: 300 + i % 7 * 150)
  }
}

page "/" (word: string = "", kind: [string] = [], order: string = "New", page: int = 1) allow public {
  try await fill()
  heading("Books")
  raw(html"""
    <form method="get" action="/">
      <label>Title or writer <input name="word" type="search" value="{word}"></label>
      <p>{kinds.map((one) => html"<label><input type='checkbox' name='kind' value='{one}' checked={kind.contains(one)}> {one}</label> ")}</p>
      <label>Order <select name="order">{orders.keys().map((one) => html"<option selected={one == order}>{one}</option>")}</select></label>
      <button>Search</button>
    </form>
    """)
  let sort = orders[order] ?? "-id"
  let count = try await db.count<Book>(search: word, in: ["title", "writer"], filter: { kind: kind })
  let books = try await db.all<Book>(search: word, in: ["title", "writer"], filter: { kind: kind }, sort: sort, sortable: ["id", "price", "title"], page: page, size: 10)
  text(if count == 1 { "1 book" } else { "{count} books" })
  if books.length == 0 { text("Nothing found. Try another word.") }
  table(["Title", "Writer", "Kind", "Price"], books.map((book) => [book.title, book.writer, book.kind, "Rs {book.price}"]))
  pager(page: page, size: 10, count: count)
}
```

```visit
GET /
200 text/html
60 books

GET /?kind=Cooking&page=2
200 text/html
20 books
Rs
```

- `page: page, size: 10` reads only ten rows. The database does the work, not your program.
- `db.count` with the same search and the same filter says how many there are.
- `pager` makes the buttons. It keeps the word and the filters in the address.

## Is it fast with many rows?

The field `kind` has an `index`. It is like the index of a book: the database finds the rows without reading all of them. Give an `index` to fields that you filter or sort by.

A search for a part of a word must still read each row. Up to some ten thousand rows, nobody notices it.

## Common mistakes

| What you see | Why |
|---|---|
| page 4 is empty after a new search | the old page number was still in the address. A form without a field `page` begins at 1 again |
| the number and the list do not fit | `db.count` and `db.all` must have the same search and filter |
| a filter that protects private rows finds everything | an empty list means "no filter". For that, use a condition, such as `(book) => book.userId == user.id` |

## Try it yourself

- Add a field for the highest price: `most: int?`, and the condition `(book) => most == null || book.price <= most`.
- Add "Dear" to `orders`, with `-price`.

## What you learned

A form with `get`, `search`, `filter`, `sort`, `db.count`, `pager` and `index`.

Next: [An album: pictures from visitors](https://asaan.devatstack.com/tutorials/34-picture-album).
