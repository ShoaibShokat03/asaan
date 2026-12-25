# HTML

The page parts `heading`, `text` and `link` are enough for a simple page. For everything else, such as lists, tables, images and forms,
write HTML.

```js website
page "/" () allow public {
  let name = "Ali & <Sara>"
  raw(html"""
    <h2>Welcome</h2>
    <p>Hello <b>{name}</b></p>
    <hr>
    """)
}
```

```visit
GET /
200 text/html
<h2>Welcome</h2>
<p>Hello <b>Ali &amp; &lt;Sara&gt;</b></p>
```

`html"..."` is HTML text, with the type `html`. `raw(...)` puts it on the page. For more than one line, use `html"""`.

If HTML is new for you, start with [Coming from HTML](from-html.md). It shows the most used tags.

## Values are safe

A value in `{ }` can never become a tag or a program. Asaan knows where the value stands, and makes it safe for that place:

| Place | What happens |
|---|---|
| between tags: `<b>{name}</b>` | `<` becomes `&lt;`, and so on |
| in an attribute with quotes: `title="{name}"` | the same, and quotes cannot end it |
| in a link: `href="{address}"` | only `http`, `https`, `mailto`, `tel` and your own pages. Anything else becomes `#` |
| later in a link: `href="/find?q={word}"` | special letters become codes such as `%20` |

```js website
page "/" () allow public {
  let bad = "javascript:alert(1)"
  let word = "red & blue"
  raw(html"<a href='{bad}'>One</a> <a href='/find?q={word}'>Two</a>")
}
```

```visit
GET /
200 text/html
<a href='#'>One</a> <a href='/find?q=red%20%26%20blue'>Two</a>
```

In places where a value could run harmful code, Asaan refuses it:

```js
page "/" (name: string = "") allow public {
  raw(html"<script>let name = '{name}'</script>")
}
```

```error
Error: `{name}` is not a value inside <script>
  in hello.an, line 2, column 11

    2 |   raw(html"<script>let name = '{name}'</script>")
      |           ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

  Help: Use script(js"let a = {{name}}"), or an attribute such as data-a="{name}". For real brackets, put spaces: { name }
```

The same is true for `style="..."`, `onclick="..."`, `srcset`, for comments, for the names of tags and attributes, and for the address
that a `<script>` or `<iframe>` loads. An attribute with a value needs quotes: `<a href="{link}">`.

Inside `{ }` you can use numbers, `bool`, text, `html` and lists of `html`.

## Quotes

Inside `html"..."`, use single quotes for attributes: `html"<a href='/'>Home</a>"`. Inside `html"""`, both kinds are fine.

A real `{`, for example in CSS, is written as `\{`.

## Lists

`map` turns each item into a piece of HTML. A list of `html` can be put in as it is:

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

## A table

```js website
class Product {
  name: string
  price: decimal
}

page "/" () allow public {
  let products = [Product("Pen", 2.5), Product("Book", 20)]
  let rows = products.map((product) => html"<tr><td>{product.name}</td><td>{product.price}</td></tr>")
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
<tr><td>Pen</td><td>2.5</td></tr><tr><td>Book</td><td>20</td></tr>
```

## Your own pieces

A function can give `html`. So you write a menu or a card once, and use it on every page:

```js website
fn menu(): html {
  return html"<nav><a href='/'>Home</a> <a href='/about'>About</a></nav>"
}

fn card(name: string, body: html): html {
  return html"<section><h2>{name}</h2>{body}</section>"
}

page "/" () allow public {
  raw(menu())
  raw(card("News", html"<p>We are <b>open</b>.</p>"))
}

page "/about" () allow public {
  raw(menu())
  heading("About")
}
```

```visit
GET /
200 text/html
<nav><a href='/'>Home</a> <a href='/about'>About</a></nav>
<section><h2>News</h2><p>We are <b>open</b>.</p></section>
```

## A part only sometimes

```js website
page "/" (sale: bool = false) allow public {
  let notice = if sale { html"<b>Sale today!</b>" } else { html"" }
  raw(html"<p>Welcome {notice}</p>")
}
```

```visit
GET /?sale=true
200 text/html
<p>Welcome <b>Sale today!</b></p>

GET /
200 text/html
<p>Welcome </p>
```

## Tags as functions

You can also write HTML without HTML. Every tag is a function. First come the attributes in `{ }`, and then what is inside:

```js website check
fn card(name: string, price: int): html {
  return div({class: "card", data-price: price},
    h2(name),
    p({class: "price"}, "Rs {price}"),
    a({href: "/buy?name={name}"}, "Buy")
  )
}

page "/" () allow public {
  div({class: "shop"},
    card("Tea", 50),
    card("Milk", 90)
  )
}
```

- Attributes can be left out: `p("Hello")`. `p({}, "Hello")` and `p("", "Hello")` are the same.
- Inside can be text, numbers, other tags, `html`, and lists: `ul(names.map((name) => li(name)))`.
- `null` and `false` leave an attribute out: `input({name: "a", disabled: false})`. `true` writes only its name.
- All values are made safe, as in `html"..."`.
- On its own line in a page, a tag is shown at once. You do not need `raw`.
- `form`, `button`, `input`, `table`, `section`, `footer`, `select`, `textarea` and `video` are also [ready parts](design.md). On their own line they are the tag only when they
  start with `{ }`: `section({class: "a"}, "Hello")`. Inside another tag, `button("Buy")` is the tag.
- `div(7, 2)` with two numbers is not a tag: it [divides](numbers.md#calculating). To show two numbers in a `div`, write `div({}, 7, 2)`.
- Your own function with the same name comes first.
- For a click that changes a `state`, use the ready part `button("Buy", onClick: ...)`.

## Limits

- `raw` puts HTML in the page at the place where you write it, always inside `<body>`. For `<head>` there are ready words, such as
  `title`, `description`, `meta` and `headLink`. See [Search engines](layout.md#search-engines).
- `<script>` with fixed code works: Asaan moves it to a file. A value cannot stand inside it, and `onclick="..."` does not compile.
  See [Coming from JavaScript](from-javascript.md).
- Your own pictures, CSS files and scripts go in the folder `public`. See [Pictures, CSS and JavaScript files](own-files.md).
- `html` is not text, and it cannot be saved in the database. Save the plain values, and make the HTML when you show them.
