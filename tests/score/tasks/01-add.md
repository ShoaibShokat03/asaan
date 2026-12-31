Write a function `add` that takes two whole numbers and gives their sum.

## Answer

```js
fn add(a: int, b: int): int { return a + b }
```

## Tests

```js
test "adds" { expect(add(2, 3) == 5) }
test "adds below zero" { expect(add(-2, -3) == -5) }
```
