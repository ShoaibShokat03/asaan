Write an api `GET /api/teas` that everybody can use. It gives all rows of a table of teas (id, name, price as a whole number) that cost at most `most`, a number in the address, the cheapest first, as JSON.

## Answer

```js
class Tea {
  id: int
  name: string
  price: int
}
table teas of Tea { id: auto }
page "/" () allow public { heading("Teas") }
api GET "/api/teas" (most: int): [Tea] fails allow public {
  return try await db.all<Tea>((t) => t.price <= most, sort: "price")
}
```

## Tests

```js
test "cheap teas first" {
  try await db.insert<Tea>(name: "Green", price: 90)
  try await db.insert<Tea>(name: "Mint", price: 50)
  try await db.insert<Tea>(name: "White", price: 500)
  let answer = try await visit("/api/teas?most=100")
  expect(answer.status == 200)
  let list = try json.parse<[Tea]>(answer.text)
  expect(list.length == 2)
  expect(list[0].name == "Mint")
  expect((try await visit("/api/teas?most=x")).status == 400)
}
```
