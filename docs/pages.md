# HTML, CSS and JavaScript in Asaan

You already know HTML, CSS and JavaScript? Use them inside your pages. Asaan checks them, and keeps
values from visitors safe. A full example is in [samples/15-shop-website.an](../samples/15-shop-website.an).

## HTML

A function can return `html`. Use it again and again:

```js
fn card(name: string, link: string?): html {
  return html"<p class=\"card\"><a href={link}>{name}</a></p>"
}

page "/" () allow public {
  let names = ["Ali", "Sara"]
  raw(html"<div>{names.map((n) => card(n, link: "/{n}"))}</div>")
}
```

- `{value}` puts a value in text or inside quotes. It can never become code.
- `html` inside `html` stays html, also a list of it. `cards.join(html"<hr>")` puts something between.
- **An attribute that can be missing:** write the value without quotes. `null` and `false` leave the
  attribute out: `<a href={link}>`, `<button disabled={busy}>`.
- `raw(...)` takes only `html`, never plain text.

## Code from another website

Paste normal HTML between three quotes. Its `<script>`, `<style>` and `style="..."` work as they are:

```js
page "/count" () allow public {
  raw(html"""
<p id="n">Count: 0</p>
<button id="add">Add</button>
<script>
  let count = 0
  document.getElementById("add").onclick = () => {
    count++
    document.getElementById("n").textContent = "Count: " + count
  }
</script>
    """)
}
```

- Inside `<script>` and `<style>`, `{ }` and `\` are normal. Asaan moves the code to a file, because browsers
  run only files on your pages. Text from a visitor can never become code this way.
- `onclick="..."` inside a tag does not compile. Give the tag an `id` and use `.onclick = ` as above.
- A value does not work inside `<script>` or `<style>`. Use `js"..."` or `css"..."` (next part), or put it in an
  attribute: `<p id="n" data-count="{count}">`, and read `n.dataset.count`.
- Scripts from other websites (`<script src="https://...">`) are blocked. Save the file in `public`.

## CSS and JavaScript with values

```js
page "/" (color: string = "red", names: string = "Ali") allow public {
  heading("Hello")
  stylesheet(css"""
    h1 { color: {{color}} }
    """)
  script(js"""
    const names = {{names.split(",")}}
    document.querySelector('h1').onclick = () => alert(names[0])
    """)
}
```

- Paste your code as it is. `{ }` and `\` are normal here. A value has **two** brackets: `{{color}}`.
- In css, a value is a number, size or color, after the `:`. `{{width}}px` is fine for numbers. Something
  else from a visitor is left out.
- In js, a value can be text, a number, a list, a map or an object. It brings its own quotes: write
  `const a = {{name}}`, not `'{{name}}'`. A whole number above 9007199254740991 is not exact in JavaScript.
- Each part becomes a file that browsers keep, only on the pages that use it. If you need two `{{` in a row
  in your code, write `{ {`.
- Your own files work too: `stylesheet("/site.css")` and `script("/app.js")`.
- Pages have a simple look. Every rule of your own css is stronger. To use the full width:
  `body { max-width: none; padding: 0 }`.

## The folder `public`

Make a folder with the name `public` next to your main file. `public/logo.png` is then `/logo.png` on your
website. `public/icon.svg`, `icon.png` or `favicon.ico` becomes the icon of the website.

- Never sent: names that start with a dot (`.env`), code (`.an`), databases, keys, `.log`, `.ini`, `.bak`, and
  links to other folders. Capital letters must match.
- **`asaan build shop.an` puts the whole folder inside `shop.exe`.** You copy only that one file. `asaan run`
  reads the folder, so you see changes when you load the page again.
- One file can have at most 100 MB. Do not save uploads of visitors here.

## One layout for all pages

```js
layout (content: html, title: string, path: string) {
  title("{title} - My shop")
  raw(html"<header><a href='/'>My shop</a></header><main>{content}</main><footer>2026</footer>")
}
```

`content` is the page. `title` and `path` are optional. Things such as `language("ur")` and
`stylesheet("/site.css")` in the layout count for every page.

## Google and other search engines

| Write this in a page or in the layout | For |
|---|---|
| `title("Shoes")` | The name of the page |
| `description("Good shoes")` | The text under it in Google |
| `shareImage("/cover.jpg")` | The picture in WhatsApp and Facebook |
| `language("ur")` | The language. Urdu, Arabic and others also go from right to left |
| `canonical("/shoes")` | The main address, when a page has more than one |
| `noIndex()` | Keeps the page out of Google |
| `jsonLd(product)` | Facts for Google, from a class. A field `type` becomes `@type` |
| `meta("author", "Sara Khan")` | Any other `<meta>` line. `og:type` and the like become `property` by themselves |
| `headLink("alternate", to: "/ur", language: "ur")` | A `<link>` line, with `type`, `language`, `sizes`, `title` and `media` |

Set `SITE_URL` to your real address, such as `https://shop.pk`. Then the canonical address and the pictures
are complete.

`/sitemap.xml` and `/robots.txt` are made for you. All pages without inputs are in the sitemap. Add others:

```js
sitemap {
  let notes = try await db.all<Note>(sql"select * from notes")
  return notes.map((note) => "/notes/{note.id}")
}
```

For your own version, put `robots.txt` or `sitemap.xml` in `public`.

**An address that has moved:** `page "/old" () allow public { goTo("/new", permanent: true) }`. This sends 301.
`/about/` goes to `/about` by itself.

## Your own error pages

```js
page 404 () allow public { heading("Nothing here") }
page 500 (message: string) allow public {
  heading("Sorry")
  text(message)
}
```

Also `page 400` (for `fail PublicError`) and `page 403`. Without them, visitors see a simple page in your
layout. The `message` never has private details. Those go to the window of your program.
