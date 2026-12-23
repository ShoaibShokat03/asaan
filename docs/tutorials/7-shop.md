# 7. A small shop with several files

A bigger program is easier to understand when each part has its own file. You make a shop with products, an order form, and a list of orders.

| File | What is in it |
|---|---|
| `shop.an` | the main file. It has the first page |
| `parts/data.an` | classes and tables |
| `parts/look.an` | the menu and other pieces of a page |
| `parts/orders.an` | everything about orders |

Make a new folder `shop`, and in it a folder `parts`.

## Step 1: the data

Save this as `parts/data.an`:

```js file parts/data.an
export class Product {
  id: int
  name: string
  price: decimal
}

export table products of Product {
  id: auto
  name: unique, max 100
}

export class Order {
  id: int
  productId: int
  customer: string
  count: int
  total: decimal
  sent: bool = false
}

export table orders of Order {
  id: auto
  productId: references products
  customer: max 100
}

// Puts some products in the shop when it is empty.
export async fn fillShop() fails {
  let first = try await db.all<Product>(sql"select * from products limit 1")
  if first.length > 0 { return }
  try await db.insert<Product>(name: "Pen", price: 25)
  try await db.insert<Product>(name: "Book", price: 450)
  try await db.insert<Product>(name: "Bag", price: 1999.50)
}
```

- `export` stands before everything that other files may use.
- `productId: references products` means: this is the id of a product. The database refuses an order for a product that does not exist.

## Step 2: the look

Save this as `parts/look.an`:

```js file parts/look.an
export fn menu(): html {
  return html"<nav><a href='/'>Shop</a> | <a href='/orders'>Orders</a></nav>"
}

export fn money(amount: decimal): string {
  let cents = int(amount * 100 + 0.5)
  let rest = cents % 100
  return "Rs {div(cents, 100)}.{if rest < 10 { "0" } else { "" }}{rest}"
}

test "money has two digits" {
  expect(money(25) == "Rs 25.00")
  expect(money(1999.5) == "Rs 1999.50")
  expect(money(0.05) == "Rs 0.05")
}
```

## Step 3: the first page

Save this as `shop.an`, in the folder `shop`:

```js website file shop.an
import { Product, products, fillShop } from "./parts/data.an"
import { menu, money } from "./parts/look.an"

page "/" () allow public {
  try await fillShop()
  raw(menu())
  heading("Our shop")
  let all = try await db.all<Product>(sql"select * from products order by name")
  let rows = all.map((product) => html"<tr><td>{product.name}</td><td>{money(product.price)}</td></tr>")
  raw(html"<table>{rows}</table>")
}
```

Go to the folder `shop`, run only the main file with `asaan run shop.an`, and open http://localhost:8080:

```visit
GET /
200 text/html
<tr><td>Bag</td><td>Rs 1999.50</td></tr><tr><td>Book</td><td>Rs 450.00</td></tr><tr><td>Pen</td><td>Rs 25.00</td></tr>
```

Asaan found the other files by itself. The link to the orders does not work yet. That is the next step.

`asaan test shop.an` also runs the tests in the other files:

```tests
ok    money has two digits

1 passed, 0 failed
```

## Step 4: orders

Save this as `parts/orders.an`. It imports from the other parts. The path starts from its own folder:

```js file parts/orders.an
import { Product, Order, orders } from "./data.an"
import { menu, money } from "./look.an"

export fn orderForm(product: Product): html {
  return html"""
    <form method="post" action="/order">
      <input type="hidden" name="productId" value="{product.id}">
      <label>Your name <input name="customer" maxlength="100" required></label>
      <label>How many? <input name="count" type="number" min="1" max="50" value="1"></label>
      <button>Order {product.name}</button>
    </form>
    """
}

fn checkOrder(customer: string, count: int): string fails {
  let clean = customer.trim()
  if clean == "" || clean.length > 100 { fail PublicError("Please write your name") }
  if count < 1 || count > 50 { fail PublicError("You can order 1 to 50 pieces") }
  return clean
}

api POST "/order" (productId: int, customer: string, count: int) fails allow public {
  let name = try checkOrder(customer, count)
  let product = try await db.one<Product>(sql"select * from products where id = {productId}")
  if product == null { fail PublicError("We do not have this product") }
  let order = try await db.insert<Order>(productId: product.id, customer: name, count: count, total: product.price * decimal(count))
  goTo("/thanks/{order.id}")
}

page "/thanks/{id}" (id: int) allow public {
  let order = try await db.one<Order>(sql"select * from orders where id = {id}")
  if order == null { fail PublicError("There is no such order") }
  raw(menu())
  heading("Thank you!")
  text("Your order number is {order.id}. Please pay {money(order.total)}.")
}

// One row of the list. It has fields from two tables.
class OrderLine {
  id: int
  customer: string
  product: string
  count: int
  total: decimal
  sent: bool
}

page "/orders" () allow public {
  raw(menu())
  heading("Orders")
  let lines = try await db.all<OrderLine>(sql"""
    select orders.id, customer, products.name as product, count, total, sent
    from orders join products on products.id = orders.product_id
    order by orders.id desc limit 100
    """)
  if lines.length == 0 { text("No orders yet.") }
  var sum: decimal = 0
  var rows: [html] = []
  for line in lines {
    sum += line.total
    let state = if line.sent { html"sent" } else { html"<form method='post' action='/sent/{line.id}'><button>Send</button></form>" }
    rows.add(html"<tr><td>{line.customer}</td><td>{line.count} x {line.product}</td><td>{money(line.total)}</td><td>{state}</td></tr>")
  }
  raw(html"<table>{rows}</table>")
  text("Together: {money(sum)}")
}

api POST "/sent/{id}" (id: int) fails allow public {
  try await db.run(sql"update orders set sent = {true} where id = {id}")
  goTo("/orders")
}

test "an order is checked" {
  expect((try checkOrder(" Ali ", 2)) == "Ali")
  var message = ""
  checkOrder("Ali", 51) catch err { message = err.message }
  expect(message == "You can order 1 to 50 pieces")
}
```

- `checkOrder` has no `export`, so only this file can use it.
- The price comes from the database, and never from the form. A visitor can change everything in a form.
- `join` puts two tables together. In the database, `productId` is called `product_id`.
- `OrderLine` has no table. It only says what one row of this answer looks like.

## Step 5: connect it

Change the main file, so that it uses the orders:

```js website file shop.an
import { Product, products, fillShop } from "./parts/data.an"
import { menu, money } from "./parts/look.an"
import { orderForm } from "./parts/orders.an"

page "/" () allow public {
  try await fillShop()
  raw(menu())
  heading("Our shop")
  let all = try await db.all<Product>(sql"select * from products order by name")
  for product in all {
    raw(html"<h2>{product.name}</h2><p>{money(product.price)}</p>{orderForm(product)}")
  }
}
```

The import brings in `orderForm`, and with it all pages and apis of that file. Order something, and look at the orders:

```visit
GET /
200 text/html
<h2>Bag</h2><p>Rs 1999.50</p>
<button>Order Pen</button>

POST /order productId=1&customer=Ali&count=3
303 /thanks/1

GET /thanks/1
200 text/html
<p>Your order number is 1. Please pay Rs 75.00.</p>

POST /order productId=2&customer=Sara&count=1
303 /thanks/2

POST /order productId=1&customer=Ali&count=500
400 text/html
You can order 1 to 50 pieces

POST /order productId=77&customer=Ali&count=1
400 text/html
We do not have this product

GET /orders
200 text/html
<td>Sara</td><td>1 x Book</td><td>Rs 450.00</td>
<td>Ali</td><td>3 x Pen</td><td>Rs 75.00</td>
<p>Together: Rs 525.00</p>

POST /sent/1
303 /orders

GET /orders
200 text/html
<td>Rs 75.00</td><td>sent</td>
```

```tests
ok    money has two digits
ok    an order is checked

2 passed, 0 failed
```

## How to divide your own program

- Put things that change together in one file.
- Data in one file, pieces of pages in another, and one file for each big part.
- Start with one file. Divide it when you begin to search for things.

## Try it yourself

- Add a page `/products/{id}` for one product, in a new file `parts/products.an`.
- Show only orders that are not sent yet, with a link to show all of them.

## Before you use it for real

Everybody can open `/orders` and see the names of your customers. So this shop is only for learning.

After [tutorial 9](9-logins.md) you can protect it: add accounts, and write `allow role("admin")` in place of `allow public` at `/orders` and `/sent/{id}`. Real payments
are in [tutorial 14](14-jobs-and-webhooks.md).

**Next:** [A finished program, and going online](8-online.md)
