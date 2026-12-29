# 46. Fast pages

People leave a page that is slow. But do not guess what is slow: measure it. You take a page with 2000 articles, and make it 20 times faster.

Do [A blog](https://asaan.devatstack.com/tutorials/32-blog) first.

## Step 1: a slow page

```js website file articles.an
class Article {
  id: int
  title: string
  text: string
  views: int = 0
}

table articles of Article {
  id: auto
  title: max 200
  text: max 20000
}

const words = 300

// Something to try with: 2000 articles.
async fn fill() fails {
  if try await db.exists<Article>((one) => one.id > 0) { return }
  var list: [Article] = []
  for i in 1..2000 { list.add(Article(0, "Article {i}", "word ".repeat(words), i * 7919 % 1000)) }
  try await db.insertAll<Article>(list)
}
try await fill()

page "/" () allow public {
  let all = try await db.all<Article>()
  let best = all.sort((one) => -one.views).slice(0, 10)
  title("Our articles")
  description("Good things to read, new each week")
  heading("Our articles")
  for one in best { link(one.title, to: "/article/{one.id}") }
}

page "/article/{id}" (id: int) allow public {
  let article = try await db.one<Article>(id)
  if article == null {
    status(404)
    fail PublicError("There is no such article")
  }
  try await db.run(sql"update articles set views = views + 1 where id = {id}")
  title(article.title)
  description(article.title)
  heading(article.title)
  text(article.text)
}
```

```visit
GET /
200 text/html
Our articles

GET /article/5
200 text/html
Article 5

GET /article/99999
404 text/html
There is no such article
```

The first start takes a moment, because `fill` writes the articles. Then measure in another terminal, two times:

```powershell
Measure-Command { Invoke-WebRequest http://127.0.0.1:8080/ -UseBasicParsing }
```

On the computer of this tutorial, the server needed 20 thousandths of a second. That does not sound like much. With 100 visitors at once, it is two seconds of work.

Why? The page reads all 2000 articles **with their whole text**, sorts them, and uses 10 titles.

## Step 2: ask for less, and make it once

```js website file articles.an
class Article {
  id: int
  title: string
  text: string
  views: int = 0
}

table articles of Article {
  id: auto
  title: max 200
  text: max 20000
}

const words = 300

// Something to try with: 2000 articles.
async fn fill() fails {
  if try await db.exists<Article>((one) => one.id > 0) { return }
  var list: [Article] = []
  for i in 1..2000 { list.add(Article(0, "Article {i}", "word ".repeat(words), i * 7919 % 1000)) }
  try await db.insertAll<Article>(list)
}
try await fill()

class Short {
  id: int
  title: string
}

static page "/" () fails allow public {
  load best = try await db.all<Short>(sql"select id, title from articles order by views desc limit 10")
  title("Our articles")
  description("Good things to read, new each week")
  heading("Our articles")
  for one in best { link(one.title, to: "/article/{one.id}") }
}

page "/article/{id}" (id: int) allow public {
  let article = try await db.one<Article>(id)
  if article == null {
    status(404)
    fail PublicError("There is no such article")
  }
  title(article.title)
  description(article.title)
  heading(article.title)
  text(article.text)
}
```

```visit
GET /
200 text/html
Our articles

GET /article/5
200 text/html
Article 5
```

- **Let the database do the work.** `order by views desc limit 10` gives 10 rows, and `select id, title` leaves the long texts where they are. `Short` is a class with only these two fields.
- `static page`: this page is the same for everybody. So Asaan makes it once, and sends it to all.
- When your program changes an article, the page is made again by itself.
- A page with a login, or with something about one person, cannot be `static`.

In step 1, each visit counted up `views`. That would make the front page new each time. So it is gone here. Counting visitors is work, and you need a reason for it.

Now the same page needs one thousandth of a second.

## Step 3: work that takes long

```js website file articles.an
class Article {
  id: int
  title: string
  text: string
  views: int = 0
}

table articles of Article {
  id: auto
  title: max 200
  text: max 20000
}

const words = 300

// Something to try with: 2000 articles.
async fn fill() fails {
  if try await db.exists<Article>((one) => one.id > 0) { return }
  var list: [Article] = []
  for i in 1..2000 { list.add(Article(0, "Article {i}", "word ".repeat(words), i * 7919 % 1000)) }
  try await db.insertAll<Article>(list)
}
try await fill()

class Short {
  id: int
  title: string
}

// Adds up something in all articles. It takes a while, and nobody needs it to the second.
async fn allWords(): int fails {
  let all = try await db.all<Article>()
  return all.sum((one) => one.text.split(" ").length)
}

static page "/" () fails allow public {
  load best = try await db.all<Short>(sql"select id, title from articles order by views desc limit 10")
  title("Our articles")
  description("Good things to read, new each week")
  heading("Our articles")
  for one in best { link(one.title, to: "/article/{one.id}") }
}

page "/article/{id}" (id: int) allow public {
  let article = try await db.one<Article>(id)
  if article == null {
    status(404)
    fail PublicError("There is no such article")
  }
  title(article.title)
  description(article.title)
  heading(article.title)
  text(article.text)
}

page "/numbers" () allow public {
  let count = try await cache.get("words", minutes: 10, () => allWords())
  title("Numbers")
  description("How much we have written")
  heading("We have written {count} words")
}
```

```visit
GET /numbers
200 text/html
We have written
```

- `allWords` must read everything. There is no way around it. But nobody needs this number to the second.
- `cache.get` keeps the answer for 10 minutes. The first visitor waits 46 thousandths of a second, and the others one.
- After a change that people must see at once, write `cache.remove("words")`.

## Look at the page like Google

```text
asaan check articles.an --web
```

It finds pictures without a size, inputs without a label, and pages without a title. All of that makes a page slow or hard to use.

## What to do first

| It is slow because | Do this |
|---|---|
| it reads more than it shows | `take`, `limit`, or a class with fewer fields |
| it looks for a value in many rows | write `index` at this field in the table |
| it is the same for everybody | `static page` |
| the work is heavy, and a little old is fine | `cache.get` |
| the pictures are large | [make them smaller](https://asaan.devatstack.com/tutorials/34-picture-album) |

Begin at the top. A cache over a bad question only hides it.

## Common mistakes

| What you see | Why |
|---|---|
| somebody sees the data of another person | private data is in the cache under one name for all. Put the id of the user into the name |
| an old value stays | it is in the cache. Wait, or use `cache.remove` |

## Try it yourself

- Open the browser tools with F12, choose "Network", and look what takes the longest.
- Add an `index` to `views`, and measure again.

## What you learned

Measuring first, asking for less, `static page`, `cache.get`, and `asaan check --web`.

Next: [A website that opens without internet](https://asaan.devatstack.com/tutorials/47-without-internet).
