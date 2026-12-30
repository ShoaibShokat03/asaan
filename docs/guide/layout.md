# One layout for all pages

Most websites show the same menu and the same end on every page. Write them once, in a `layout`.

```js website
layout (content: html, title: string, path: string) {
  title("{title} - My shop")
  raw(html"<header><a href='/'>My shop</a> <a href='/about'>About</a></header>")
  raw(html"<main>{content}</main>")
  raw(html"<footer>Open from 9 to 6</footer>")
}

page "/" () allow public {
  heading("Welcome")
}

page "/about" () allow public {
  heading("About us")
}
```

| Input | What it is |
|---|---|
| `content: html` | the page itself. Put it where you want it |
| `title: string` | the title of the page. You can leave it out |
| `path: string` | the address, such as `/about`. You can leave it out |

- A program has one layout. It is used for every page, also for the error pages.
- `language("ur")` and `stylesheet("/site.css")` in the layout count for every page.
- It can have parts that change: see [A menu, a search box or a cart](#a-menu-a-search-box-or-a-cart).

## The page that is open now

`path` tells you which link to mark in the menu:

```js website
fn item(name: string, to: string, path: string): html {
  let now = if path == to { "page" } else { null }
  return html"<a href={to} aria-current={now}>{name}</a> "
}

layout (content: html, path: string) {
  raw(html"<nav>{item("Home", to: "/", path: path)}{item("Prices", to: "/prices", path: path)}</nav>")
  raw(content)
}

page "/" () allow public { heading("Home") }
page "/prices" () allow public { heading("Prices") }
```

`null` leaves the attribute out. See [HTML](html.md).

## A menu, a search box or a cart

**This needs the next version of Asaan, after 0.9.3.**

A layout can use `state`, `live` and events, as a page:

```js website
class Order {
  id: int
  text: string
}

table orders of Order { id: auto }

state cart = 0

layout (content: html, title: string, path: string) {
  state open = false
  live count = try await db.count<Order>()

  title("{title} - My shop")
  row {
    button("Menu", onClick: () => open = !open)
    text("Cart: {cart}. Orders today: {count}")
  }
  if open {
    link("Home", to: "/")
    link("Tea", to: "/tea")
  }
  raw(html"<main>{content}</main>")
}

page "/" () allow public {
  title("Home")
  heading("Welcome")
}

page "/tea" () allow public {
  title("Tea")
  heading("Tea")
  button("Buy", onClick: () => cart += 1)
}
```

```visit
GET /tea
200 text/html
Menu
Cart: 0. Orders today: 0
Tea
Buy
```

- **It stays.** When the visitor goes to another page, the menu stays open, and the search box keeps its text. Only what the server gives, such as `title`, `path` and `count`, gets its new value. For this, your website works as with [`app.start(spa: true)`](pages.md#a-single-page-app).
- A page and the layout share a value with a [`state` outside the pages](live-screens.md#state-for-the-whole-website), such as `cart` here.
- Only the lines that change go to the browser. All others stay plain HTML.
- Should the page itself be inside a part that changes, such as an `if`? Then write `raw(content)` alone, without HTML around it.

## Search engines

These words tell Google and other sites about a page. Write them in a page, or in the layout when they count for every page.

| Write | For |
|---|---|
| `title("Shoes")` | the name of the page |
| `description("Good shoes for children")` | the text under it in Google |
| `shareImage("/cover.jpg")` | the picture when somebody shares the page in WhatsApp or Facebook |
| `language("ur")` | the language. Urdu, Arabic and others also go from right to left |
| `canonical("/shoes")` | the main address, when a page has more than one |
| `noIndex()` | keeps the page out of Google |
| `jsonLd(product)` | facts for Google, from an object. A field `type` becomes `@type` |
| `meta("author", "Sara Khan")` | any other `<meta>` line |
| `headLink("alternate", to: "/ur", language: "ur")` | a `<link>` line |

```js website
page "/shoes" () allow public {
  title("Shoes for children")
  description("Strong shoes, from size 20 to 35")
  shareImage("/shoes.jpg")
  heading("Shoes")
}
```

### Other lines in `<head>`: `meta` and `headLink`

```js website
page "/news" () allow public {
  title("News")
  meta("author", "Sara Khan")
  meta("og:type", "article")
  meta("google-site-verification", "abc123")
  headLink("alternate", to: "/ur/news", language: "ur")
  headLink("icon", to: "/news.png", type: "image/png")
  heading("News")
}
```

```visit
GET /news
200 text/html
<meta name="author" content="Sara Khan">
<meta property="og:type" content="article">
hreflang="ur"
```

- The first value is the name. Write it in the code as plain text. The second one can be any text, also from the database. Asaan makes it safe.
- Names such as `og:type` and `article:author` become `property="..."` by themselves.
- `headLink` takes `alternate`, `icon`, `apple-touch-icon`, `mask-icon`, `manifest`, `next`, `prev`, `author`, `license`, `me`, `help`, `search`,
  `preconnect` and `dns-prefetch`. It can also have `type`, `language`, `sizes`, `title` and `media`.
- When the page and the layout give the same `meta`, the one of the page counts.
- Your own `og:title`, `twitter:card` or `icon` replaces the one that Asaan makes.
- `http-equiv` and names that change the safety of the page, such as `referrer`, do not compile. For CSS use `stylesheet`, and for scripts `script`.

Set `SITE_URL` to your real address in [`.env`](env.md), such as `https://shop.pk`. Then the addresses for Google and WhatsApp are complete.

## The parts of a page: `page.head`, `page.meta` and `page.body`

```js website check
page "/news" () allow public {
  page.head {
    page.title("News")
    page.meta.description("What is new")
    page.meta.author("Sara Khan")
    page.meta.ogType("article")
    page.link("icon", to: "/news.png")
  }
  page.body {
    heading("News")
  }
}
```

| Write | The same as |
|---|---|
| `page.title("News")`, `page.meta.title("News")` | `title("News")` |
| `page.meta.description("...")` | `description("...")` |
| `page.meta.image("/a.jpg")` | `shareImage("/a.jpg")` |
| `page.meta.author("Sara")` | `meta("author", "Sara")` |
| `page.meta.themeColor("#fff")` | `meta("theme-color", "#fff")` |
| `page.meta.ogType("article")`, `page.meta.twitterSite("@a")` | `meta("og:type", ...)`, `meta("twitter:site", ...)` |
| `page.link("icon", to: "/a.png")` | `headLink("icon", to: "/a.png")` |
| `page.canonical`, `page.language`, `page.noIndex`, `page.jsonLd`, `page.stylesheet`, `page.script` | the same words without `page.` |

`page.head { }` and `page.body { }` only put your code in order. You can leave them out. `state` lines still come before all of this.

## AI assistants: `llms.txt`

Asaan makes `/llms.txt` for you. AI assistants read there what your website is, and which pages it has. The pages are the same as in the sitemap. Say more with
`app.name("My shop")` and `app.about("Fresh bread in Lahore")`.

`app.aiAgents(false)` writes in `robots.txt` that programs such as GPTBot and ClaudeBot may not read the website, and removes `/llms.txt`. Good programs follow it, but
it is not a lock. For private pages use `allow user`.

## The list of pages: `sitemap`

Asaan makes `/sitemap.xml` and `/robots.txt` for you. All pages without inputs are in the list. Add the others yourself:

```js website
class Product {
  id: int
  name: string
}
table products of Product { id: auto }

page "/products/{id}" (id: int) allow public {
  let product = try await db.one<Product>(id)
  if product == null { fail PublicError("We do not have this product") }
  heading(product.name)
}

sitemap {
  let products = try await db.all<Product>()
  return products.map((product) => "/products/{product.id}")
}
```

For your own version, put `robots.txt` or `sitemap.xml` in the folder [`public`](own-files.md). Or write it with an `api`:

```js website
page "/" () allow public { heading("Home") }

api GET "/robots.txt" () allow public {
  sendText("User-agent: *\nDisallow: /cart\n")
}
```

```visit
GET /robots.txt
200 text/plain
User-agent: *
Disallow: /cart
```

For `/sitemap.xml`, write `sendText(xml, type: "application/xml")`.

## An address that has moved

```js website
page "/old" () allow public { goTo("/new", permanent: true) }
page "/new" () allow public { heading("The new address") }
```

`permanent: true` tells Google to remember the new address.

## Your own error pages

```js website
page 404 () allow public {
  heading("Nothing here")
  link("Back to the start", to: "/")
}

page 500 (message: string) allow public {
  heading("Sorry")
  text(message)
}
```

You can write `page 400` (for `fail PublicError`), `403`, `404` and `500`. Without them, visitors see a simple page in your layout. `message` never has private
details. Those are only in the window of your program. There is also `page 503`, for a website that is [paused](pause.md).
