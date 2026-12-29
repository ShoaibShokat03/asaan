# 75. Bills as PDF

A customer wants a paper. You write a bill in a window, save it as a PDF, and keep all bills, so that you can print each one again.

Do [Stock](https://asaan.devatstack.com/tutorials/57-stock) first.

## Step 1: from fields to a paper

```js file bills.an
app.zone("+05:00") // the clock of Pakistan

class Item {
  var name: string
  var count: int
  var price: decimal
}

fn total(items: [Item]): decimal { return items.sum((one) => one.price * decimal(one.count)) }

test "total" { expect(total([Item("Tea", 2, 95.50), Item("Bread", 1, 60)]) == 251) }

fn pdfOf(number: string, customer: string, day: time, items: [Item]): Pdf {
  let doc = Pdf("Bill {number}")
  doc.heading("Sara's Shop")
  doc.text("Mall Road 5, Lahore")
  doc.text("Bill {number}, {day.format("d MMMM yyyy")}", align: "right")
  doc.text("For {customer}")
  doc.space(10)
  doc.table(["What", "How many", "Price", "Together"], items.map((one) => [one.name, "{one.count}", one.price.money("Rs "), (one.price * decimal(one.count)).money("Rs ")]))
  doc.line()
  doc.text("Total: {total(items).money("Rs ")}", size: 14, bold: true, align: "right")
  return doc
}

window Main() {
  state customer = ""
  state items: [Item] = []
  state name = ""
  state many = "1"
  state price = ""
  computed amount = decimal.parse(price.trim().replace(",", "")) catch null
  computed count = int.parse(many.trim()) catch 0

  fn add() {
    if amount == null { return }
    items = [...items, Item(name.trim(), count, amount)]
    name = ""
    many = "1"
    price = ""
  }
  async fn save() fails {
    let path = await chooseSaveFile("bill.pdf")
    if path == null { return }
    try await pdfOf("1", customer, time.now, items).save(path)
    await message("The bill is saved")
  }

  title("Bills")
  size(560, 520)
  input(label: "Customer", bind: customer)
  row {
    input(label: "What", bind: name)
    input(label: "How many", bind: many)
    input(label: "Price", bind: price)
    button("Add", disabled: name.trim() == "" || count < 1 || amount == null, onClick: add)
  }
  table(["What", "How many", "Price"], items, row: (one) => [one.name, "{one.count}", one.price.money("Rs ")], label: "Items")
  heading(total(items).money("Rs "), level: 2)
  button("Save as PDF", kind: "main", disabled: items.length == 0 || customer.trim() == "", onClick: save)
}
```

- `decimal` is the right type for money. With `float`, 0.1 + 0.2 is not exactly 0.3.
- `pdfOf` gets all that it needs, and gives a finished PDF. It does not know the window.
- `chooseSaveFile` opens the window of Windows. `null` means that the person clicked "Cancel".
- You print the file with the program that opens it, as any other PDF.

## Step 2: keep the bills

```js file bills.an
app.zone("+05:00") // the clock of Pakistan

class Item {
  var name: string
  var count: int
  var price: decimal
}

fn total(items: [Item]): decimal { return items.sum((one) => one.price * decimal(one.count)) }

test "total" { expect(total([Item("Tea", 2, 95.50), Item("Bread", 1, 60)]) == 251) }

class Bill {
  id: int
  customer: string
  at: time
}

class Line {
  id: int
  billId: int
  name: string
  count: int
  price: decimal
}

class BillView extends Bill {
  lines: [Line]
}

table bills of Bill {
  id: auto
  customer: max 100
  at: now
}

table lines of Line {
  id: auto
  billId: references bills, delete together
  name: max 100
}

async fn lastBills(): [BillView] fails { return try await db.all<BillView>(sort: "-id", take: 200) }

fn itemsOf(bill: BillView): [Item] { return bill.lines.map((one) => Item(one.name, one.count, one.price)) }

fn pdfOf(number: string, customer: string, day: time, items: [Item]): Pdf {
  let doc = Pdf("Bill {number}")
  doc.heading("Sara's Shop")
  doc.text("Mall Road 5, Lahore")
  doc.text("Bill {number}, {day.format("d MMMM yyyy")}", align: "right")
  doc.text("For {customer}")
  doc.space(10)
  doc.table(["What", "How many", "Price", "Together"], items.map((one) => [one.name, "{one.count}", one.price.money("Rs "), (one.price * decimal(one.count)).money("Rs ")]))
  doc.line()
  doc.text("Total: {total(items).money("Rs ")}", size: 14, bold: true, align: "right")
  return doc
}

window Main() {
  state customer = ""
  state items: [Item] = []
  state name = ""
  state many = "1"
  state price = ""
  computed amount = decimal.parse(price.trim().replace(",", "")) catch null
  computed count = int.parse(many.trim()) catch 0
  load bills = lastBills()
  state chosen: BillView? = null

  fn add() {
    if amount == null { return }
    items = [...items, Item(name.trim(), count, amount)]
    name = ""
    many = "1"
    price = ""
  }
  async fn write() fails {
    try await db.transaction {
      let bill = try await db.insert<Bill>(customer: customer.trim())
      for one in items { try await db.insert<Line>(billId: bill.id, name: one.name, count: one.count, price: one.price) }
    }
    customer = ""
    items = []
    bills = try await lastBills()
  }
  async fn save() fails {
    let bill = chosen
    if bill == null { return }
    let path = await chooseSaveFile("bill-{bill.id}.pdf")
    if path == null { return }
    try await pdfOf("{bill.id}", bill.customer, bill.at, itemsOf(bill)).save(path)
    await message("Bill {bill.id} is saved")
  }

  title("Bills")
  size(560, 520)
  tabs {
    tab("New bill") {
      input(label: "Customer", bind: customer)
      row {
        input(label: "What", bind: name)
        input(label: "How many", bind: many)
        input(label: "Price", bind: price)
        button("Add", disabled: name.trim() == "" || count < 1 || amount == null, onClick: add)
      }
      table(["What", "How many", "Price"], items, row: (one) => [one.name, "{one.count}", one.price.money("Rs ")], label: "Items")
      heading(total(items).money("Rs "), level: 2)
      button("Write the bill", kind: "main", disabled: items.length == 0 || customer.trim() == "", onClick: write)
    }
    tab("All bills") {
      table(["Number", "Customer", "Day", "Total"], bills, row: (one) => ["{one.id}", one.customer, one.at.format("d MMM yyyy"), total(itemsOf(one)).money("Rs ")], bind: chosen, label: "Bills")
      button("Save as PDF", kind: "main", disabled: chosen == null, onClick: save)
    }
  }
}
```

- A bill has several lines. So there are two tables, and `billId` says where a line belongs.
- `BillView` has a field `lines`. Asaan fills it by itself, because `lines` refers to `bills`.
- `db.transaction`: all or nothing. If the power goes off in the middle, there is no half bill.
- **The price is saved in the line.** Next year tea costs more, but the old bill must not change.
- The number of the bill comes from the database. So no number is there two times.
- There is no "Delete" and no "Change". In many countries, a bill must stay as it is. For a mistake you write a new one, with a price below 0. Ask somebody who knows the rules of your country.

## Common mistakes

| What you see | Why |
|---|---|
| "It cannot be saved" | the PDF is still open in another program. Close it there |
| the total is wrong by one cent | somewhere is a `float`. Use `decimal` everywhere |

## Try it yourself

- Add a tax of 17 percent, with its own line in the PDF.
- Put your logo at the top, and send the bill by email, as in [A bill by email](https://asaan.devatstack.com/tutorials/43-bill-by-email).

## What you learned

`Pdf` in a Windows app, `chooseSaveFile`, two tables that belong together, and why old bills do not change.

Next: [Heavy work](https://asaan.devatstack.com/tutorials/76-heavy-work).
