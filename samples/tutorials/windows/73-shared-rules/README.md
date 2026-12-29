# 73. One set of rules for app and website

A shop has a website for the customers, and a Windows app for the desk. Both know products, and both must refuse a price of 0. If you write this two times, the two will be different one day. You write it once.

Do [A chat for the office](https://asaan.devatstack.com/tutorials/72-office-chat) first, and [Logins](https://asaan.devatstack.com/tutorials/9-logins).

Make one folder with three files.

## Step 1: the rules

```js file rules.an
// The website and the Windows app both use this file.

export class Product {
  id: int
  name: string
  price: decimal
  count: int
}

// What the app sends for a new product.
export class NewProduct {
  name: string
  price: decimal
  count: int
}

// What is wrong, or null.
export fn problem(product: NewProduct): string? {
  if product.name.trim().length < 2 { return "Please write a name" }
  if product.price <= 0 { return "The price must be more than 0" }
  if product.count < 0 { return "There cannot be less than nothing" }
  return null
}

test "problem" {
  expect(problem(NewProduct("Tea", 95, 3)) == null)
  expect(problem(NewProduct("Tea", 0, 3)) == "The price must be more than 0")
}
```

- `export` lets other files use it.
- There is no window and no page in it. Only what a product is, and what is allowed.
- `asaan test rules.an` tests the rules alone.

## Step 2: the website

```js website file site.an
import { Product, NewProduct, problem } from "./rules.an"

class User {
  id: int
  email: string
  secret passwordHash: string
}

table users of User {
  id: auto
  email: unique, max 255
}

table products of Product {
  id: auto
  name: unique, max 100
}

// The first start makes the owner, from the file .env
async fn owner() fails {
  let email = env("OWNER_EMAIL") ?? ""
  let password = env("OWNER_PASSWORD") ?? ""
  if email == "" || try await db.exists<User>((user) => user.email == email) { return }
  try await db.insert<User>(email: email, passwordHash: try await auth.hash(password))
}
try await owner()

page "/" () allow public {
  title("Our shop")
  heading("Our shop")
  for product in try await db.all<Product>(sort: "name") {
    text("{product.name}: {product.price.money("Rs ")}{if product.count == 0 { ", sold out" } else { "" }}")
  }
}

api POST "/token" (email: string, password: string): string fails allow public {
  return try await auth.token(email, password, days: 30)
}

api GET "/api/products" (): [Product] fails allow token { return try await db.all<Product>(sort: "name") }

api POST "/api/products" (name: string, price: decimal, count: int): Product fails allow token {
  let wrong = problem(NewProduct(name, price, count))
  if wrong != null { fail PublicError(wrong) }
  return try await db.save<Product>(by: "name", name: name.trim(), price: price, count: count)
}
```

```text file .env
OWNER_EMAIL=owner@example.com
OWNER_PASSWORD=change-this-password
```

- The database is only here. **The app never opens the database.** It asks the website.
- `/token` takes email and password, and gives a token. This is a long secret text that says who somebody is. See [Tokens](https://asaan.devatstack.com/guide/tokens).
- `allow token` lets only people with a token in.
- `problem` is called here too. The app has asked it already, but the website must not trust anybody.

## Step 3: the app

```js file desk.an
import { Product, NewProduct, problem } from "./rules.an"

class SignIn {
  email: string
  password: string
}
class Wrong { error: string }

fn site(): string { return env("SITE") ?? "http://localhost:8080" }

async fn signIn(email: string, password: string): string fails {
  let reply = try await http.post("{site()}/token", SignIn(email, password), timeoutMs: 8000)
  if reply.status != 200 { fail (try reply.json<Wrong>()).error }
  return try reply.json<string>()
}

async fn products(token: string): [Product] fails {
  let reply = try await http.get("{site()}/api/products", headers: { "Authorization": "Bearer {token}" }, timeoutMs: 8000)
  if reply.status != 200 { fail (try reply.json<Wrong>()).error }
  return try reply.json<[Product]>()
}

async fn save(token: string, product: NewProduct) fails {
  let reply = try await http.post("{site()}/api/products", product, headers: { "Authorization": "Bearer {token}" }, timeoutMs: 8000)
  if reply.status != 200 { fail (try reply.json<Wrong>()).error }
}

window Main() {
  state email = ""
  state password = ""

  title("Shop desk")
  size(340, 220)
  input(label: "Email", bind: email)
  input(label: "Password", type: "password", bind: password)
  button("Sign in", kind: "main", disabled: email == "" || password == "", onClick: async () => {
    let token = try await signIn(email.trim(), password)
    Desk(token, try await products(token)).open()
    close()
  })
}

window Desk(token: string, first: [Product]) {
  state all = first
  state chosen: Product? = null
  state name = ""
  state price = ""
  state count = "0"
  computed draft = NewProduct(name.trim(), decimal.parse(price.trim()) catch 0, int.parse(count.trim()) catch -1)
  computed wrong = problem(draft)

  title("Products on the website")
  size(520, 440)
  table(["Name", "Price", "There are"], all, row: (one) => [one.name, one.price.money("Rs "), "{one.count}"], bind: chosen, label: "Products",
    onOpen: (one) => {
      name = one.name
      price = "{one.price}"
      count = "{one.count}"
    })
  text("Double click a product to change it")
  row {
    input(label: "Name", bind: name)
    input(label: "Price", bind: price)
    input(label: "There are", bind: count)
  }
  if name != "" && wrong != null { text(wrong, color: "#b42318") }
  button("Put it on the website", kind: "main", disabled: wrong != null, onClick: async () => {
    try await save(token, draft)
    all = try await products(token)
    name = ""
    price = ""
    count = "0"
  })
}
```

Start both, in two terminals:

```powershell
asaan run site.an
asaan run desk.an
```

- The app calls `problem` with each letter, so the person sees the mistake at once, without asking the server.
- The token lives in the window, and is gone when it closes. We do not write it to the disk.
- `db.save` with `by: "name"` changes the product when the name is there. Else it makes a new one.

Now change a rule: a price can be 100,000 at most. Write it into `rules.an`, add a line to the test, and start both again. App and website both know it.

## Common mistakes

| What you see | Why |
|---|---|
| the app has an old rule | you built only the website again. Build both |
| the app cannot read the answer | a field has a new name in `rules.an`, and one of the two is old. Add new fields, and do not rename old ones |

## Try it yourself

- Add a button that deletes a product. Which file needs a change?
- Write a second app for the phone, with the same `rules.an`.

## What you learned

`export` and `import`, one file of rules, tokens, and why the server checks again.

Next: [There is a new version](https://asaan.devatstack.com/tutorials/74-new-version).
