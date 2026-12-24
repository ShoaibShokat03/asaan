# Coming from HTML

HTML describes what is on a page. Each entry here shows the HTML, then the same in Asaan, and then what Asaan makes from it.

Many things have their own word in Asaan, such as `heading`, `image` and `card`. All of them are in [Design](design.md). For the others, you write the HTML itself
inside `raw(html"...")`. See also [Pages](pages.md) and [HTML](html.md).

| HTML | Asaan |
|---|---|
| `<h1>` | `heading("...")` |
| `<p>` | `text("...")` |
| `<a>` | `link("...", to: "/")` |
| `<title>` | `title("...")` |
| `<h2>` | `heading("...", level: 2)` |
| `<img>`, `<video>` | `image("/cat.jpg", label: "A cat")`, `video(...)` |
| `<table>`, `<form>`, `<nav>` | `table(...)`, `form(...) { }`, `menu(...) { }`, or your own HTML |
| `<ul>` and all others | `raw(html"...")` |
| `<meta>`, `<link>` | `description(...)`, `shareImage(...)`, `stylesheet(...)`. For others [`meta(...)` and `headLink(...)`](layout.md#other-lines-in-head-meta-and-headlink) |

## The whole page

```html
<!doctype html>
<html>
  <head>
    <meta charset="utf-8">
    <title>My shop</title>
  </head>
  <body>
    <p>Welcome</p>
  </body>
</html>
```

```js website
page "/" () allow public {
  title("My shop")
  text("Welcome")
}
```

```visit
GET /
200 text/html
<!doctype html>
<meta charset="utf-8">
<title>My shop</title>
<p>Welcome</p>
```

**Asaan makes:** the whole page around your content, with `<html>`, `<head>`, `<body>`, the settings for phones, and a simple style.

## Headings

```html
<h1>Our shop</h1>
<h2>Fruits</h2>
```

```js website
page "/" () allow public {
  heading("Our shop")
  raw(html"<h2>Fruits</h2>")
}
```

```visit
GET /
200 text/html
<h1>Our shop</h1>
<h2>Fruits</h2>
```

**Asaan makes:** `heading` becomes `<h1>`. The first one is also the title of the browser tab, unless you use `title`. For smaller
headings write `heading("Fruits", level: 2)`.

## Text

```html
<p>Fresh &amp; cheap</p>
<p>Open <b>every</b> day</p>
```

```js website
page "/" () allow public {
  text("Fresh & cheap")
  raw(html"<p>Open <b>every</b> day</p>")
}
```

```visit
GET /
200 text/html
<p>Fresh &amp; cheap</p>
<p>Open <b>every</b> day</p>
```

**Asaan makes:** `text` becomes `<p>`. You write normal letters, and signs such as `&` and `<` are made safe for you.

## Links

```html
<a href="/about">About us</a>
<a href="https://example.com" target="_blank">Another site</a>
```

```js website
page "/" () allow public {
  link("About us", to: "/about")
  raw(html"<a href='https://example.com' target='_blank'>Another site</a>")
}

page "/about" () allow public { heading("About us") }
```

```visit
GET /
200 text/html
<a href="/about">About us</a>
<a href='https://example.com' target='_blank'>Another site</a>
```

**Asaan makes:** `link` becomes an `<a>`. For a link inside a sentence, write the HTML.

## Images

```html
<img src="https://example.com/cat.jpg" alt="A cat" width="300">
```

```js website
page "/" () allow public {
  raw(html"<img src='https://example.com/cat.jpg' alt='A cat' width='300'>")
}
```

```visit
GET /
200 text/html
<img src='https://example.com/cat.jpg' alt='A cat' width='300'>
```

**Asaan makes:** the same `<img>`. For a picture of your own, put it in the folder [`public`](own-files.md), and write `/cat.jpg`. Always write the `alt` text, for
people who cannot see the picture. Shorter: `image("/cat.jpg", label: "A cat")`.

## Lists

```html
<ul>
  <li>Apple</li>
  <li>Mango</li>
</ul>
```

```js website
page "/" () allow public {
  let fruits = ["Apple", "Mango"]
  let items = fruits.map((fruit) => html"<li>{fruit}</li>")
  raw(html"<ul>{items}</ul>")
}
```

```visit
GET /
200 text/html
<ul><li>Apple</li><li>Mango</li></ul>
```

**Asaan makes:** one `<li>` for each item of your list. For a fixed list, you can also write the HTML by hand. `<ol>` works in the same way.

## Tables

```html
<table>
  <tr><th>Name</th><th>Price</th></tr>
  <tr><td>Pen</td><td>2</td></tr>
</table>
```

```js website
page "/" () allow public {
  let prices = { "Pen": 2, "Book": 20 }
  var rows: [html] = []
  for name, price in prices {
    rows.add(html"<tr><td>{name}</td><td>{price}</td></tr>")
  }
  raw(html"""
    <table>
      <tr><th>Name</th><th>Price</th></tr>
      {rows}
    </table>
    """)
}
```

```visit
GET /
200 text/html
<tr><td>Pen</td><td>2</td></tr><tr><td>Book</td><td>20</td></tr>
```

**Asaan makes:** the same table, with lines between the rows.

## Forms, inputs and buttons

HTML can only show a form. Something on the server must receive it. In Asaan both parts are in one file:

```html
<form method="post" action="/order">
  <label>Name <input name="name" required></label>
  <label>How many? <input name="count" type="number" value="1"></label>
  <label><input name="gift" type="checkbox"> As a gift</label>
  <button>Order</button>
</form>
```

```js website
page "/" () allow public {
  raw(html"""
    <form method="post" action="/order">
      <label>Name <input name="name" required></label>
      <label>How many? <input name="count" type="number" value="1"></label>
      <label><input name="gift" type="checkbox"> As a gift</label>
      <button>Order</button>
    </form>
    """)
}

api POST "/order" (name: string, count: int, gift: bool = false) allow public {
  print("{name} wants {count}, gift: {gift}")
  goTo("/")
}
```

```visit
GET /
200 text/html
<form method="post" action="/order">
<button>Order</button>

POST /order name=Ali&count=2
303 /
```

**Asaan makes:** the same form, and a part of the server that checks each input. All kinds of inputs are in [Forms](forms.md).

For a button that changes the page at once, use `button("Add", onClick: ...)`. See [Coming from JavaScript](from-javascript.md#click).

## A menu on every page

In HTML you copy the menu into every file. In Asaan it is a function:

```html
<nav>
  <a href="/">Home</a>
  <a href="/about">About</a>
</nav>
```

```js website
fn menu(): html {
  return html"<nav><a href='/'>Home</a> <a href='/about'>About</a></nav>"
}

page "/" () allow public {
  raw(menu())
  heading("Home")
}

page "/about" () allow public {
  raw(menu())
  heading("About")
}
```

```visit
GET /about
200 text/html
<nav><a href='/'>Home</a> <a href='/about'>About</a></nav>
<h1>About</h1>
```

**Asaan makes:** the same `<nav>` on each page. Change it once, and it changes everywhere.

## Boxes: `div`, `section` and others

```html
<section>
  <h2>News</h2>
  <p>We are open.</p>
</section>
```

```js website
fn box(name: string, body: string): html {
  return html"<section><h2>{name}</h2><p>{body}</p></section>"
}

page "/" () allow public {
  raw(box("News", "We are open."))
}
```

```visit
GET /
200 text/html
<section><h2>News</h2><p>We are open.</p></section>
```

**Asaan makes:** the same tags.

You can also open a tag in one `raw`, and close it in a later one. Then `heading`, `text` and others can stand between them:

```js website
page "/" () allow public {
  raw(html"<section>")
  heading("News")
  text("We are open.")
  raw(html"</section>")
}
```

```visit
GET /
200 text/html
<section>
<h1>News</h1>
</section>
```

Asaan does not check that you close every tag. When a page looks strange, look for a missing `</section>` or `</div>` first.

## Meta tags

```html
<meta name="description" content="The best fruits in Lahore">
<meta property="og:image" content="https://example.com/shop.jpg">
<link rel="icon" href="/icon.png">
```

```js website
page "/" () allow public {
  title("Fresh fruits")
  description("The best fruits in Lahore")
  shareImage("/shop.jpg")
  heading("Fruits")
}
```

**Asaan makes:** the `<meta>` lines. It writes `charset` and `viewport` by itself. For the icon, put a file `icon.png` in the folder `public`. See
[Search engines](layout.md#search-engines).

## Comments

```html
<!-- Visitors can see this in the source of the page -->
```

```js website
page "/" () allow public {
  // Visitors never see this.
  text("Hello")
}
```

```visit
GET /
200 text/html
<p>Hello</p>
```

**Asaan makes:** nothing. Its comments stay in your code.

## Raw HTML: the rules

- `raw(html"...")` puts it in the page. `html` functions make pieces that you can use again.
- Use `'` for attributes in `html"..."`. In `html"""..."""` you can use both.
- Every value in `{ }` is made safe. Values that could run code are refused. See [HTML](html.md#values-are-safe).
- `<script>` with fixed code works. `onclick="..."` does not compile: give the button an `id`. See [Coming from JavaScript](from-javascript.md#raw-javascript).
