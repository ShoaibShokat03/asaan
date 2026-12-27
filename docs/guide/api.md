# Api

An `api` is an address for forms and other programs, not for reading by people. It does work, and answers with data as
[JSON](json.md).

```js website
class Product {
  name: string
  price: decimal
}

api GET "/api/products" (): [Product] allow public {
  return [Product("Pen", 2.5), Product("Book", 20)]
}
```

```visit
GET /api/products
200 application/json
[{"name":"Pen","price":"2.5"},{"name":"Book","price":"20"}]
```

## The parts of the first line

`api POST "/notes" (text: string): Note fails allow public { ... }`

| Part | Meaning |
|---|---|
| `POST` | the method. It says what the request wants |
| `"/notes"` | the address, as for a [page](pages.md) |
| `(text: string)` | the inputs |
| `: Note` | what it sends back. Leave it out to send nothing |
| `fails` | it can go wrong. Needed when you use `try` or `fail` |
| `allow public` | who may use it. Everyone |

The order is always the same.

| Method | Use it to |
|---|---|
| `GET` | read. It should never change anything |
| `POST` | add, or do something |
| `PUT` | replace |
| `PATCH` | change a part |
| `DELETE` | remove |

One address can have several methods. HTML forms can only use `GET` and `POST`.

## What each return type sends

The return type decides the answer. Asaan always sends JSON:

| Return type | You return | The other side gets | Status |
|---|---|---|---|
| none | nothing | an empty answer | 204 |
| `string` | `"hello"` | `"hello"`, with the quotes | 200 |
| `int`, `float` | `5` | `5` | 200 |
| `decimal` | `2.50` | `"2.5"`, as text so that it stays exact | 200 |
| `bool` | `true` | `true` | 200 |
| `string?` and others with `?` | `null` | `null` | 200 |
| `[int]` | `[1, 2]` | `[1,2]` | 200 |
| `{string: string}` | `{ "text": "hello" }` | `{"text":"hello"}` | 200 |
| your class | `Product("Pen", 2)` | `{"name":"Pen","price":"2"}` | 200 |
| your enum | `Status.paid` | `"paid"` | 200 |

```js website
enum Status {
  open
  paid
}
class Greeting {
  text: string
  private from: string = "me"
}

api GET "/nothing" () allow public { }
api GET "/text" (): string allow public { return "hello" }
api GET "/number" (): int allow public { return 5 }
api GET "/money" (): decimal allow public { return 2.50 }
api GET "/yes" (): bool allow public { return true }
api GET "/null" (): string? allow public { return null }
api GET "/list" (): [int] allow public { return [1, 2] }
api GET "/map" (): {string: string} allow public { return { "text": "hello" } }
api GET "/object" (): Greeting allow public { return Greeting("hello") }
api GET "/status" (): Status allow public { return Status.paid }
```

```visit
GET /nothing
204

GET /text
200 application/json
"hello"

GET /number
200 application/json
5

GET /money
200 application/json
"2.5"

GET /yes
200 application/json
true

GET /null
200 application/json
null

GET /list
200 application/json
[1,2]

GET /map
200 application/json
{"text":"hello"}

GET /object
200 application/json
{"text":"hello"}

GET /status
200 application/json
"paid"
```

- Private fields are never sent.
- Only the fields of the written type are sent. With `: Animal`, a `Dog` shows only what an `Animal` has.
- `html` is not possible here. To show HTML, make a [page](pages.md).
- For plain text without quotes, a file, another status number or your own headers, see [Other answers](server.md#other-answers).

Which one to choose? Make a class. It shows other people what they can expect, and Asaan checks that every field is there. For a small answer or a quick try, use free JSON.

## Free JSON

With the return type `json`, you write the answer at once, without a class:

```js website
api GET "/test" (): json allow public {
  return { "text": "hello", "count": 5, "tags": ["a", "b"] }
}
```

```visit
GET /test
200 application/json
{"text":"hello","count":5,"tags":["a","b"]}
```

- The values can have different types. That is not possible in a normal [map](maps.md).
- It only works directly after `return`. You cannot keep such an object in a variable.
- A list works too: `return [1, "two", true]`.

## Inputs

```js website
api GET "/search" (word: string, page: int = 1, limit: int?): string allow public {
  return "{word}, page {page}, limit {limit ?? 20}"
}

api POST "/people" (name: string, age: int, member: bool = false): string allow public {
  return "{name} {age} {member}"
}

api DELETE "/people/{id}" (id: int): string allow public {
  return "Person {id} is gone"
}
```

```visit
GET /search?word=pen&page=2
200 application/json
"pen, page 2, limit 20"

POST /people name=Ali&age=30&member=on
200 application/json
"Ali 30 true"

POST /people {"name": "Sara", "age": 25}
200 application/json
"Sara 25 false"

DELETE /people/7
200 application/json
"Person 7 is gone"

POST /people name=Ali
400 application/json
{"error":"`age` is missing","fields":{"age":"This is missing"}}

POST /people {"name": "Sara", "age": "25"}
400 application/json
{"error":"`age` must be a whole number, but it is text","fields":{"age":"`age` must be a whole number, but it is text"}}
```

| Where an input comes from | When |
|---|---|
| the path, such as `{id}` | always first |
| after the `?` in the address | for `GET` |
| the form or the JSON that was sent | for all other methods |

- The other side sends a form or JSON. You write the same code for both, and Asaan checks every value before your code runs.
- An input can be a simple value, an enum, a list, a map or an object. Objects and maps must come as JSON.
- Rules such as `name: string min 2 max 50` are checked for you. See [Rules for inputs](server.md#rules-for-inputs).
- A file has the type `Upload`. See [Uploads](uploads.md).
- In JSON, a number must be a number: `25`, not `"25"`. A `decimal` can also be text.
- An input that you did not ask for is skipped in a form or an address. In JSON it is a mistake, with status 400.
- A checkbox sends `on`, which becomes `true`. When it is not checked, a browser sends nothing. So write `member: bool = false`.
- An empty number field in a form counts as missing. An empty text is a real text, so check it: `if name.trim() == "" { ... }`.
- One request can be at most 1 MB.

## Errors

```js website
api GET "/divide" (a: int, b: int): float fails allow public {
  if b == 0 { fail PublicError("b cannot be 0") }
  return a / b
}

api GET "/broken" () fails allow public {
  fail "The password of the database is wrong"
}
```

```visit
GET /divide?a=7&b=2
200 application/json
3.5

GET /divide?a=7&b=0
400 application/json
{"error":"b cannot be 0"}

GET /broken
500 application/json

GET /nothing-here
404 application/json
{"error":"This page does not exist"}

POST /divide a=1&b=2
405 application/json
{"error":"This address cannot be used in this way"}
```

| Status | When |
|---|---|
| 200 | The answer has data |
| 204 | It worked, and there is nothing to send |
| 303 | `goTo` sends the visitor to another page |
| 400 | An input is wrong or missing, or you used `PublicError` |
| 403 | The request came from a form on another website |
| 404 | There is no such address |
| 405 | The address exists, but not with this method |
| 413 | The request is too big |
| 415 | It was not a form and not JSON |
| 500 | Something went wrong. The real message is only in your terminal |

A program gets errors as JSON: `{"error":"..."}`. When a browser asks for the address, it gets a small page instead.

## After a form: `goTo`

An `api` that is used by a form sends the visitor to a page when it is done:

```js website
api POST "/save" (name: string) allow public {
  print("Saved {name}")
  goTo("/")
}

page "/" () allow public { heading("Home") }
```

```visit
POST /save name=Ali
303 /
```

See [Forms](forms.md) for the whole way.

## Who can use it

| Write | Who |
|---|---|
| `allow public` | everyone, also programs that try things out |
| `allow user` | people who signed in. See [Logins](logins.md) |
| `allow role("admin")` | people with this role |
| `allow token` | apps and programs with a [token](tokens.md) |

Many apis with the same rule can stand in a [group](groups.md).

Requests from forms and scripts on **other** websites are refused, except for `GET`. That is why a `GET` should never change anything. To allow another
website, see [`from`](server.md#calls-from-other-websites-from).

## A page that explains your apis: `apiDocs`

```js website check
app.start(name: "My shop", apiDocs: "/docs")

api GET "/price" (size: int min 1 max 5): decimal allow public { return 2.50 }
```

Now `/docs` shows your apis, their inputs and what they give, and everybody can try them there. `/docs/docs.json` is the same for other programs (OpenAPI 3.1).

- Each visitor sees only the apis that they may use. An api with `allow user` or `allow token` is there only for somebody who is signed in, and one with `allow role("admin")` only for an admin.
  Nothing says that there are more.
- Trying an api is real: `DELETE` deletes.
- It is off until you write it. On your server, `API_DOCS=off` switches it off again.

## Common mistakes

| You wrote | Write this |
|---|---|
| `api GET "/a" () { }` | `api GET "/a" () allow public { }` |
| `api get "/a"` | `api GET "/a"` |
| `api GET "/a" () allow public fails` | `api GET "/a" () fails allow public` |
| `return json({ ... })` | `(): json` in the first line, and `return { ... }` |
| `return html"..."` in an api | a `page` with `raw(html"...")` |
| `return json.text(user)` | `: User` and `return user`. Asaan makes the JSON |
