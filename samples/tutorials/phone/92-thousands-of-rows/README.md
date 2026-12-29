# 92. Thousands of rows, and still fast

With ten rows, every app is fast. With 5000, you see who has thought about it. You build a list, see what is slow, and repair it.

Do [Expenses](https://asaan.devatstack.com/tutorials/26-expenses) first.

## Step 1: all of them

```js file words.an
class Word {
  id: int
  english: string
  note: string
}

table words of Word on phone {
  id: auto
  english: max 60
  note: max 200
}

// Makes 5000 rows, so that we have something to try.
async fn fill() fails {
  if try await db.count<Word>() > 0 { return }
  try await db.transaction {
    for i in 1..5000 { try await db.insert<Word>(english: "{random.pick(["apple", "bread", "city", "door", "earth", "friend", "green"]) ?? "word"} {i}", note: "Word number {i}") }
  }
}

async fn allWords(): [Word] fails {
  try await fill()
  return try await db.all<Word>(sort: "-id")
}

screen Main() {
  load all = allWords()

  title("{all.length} words")
  list(all, row: (one) => one.english, text: (one) => one.note, label: "Words", onOpen: (one) => toast(one.note))
}
```

- `fill` makes 5000 rows, so that there is something to try. All in one `db.transaction`: that is many times faster than 5000 single ones, because the phone writes to its storage only once.
- `list` draws only the rows that you see. So scrolling is smooth, also with 5000.
- **But all 5000 are read** before the screen opens. On a cheap phone, you wait for it, each time.

With `for ... { item(...) }` it would be much worse. Then the phone also makes 5000 parts. For long lists, always take `list`.

## Step 2: in pieces

Nobody reads 5000 rows. So get 50:

```js file words.an
class Word {
  id: int
  english: string
  note: string
}

table words of Word on phone {
  id: auto
  english: max 60
  note: max 200
}

// Makes 5000 rows, so that we have something to try.
async fn fill() fails {
  if try await db.count<Word>() > 0 { return }
  try await db.transaction {
    for i in 1..5000 { try await db.insert<Word>(english: "{random.pick(["apple", "bread", "city", "door", "earth", "friend", "green"]) ?? "word"} {i}", note: "Word number {i}") }
  }
}

async fn allWords(): [Word] fails {
  try await fill()
  return try await db.all<Word>(sort: "-id")
}

const piece = 50

// The next 50 words after this one. null: from the beginning.
async fn some(word: string, last: int?): [Word] fails {
  return try await db.all<Word>(search: word.trim(), in: ["english", "note"], sort: "-id", after: last, take: piece)
}

async fn firstWords(): [Word] fails {
  try await fill()
  return try await some("", null)
}

screen Main() {
  load first = firstWords()
  state words = first
  state more = first.length == piece
  state search = ""

  async fn look() fails {
    words = try await some(search, null)
    more = words.length == piece
  }
  async fn next() fails {
    let new = try await some(search, words.get(words.length - 1)?.id)
    more = new.length == piece
    words = [...words, ...new]
  }

  title("Words")
  input(label: "Search", type: "search", bind: search)
  button("Search", kind: "main", onClick: look)
  if words.length == 0 { text("Nothing found") }
  list(words, row: (one) => one.english, text: (one) => one.note, label: "Words", onOpen: (one) => toast(one.note))
  if more { button("Show more", onClick: next) }
}
```

- `take: 50` gets only 50 rows, and `after` begins behind the last one that you have.
- `after` works with `sort: "id"` and `sort: "-id"`. Here the newest come first.
- `more` is false when fewer than 50 came. Then there is nothing after them, and the button goes away.
- The search asks the database, and not the list on the screen. On the screen are only 50.

The same works with a server. There it matters even more, because the rows travel through the internet.

## Step 3: search while typing

```js file words.an
class Word {
  id: int
  english: string
  note: string
}

table words of Word on phone {
  id: auto
  english: max 60
  note: max 200
}

// Makes 5000 rows, so that we have something to try.
async fn fill() fails {
  if try await db.count<Word>() > 0 { return }
  try await db.transaction {
    for i in 1..5000 { try await db.insert<Word>(english: "{random.pick(["apple", "bread", "city", "door", "earth", "friend", "green"]) ?? "word"} {i}", note: "Word number {i}") }
  }
}

async fn allWords(): [Word] fails {
  try await fill()
  return try await db.all<Word>(sort: "-id")
}

const piece = 50

// The next 50 words after this one. null: from the beginning.
async fn some(word: string, last: int?): [Word] fails {
  return try await db.all<Word>(search: word.trim(), in: ["english", "note"], sort: "-id", after: last, take: piece)
}

async fn firstWords(): [Word] fails {
  try await fill()
  return try await some("", null)
}

screen Main() {
  load first = firstWords()
  state words = first
  state more = first.length == piece
  state search = ""

  async fn look() fails {
    words = try await some(search, null)
    more = words.length == piece
  }
  async fn next() fails {
    let new = try await some(search, words.get(words.length - 1)?.id)
    more = new.length == piece
    words = [...words, ...new]
  }
  state asked = "" // what the list shows now
  timer 300 {
    if asked == search { return }
    asked = search
    try await look()
  }

  title("Words")
  input(label: "Search", type: "search", bind: search)
  if words.length == 0 { text("Nothing found") }
  list(words, row: (one) => one.english, text: (one) => one.note, label: "Words", onOpen: (one) => toast(one.note))
  if more { button("Show more", onClick: next) }
}
```

Do not search at each letter. For "bread", that would be five searches, and four of them for nothing. The timer looks about three times in a second if the text has changed. So fast typing gives one search.

## Common mistakes

| What you see | Why |
|---|---|
| "Show more" gives rows that are there already | `after` got the first id, and not the last one |
| the search does not find a word that exists | it looks only in the list on the screen |

## Try it yourself

- Print how long it takes: `time.now` before and after.
- Show how many rows there are in all, with `db.count`.

## What you learned

`list` for long lists, pieces with `take` and `after`, one transaction for many rows, and a search that waits a moment.

Next: [No internet](https://asaan.devatstack.com/tutorials/93-no-internet).
