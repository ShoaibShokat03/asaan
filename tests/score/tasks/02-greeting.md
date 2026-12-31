Write a function `greeting` that takes a name, which can be missing (null), and gives the text "Hello Ali!" for the name Ali, and "Hello!" when there is no name.

## Answer

```js
fn greeting(name: string?): string {
  if name == null { return "Hello!" }
  return "Hello {name}!"
}
```

## Tests

```js
test "with a name" { expect(greeting("Ali") == "Hello Ali!") }
test "without" { expect(greeting(null) == "Hello!") }
```
