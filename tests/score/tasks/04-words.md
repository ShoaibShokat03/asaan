Write a function `countWords` that takes a text and gives a map: each word in small letters, and how often it is there. Words are separated by one space.

## Answer

```js
fn countWords(text: string): {string: int} {
  var counts: {string: int} = {}
  for word in text.lower().split(" ") { counts[word] = (counts[word] ?? 0) + 1 }
  return counts
}
```

## Tests

```js
test "counts" {
  let counts = countWords("Tea and tea and milk")
  expect(counts["tea"] == 2)
  expect(counts["and"] == 2)
  expect(counts["milk"] == 1)
  expect(counts["coffee"] == null)
}
```
