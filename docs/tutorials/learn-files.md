# Files: keep things when the program ends

When a program ends, its variables are gone. What you write in a file stays.

## Write and read

```js
try await file.write("note.txt", "Buy milk")
let text = try await file.read("note.txt")
print(text)
```

```output
Buy milk
```

Two new words stand here:

- `await`: the disk needs a moment. Wait until it is ready.
- `try`: it can go wrong, for example when the disk is full. See [Errors](learn-errors.md).

`file.write` replaces **everything** that was in the file.

## Add at the end

```js
try await file.write("log.txt", "Start\n")
try await file.append("log.txt", "Second line\n")
try await file.append("log.txt", "Third line\n")
print(try await file.read("log.txt"))
```

```output
Start
Second line
Third line
```

`\n` is the end of the line. You write it yourself.

## When the file is not there

```js
let text = await file.read("nothing.txt") catch err {
  print(err.message)
  return
}
print(text)
```

```output
The file `nothing.txt` was not found
```

Or take a ready text: `await file.read("settings.txt") catch "color=blue"`.

## Line by line

```js
try await file.write("names.txt", "Ali\nSara\n\nZain\n")
let text = try await file.read("names.txt")
for line in text.lines() {
  if line == "" { continue }
  print("Hello {line}")
}
```

```output
Hello Ali
Hello Sara
Hello Zain
```

## Folders

```js
try await file.makeFolder("bills/2026")
try await file.write("bills/2026/one.txt", "100")
try await file.write("bills/2026/two.txt", "250")
print(try await file.list("bills/2026"))
try await file.remove("bills/2026/one.txt")
print(await file.exists("bills/2026/one.txt"))
```

```output
["one.txt", "two.txt"]
false
```

`file.remove` deletes for ever. There is no bin.

## Real example: a report from a table of sales

Excel can save a table as CSV. The program reads it, adds up each product, and writes a report. First the file `sales.csv`:

```text file sales.csv
date,product,count,price
2026-01-02,Tea,3,350
2026-01-02,Sugar,2,145.50
2026-01-03,Tea,1,350
2026-01-03,"Rice, long",4,320
2026-01-04,Sugar,oops,145.50
```

```js
let rows = try csv.read(try await file.read("sales.csv"))

var sums: {string: decimal} = {}
var skipped = 0
for i, row in rows {
  if i == 0 { continue } // the names of the columns
  let count = int(row[2], 0)
  let price = decimal(row[3], 0)
  if count == 0 || price == 0 {
    skipped++
    print("Line {i + 1} is not right: {row.join(" | ")}")
    continue
  }
  sums[row[1]] = (sums[row[1]] ?? 0) + price * decimal(count)
}

var report = "Sales in January\n\n"
for product in sums.keys().sort() {
  report = "{report}{product.padEnd(12)} {(sums[product] ?? 0).format(2).padStart(10)}\n"
}
report = "{report}\nTotal        {sums.values().sum().format(2).padStart(10)}\n"
if skipped > 0 { report = "{report}Lines that were left out: {skipped}\n" }

try await file.write("report.txt", report)
print(try await file.read("report.txt"))
```

```output
Line 6 is not right: 2026-01-04 | Sugar | oops | 145.50
Sales in January

Rice, long     1,280.00
Sugar            291.00
Tea            1,400.00

Total          2,971.00
Lines that were left out: 1
```

`csv.read` knows the rules of CSV, such as the `,` inside `"Rice, long"`. `split(",")` would cut there.

## Common mistakes

| You wrote | Write this |
|---|---|
| `file.read("a.txt")` | `try await file.read("a.txt")` |
| `"C:\data\a.txt"` | `"C:/data/a.txt"` |
| `file.write` to add a line | `file.append` |

## Try it yourself

Write a program that counts how often you started it. It keeps the number in a file. One answer:

```js
let old = int((await file.read("starts.txt") catch "0").trim(), 0)
try await file.write("starts.txt", "{old + 1}")
print("Start number {old + 1}")
```

```output
Start number 1
```

**Next:** [JSON](learn-json.md). More about this: [Files](../guide/files.md)
