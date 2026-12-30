Write a class `Item` with the fields name, price (money, exact) and count, in this order, and a function `total` that takes a list of items and gives the price of all together.

## Answer

```js
class Item {
  name: string
  price: decimal
  count: int
}
fn total(items: [Item]): decimal {
  var sum: decimal = 0
  for item in items { sum += item.price * decimal(item.count) }
  return sum
}
```

## Tests

```js
test "the sum is exact" { expect(total([Item("Tea", 0.1, 3), Item("Cup", 2.5, 2)]) == 5.3) }
test "nothing" { expect(total([]) == 0) }
```
