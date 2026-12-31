Write a website with teas (id, name, stock as a whole number) and orders (id, teaId, count). A function `order(teaId, count)`, which is async and can fail, takes the count from the stock and saves an order, both or none. It fails with "Not enough in stock" when there is too little, and with "No such tea" when the tea does not exist. The page / is for everybody and shows the name and the stock of each tea.

## Answer

```js
class Tea {
  id: int
  name: string
  stock: int
}
table teas of Tea { id: auto }
class Order {
  id: int
  teaId: int
  count: int
}
table orders of Order { id: auto, teaId: references teas }
async fn order(teaId: int, count: int) fails {
  try await db.transaction {
    let tea = try await db.one<Tea>(teaId)
    if tea == null { fail "No such tea" }
    if tea.stock < count { fail "Not enough in stock" }
    try await db.update<Tea>(teaId, stock: tea.stock - count)
    try await db.insert<Order>(teaId: teaId, count: count)
  }
}
page "/" () allow public {
  heading("Teas")
  for tea in try await db.all<Tea>() { text("{tea.name}: {tea.stock}") }
}
```

## Tests

```js
test "both or none" {
  let tea = try await db.insert<Tea>(name: "Mint", stock: 5)
  try await order(tea.id, 3)
  expect((try await db.one<Tea>(tea.id))?.stock == 2)
  var message = ""
  await order(tea.id, 3) catch err { message = err.message }
  expect(message == "Not enough in stock")
  await order(999, 1) catch err { message = err.message }
  expect(message == "No such tea")
  expect((try await db.count<Order>()) == 1)
  expect((try await visit("/")).text.contains("Mint"))
}
```
