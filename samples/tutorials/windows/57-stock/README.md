# 57. The stock of a shop

How many are left, and who took them? You make a program for a small store room. You learn to change two tables together, and to let mistakes speak.

Do [A to-do list that stays](https://asaan.devatstack.com/tutorials/54-to-do-list) first.

## Step 1: products with a code

```js file stock.an
class Product {
  id: int
  code: string
  name: string
  count: int
  least: int // order more when there are fewer
}

table products of Product {
  id: auto
  code: unique, max 20
  name: max 100
}

async fn allProducts(): [Product] fails { return try await db.all<Product>(sort: "name") }

window Main() {
  load products = allProducts()
  state code = ""
  state name = ""

  async fn add() fails {
    await db.insert<Product>(code: code.trim().upper(), name: name.trim(), count: 0, least: 5) catch err {
      if err.kind == "duplicate" { fail "There is a product with the code {code.trim().upper()}" }
      fail err.message
    }
    code = ""
    name = ""
    products = try await allProducts()
  }

  title("Stock")
  size(620, 520)
  row {
    input(label: "Code", bind: code)
    input(label: "Name", bind: name)
    button("Add", kind: "main", disabled: code.trim() == "" || name.trim() == "", onClick: add)
  }
  table(["Code", "Name", "There are"], products, row: (one) => [one.code, one.name, "{one.count}"], label: "Products")
}
```

Add two products with the same code. The program says "There is a product with the code TEA1".

- `code: unique` lets the database refuse a second one. It is sure, also when two programs write at the same time.
- `err.kind == "duplicate"` tells this problem from all others. Then you can say it in the words of a person.
- `upper()` makes `tea1` and `TEA1` the same.
- When a function of a button fails, the window shows the message. The fields keep what was written.

## Step 2: in and out, with a history

A number alone says nothing. When 3 are missing, you want to know why. So each change is written down:

```js file stock.an
class Product {
  id: int
  code: string
  name: string
  count: int
  least: int // order more when there are fewer
}

table products of Product {
  id: auto
  code: unique, max 20
  name: max 100
}

class Move {
  id: int
  productId: int
  change: int
  why: string
  at: time
}

table moves of Move {
  id: auto
  productId: references products, delete together
  why: max 100
  at: now
}

// Puts things in or takes them out, and writes it down. Both, or nothing.
async fn change(id: int, by: int, why: string) fails {
  try await db.transaction {
    let product = try await db.one<Product>(id)
    if product == null { fail "This product is gone" }
    if product.count + by < 0 { fail "There are only {product.count} of {product.name}" }
    try await db.update<Product>(id, count: product.count + by)
    try await db.insert<Move>(productId: id, change: by, why: why)
  }
}

async fn allProducts(): [Product] fails { return try await db.all<Product>(sort: "name") }

window Main() {
  load products = allProducts()
  state code = ""
  state name = ""
  state chosen: Product? = null
  state many = "1"
  computed number = int.parse(many.trim()) catch 0

  async fn add() fails {
    await db.insert<Product>(code: code.trim().upper(), name: name.trim(), count: 0, least: 5) catch err {
      if err.kind == "duplicate" { fail "There is a product with the code {code.trim().upper()}" }
      fail err.message
    }
    code = ""
    name = ""
    products = try await allProducts()
  }
  async fn move(by: int, why: string) fails {
    if chosen == null { return }
    let id = chosen.id
    try await change(id, by: by, why: why)
    products = try await allProducts()
    chosen = products.find((one) => one.id == id)
  }

  title("Stock")
  size(620, 520)
  row {
    input(label: "Code", bind: code)
    input(label: "Name", bind: name)
    button("Add", kind: "main", disabled: code.trim() == "" || name.trim() == "", onClick: add)
  }
  table(["Code", "Name", "There are"], products,
    row: (one) => [one.code, one.name, "{one.count}"],
    bind: chosen, label: "Products")
  row {
    input(label: "How many?", bind: many)
    button("Came in", disabled: chosen == null || number < 1, onClick: async () => { try await move(number, "came in") })
    button("Sold", disabled: chosen == null || number < 1, onClick: async () => { try await move(-number, "sold") })
  }
}
```

- `change` does two things: it changes the number, and writes a line. `db.transaction` makes them one. When the second fails, the first is taken back.
- Nobody can sell 20 when there are 12. `fail` leaves the function, and nothing is saved.
- After the change, the list is new. So the program looks for the same product in the new list, by its `id`. The person can click "Sold" again at once.

## Step 3: what must I order?

```js file stock.an
app.zone("+05:00") // the clock of Pakistan

class Product {
  id: int
  code: string
  name: string
  count: int
  least: int // order more when there are fewer
}

table products of Product {
  id: auto
  code: unique, max 20
  name: max 100
}

class Move {
  id: int
  productId: int
  change: int
  why: string
  at: time
}

table moves of Move {
  id: auto
  productId: references products, delete together
  why: max 100
  at: now
}

// Puts things in or takes them out, and writes it down. Both, or nothing.
async fn change(id: int, by: int, why: string) fails {
  try await db.transaction {
    let product = try await db.one<Product>(id)
    if product == null { fail "This product is gone" }
    if product.count + by < 0 { fail "There are only {product.count} of {product.name}" }
    try await db.update<Product>(id, count: product.count + by)
    try await db.insert<Move>(productId: id, change: by, why: why)
  }
}

async fn allProducts(): [Product] fails { return try await db.all<Product>(sort: "name") }

window Main() {
  load products = allProducts()
  state code = ""
  state name = ""
  state chosen: Product? = null
  state many = "1"
  computed number = int.parse(many.trim()) catch 0
  computed low = products.filter((one) => one.count < one.least)
  state onlyLow = false

  async fn add() fails {
    await db.insert<Product>(code: code.trim().upper(), name: name.trim(), count: 0, least: 5) catch err {
      if err.kind == "duplicate" { fail "There is a product with the code {code.trim().upper()}" }
      fail err.message
    }
    code = ""
    name = ""
    products = try await allProducts()
  }
  async fn move(by: int, why: string) fails {
    if chosen == null { return }
    let id = chosen.id
    try await change(id, by: by, why: why)
    products = try await allProducts()
    chosen = products.find((one) => one.id == id)
  }

  title("Stock")
  size(620, 520)
  row {
    input(label: "Code", bind: code)
    input(label: "Name", bind: name)
    button("Add", kind: "main", disabled: code.trim() == "" || name.trim() == "", onClick: add)
  }
  if low.length > 0 {
    row {
      text("Order more of {low.length}: {low.map((one) => one.name).join(", ")}", color: "#b42318")
      checkbox(label: "Show only these", bind: onlyLow)
    }
  }
  table(["Code", "Name", "There are", "At least"], if onlyLow { low } else { products },
    row: (one) => [one.code, one.name, "{one.count}", "{one.least}"],
    bind: chosen, label: "Products")
  row {
    input(label: "How many?", bind: many)
    button("Came in", disabled: chosen == null || number < 1, onClick: async () => { try await move(number, "came in") })
    button("Sold", disabled: chosen == null || number < 1, onClick: async () => { try await move(-number, "sold") })
    button("History", disabled: chosen == null, onClick: () => { if chosen != null { History(chosen).open() } })
  }
}

window History(product: Product) {
  load moves = db.all<Move>((one) => one.productId == product.id, sort: "-id", take: 200)

  title("History of {product.name}")
  size(420, 360)
  if moves.length == 0 { text("Nothing happened yet") }
  table(["When", "What", "How many"], moves, row: (one) => [one.at.format("d MMM, HH:mm"), one.why, "{one.change}"], label: "Moves")
}
```

- `low` is computed from the list. It is always right, and you never save it.
- `History(chosen).open()` opens a window for this product. `load` reads its lines before the window opens.

## Common mistakes

| What you see | Why |
|---|---|
| the number and the history do not fit | somebody changed `count` without a line. Let only one function change it |
| nothing is chosen after a sale | the list was read again. Look for the product by its `id` |

## Try it yourself

- Add a place, such as "Shelf 3", and search for it.
- Give each product its own smallest number: a field for `least` when you add it.

## What you learned

`unique`, kinds of errors, `db.transaction` in a window, a history, and warnings that are computed.

Next: [Students and marks](https://asaan.devatstack.com/tutorials/58-students-and-marks).
