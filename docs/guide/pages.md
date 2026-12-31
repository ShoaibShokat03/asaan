# Pages

A `page` is what people see in their browser. Your program is the website: there is no other web server to install.

```js website
page "/" () allow public {
  heading("Hello from my website")
  text("Made with Asaan.")
  link("About", to: "/about")
}

page "/about" () allow public {
  heading("About")
  text("This is the second page.")
}
```

```visit
GET /
200 text/html
<h1>Hello from my website</h1>
<p>Made with Asaan.</p>
<a href="/about">About</a>

GET /about
200 text/html
<h1>About</h1>
```

Save it as `site.an`, run `asaan run site.an`, and open http://localhost:8080. The terminal shows:

```text
Your website is ready: http://localhost:8080
Press Ctrl+C to stop it.
```

After you change the file, stop the program with **Ctrl+C**, and run it again.

## The parts of the first line

`page "/about" () allow public { ... }`

| Part | Meaning |
|---|---|
| `"/about"` | the address of the page on your site. It starts with `/` |
| `()` | the inputs. See [below](#inputs-from-the-address) |
| `allow public` | who may open it. `public` is everyone |

You must write `allow`, so a page is never open to everyone by accident:

```js
page "/" () {
  heading("Hello")
}
```

```error
Error: Say who can use this, with `allow`
  in hello.an, line 1, column 13

    1 | page "/" () {
      |             ^

  Help: Write one of these before the `{`: allow public, allow user, allow role("admin"), allow member("admin")
```

`allow user` and `allow role("admin")` are for people who signed in. See [Logins](logins.md). When many pages have the same rule, use a [group](groups.md).

## What you can put on a page

| Write | Shows |
|---|---|
| `heading("Notes")` | a big title at this place |
| `text("Hello")` | a paragraph |
| `link("Home", to: "/")` | a link |
| `raw(html"<hr>")` | any [HTML](html.md): lists, tables, images, forms |
| `title("My notes")` | the name in the browser tab. Without it, the first `heading` is used |
| `goTo("/login")` | sends the visitor to another page of your site |

There are many more parts, such as cards, tables and pictures: see [Design](design.md).

They only take text. For a number, write `text("{count}")`. A page is made from top to bottom, and you can use `if`, loops, functions and
everything else between the parts:

```js website
fn price(amount: decimal): string { return "Rs {amount}" }

page "/" () allow public {
  title("Shop")
  heading("Our fruits")
  let fruits = { "Apple": 50, "Mango": 120 }
  for name, cost in fruits {
    text("{name}: {price(decimal(cost))}")
  }
  if fruits.length > 5 { text("What a big shop!") }
}
```

```visit
GET /
200 text/html
<title>Shop</title>
<p>Apple: Rs 50</p>
<p>Mango: Rs 120</p>
```

These parts only work directly inside a `page`, not in your own functions. To use a piece on more pages, make a function that gives
[`html`](html.md#your-own-pieces).

## Text is always safe

Text from a visitor can never become HTML or a program on your page. `text("<b>Hi</b>")` shows the letters `<b>Hi</b>`, not bold text.

## Inputs from the address

A name in `{ }` in the address becomes an input. Other inputs come from the part after `?`.

```js website
page "/hello/{name}" (name: string, times: int = 1) allow public {
  for i in 1..times { text("Hello {name}, {i}") }
}

page "/hello/everybody" () allow public {
  text("Hello to all")
}
```

```visit
GET /hello/Ali?times=2
200 text/html
<p>Hello Ali, 1</p>
<p>Hello Ali, 2</p>

GET /hello/everybody
200 text/html
<p>Hello to all</p>

GET /hello/Ali?times=many
400 text/html
`times` must be a whole number
```

- An input can be `string`, `int`, `float`, `decimal`, `bool`, [`time`](time.md) or an [enum](enums.md), or a list of these: `(tag: [string])` for
  `?tag=a&tag=b`. Asaan reads and checks it before your code runs.
- With a default value, or a type with `?`, the visitor can leave it out. Without them, a missing input gives an error page with
  status 400.
- A wrong value in the path itself, such as `/notes/abc` where `id` is an `int`, gives status 404: this page does not exist.
- A fixed address, such as `/hello/everybody`, goes before one with `{name}`.
- Only one input can stand between two `/`.
- `/about/` is another address than `/about`.

An `int` from a visitor can be very big. For things such as `times` above, set a limit in your code.

## A page that waits

Inside a page you can use `await` and `try` for [files](files.md) and the [database](database.md). A page does not need the words
`async` or `fails`.

## Errors in a page

```js website
page "/notes/{id}" (id: int) allow public {
  if id > 100 { fail PublicError("This note does not exist") }
  if id == 13 { fail "The secret table is broken" }
  heading("Note {id}")
}
```

```visit
GET /notes/500
400 text/html
This note does not exist

GET /notes/13
500 text/html
Something went wrong. The number of this problem is

GET /none
404 text/html
```

- `fail PublicError("...")` shows its message to the visitor, with status 400.
- Every other error stays private. The visitor gets a number, and your terminal shows the same number with the real message, the file
  and the line.
- Mistakes such as a division by zero stop only that visit. The website goes on.

An address that does not exist gives the status 404. A browser shows a small page for it. You can
[write these pages yourself](layout.md#your-own-error-pages).

## Stop a page early

`return` ends the page. What was already added is shown. `goTo` does not stop the page by itself, so write `return` after it when more
code follows:

```js website
page "/old" () allow public {
  goTo("/new")
}

page "/new" () allow public {
  heading("The new page")
  return
}
```

```visit
GET /old
303 /new

GET /new
200 text/html
<h1>The new page</h1>
```

`goTo` only leads to pages of your own site.

## The look

Every page gets a simple, clean style, which also works on phones and in dark mode. For cards, colours and a look of your own, see
[Design](design.md).

## The same menu on every page

Write it once, in a [layout](layout.md). There you also find the words for Google.

## Pictures and other files

Put them in the folder `public`. See [Pictures, CSS and JavaScript files](own-files.md).

## Pages that change while they are open

See [Live screens](live-screens.md).

## A page that is made once: `static page`

Many pages are the same for every visitor: prices, a menu, a list of articles. Write `static` before `page`. Asaan then makes the page once, keeps it, and sends it to everybody. That is faster, and the database rests.

```js check
class Price {
  id: int
  name: string
  cost: int
}
table prices of Price { id: auto }

static page "/prices" () fails allow public {
  load all = try await db.all<Price>()
  heading("Prices")
  for price in all { text("{price.name}: {price.cost}") }
}
```

- When your program changes a table that the page has read, the page is made again by itself.
- Something that changes by itself, like the time, needs a limit: `static page "/news" () allow public every "10 minutes" { ... }`.
- To make a page again now, write `remake("/prices")` in an api or a click.
- A page with [inputs from the address](#inputs-from-the-address) is kept once for each input.
- Everybody gets the same page, so it can have nothing about one person: no login, no cookies, no forms. Asaan finds this before the program runs. Then use a normal `page`.

## A single-page app

Write this line once, outside the pages:

```js website check
app.start(spa: true)

layout(content: html) {
  menu("App-1") {
    link("Home", to: "/")
    link("About", to: "/about")
  }
  raw(content)
}

page "/" () allow public {
  title("Home")
  heading("Home")
}

page "/about" () allow public {
  title("About")
  heading("About")
}
```

Now a link changes only what is on the screen. The browser does not load the whole page again. You do not need a `state` for it, and it works with links in your own HTML too.

- The address, the back button and the title keep working. Every page also opens by its own address, so Google can find it.
- Only the parts that are different change. A menu, a picture or a video that is the same on both pages stays as it is. An open phone menu or dialog closes.
- A page that was seen opens again at once. Asaan asks the server at the same time, and when something is new there, the page changes. This is only for pages that are the same for
  everybody: a page with a login or a `state` comes from the server each time. After a call of a `server fn`, nothing is kept.
- What the visitor typed in the page goes away. In the [`layout`](layout.md) around the pages it stays, such as in a search box.
- A value for more than one page: [state for the whole website](live-screens.md#state-for-the-whole-website).
- What is the same on all pages goes in the [`layout`](layout.md), so you write it once.
- These still load the whole page: links to other websites and to files, links with `target`, a form with `to:`, and pages that add their own JavaScript with `script`.
- A `<script>` in your `layout` also loads the whole page each time. Write `<script data-once>` when it must run only once. It can listen to `an-show`, which comes after each new
  page: `document.addEventListener("an-show", show)`.
- `app.spa()` is a short way to write `app.start(spa: true)`. More settings: [`app`](settings.md#the-settings-in-your-code-app).
- Without this line, only pages with a `state` or an event do this.

## Common mistakes

| You wrote | Write this |
|---|---|
| `page "about"` | `page "/about"` |
| `page "/" (): string` | `page "/" ()`. A page gives nothing back |
| `print("Hello")` for the visitor | `text("Hello")`. `print` writes in your terminal |
| `text(5)` | `text("{5}")` |
| `raw("<b>Hi</b>")` | `raw(html"<b>Hi</b>")` |
