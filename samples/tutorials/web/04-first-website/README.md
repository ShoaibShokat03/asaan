# 4. Your first website

You make a website for a small shop, with two pages. You need no web server and no other files. Your program is the server.

## Step 1: one page

Make a file `site.an`:

```js website file site.an
page "/" () allow public {
  heading("Ali's fruit shop")
  text("Fresh fruit, every day.")
}
```

Run it:

```text
asaan run site.an
```

The terminal shows:

```text
Your website is ready: http://localhost:8080
Press Ctrl+C to stop it.
```

Open http://localhost:8080 in your browser. You see a big title and a line of text. `localhost` is the name for your own computer. Nobody else can see the
page yet.

```visit
GET /
200 text/html
fruit shop</h1>
<p>Fresh fruit, every day.</p>
```

- `page "/"` is the page at the address `/`, the first page of a site.
- `()` holds the inputs. This page has none.
- `allow public` means that everybody may open it. You must always say it.

A box like the last one shows some of what the browser gets: the address, the status 200 for "good", and lines of the page.

## Step 2: change it

The program that runs does not see your changes. So for every change: press **Ctrl+C** in the terminal, run it again, and load the page again with **F5**.

Add a second page, and links between them:

```js website file site.an
page "/" () allow public {
  heading("Ali's fruit shop")
  text("Fresh fruit, every day.")
  link("Our fruits", to: "/fruits")
}

page "/fruits" () allow public {
  heading("Our fruits")
  text("Mango, apple and banana.")
  link("Back", to: "/")
}
```

```visit
GET /fruits
200 text/html
<h1>Our fruits</h1>
<p>Mango, apple and banana.</p>
<a href="/">Back</a>
```

Click on the links. You have a website with two pages.

What happens when you open http://localhost:8080/cars? Asaan answers that this page does not exist:

```visit
GET /cars
404
```

## Step 3: data and a loop

Now the fruits come from a list, with a price for each. A page can use everything that you know from programs:

```js website file site.an
class Fruit {
  name: string
  price: decimal
}

fn allFruits(): [Fruit] {
  return [Fruit("Mango", 250), Fruit("Apple", 180), Fruit("Banana", 90.50)]
}

page "/" () allow public {
  heading("Ali's fruit shop")
  text("Fresh fruit, every day. We have {allFruits().length} kinds.")
  link("Our fruits", to: "/fruits")
}

page "/fruits" () allow public {
  heading("Our fruits")
  for fruit in allFruits() {
    text("{fruit.name}: Rs {fruit.price}")
  }
  link("Back", to: "/")
}
```

```visit
GET /
200 text/html
We have 3 kinds.

GET /fruits
200 text/html
<p>Mango: Rs 250</p>
<p>Banana: Rs 90.5</p>
```

Add a fruit to the list, and both pages change.

## Step 4: your own HTML

`heading`, `text` and `link` make simple pages. For more, write HTML. HTML is the language of pages: `<b>` starts bold letters and `</b>` ends them. A table
shows the prices better:

```js website file site.an
class Fruit {
  name: string
  price: decimal
}

fn allFruits(): [Fruit] {
  return [Fruit("Mango", 250), Fruit("Apple", 180), Fruit("Banana", 90.50)]
}

fn menu(): html {
  return html"<nav><a href='/'>Home</a> | <a href='/fruits'>Fruits</a></nav>"
}

page "/" () allow public {
  raw(menu())
  heading("Ali's fruit shop")
  raw(html"<p>Fresh fruit, <b>every day</b>. We have {allFruits().length} kinds.</p>")
}

page "/fruits" () allow public {
  raw(menu())
  heading("Our fruits")
  let rows = allFruits().map((fruit) => html"<tr><td>{fruit.name}</td><td>Rs {fruit.price}</td></tr>")
  raw(html"""
    <table>
      <tr><th>Fruit</th><th>Price for 1 kg</th></tr>
      {rows}
    </table>
    """)
}
```

```visit
GET /
200 text/html
<nav><a href='/'>Home</a> | <a href='/fruits'>Fruits</a></nav>
<p>Fresh fruit, <b>every day</b>. We have 3 kinds.</p>

GET /fruits
200 text/html
<tr><td>Mango</td><td>Rs 250</td></tr>
```

- `html"..."` is a piece of HTML, and `raw(...)` puts it on the page.
- `menu` is written once, and used on both pages.
- `map` makes one table row from each fruit.

## Step 5: a page for each fruit

One `page` can show all fruits, when a part of the address is an input. Add this page at the end:

```js website file site.an
class Fruit {
  name: string
  price: decimal
}

fn allFruits(): [Fruit] {
  return [Fruit("Mango", 250), Fruit("Apple", 180), Fruit("Banana", 90.50)]
}

page "/" () allow public {
  heading("Ali's fruit shop")
  for fruit in allFruits() { link(fruit.name, to: "/fruits/{fruit.name.lower()}") }
}

page "/fruits/{name}" (name: string, kilos: int = 1) allow public {
  let found = allFruits().filter((fruit) => fruit.name.lower() == name)
  if found.length == 0 { fail PublicError("We do not sell {name}") }
  let fruit = found[0]
  heading(fruit.name)
  text("{kilos} kg costs Rs {fruit.price * decimal(kilos)}")
  link("Back", to: "/")
}
```

```visit
GET /fruits/mango
200 text/html
<h1>Mango</h1>
<p>1 kg costs Rs 250</p>

GET /fruits/mango?kilos=3
200 text/html
<p>3 kg costs Rs 750</p>

GET /fruits/car
400 text/html
We do not sell car

GET /fruits/mango?kilos=many
400 text/html
`kilos` must be a whole number
```

- `{name}` in the address fills the input `name`.
- `kilos` comes after a `?` in the address. It has a default, so you can leave it out.
- Asaan checks that `kilos` is a number. You did not have to write that.
- `fail PublicError(...)` shows a message to the visitor.

## Try it yourself

- Show a picture of a mango. Put `mango.jpg` in a folder `public` next to your file, and write `image("/mango.jpg", label: "A mango")`.
- Give all pages the same menu, with a [layout](https://asaan.devatstack.com/guide/layout).
- Add a page `/contact` with your address, and a link to it.
- Show "Too much for us" when `kilos` is more than 100.

## What you know now

Pages, links, inputs from the address, HTML with safe values, and pieces that you use again.

**Next:** [A notes website with a database](https://asaan.devatstack.com/tutorials/5-notes-website)
