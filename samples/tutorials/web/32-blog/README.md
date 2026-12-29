# 32. A blog with pages from the database

One program can have thousands of pages without thousands of files. You make a blog: each post is a row in a table, and has its own address.

You need to know [forms and tables](https://asaan.devatstack.com/tutorials/5-notes-website).

## Step 1: a list of posts

```js website file blog.an
class Post {
  id: int
  slug: string
  title: string
  body: string
  at: time
}

table posts of Post {
  id: auto
  slug: unique, max 80
  title: max 120
  body: max 20000
  at: now
}

page "/" () allow public {
  heading("Posts")
  let posts = try await db.all<Post>(sort: "-id", take: 20)
  if posts.length == 0 { text("Nothing here yet.") }
  for post in posts { text(post.title) }
}
```

Run `asaan dev blog.an`, and open http://localhost:8080. It says "Nothing here yet.".

`slug` is the name of a post in the address, such as `my-first-post`. It must be `unique`: two posts cannot live at one address.

## Step 2: write a post

```js website file blog.an
class Post {
  id: int
  slug: string
  title: string
  body: string
  at: time
}

table posts of Post {
  id: auto
  slug: unique, max 80
  title: max 120
  body: max 20000
  at: now
}

// "My first post!" becomes "my-first-post"
fn slugOf(title: string): string {
  return title.lower().replacePattern("[^a-z0-9]+", "-").replacePattern("^-|-$", "")
}

page "/" () allow public {
  heading("Posts")
  let posts = try await db.all<Post>(sort: "-id", take: 20)
  if posts.length == 0 { text("Nothing here yet.") }
  for post in posts { text(post.title) }
}

// Only on your own computer: see "Before you put it online".
page "/write" () allow public {
  heading("A new post")
  form(to: "/write") {
    input(label: "Title", name: "title", required: true)
    textarea(label: "Text", name: "body", rows: 12)
    button("Save")
  }
}

api POST "/write" (title: string min 3 max 120, body: string min 1 max 20000) fails allow public {
  let slug = slugOf(title)
  if slug == "" { fail PublicError("Use some letters from a to z", field: "title") }
  if try await db.exists<Post>((post) => post.slug == slug) { fail PublicError("There is a post with this title", field: "title") }
  try await db.insert<Post>(slug: slug, title: title, body: body)
  goTo("/")
}
```

```visit
POST /write title=My first post!&body=Hello
303 /

GET /
200 text/html
My first post!

POST /write title=My first post&body=Again
400 text/html
There is a post with this title
```

- `slugOf` makes the address. `replacePattern` changes everything that is not a letter or a number into `-`. The second one takes a `-` away at the beginning and the end.
- The program looks for the same slug before it saves. Then the person gets a good message, in place of an error of the database.
- A title with only Urdu letters has no letter from a to z. So the program asks for some. You can also add a field for the address.

## Step 3: one page for each post

```js website file blog.an
app.zone("+05:00") // the clock of Pakistan

class Post {
  id: int
  slug: string
  title: string
  body: string
  at: time
}

table posts of Post {
  id: auto
  slug: unique, max 80
  title: max 120
  body: max 20000
  at: now
}

// "My first post!" becomes "my-first-post"
fn slugOf(title: string): string {
  return title.lower().replacePattern("[^a-z0-9]+", "-").replacePattern("^-|-$", "")
}

// An empty line begins a new paragraph.
fn paragraphs(body: string): html {
  let parts = body.replace("\r", "").split("\n\n").filter((part) => part.trim() != "")
  return html"{parts.map((part) => html"<p>{part}</p>")}"
}

layout (content: html, title: string) {
  title("{title} - Sara writes")
  menu("Sara writes") { link("All posts", to: "/") }
  section { raw(content) }
}

page "/" () allow public {
  heading("Posts")
  let posts = try await db.all<Post>(sort: "-id", take: 20)
  if posts.length == 0 { text("Nothing here yet.") }
  for post in posts {
    card(post.title) {
      text(post.at.format("d MMMM yyyy"))
      link("Read it", to: "/posts/{post.slug}")
    }
  }
}

page "/posts/{slug}" (slug: string) allow public {
  let post = try await db.one<Post>((post) => post.slug == slug)
  if post == null {
    status(404)
    heading("This post does not exist")
    return
  }
  heading(post.title)
  text(post.at.format("d MMMM yyyy"))
  raw(paragraphs(post.body))
}

// Only on your own computer: see "Before you put it online".
page "/write" () allow public {
  heading("A new post")
  form(to: "/write") {
    input(label: "Title", name: "title", required: true)
    textarea(label: "Text", name: "body", rows: 12)
    button("Save")
  }
}

api POST "/write" (title: string min 3 max 120, body: string min 1 max 20000) fails allow public {
  let slug = slugOf(title)
  if slug == "" { fail PublicError("Use some letters from a to z", field: "title") }
  if try await db.exists<Post>((post) => post.slug == slug) { fail PublicError("There is a post with this title", field: "title") }
  try await db.insert<Post>(slug: slug, title: title, body: body)
  goTo("/")
}
```

```visit
POST /write title=Tea in the rain&body=First part.
303 /

GET /posts/tea-in-the-rain
200 text/html
<p>First part.</p>

GET /posts/nothing-here
404 text/html
This post does not exist
```

- `page "/posts/{slug}"` is one page for all posts. The part in `{ }` becomes the input `slug`.
- `status(404)` tells browsers and Google that there is nothing. A page that says "not found" with status 200 lands in the search results.
- `paragraphs` gives `html`. Text inside `{ }` is made safe, so a post cannot put a program on your page.
- `app.zone("+05:00")` is the clock of your country. Without it, a website uses the world time, and a post from two in the morning has the date of yesterday.
- `layout` puts the same menu on all pages.

## Step 4: drafts

A post needs time. So it begins as a draft, and only you see it:

```js website file blog.an
app.zone("+05:00") // the clock of Pakistan

class Post {
  id: int
  slug: string
  title: string
  body: string
  at: time
  shown: bool = false
}

table posts of Post {
  id: auto
  slug: unique, max 80
  title: max 120
  body: max 20000
  at: now
}

// "My first post!" becomes "my-first-post"
fn slugOf(title: string): string {
  return title.lower().replacePattern("[^a-z0-9]+", "-").replacePattern("^-|-$", "")
}

// An empty line begins a new paragraph.
fn paragraphs(body: string): html {
  let parts = body.replace("\r", "").split("\n\n").filter((part) => part.trim() != "")
  return html"{parts.map((part) => html"<p>{part}</p>")}"
}

layout (content: html, title: string) {
  title("{title} - Sara writes")
  menu("Sara writes") { link("All posts", to: "/") }
  section { raw(content) }
}

page "/" () allow public {
  heading("Posts")
  let posts = try await db.all<Post>((post) => post.shown, sort: "-id", take: 20)
  if posts.length == 0 { text("Nothing here yet.") }
  for post in posts {
    card(post.title) {
      text(post.at.format("d MMMM yyyy"))
      link("Read it", to: "/posts/{post.slug}")
    }
  }
}

page "/posts/{slug}" (slug: string) allow public {
  let post = try await db.one<Post>((post) => post.slug == slug && post.shown)
  if post == null {
    status(404)
    heading("This post does not exist")
    return
  }
  heading(post.title)
  text(post.at.format("d MMMM yyyy"))
  raw(paragraphs(post.body))
  description(post.body.slice(0, 150))
}

// Only on your own computer: see "Before you put it online".
page "/write" () allow public {
  heading("A new post")
  form(to: "/write") {
    input(label: "Title", name: "title", required: true)
    textarea(label: "Text", name: "body", rows: 12)
    checkbox(label: "Show it to everybody", name: "shown")
    button("Save")
  }
  heading("All posts", level: 2)
  for post in try await db.all<Post>(sort: "-id") {
    row {
      text(post.title)
      badge(if post.shown { "Shown" } else { "Draft" }, kind: if post.shown { "good" } else { "info" })
      form(to: "/turn/{post.id}") { button(if post.shown { "Hide" } else { "Show" }, kind: "plain") }
    }
  }
}

api POST "/write" (title: string min 3 max 120, body: string min 1 max 20000, shown: bool = false) fails allow public {
  let slug = slugOf(title)
  if slug == "" { fail PublicError("Use some letters from a to z", field: "title") }
  if try await db.exists<Post>((post) => post.slug == slug) { fail PublicError("There is a post with this title", field: "title") }
  try await db.insert<Post>(slug: slug, title: title, body: body, shown: shown)
  goTo("/write", flash: "Saved")
}

api POST "/turn/{id}" (id: int) fails allow public {
  let post = try await db.one<Post>(id)
  if post == null { fail PublicError("This post is gone") }
  try await db.update<Post>(id, shown: !post.shown)
  goTo("/write")
}
```

```visit
POST /write title=Not ready&body=Only an idea
303 /write

GET /
200 text/html
Nothing here yet.

GET /posts/not-ready
404 text/html

POST /turn/1
303 /write

GET /posts/not-ready
200 text/html
Only an idea
```

- `shown: bool = false` has a normal value. So the posts that you have already stay, and become drafts. Show them again with the button.
- The draft must be closed in **two** places: in the list, and at its own address. Somebody could guess the address.
- `description(...)` is the text that Google shows below the title.

## Before you put it online

Everybody can open `/write` now. On a real website, only you may do that. Two things are needed: accounts, as in [Logins](https://asaan.devatstack.com/tutorials/9-logins), and `allow role("admin")` in place of `allow public` at `/write` and `/turn/{id}`. How you become the first admin is in [Logins](https://asaan.devatstack.com/guide/logins#the-first-admin).

## Common mistakes

| What you see | Why |
|---|---|
| a new title, but the old address | the slug is made once. That is good: old links go on working |
| the text is one long piece | write an empty line between two paragraphs |
| your posts are gone after a change | you started the program in another folder. The file `app.db` is in the first one |

## Try it yourself

- Show the first 100 letters of each post in the list: `post.body.slice(0, 100)`.
- Add a button to delete a post.

## What you learned

Pages with a name in the address, a slug, status 404, a layout, and drafts.

Next: [Search, filters and pages](https://asaan.devatstack.com/tutorials/33-search-and-filters).
