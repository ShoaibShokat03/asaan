# 60. A viewer for CSV files

Banks, shops and Excel give you lists as CSV: a text with a line for each row. You make a program that shows such a list, searches in it, and adds up a column.

Do [An address book](https://asaan.devatstack.com/tutorials/55-address-book) first.

## Step 1: open a file

```js file viewer.an
// Excel uses `;` in some countries. Take the sign that is more often in the first line.
fn signOf(text: string): string {
  let first = text.split("\n").get(0) ?? ""
  return if first.split(";").length > first.split(",").length { ";" } else { "," }
}

test "signOf" {
  expect(signOf("name;age\nAli, junior;30") == ";")
  expect(signOf("name,age") == ",")
}

window Main() {
  state name = ""
  state titles: [string] = []
  state rows: [[string]] = []

  async fn open() fails {
    let path = await chooseFile("csv", "txt")
    if path == null { return }
    let text = try await file.read(path)
    let all = try csv.read(text, separator: signOf(text))
    if all.length == 0 { fail "This file is empty" }
    titles = all[0]
    rows = all.slice(1)
    name = path
  }

  title(if name == "" { "CSV viewer" } else { name })
  size(720, 480)
  menu("File") {
    button("Open", key: "Ctrl+O", onClick: open)
  }
  if name == "" {
    text("Open a CSV file from Excel, a bank or a shop")
    button("Open", kind: "main", onClick: open)
  } else {
    table(titles, rows, row: (row) => row, label: "Rows")
    text("{rows.length} rows")
  }
}
```

- `csv.read` gives a list of rows, and each row is a list of texts. It understands quotes: `"Milk, fresh"` is one value.
- The program does not know the columns before. `table(titles, rows, row: (row) => row)` takes what the file has.
- In some countries, Excel puts `;` between the values. `signOf` looks at the first line, and takes the sign that is there more often.
- 100,000 rows are no problem for the table: only the rows that you see are drawn.

No file at hand? Write this in Notepad, and save it as `shop.csv`:

```text
Name,City,Price
Tea,Lahore,"1,200.50"
Rice,Karachi,300
```

## Step 2: search

```js file viewer.an
// Excel uses `;` in some countries. Take the sign that is more often in the first line.
fn signOf(text: string): string {
  let first = text.split("\n").get(0) ?? ""
  return if first.split(";").length > first.split(",").length { ";" } else { "," }
}

test "signOf" {
  expect(signOf("name;age\nAli, junior;30") == ";")
  expect(signOf("name,age") == ",")
}

window Main() {
  state name = ""
  state titles: [string] = []
  state rows: [[string]] = []
  state word = ""
  computed found = rows.filter((row) => word.trim() == "" || row.join(" ").lower().contains(word.trim().lower()))

  async fn open() fails {
    let path = await chooseFile("csv", "txt")
    if path == null { return }
    let text = try await file.read(path)
    let all = try csv.read(text, separator: signOf(text))
    if all.length == 0 { fail "This file is empty" }
    titles = all[0]
    rows = all.slice(1)
    name = path
    word = ""
  }

  title(if name == "" { "CSV viewer" } else { name })
  size(720, 480)
  menu("File") {
    button("Open", key: "Ctrl+O", onClick: open)
  }
  if name == "" {
    text("Open a CSV file from Excel, a bank or a shop")
    button("Open", kind: "main", onClick: open)
  } else {
    input(label: "Search", bind: word)
    table(titles, found, row: (row) => row, label: "Rows")
    text("{found.length} of {rows.length} rows")
  }
}
```

`rows` stays as it is. `found` is computed from it. So an empty search field shows everything again, and nothing can get lost.

## Step 3: add up, and save what you found

```js file viewer.an
// Excel uses `;` in some countries. Take the sign that is more often in the first line.
fn signOf(text: string): string {
  let first = text.split("\n").get(0) ?? ""
  return if first.split(";").length > first.split(",").length { ";" } else { "," }
}

test "signOf" {
  expect(signOf("name;age\nAli, junior;30") == ";")
  expect(signOf("name,age") == ",")
}

// The sum of a column, or null when one of its values is no number.
fn sumOf(rows: [[string]], column: int): decimal? {
  var sum: decimal = 0
  for row in rows {
    let text = (row.get(column) ?? "").trim().replace(",", "")
    if text == "" { continue }
    let value = decimal.parse(text) catch null
    if value == null { return null }
    sum += value
  }
  return sum
}

test "sumOf" {
  expect(sumOf([["Tea", "1,200.50"], ["Rice", ""], ["Milk", "99.50"]], 1) == 1300)
  expect(sumOf([["Tea", "many"]], 1) == null)
}

window Main() {
  state name = ""
  state titles: [string] = []
  state rows: [[string]] = []
  state word = ""
  computed found = rows.filter((row) => word.trim() == "" || row.join(" ").lower().contains(word.trim().lower()))
  state column = ""
  computed sum = sumOf(found, titles.indexOf(column) ?? -1)

  async fn open() fails {
    let path = await chooseFile("csv", "txt")
    if path == null { return }
    let text = try await file.read(path)
    let all = try csv.read(text, separator: signOf(text))
    if all.length == 0 { fail "This file is empty" }
    titles = all[0]
    rows = all.slice(1)
    name = path
    word = ""
    column = titles[0]
  }
  async fn save() fails {
    let path = await chooseSaveFile("found.csv")
    if path == null { return }
    try await file.write(path, csv.write([titles, ...found]))
    await message("{found.length} rows are saved")
  }

  title(if name == "" { "CSV viewer" } else { name })
  size(720, 480)
  menu("File") {
    button("Open", key: "Ctrl+O", onClick: open)
    button("Save what is found", key: "Ctrl+S", disabled: rows.length == 0, onClick: save)
  }
  if name == "" {
    text("Open a CSV file from Excel, a bank or a shop")
    button("Open", kind: "main", onClick: open)
  } else {
    input(label: "Search", bind: word)
    table(titles, found, row: (row) => row, label: "Rows")
    text("{found.length} of {rows.length} rows")
    row {
      select(label: "Add up", options: titles, bind: column)
      text(if sum == null { "These are not only numbers" } else { "Sum: {sum.money("")}" })
    }
  }
}
```

- A value in a file is always a text. `decimal.parse` makes a number of it. `1,200.50` has a comma for people, so it is taken away first.
- When one value is no number, `sumOf` gives `null`, and the window says so. **Do not just skip it.** Then the sum would be wrong, and nobody would know.
- The sum is about `found`, the rows on the screen. So you can ask: "How much from Lahore?"

## Common mistakes

| What you see | Why |
|---|---|
| everything is in one column | the file has another sign, such as a tab. Ask for it with `separator: "\t"` |
| Urdu letters are strange | the file is not UTF-8. In Excel, choose "CSV UTF-8" when you save |

## Try it yourself

- Show the smallest and the largest number of the column too.
- Save the rows into a database, and compare two months.

## What you learned

`csv.read`, a table with unknown columns, texts and numbers, and honest sums.

Next: [Rename many files](https://asaan.devatstack.com/tutorials/61-rename-files).
