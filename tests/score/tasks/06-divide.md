Write a function `share` that divides an amount (whole number) by a number of people (whole number) and gives a whole number without the rest. With 0 people or less it fails with the message "There must be at least one person".

## Answer

```js
fn share(amount: int, people: int): int fails {
  if people < 1 { fail "There must be at least one person" }
  return div(amount, people)
}
```

## Tests

```js
test "shares" { expect((try share(10, 3)) == 3) }
test "nobody" {
  var message = ""
  share(10, 0) catch err { message = err.message }
  expect(message == "There must be at least one person")
}
```
