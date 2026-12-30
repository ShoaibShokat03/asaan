Write an enum `Light` with red, yellow and green, and a function `next` that gives the light that comes after: red, then green, then yellow, then red again.

## Answer

```js
enum Light {
  red
  yellow
  green
}
fn next(light: Light): Light {
  return match light {
    red => Light.green
    green => Light.yellow
    yellow => Light.red
  }
}
```

## Tests

```js
test "goes around" {
  expect(next(Light.red) == Light.green)
  expect(next(Light.green) == Light.yellow)
  expect(next(Light.yellow) == Light.red)
}
```
