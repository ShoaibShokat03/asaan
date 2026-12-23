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
- A layout cannot have `state` or events. See [Live screens](live-screens.md#limits).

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

```js website
page "/shoes" () allow public {
  title("Shoes for children")
  description("Strong shoes, from size 20 to 35")
  shareImage("/shoes.jpg")
  heading("Shoes")
}
```

Set `SITE_URL` to your real address in [`.env`](env.md), such as `https://shop.pk`. Then the addresses for Google and WhatsApp are complete.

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

For your own version, put `robots.txt` or `sitemap.xml` in the folder [`public`](own-files.md).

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
details. Those are only in the window of your program.
