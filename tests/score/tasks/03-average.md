Write a function `average` that takes a list of whole numbers and gives their average as a float. For an empty list it gives 0.

## Answer

```js
fn average(numbers: [int]): float {
  if numbers.length == 0 { return 0.0 }
  return float(numbers.sum((n) => n)) / float(numbers.length)
}
```

## Tests

```js
test "average" { expect(average([1, 2, 6]) == 3.0) }
test "not whole" { expect(average([1, 2]) == 1.5) }
test "empty" { expect(average([]) == 0.0) }
```
