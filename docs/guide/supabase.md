# Supabase

**This needs the next version of Asaan, after 0.9.2.**

[Supabase](https://supabase.com) is a ready server with a database, accounts and files. Asaan can use all three.

```js check
import { Supabase, Rows } from "asaan/supabase"

class Product {
  id: int
  name: string
  price: int
}

let supa = Supabase(env("SUPABASE_URL") ?? "", env("SUPABASE_KEY") ?? "")
let products = Rows<Product>(supa, "products")

for product in try await products.all(where: { "city": "Lahore" }, order: "price.desc", limit: 20) {
  print("{product.name}: {product.price}")
}
```

You find the address and the key in the settings of your project. Write them in [`.env`](env.md).

**The `service_role` key opens everything.** Use it only on your own server, and never in a phone app. For visitors, use the `anon` key and switch on *Row Level Security* in Supabase. Then `supa.as(ticket)` works with the rights of one visitor.

## Rows

| Write | What it does |
|---|---|
| `products.all(where: {...}, order: "price.desc", limit: 20, skip: 40)` | a list. Without `limit`, at most 100 |
| `products.one({ "id": "7" })` | the first one, or `null` |
| `products.insert(Product(7, "Tea", 450))` | saves it, and gives the row |
| `products.update({ "id": "7" }, { "price": "500" })` | changes these rows |
| `products.remove({ "id": "7" })` | deletes these rows |
| `supa.call("total_sales", { "city": "Lahore" })` | a function in the database, as [`Json`](json.md) |

The fields of the class have the names of the columns.

## Accounts and files

| Write | What it does |
|---|---|
| `supa.signUp(email, password)`, `supa.signIn(email, password)` | gives the user, with a `ticket` |
| `supa.user(ticket)` | who it is, or `null` |
| `supa.again(newTicket)` | a fresh ticket, when the old one ends |
| `supa.signOut(ticket)` | ends it |
| `supa.saveFile("photos/1.jpg", data, type: "image/jpeg")` | keeps a file. The first part is the bucket |
| `supa.readFile(name)`, `supa.removeFile(name)`, `supa.linkFile(name, minutes: 10)` | reads, deletes, and a link for a short time |

It was tried with a program that acts like Supabase, and not yet with the real one. Changes that come live are not there yet.
