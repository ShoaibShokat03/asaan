Write a class `Account` with a private field for the balance (whole number, 0 at the start), and the functions `put(amount)`, `take(amount)` and `balance()`. `take` fails with the message "Not enough money" when there is less than the amount. An account is made with `Account()`.

## Answer

```js
class Account {
  private var money: int = 0
  fn put(amount: int) { this.money += amount }
  fn take(amount: int) fails {
    if amount > this.money { fail "Not enough money" }
    this.money -= amount
  }
  fn balance(): int { return this.money }
}
```

## Tests

```js
test "in and out" {
  let a = Account()
  a.put(100)
  try a.take(30)
  expect(a.balance() == 70)
  var message = ""
  a.take(71) catch err { message = err.message }
  expect(message == "Not enough money")
  expect(a.balance() == 70)
}
```
