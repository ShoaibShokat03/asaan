# 64. Menus, shortcuts and undo

People who use a program each day want keys, and not only a mouse. You make a tool that changes texts: sort lines, take away doubles, write capitals. And you learn to build "Undo".

You need to know [windows](https://asaan.devatstack.com/tutorials/50-window-with-fields).

## Step 1: menus with keys

```js file tools.an
fn linesOf(text: string): [string] { return text.split("\n") }

// "the TEA house" becomes "The Tea House"
fn capitals(text: string): string {
  return linesOf(text).map((line) => line.split(" ").map((word) => "{word.slice(0, 1).upper()}{word.slice(1).lower()}").join(" ")).join("\n")
}

test "capitals" {
  expect(capitals("the TEA house\nin  lahore") == "The Tea House\nIn  Lahore")
}

window Main() {
  state words = ""

  title("Text tools")
  size(620, 440)
  menu("Letters") {
    button("Large", key: "Ctrl+Shift+U", onClick: () => words = words.upper())
    button("Small", key: "Ctrl+Shift+L", onClick: () => words = words.lower())
    button("Capitals", key: "Ctrl+Shift+C", onClick: () => words = capitals(words))
  }
  menu("Lines") {
    button("Sort", key: "F5", onClick: () => words = linesOf(words).sort().join("\n"))
    button("Without doubles", key: "F6", onClick: () => words = linesOf(words).unique().join("\n"))
    divider()
    button("Without empty ones", key: "F7", onClick: () => words = linesOf(words).filter((line) => line.trim() != "").join("\n"))
  }
  textarea(label: "Text", bind: words)
}
```

- Each `menu` is a word at the top. `divider()` is a line between two groups.
- `key` is shown beside the name. So people learn it while they use the menu.
- `Ctrl+C`, `Ctrl+V` and `Ctrl+Z` belong to the text field. Do not take them away.
- A text with many lines becomes a list with `split("\n")`. A list can `sort`, `unique` and `filter`. `join("\n")` makes a text of it again.

## Step 2: undo

```js file tools.an
fn linesOf(text: string): [string] { return text.split("\n") }

// "the TEA house" becomes "The Tea House"
fn capitals(text: string): string {
  return linesOf(text).map((line) => line.split(" ").map((word) => "{word.slice(0, 1).upper()}{word.slice(1).lower()}").join(" ")).join("\n")
}

test "capitals" {
  expect(capitals("the TEA house\nin  lahore") == "The Tea House\nIn  Lahore")
}

window Main() {
  state words = ""
  state before: [string] = []
  state later: [string] = []

  // Every change goes through here, so that "Undo" knows it.
  fn change(now: string) {
    if now == words { return }
    before.add(words)
    if before.length > 50 { before.remove(0) }
    later = []
    words = now
  }
  fn undo() {
    if before.length == 0 { return }
    later.add(words)
    words = before[before.length - 1]
    before.remove(before.length - 1)
  }
  fn redo() {
    if later.length == 0 { return }
    before.add(words)
    words = later[later.length - 1]
    later.remove(later.length - 1)
  }

  title("Text tools")
  size(620, 440)
  menu("Change") {
    button("Undo", key: "Ctrl+Shift+Z", disabled: before.length == 0, onClick: undo)
    button("Do it again", key: "Ctrl+Shift+Y", disabled: later.length == 0, onClick: redo)
  }
  menu("Letters") {
    button("Large", key: "Ctrl+Shift+U", onClick: () => change(words.upper()))
    button("Small", key: "Ctrl+Shift+L", onClick: () => change(words.lower()))
    button("Capitals", key: "Ctrl+Shift+C", onClick: () => change(capitals(words)))
  }
  menu("Lines") {
    button("Sort", key: "F5", onClick: () => change(linesOf(words).sort().join("\n")))
    button("Without doubles", key: "F6", onClick: () => change(linesOf(words).unique().join("\n")))
    divider()
    button("Without empty ones", key: "F7", onClick: () => change(linesOf(words).filter((line) => line.trim() != "").join("\n")))
  }
  textarea(label: "Text", bind: words)
}
```

- `before` is a pile of old texts. Each change puts one on it, and "Undo" takes the top one off.
- What was undone goes on the pile `later`. A new change empties it, because the old way ends there.
- **All changes go through `change`.** One that forgets it could not be undone.
- 50 steps are enough. Without an end, a large text would fill the memory.

What you type is not a step here. For that, the field has its own `Ctrl+Z`.

## Step 3: the person decides how it looks

```js file tools.an
fn linesOf(text: string): [string] { return text.split("\n") }

// "the TEA house" becomes "The Tea House"
fn capitals(text: string): string {
  return linesOf(text).map((line) => line.split(" ").map((word) => "{word.slice(0, 1).upper()}{word.slice(1).lower()}").join(" ")).join("\n")
}

test "capitals" {
  expect(capitals("the TEA house\nin  lahore") == "The Tea House\nIn  Lahore")
}

window Main() {
  state words = ""
  state before: [string] = []
  state later: [string] = []
  state wide = true
  state counts = true

  // Every change goes through here, so that "Undo" knows it.
  fn change(now: string) {
    if now == words { return }
    before.add(words)
    if before.length > 50 { before.remove(0) }
    later = []
    words = now
  }
  fn undo() {
    if before.length == 0 { return }
    later.add(words)
    words = before[before.length - 1]
    before.remove(before.length - 1)
  }
  fn redo() {
    if later.length == 0 { return }
    before.add(words)
    words = later[later.length - 1]
    later.remove(later.length - 1)
  }

  title("Text tools")
  size(620, 440)
  menu("Change") {
    button("Undo", key: "Ctrl+Shift+Z", disabled: before.length == 0, onClick: undo)
    button("Do it again", key: "Ctrl+Shift+Y", disabled: later.length == 0, onClick: redo)
  }
  menu("Letters") {
    button("Large", key: "Ctrl+Shift+U", onClick: () => change(words.upper()))
    button("Small", key: "Ctrl+Shift+L", onClick: () => change(words.lower()))
    button("Capitals", key: "Ctrl+Shift+C", onClick: () => change(capitals(words)))
  }
  menu("Lines") {
    button("Sort", key: "F5", onClick: () => change(linesOf(words).sort().join("\n")))
    button("Without doubles", key: "F6", onClick: () => change(linesOf(words).unique().join("\n")))
    divider()
    button("Without empty ones", key: "F7", onClick: () => change(linesOf(words).filter((line) => line.trim() != "").join("\n")))
  }
  menu("View") {
    checkbox(label: "Buttons", bind: wide)
    checkbox(label: "Numbers at the bottom", bind: counts)
    menu("Help") {
      button("All keys", key: "F1", onClick: async () => { await message("F5: sort\nF6: without doubles\nF7: without empty lines\nCtrl+Shift+Z: undo") })
    }
  }
  if wide {
    row {
      button("Undo", disabled: before.length == 0, onClick: undo)
      button("Sort", onClick: () => change(linesOf(words).sort().join("\n")))
      button("Without doubles", onClick: () => change(linesOf(words).unique().join("\n")))
    }
  }
  textarea(label: "Text", bind: words)
  if counts { text("{linesOf(words).length} lines, {words.length} letters") }
}
```

- A `checkbox` in a menu has a check mark. It is joined to a `state` as always.
- A menu can be inside a menu. Do not go deeper than that. Nobody finds it.
- Things that are used often are there two times: in the menu, with a key, and as a button.

## Common mistakes

| What you see | Why |
|---|---|
| "This cannot be the `key` of a button" | a key needs `Ctrl`, `Alt`, or is one of F1 to F12, without F10 |
| "Undo" jumps too far | two changes were made with one call of `change` |

## Try it yourself

- Add "Turn the lines around": `reverse()`.
- Give each step a name, and show it: "Undo: sort".

## What you learned

`menu`, `key`, `divider`, working with lines, and undo with two piles.

Next: [Windows that give a value back](https://asaan.devatstack.com/tutorials/65-windows-that-answer).
