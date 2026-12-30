Write a class `City` with the fields name (text) and people (whole number), and a function `readCities` that takes a JSON text with a list of such objects and gives the list of cities. When the JSON is wrong, it fails.

## Answer

```js
class City {
  name: string
  people: int
}
fn readCities(text: string): [City] fails { return try json.parse<[City]>(text) }
```

## Tests

```js
test "reads" {
  let all = try readCities("[\{\"name\":\"Lahore\",\"people\":13}]")
  expect(all.length == 1)
  expect(all[0].name == "Lahore")
}
test "wrong JSON" {
  let all = readCities("[\{\"name\":5}]") catch []
  expect(all.length == 0)
}
```
