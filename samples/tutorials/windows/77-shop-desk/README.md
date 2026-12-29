# 77. A whole shop desk

This is the last of the desktop tutorials. You put together what you know: logins, products, a basket, receipts, and the numbers of the day.

Do these first: [Stock](https://asaan.devatstack.com/tutorials/57-stock), [Windows that give a value back](https://asaan.devatstack.com/tutorials/65-windows-that-answer) and [Bills as PDF](https://asaan.devatstack.com/tutorials/75-bills-as-pdf).

## Think first

Before the first line, write down who does what:

| Who | Can |
|---|---|
| the owner | change products, add sellers, and all that a seller can |
| a seller | sell, see the products, and see the sales of today |

And what must never happen:

- Something is sold that is not there.
- A sale is written, but the stock is not changed.
- An old receipt changes, because the price changed.

These three lines are the most important part. The rules in the program come from them.

## The program

```js file shop.an
app.name("Shop Desk")
app.version("1.0.0")
app.maker("Sara Khan")
app.zone("+05:00") // the clock of Pakistan

// ---------- What is saved ----------

class User {
  id: int
  email: string // here just a name
  secret passwordHash: string
  role: string
}

class Product {
  id: int
  code: string
  name: string
  price: decimal
  count: int
}

class Sale {
  id: int
  seller: string
  at: time
}

class Line {
  id: int
  saleId: int
  productId: int
  name: string
  count: int
  price: decimal
}

class SaleView extends Sale {
  lines: [Line]
}

table users of User {
  id: auto
  email: unique, max 60
}
table products of Product {
  id: auto
  code: unique, max 20
  name: max 100
}
table sales of Sale {
  id: auto
  seller: max 60
  at: now
}
table lines of Line {
  id: auto
  saleId: references sales, delete together
  productId: index
  name: max 100
}

// ---------- The rules ----------

class Basket {
  product: Product
  var count: int
}

fn total(basket: [Basket]): decimal { return basket.sum((one) => one.product.price * decimal(one.count)) }
fn totalOf(sale: SaleView): decimal { return sale.lines.sum((one) => one.price * decimal(one.count)) }

async fn sell(seller: string, basket: [Basket]): int fails {
  if basket.length == 0 { fail "Nothing is in the basket" }
  var number = 0
  try await db.transaction {
    let sale = try await db.insert<Sale>(seller: seller)
    for one in basket {
      let now = try await db.one<Product>(one.product.id)
      if now == null { fail "{one.product.name} is not there any more" }
      if now.count < one.count { fail "There are only {now.count} of {now.name}" }
      try await db.update<Product>(now.id, count: now.count - one.count)
      try await db.insert<Line>(saleId: sale.id, productId: now.id, name: now.name, count: one.count, price: now.price)
    }
    number = sale.id
  }
  return number
}

test "sell takes from the stock, all or nothing" {
  let tea = try await db.insert<Product>(code: "T", name: "Tea", price: 95, count: 3)
  let rice = try await db.insert<Product>(code: "R", name: "Rice", price: 300, count: 1)
  let number = try await sell("Ali", [Basket(tea, 2)])
  expect((try await db.one<Product>(tea.id))?.count == 1)
  expect(try await db.count<Line>((one) => one.saleId == number) == 1)
  var message = ""
  try {
    let more = try await sell("Ali", [Basket(tea, 1), Basket(rice, 5)])
    message = "sold {more}"
  } catch err { message = err.message }
  expect(message == "There are only 1 of Rice")
  expect((try await db.one<Product>(tea.id))?.count == 1) // the tea is back
}

async fn allProducts(): [Product] fails { return try await db.all<Product>(sort: "name", take: 1000) }
async fn salesOf(day: time): [SaleView] fails {
  let next = day.addDays(1)
  return try await db.all<SaleView>((sale) => sale.at >= day && sale.at < next, sort: "-id", take: 1000)
}
async fn peopleCount(): int fails { return try await db.count<User>() }

fn receipt(sale: SaleView): Pdf {
  let doc = Pdf("Receipt {sale.id}")
  doc.heading("Sara's Shop")
  doc.text("Receipt {sale.id}, {sale.at.format("d MMMM yyyy, HH:mm")}")
  doc.table(["What", "How many", "Price", "Together"], sale.lines.map((one) => [one.name, "{one.count}", one.price.money("Rs "), (one.price * decimal(one.count)).money("Rs ")]))
  doc.text("Total: {totalOf(sale).money("Rs ")}", size: 14, bold: true, align: "right")
  doc.text("Served by {sale.seller}")
  return doc
}

// What all windows share. When one changes it, the others show it.
class Desk {
  var products: [Product]
  var sales: [SaleView]
}

async fn refresh(desk: Desk) fails {
  desk.products = try await allProducts()
  desk.sales = try await salesOf(time.today)
}

// ---------- Signing in ----------

window Main() {
  load people = peopleCount()
  state name = ""
  state password = ""
  state problem = ""

  async fn enter() fails {
    let clean = name.trim().lower()
    if people == 0 {
      if clean.length < 2 || password.length < 8 {
        problem = "A name, and a password with 8 letters or more"
        return
      }
      try await db.insert<User>(email: clean, passwordHash: try await auth.hash(password), role: "owner")
    }
    let user = try await db.one<User>((one) => one.email == clean)
    let right = try await auth.check(password, user?.passwordHash, login: clean)
    if !right || user == null {
      problem = "Wrong name or password"
      return
    }
    Shop(user, Desk(try await allProducts(), try await salesOf(time.today))).open()
    close()
  }

  title("Shop Desk")
  size(340, 250)
  if people == 0 { text("Welcome. Who is the owner? Choose a name and a password") }
  input(label: "Name", bind: name)
  input(label: "Password", type: "password", bind: password)
  if problem != "" { text(problem, color: "#b42318") }
  button(if people == 0 { "Make the owner" } else { "Sign in" }, kind: "main", disabled: name.trim() == "" || password == "", onClick: enter)
}

// ---------- The shop ----------

window Shop(user: User, desk: Desk) {
  state basket: [Basket] = []
  state code = ""
  state problem = ""
  state inBasket: Basket? = null
  state chosenSale: SaleView? = null
  state chosenProduct: Product? = null
  computed found = desk.products.filter((one) => one.name.lower().contains(code.trim().lower()) || one.code.lower() == code.trim().lower())

  fn put(product: Product) {
    let old = basket.find((one) => one.product.id == product.id)
    if old == null { basket = [...basket, Basket(product, 1)] } else {
      old.count += 1
      basket = [...basket]
    }
    code = ""
    problem = ""
  }
  async fn pay() fails {
    let number = await sell(user.email, basket) catch err {
      problem = err.message
      return
    }
    basket = []
    problem = "Sale {number} is written"
    try await refresh(desk)
  }

  title("Shop Desk: {user.email}")
  size(720, 560)
  tabs {
    tab("Sell") {
      row {
        input(label: "Code or name", bind: code)
        button("Put in", key: "F2", disabled: code.trim() == "" || found.length == 0, onClick: () => {
          let first = found.get(0)
          if first != null { put(first) }
        })
      }
      if code.trim() != "" { text(if found.length == 0 { "Nothing has this name" } else { found.slice(0, 4).map((one) => one.name).join(", ") }) }
      table(["What", "How many", "Price", "Together"], basket,
        row: (one) => [one.product.name, "{one.count}", one.product.price.money("Rs "), (one.product.price * decimal(one.count)).money("Rs ")], bind: inBasket, label: "Basket")
      heading(total(basket).money("Rs "), level: 2)
      if problem != "" { text(problem) }
      row {
        button("Paid", kind: "main", key: "F9", disabled: basket.length == 0, onClick: pay)
        button("Take out", disabled: inBasket == null, onClick: () => {
          let gone = inBasket
          if gone != null { basket = basket.filter((one) => one.product.id != gone.product.id) }
          inBasket = null
        })
      }
    }
    tab("Products") {
      table(["Code", "Name", "Price", "There are"], desk.products, row: (one) => [one.code, one.name, one.price.money("Rs "), "{one.count}"], bind: chosenProduct, label: "Products")
      if user.role == "owner" {
        row {
          button("New product", onClick: () => Edit(null, desk).open())
          button("Change", disabled: chosenProduct == null, onClick: () => Edit(chosenProduct, desk).open())
        }
      }
    }
    tab("Today") {
      heading("{desk.sales.length} sales, {desk.sales.sum((one) => totalOf(one)).money("Rs ")}", level: 2)
      table(["Number", "Time", "Seller", "Total"], desk.sales, row: (one) => ["{one.id}", one.at.format("HH:mm"), one.seller, totalOf(one).money("Rs ")], bind: chosenSale, label: "Sales")
      button("Receipt as PDF", disabled: chosenSale == null, onClick: async () => {
        let sale = chosenSale
        if sale == null { return }
        let path = await chooseSaveFile("receipt-{sale.id}.pdf")
        if path != null { try await receipt(sale).save(path) }
      })
    }
    if user.role == "owner" {
      tab("Sellers") {
        text("A seller can sell and see the products, but not change them")
        button("New seller", onClick: () => Seller().open())
      }
    }
  }
}

window Edit(old: Product?, desk: Desk) {
  state code = old?.code ?? ""
  state name = old?.name ?? ""
  state price = "{old?.price ?? 0}"
  state count = "{old?.count ?? 0}"
  computed money = decimal.parse(price.trim()) catch null
  computed many = int.parse(count.trim()) catch -1

  title(if old == null { "New product" } else { "Change a product" })
  size(360, 340)
  input(label: "Code", bind: code)
  input(label: "Name", bind: name)
  input(label: "Price", bind: price)
  input(label: "There are", bind: count)
  button("Save", kind: "main", disabled: code.trim() == "" || name.trim() == "" || money == null || many < 0, onClick: async () => {
    if money == null { return }
    if old == null { try await db.insert<Product>(code: code.trim(), name: name.trim(), price: money, count: many) }
    else { try await db.update<Product>(old.id, code: code.trim(), name: name.trim(), price: money, count: many) }
    try await refresh(desk)
    close()
  })
}

window Seller() {
  state name = ""
  state password = ""

  title("New seller")
  size(340, 220)
  input(label: "Name", bind: name)
  input(label: "Password, 8 letters or more", type: "password", bind: password)
  button("Save", kind: "main", disabled: name.trim().length < 2 || password.length < 8, onClick: async () => {
    try await db.insert<User>(email: name.trim().lower(), passwordHash: try await auth.hash(password), role: "seller")
    close()
  })
}
```

Start it. The first start asks for the owner. Then add products, and sell something:

1. Write a code or a part of the name, and press F2. A scanner for bar codes works too: it types the code like a keyboard.
2. Press F9 when it is paid.
3. In "Today" you see the sale, and can save the receipt.

## How it is built

- **What is saved** is at the top, then **the rules**, and the windows come last. A rule never knows a window.
- `sell` is the heart. It reads each product again **inside the transaction**. The number on the screen can be old.
- When one product is missing, `fail` takes back everything. The test shows it: the tea is back.
- `Desk` is shared by all windows. When `Edit` saves a product, `refresh` fills `Desk`, and the table in `Shop` shows it.
- The passwords are not saved, only their hash. `auth.check` also makes it slow for somebody who tries many.

## What this program is not

- The database is a file on this computer. Somebody who can open this file can change it. The login stops a seller from clicking the wrong thing. It does not stop a thief with the computer.
- Two desks need a server in the middle, as in [One set of rules for app and website](https://asaan.devatstack.com/tutorials/73-shared-rules).
- Many countries have rules for cash desks. Ask before you use it in a real shop.

## Common mistakes

| What you see | Why |
|---|---|
| nobody knows the password of the owner | nobody can read it, and that is right. Write it down and keep it in a safe place |
| all data is gone on a new computer | copy `app.db`, while the program is closed |

## Try it yourself

- Show in red which products are nearly sold out.
- Let the owner change the password of a seller.
- Add the numbers of the last seven days.
- Make a setup of it, as in [Share your app](https://asaan.devatstack.com/tutorials/17-share-your-app).

## What you learned

Thinking before writing, rules apart from windows, one heart that is tested, and knowing what a program cannot do.

You have reached the end of the desktop tutorials. Look at [all tutorials](https://asaan.devatstack.com/tutorials), or build something that you need yourself.
