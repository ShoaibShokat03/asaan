# A table with search, filters and pages: `dataTable`

An admin page needs a list where people can search, sort and turn pages. With `dataTable` you only say which columns there are:

```js website check
class Product {
  id: int
  name: string
  brand: string
  price: decimal
  stock: int
}
table products of Product { id: auto }

page "/" () allow public {
  title("Products")
  description("All our products")
  dataTable<Product>(columns: ["name", "brand", "price"], search: ["name"], filter: ["brand"], size: 20)
}
```

The database does the work, so the page is fast with many rows too. What the visitor chooses stands in the address, such as
`/?search=tea&brand=Lipton&sort=-price&page=2`. So going back, loading again and sending the link to somebody all work.

Everything works without JavaScript. With JavaScript the table changes without loading the page again, and it searches while you type.
The head of the table stays in sight. On a phone each row becomes a small card.

## What you can give it

| | |
|---|---|
| `columns: ["name", "price"]` | the columns, in this order. Nothing else of a row is sent |
| `titles: { price: "Price in rupees" }` | another title. `createdAt` is shown as "Created at" by itself |
| `cells: { price: (p) => "{p.price} Rs" }` | what a cell shows. See below |
| `search: ["name", "about"]` | a field for a word. It looks in these fields |
| `filter: ["brand", "state"]` | the visitor chooses one value: from a `string`, `int`, `bool` or [enum](enums.md). At each value stands how many rows it would find |
| `between: ["price", "createdAt"]` | the lowest and the highest value, for numbers and days. See below |
| `show: (p) => card { }` | cards or something else in place of the table. See below |
| `sortable: ["name", "price"]` | who can be sorted by a click. Without it: all columns that the database knows |
| `sort: "-price"` | the order at the beginning. `-` puts the biggest first |
| `hideable: ["stock"]` | columns that the visitor can hide |
| `size: 20` | rows on a page, 1 to 200 |
| `csv: true` | a button that saves the result as a CSV file |
| `choose: { "Delete": "/products/delete" }` | buttons for the chosen rows. See below |
| `label: "Products"`, `empty: "No products yet"` | the name for a screen reader, and the text when there are no rows |

A condition comes first, in normal code: `dataTable<Product>((p) => p.stock > 0, columns: ["name"])`.

Also `style:`, `class:` and the other [words for the look](design.md) work. The pieces for a [style](styles.md) are `tools`, `head`, `rows` and `cells`.

## Filters above your own cards

**This needs the next version of Asaan, after 0.9.3.**

A shop shows cards, not a table. With `show` you say what stands for each row. Search, filters, order and pages stay the same:

```js website
class Product {
  id: int
  name: string
  brand: string
  price: decimal
  inStock: bool
}
table products of Product { id: auto }

page "/" () allow public {
  title("Shop")
  description("All our products")
  dataTable<Product>(
    search: ["name"],
    filter: ["brand", "inStock"],
    between: ["price"],
    sortable: ["name", "price"],
    show: (p) => card {
      heading(p.name, level: 2)
      text("{p.brand}, Rs {p.price}")
    }
  )
}

async fn start() fails {
  if (try await db.count<Product>()) > 0 { return }
  try await db.insert<Product>(name: "Green tea", brand: "Lipton", price: 50, inStock: true)
  try await db.insert<Product>(name: "Coffee", brand: "Nescafe", price: 80, inStock: true)
}
try await start()
app.start()
```

```visit
GET /?priceFrom=60
200 text/html
<option value="Nescafe">Nescafe (1)</option>
<h2>Coffee</h2>
```

- `between: ["price"]` makes two fields. In the address they are `priceFrom` and `priceTo`. For a `time` the visitor chooses days, and the last day counts too.
- The numbers at the choices follow the other filters: with "Lipton" chosen, you see how many of Lipton are in stock.
- "Clear" takes all filters away.
- Only fields that you name can be filtered. Something else in the address does nothing.

## Your own cells

A cell can show text or a part, such as a link or a badge. A name in `columns` that is not a field is a column of your own:

```js website check
enum State {
  open
  sold
}
class Product {
  id: int
  name: string
  price: decimal
  state: State
}
table products of Product { id: auto }

page "/" () allow public {
  title("Products")
  description("All our products")
  dataTable<Product>(
    columns: ["name", "price", "state", "change"],
    cells: {
      price: (p) => "{p.price} Rs",
      state: (p) => badge("{p.state}", kind: if p.state == State.open { "good" } else { "info" }),
      change: (p) => link("Change", to: "/edit/{p.id}")
    }
  )
}
page "/edit/{id}" (id: int) allow public { heading("Product {id}") }
```

A cell cannot use `await`, because then each row would ask the database again. Use a [class with the data of both tables](database.md#rows-with-their-own-rows).

## Do something with the chosen rows

`choose` shows a box at each row. The button sends the chosen ids to an `api POST` of your program. This one has an input of type `[int]`:

```js website check
class Product {
  id: int
  name: string
}
table products of Product {
  id: auto
  trash: "30 days"
}

page "/" () allow role("admin") {
  title("Products")
  dataTable<Product>(columns: ["name"], choose: { "Delete": "/products/delete" })
}
page "/login" () allow public { heading("Sign in") }
api POST "/products/delete" (ids: [int]) fails allow role("admin") {
  for id in ids { try await db.delete<Product>(id) }
  goTo("/", flash: "Deleted")
}
class User {
  id: int
  role: string
  email: string
  secret passwordHash: string
}
table users of User { id: auto }
```

The `api` checks everything itself, as always: who may use it, and whose rows they are. Anybody can send any id to it. Nothing asks "Are you sure?",
so give the table a [`trash`](trash.md). Then a wrong click can be undone.

## What is safe by itself

- Only the names that you wrote can be sorted, searched, filtered or saved. Another name in the address does nothing.
- A `secret` field can never be used. The program does not compile.
- A table with [`owner`](logins.md#rows-that-belong-to-someone) or [`company`](companies.md) shows only the rows of the visitor. The number of rows, the choices of a filter and
  the CSV file count only these too. To show the rows of all, write `anyUser: true` or `anyCompany: true`.
- All values are shown as text, never as HTML.
- In a CSV file, a text that starts with `=`, `+`, `-` or `@` gets a `'` before it. So Excel does not run it.

Two things to know:

- Sorting shows an order. When a cell hides a part of a value, such as `"***{p.phone.last(3)}"`, leave this field out of `sortable`.
- The CSV file has what people see in the cells, without the hidden columns and without parts such as links. It has at most 10,000 rows.

## Two tables on one page

Give the second one a `name`. It stands in the address, so each has its own search and pages: `/?search=tea&orders_page=2`.

```js website check
class Product {
  id: int
  name: string
}
class Order {
  id: int
  code: string
}
table products of Product { id: auto }
table orders of Order { id: auto }

page "/" () allow public {
  title("Shop")
  description("Products and orders")
  dataTable<Product>(columns: ["name"], search: ["name"])
  dataTable<Order>(columns: ["code"], name: "orders")
}
```

## Where it can be

Directly in a `page` of a website. Not in a layout, a loop, a `form` or [your own part](own-parts.md), and not on a page with `state` or events such as `onClick`.
It is not there for Windows apps and phone apps.

Is a large table slow? Give the fields of `filter` and `sort` an [`index`](database.md#shorter-ways-without-much-sql).
