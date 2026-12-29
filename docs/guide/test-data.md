# Test data: `testData`

**This needs the next version of Asaan, after 0.9.2.**

An empty website is hard to judge. Say how many rows you want, and Asaan makes them up:

```js check
class User {
  id: int
  name: string
  email: string
}
class Order {
  id: int
  userId: int
  price: int
  note: string?
}
table users of User { id: auto, email: unique, max 255 }
table orders of Order { id: auto, userId: references users }

testData {
  add 50 User
  add 200 Order (price: random.int(1, 500))
}

page "/" () allow public {
  for user in try await db.all<User>() { text("{user.name}, {user.email}") }
}
```

Then type:

```
asaan testdata site.an
```

```
Added 50 rows to users
Added 200 rows to orders
The same rows again, in an empty database: asaan testdata site.an 4821
```

With the number at the end you get the same rows again. Times count from today.

## Your own values

Between `( )` you give the values that matter. They are worked out again for each row, so `random.int(1, 500)` gives each order another price.
Asaan makes up the rest from the name, the type and the rules of the field:

| Field | What it gets |
|---|---|
| `name`, `firstName`, `author` | names in several languages, such as Urdu, Arabic, Chinese and German. In a table without people: `Green Lamp` |
| `email` | the same name, at `example.com`. Those addresses belong to nobody, so no email arrives |
| `phone`, `city`, `country`, `address`, `slug`, `code`, `url` | what the name says |
| `text`, `note`, `description` | one to three sentences |
| `price`, `stock`, `age`, `rating` and other numbers | a number that can be right |
| `endsAt`, `birthday` and other times | soon, long ago, or in the last year |
| a field with `references` or `owner` | a row that is there. So add users before orders |
| `max 20` | never longer than that |
| `unique` | never the same twice |
| a field with `?` | sometimes `null` |
| a field with a value in the class, like `role: string = "customer"` | that value |
| a `secret` field | letters by chance, so nobody can sign in as this user |

To sign in yourself, add one user with a password: `add 1 User (email: "me@example.com", passwordHash: try await auth.hash("..."))`.

## In a test

```js
class Product {
  id: int
  name: string
  stock: int
}
table products of Product { id: auto }

testData { add 30 Product }

test "the list has all products" {
  try await testData()
  expect((try await db.count<Product>()) == 30)
}
```

```tests
ok    the list has all products

1 passed, 0 failed
```

`testData()` gives the same rows each time, and `testData(7)` gives others. The [tests](tests.md) have their own empty database.

## Good to know

- `asaan testdata` never deletes a row. When a table has rows already, it asks first. `--yes` leaves out the question.
- It uses the database of your settings, so do not type it on the server of a real website.
- All rows are added, or none.
- `testData { }` is not in the program that `asaan run` and `asaan build` make.
- It stands once, in the main file, and only for tables in `db`.
