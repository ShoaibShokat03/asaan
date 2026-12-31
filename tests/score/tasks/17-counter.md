Write a website with one page / for everybody. It shows the text "Count: 0" and a button "More". Each click on it makes the number one bigger, without loading the page again.

## Answer

```js
page "/" () allow public {
  state count = 0
  text("Count: {count}")
  button("More", onClick: () => count += 1)
}
```

## Tests

```js
test "the first look" {
  let page = try await visit("/")
  expect(page.text.contains("Count: 0"))
  expect(page.html.contains("More"))
  expect(page.html.contains("<script"))
}
```
