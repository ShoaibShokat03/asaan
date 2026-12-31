Write a website with one page at the address / that everybody can open. It has the heading "Tea House" and the text "Open from 9 to 5".

## Answer

```js
page "/" () allow public {
  heading("Tea House")
  text("Open from 9 to 5")
}
```

## Tests

```js
test "the page" {
  let page = try await visit("/")
  expect(page.status == 200)
  expect(page.html.contains("Tea House</h1>"))
  expect(page.text.contains("Open from 9 to 5"))
}
```
