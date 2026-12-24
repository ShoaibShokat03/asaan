# 6. A JSON api, and testing it

A page is for people. An `api` is for programs, such as an app on a phone or another website. You make an api for books, and try it from the terminal.

## Step 1: the first answer

Make a file `books.an`:

```js website file books.an
class Greeting {
  text: string
}

api GET "/api/hello" (): Greeting allow public {
  return Greeting("hello")
}
```

Run it with `asaan run books.an`. Open **another** terminal, because the first one is busy with the website, and ask for the address:

```text
curl.exe http://localhost:8080/api/hello
```

```visit
GET /api/hello
200 application/json
{"text":"hello"}
```

`curl.exe` is a program of Windows that asks for an address and shows the answer. Your browser can show it too.

`: Greeting` is the return type. You return an object, and Asaan sends it as JSON. You never write the JSON yourself.

## Step 2: a list from the database

```js website file books.an
class Book {
  id: int
  name: string
  price: decimal
}

table books of Book {
  id: auto
  name: max 100
}

api GET "/api/books" (): [Book] fails allow public {
  return try await db.all<Book>(sql"select * from books order by id")
}

api POST "/api/books" (name: string, price: decimal): Book fails allow public {
  let clean = name.trim()
  if clean == "" || clean.length > 100 { fail PublicError("The name must have 1 to 100 letters") }
  if price < 0 { fail PublicError("The price cannot be less than 0") }
  return try await db.insert<Book>(name: clean, price: price)
}
```

`GET` reads and `POST` adds. Both use the same address. Add a book from the second terminal:

```text
curl.exe -d "name=Asaan for all" -d "price=250.50" http://localhost:8080/api/books
curl.exe http://localhost:8080/api/books
```

```visit
POST /api/books name=Asaan for all&price=250.50
200 application/json
{"id":1,"name":"Asaan for all","price":"250.5"}

GET /api/books
200 application/json
[{"id":1,"name":"Asaan for all","price":"250.5"}]
```

- `fails` stands before `allow`, because the database can fail.
- The price is sent as text, `"250.5"`. So no other program can make a small mistake with it.

## Step 3: sending JSON

Most programs send JSON and not a form. Your code stays the same. In the terminal, the quotes are difficult, so put the JSON in a file `book.json`:

```json file book.json
{ "name": "My second book", "price": 99 }
```

```text
curl.exe -H "Content-Type: application/json" --data "@book.json" http://localhost:8080/api/books
```

```visit
POST /api/books {"name": "My second book", "price": 99}
200 application/json
```

## Step 4: what if it is wrong?

Try to break it. A good api gives clear answers:

```visit
POST /api/books name=Cheap
400 application/json
{"error":"`price` is missing","fields":{"price":"This is missing"}}

POST /api/books name=Cheap&price=nothing
400 application/json
{"error":"`price` must be a number","fields":{"price":"This must be a number"}}

POST /api/books name=Cheap&price=-5
400 application/json
{"error":"The price cannot be less than 0"}

POST /api/books {"name": 5, "price": 1}
400 application/json
{"error":"`name` must be text, but it is a whole number","fields":{"name":"`name` must be text, but it is a whole number"}}

GET /api/cars
404 application/json
{"error":"This page does not exist"}
```

Only the third one is your own check. Asaan did the others. The number, such as 400, is the **status**. `curl.exe -i` shows it. 200 is good, 400 means that the
question was wrong, and 404 means that there is nothing at this address.

## Step 5: one book, change and delete

```js website file books.an
class Book {
  id: int
  name: string
  price: decimal
}

table books of Book {
  id: auto
  name: max 100
}

fn checkName(name: string): string fails {
  let clean = name.trim()
  if clean == "" || clean.length > 100 { fail PublicError("The name must have 1 to 100 letters") }
  return clean
}

fn checkPrice(price: decimal): decimal fails {
  if price < 0 { fail PublicError("The price cannot be less than 0") }
  return price
}

async fn find(id: int): Book fails {
  let book = try await db.one<Book>(sql"select * from books where id = {id}")
  if book == null { fail PublicError("There is no book {id}") }
  return book
}

api GET "/api/books" (search: string = "", limit: int = 20): [Book] fails allow public {
  if limit < 1 || limit > 100 { fail PublicError("The limit must be from 1 to 100") }
  let like = "%{search}%"
  return try await db.all<Book>(sql"select * from books where name like {like} order by id limit {limit}")
}

api GET "/api/books/{id}" (id: int): Book fails allow public {
  return try await find(id)
}

api POST "/api/books" (name: string, price: decimal): Book fails allow public {
  return try await db.insert<Book>(name: try checkName(name), price: try checkPrice(price))
}

api PUT "/api/books/{id}" (id: int, name: string, price: decimal): Book fails allow public {
  try await find(id)
  try await db.run(sql"update books set name = {try checkName(name)}, price = {try checkPrice(price)} where id = {id}")
  return try await find(id)
}

api DELETE "/api/books/{id}" (id: int) fails allow public {
  try await find(id)
  try await db.run(sql"delete from books where id = {id}")
}

test "a name is checked" {
  expect((try checkName("  Pen ")) == "Pen")
  var message = ""
  checkName(" ") catch err { message = err.message }
  expect(message == "The name must have 1 to 100 letters")
}

test "a book is found" {
  let book = try await db.insert<Book>(name: "Test", price: 5)
  expect((try await find(book.id)).name == "Test")
}
```

```visit
POST /api/books name=Red book&price=10
200 application/json
{"id":1,"name":"Red book","price":"10"}

POST /api/books name=Blue book&price=20
200 application/json

GET /api/books/1
200 application/json
{"id":1,"name":"Red book","price":"10"}

PUT /api/books/1 name=Green book&price=12
200 application/json
{"id":1,"name":"Green book","price":"12"}

GET /api/books?search=blue&limit=5
200 application/json
[{"id":2,"name":"Blue book","price":"20"}]

DELETE /api/books/2
204

GET /api/books/2
400 application/json
{"error":"There is no book 2"}
```

In the terminal, `-X` chooses the method:

```text
curl.exe -X PUT -d "name=Green book" -d "price=12" http://localhost:8080/api/books/1
curl.exe -X DELETE http://localhost:8080/api/books/2
```

The work that is needed more than once stands in functions: `checkName`, `checkPrice` and `find`. Functions can be tested without a browser:

```tests
ok    a name is checked
ok    a book is found

2 passed, 0 failed
```

## Try it yourself

- Add a field `pages: int = 0` for the number of pages. The table gets it by itself, because it has a default value.
- Let Asaan check the inputs: `name: string min 1 max 100`. Then you do not need `checkName`. See [Rules for inputs](../guide/server.md#rules-for-inputs).
- For a quick answer without a class, try `(): json` and `return { "text": "hello" }`. See [Free JSON](../guide/api.md#free-json).
- Add `api GET "/api/count" (): int` that gives the number of books.

## What you know now

`api` with all methods, return types, inputs from forms and JSON, clear errors, and testing with `curl` and `asaan test`.

Everybody can use this api, also `DELETE`. So keep it on your own PC. [Tutorial 13](13-mobile-api.md) makes an api where each user has a login.

**Next:** [A small shop](7-shop.md)
