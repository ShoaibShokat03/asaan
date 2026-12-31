Write a website with a table of products (id, name of at most 100 letters, price as a whole number). The page / is for everybody and has an optional text `word` in the address. It shows the names of all products that have this word in their name, in any case of letters. Without a word it shows all. When there is none, it shows "Nothing found".

## Answer

```js
class Product {
  id: int
  name: string
  price: int
}
table products of Product { id: auto, name: max 100 }
page "/" (word: string max 100 = "") allow public {
  heading("Products")
  let found = (try await db.all<Product>()).filter((p) => p.name.lower().contains(word.lower()))
  if found.length == 0 { text("Nothing found") }
  for product in found { text(product.name) }
}
```

## Tests

```js
test "finds" {
  try await db.insert<Product>(name: "Green tea", price: 5)
  try await db.insert<Product>(name: "Black coffee", price: 6)
  expect((try await visit("/")).text.contains("Black coffee"))
  let page = try await visit("/?word=TEA")
  expect(page.text.contains("Green tea"))
  expect(!page.text.contains("Black coffee"))
  expect((try await visit("/?word=%25")).text.contains("Nothing found"))
}
```
