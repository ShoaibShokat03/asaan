Write an async function `lineCount` that takes the path of a text file and gives how many lines in it are not empty. When the file cannot be read, it gives 0.

## Answer

```js
async fn lineCount(path: string): int {
  let text = await file.read(path) catch err { return 0 }
  return text.split("\n").filter((line) => line.trim() != "").length
}
```

## Tests

```js
test "counts lines" {
  use fake files
  try await file.write("a.txt", "one\n\ntwo\n  \nthree\n")
  expect((await lineCount("a.txt")) == 3)
  expect((await lineCount("nothing.txt")) == 0)
}
```
