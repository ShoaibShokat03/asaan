# A bill as PDF, and an email

After an order, people want a bill. You make a real PDF, and an email that brings them to it.

Do [A contact page](https://asaan.devatstack.com/tutorials/31-contact-page) for the email, and [Orders with their items](https://asaan.devatstack.com/tutorials/39-orders-with-items) for the tables.

## Step 1: a PDF behind a secret address

```js website file bills.an
app.zone("+05:00") // the clock of Pakistan

class Bill {
  id: int
  key: string // the secret part of the address
  name: string
  email: string
  at: time
}

class Item {
  id: int
  billId: int
  name: string
  count: int
  price: decimal
}

class BillView extends Bill {
  items: [Item]
}

table bills of Bill {
  id: auto
  key: unique, max 40
  name: max 100
  email: max 255
  at: now
}

table items of Item {
  id: auto
  billId: references bills, delete together
  name: max 100
}

fn total(items: [Item]): decimal { return items.sum((one) => one.price * decimal(one.count)) }

fn pdfOf(bill: BillView): Pdf {
  let doc = Pdf("Bill {bill.id}")
  doc.heading("Tea House")
  doc.text("Bill {bill.id}, {bill.at.format("d MMMM yyyy")}", align: "right")
  doc.text("For {bill.name}")
  doc.space(10)
  doc.table(["What", "How many", "Price", "Together"], bill.items.map((one) => [one.name, "{one.count}", one.price.money("Rs "), (one.price * decimal(one.count)).money("Rs ")]))
  doc.line()
  doc.text("Total: {total(bill.items).money("Rs ")}", size: 14, bold: true, align: "right")
  return doc
}

page "/" () allow public {
  heading("Order tea")
  form(to: "/order") {
    input(label: "Your name", name: "name", required: true)
    input(label: "Your email", name: "email", type: "email", required: true)
    input(label: "Boxes of tea", name: "count", type: "number", value: "1")
    button("Order")
  }
}

api POST "/order" (name: string min 2 max 100, email: string email, count: int min 1 max 100) fails allow public limit 10 per hour {
  let key = random.text(32)
  try await db.transaction {
    let bill = try await db.insert<Bill>(key: key, name: name.trim(), email: email.lower())
    try await db.insert<Item>(billId: bill.id, name: "Green tea", count: count, price: 450)
    try await db.insert<Item>(billId: bill.id, name: "Sending", count: 1, price: 200)
  }
  goTo("/bill/{key}")
}

page "/bill/{key}" (key: string max 40) allow public {
  let bill = try await db.one<BillView>((bill) => bill.key == key)
  if bill == null {
    status(404)
    fail PublicError("There is no such bill")
  }
  heading("Thank you, {bill.name}")
  table(["What", "How many"], bill.items.map((one) => [one.name, "{one.count}"]))
  text("Total: {total(bill.items).money("Rs ")}")
  link("The bill as PDF", to: "/bill/{key}/pdf")
}

api GET "/bill/{key}/pdf" (key: string max 40) fails allow public {
  let bill = try await db.one<BillView>((bill) => bill.key == key)
  if bill == null {
    status(404)
    fail PublicError("There is no such bill")
  }
  try sendPdf(pdfOf(bill), name: "bill-{bill.id}.pdf")
}
```

```visit
POST /order name=Sara Khan&email=sara@example.com&count=2
303 /bill/*

GET (the address from before)
200 text/html
Thank you, Sara Khan
Rs 1,100.00

GET (the address from before)/pdf
200 application/pdf
%PDF

GET /bill/12
404 text/html
There is no such bill
```

- `pdfOf` makes the page from top to bottom: a heading, texts, a table, a line. `sendPdf` gives it to the visitor.
- **Why not `/bill/12`?** Then everybody could try `/bill/11` and read the bill of somebody else. `random.text(32)` makes a key that nobody can guess.
- The price stands in the item. When tea costs more next month, this bill stays as it was.
- Nothing is saved on the disk. The PDF is made new each time, from the database.

## Step 2: the email

```js website file bills.an
app.zone("+05:00") // the clock of Pakistan

class Bill {
  id: int
  key: string // the secret part of the address
  name: string
  email: string
  at: time
  sent: bool = false
}

class Item {
  id: int
  billId: int
  name: string
  count: int
  price: decimal
}

class BillView extends Bill {
  items: [Item]
}

table bills of Bill {
  id: auto
  key: unique, max 40
  name: max 100
  email: max 255
  at: now
}

table items of Item {
  id: auto
  billId: references bills, delete together
  name: max 100
}

fn total(items: [Item]): decimal { return items.sum((one) => one.price * decimal(one.count)) }

fn pdfOf(bill: BillView): Pdf {
  let doc = Pdf("Bill {bill.id}")
  doc.heading("Tea House")
  doc.text("Bill {bill.id}, {bill.at.format("d MMMM yyyy")}", align: "right")
  doc.text("For {bill.name}")
  doc.space(10)
  doc.table(["What", "How many", "Price", "Together"], bill.items.map((one) => [one.name, "{one.count}", one.price.money("Rs "), (one.price * decimal(one.count)).money("Rs ")]))
  doc.line()
  doc.text("Total: {total(bill.items).money("Rs ")}", size: 14, bold: true, align: "right")
  return doc
}

page "/" () allow public {
  heading("Order tea")
  form(to: "/order") {
    input(label: "Your name", name: "name", required: true)
    input(label: "Your email", name: "email", type: "email", required: true)
    input(label: "Boxes of tea", name: "count", type: "number", value: "1")
    button("Order")
  }
}

api POST "/order" (name: string min 2 max 100, email: string email, count: int min 1 max 100) fails allow public limit 10 per hour {
  let key = random.text(32)
  var id = 0
  try await db.transaction {
    let bill = try await db.insert<Bill>(key: key, name: name.trim(), email: email.lower())
    try await db.insert<Item>(billId: bill.id, name: "Green tea", count: count, price: 450)
    try await db.insert<Item>(billId: bill.id, name: "Sending", count: 1, price: 200)
    id = bill.id
  }
  sendBill.add(id)
  goTo("/bill/{key}")
}

page "/bill/{key}" (key: string max 40) allow public {
  let bill = try await db.one<BillView>((bill) => bill.key == key)
  if bill == null {
    status(404)
    fail PublicError("There is no such bill")
  }
  heading("Thank you, {bill.name}")
  table(["What", "How many"], bill.items.map((one) => [one.name, "{one.count}"]))
  text("Total: {total(bill.items).money("Rs ")}")
  link("The bill as PDF", to: "/bill/{key}/pdf")
}

api GET "/bill/{key}/pdf" (key: string max 40) fails allow public {
  let bill = try await db.one<BillView>((bill) => bill.key == key)
  if bill == null {
    status(404)
    fail PublicError("There is no such bill")
  }
  try sendPdf(pdfOf(bill), name: "bill-{bill.id}.pdf")
}

job sendBill(id: int) retry 3 {
  let bill = try await db.one<BillView>(id)
  if bill == null || bill.sent { return }
  let site = env("SITE") ?? "http://localhost:8080"
  try await email.send(to: bill.email, subject: "Your bill {bill.id}", text: "Hello {bill.name},\n\nthank you for your order. Your bill:\n{site}/bill/{bill.key}/pdf\n\nTotal: {total(bill.items).money("Rs ")}\n\nTea House")
  try await db.update<Bill>(id, sent: true)
}
```

```visit
POST /order name=Sara Khan&email=sara@example.com&count=1
303 /bill/*
```

The email has the address of the bill, and not the file itself: Asaan cannot put files into an email yet. An address also has good sides. The email is small, and it does not land in the spam so easily.

- The mail server can be slow, or away. So the work goes into a `job`. The visitor sees "Thank you" at once, and `retry 3` tries again later.
- A job can run twice. `sent` makes sure that the second time does nothing.
- `sendBill.add(id)` comes **after** the transaction. Inside, the job could start before the bill is really saved.
- Write `SITE=https://your-website.com` into the `.env` file when you go online. A mail server needs its settings there too, as in the tutorial "A contact page with an email".

## Common mistakes

| What you see | Why |
|---|---|
| no email comes | look into the terminal, and into the spam folder |
| the address begins with `localhost` | `SITE` is missing |
| the date is one day too early | `app.zone` is missing |

## Try it yourself

- Put your address and your tax number at the end of the PDF.
- Write the bill in Urdu. The PDF turns around by itself. See [PDF files](https://asaan.devatstack.com/guide/pdf).

## What you learned

Making a PDF, an address that nobody can guess, and an email that is sent once.

Next: [A website in two languages](https://asaan.devatstack.com/tutorials/44-two-languages).
