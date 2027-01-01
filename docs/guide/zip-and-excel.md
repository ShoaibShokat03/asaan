# ZIP, Excel and Word files

You need no other program for this, and Excel and Word do not have to be on the computer.

## Make data smaller: `compress`

```js
let small = "Hello hello hello ".repeat(100).compress()
print("{small.length} bytes")

let text = try small.expand().toText()
print(text.length)
```

`compress` works on text and on [`bytes`](bytes.md), and gives bytes. They have the format of `.gz` files. `expand` makes them as they were.

A few bytes can become very many. So `expand` stops at 50 MB. When you trust the data and need more, write it: `try data.expand(max: "500 mb")`. A size ends with `kb`, `mb` or `gb`.

## ZIP files

```js check
try await zip.make("photos.zip", ["photos", "notes.txt"])

for name in try await zip.list("photos.zip") { print(name) }

try await zip.open("photos.zip", to: "copy")
let notes = try await zip.read("photos.zip", "notes.txt")
print(try notes.toText())
```

| Write | What it does |
|---|---|
| `zip.make(path, files)` | makes a ZIP file from files and folders. A folder comes with everything in it |
| `zip.list(path)` | the names of all files in it. A file in a folder is `photos/cat.jpg` |
| `zip.open(path, to: folder)` | puts all files in a folder. The folder is made when it is missing |
| `zip.read(path, name)` | one file, as `bytes`. Nothing is written to the disk |

All of them need `try await`. The names in the ZIP file are the paths as you write them, and names in every language work.
`zip.open` writes over a file that has the same name.

### A ZIP file with a password

```js check
let word = env("ZIP_PASSWORD") ?? ""
try await zip.make("bills.zip", ["bills"], password: word)
try await zip.open("bills.zip", to: "copy", password: word)
print((try await zip.read("bills.zip", "bills/may.txt", password: word)).length)
```

- The files are locked with AES-256. 7-Zip, WinRAR and PHP open them. The normal window of Windows cannot open them on many computers.
- The names of the files and their sizes are not hidden. Everybody can see them, also with `zip.list`.
- Take a long password. A short one can be found by trying many, because the ZIP form itself has a weak protection against that.
- An empty password is an error too, so a missing `ZIP_PASSWORD` never makes a file without a lock.
- A wrong password gives an error, and nothing is written. When somebody changed the file, you get an error too.
- Asaan also opens ZIP files with the old lock, ZipCrypto. It never makes them, because that lock is easy to break.

### A ZIP file from a stranger

A ZIP file can be made to do harm. Asaan always looks first:

- No file can come outside the folder of `to`. A ZIP file with a name such as `../../app.exe` or `C:\app.exe` gives an error, and nothing is written.
- `zip.open` takes at most 500 MB and 10,000 files. `zip.read` takes at most 50 MB.
- Links and broken files give an error.

You can change the limits:

```js check
await zip.open("upload.zip", to: "uploads/7", max: "20 mb", maxFiles: 100) catch err {
  print(err.message)
}
```

## Read an Excel file

Make a class with a field for each column. The first row of the sheet must have the names of the columns:

| Name | Unit price | Sold on |
|---|---|---|
| Pen | 2.50 | 20 May 2026 |

```js check
class Product {
  name: string
  unitPrice: decimal
  soldOn: time?
}

let products = try await excel.read<Product>("products.xlsx")
for p in products { print("{p.name}: {p.unitPrice}") }
```

- `unitPrice` finds the column `Unit price`, `unit_price` or `UNITPRICE`. Columns that the class does not have are left out.
- A field can be `string`, `int`, `float`, `decimal`, `bool`, `time` or an [enum](enums.md) without data.
- An empty cell is `""` in a `string`. For other fields write `?` or a normal value, like `count: int = 0`. Empty rows are left out.
- Of a formula you get the last result that Excel saved.

When a value is wrong, the error says where:

```
Row 12 of the sheet `Prices`: `unitPrice` must be a number, but it is `abc`
```

The first sheet is read. For another one, write its name: `excel.read<Product>("shop.xlsx", sheet: "Prices")`.

Without a class, you get all rows as text:

```js check
print(try await excel.sheets("shop.xlsx"))
for row in try await excel.rows("shop.xlsx", sheet: "Prices") { print(row.join(", ")) }
```

## Write an Excel file

```js check
class Order {
  id: int
  customerName: string
  price: decimal
  day: time
}

let orders = [Order(1, "Ali", 12.50, time.now)]
try await excel.write("orders.xlsx", orders)
```

The first row gets the names of the fields in bold, here `Id`, `Customer name`, `Price` and `Day`. Fields that are `private` or `secret` are left out. The file is written new each time.

For more sheets, give each list a name:

```js check
class Order { id: int }
let orders = [Order(1)]
let prices = [["Name", "Price"], ["Pen", "2.50"]]
try await excel.write("shop.xlsx", orders: orders, prices: prices)
```

A list of lists works too. Its first row is bold.

Each column is as wide as its longest text. To choose it yourself, write how many letters each column has. This needs the next version of Asaan, after 0.9.5.

```js check
class Order {
  id: int
  customerName: string
  note: string
}
let orders = [Order(1, "Ali", "Please call first")]
try await excel.write("orders.xlsx", orders, widths: [8, 0, 40])
```

The numbers are for the columns from the left, in every sheet. `0`, and a column without a number, is as wide as its longest text. `excel.toBytes` has `widths` too.

Text always stays text: `=1+1` is not run as a formula. A whole number of more than 15 digits is written as text, because Excel would change its last digits.

## In a website

`excel.toBytes` makes the file without the disk, and `sendBytes` sends it. `excel.from` reads the file of a visitor:

```js website
class Product {
  name: string
  price: decimal
}

api GET "/products.xlsx" () fails allow public {
  let data = try excel.toBytes([Product("Pen", 2.50)])
  sendBytes(data, name: "products.xlsx")
}

api POST "/products" () fails allow public {
  let upload = try request.file("list", only: ".xlsx", maxMb: 5)
  if upload == null { fail PublicError("Choose a file") }
  let products = await excel.from<Product>(upload.bytes, max: "20 mb") catch err {
    fail PublicError(err.message)
  }
  sendText("{products.length} products")
}
```

### Send many files as one ZIP file

`sendZip` makes the ZIP file while it sends it. The download starts at once, and the files can be bigger than the memory:

```js website
api GET "/photos.zip" (files: [string] max 200) fails allow public {
  if files.length == 0 { fail PublicError("Choose a photo first") }
  try sendZip("uploads", files, name: "photos.zip")
}
```

- The address is `/photos.zip?files=cat.jpg&files=dog.jpg`, or a form with check boxes of the name `files`. When only some people may have a file, write `allow user` and take the names from the database.
- The first value is the folder, as in [`sendFile`](uploads.md#show-the-files). Names from a visitor can never leave it, and a hidden file such as `.env` is never sent.
- `try sendZip("bills/may")` sends the whole folder, with the folders in it. Hidden files stay out. Without `name`, the file is called `may.zip`.
- When one of the files is missing, the visitor gets a 404 and nothing else. No files at all, or two names that differ only in big and small letters, give an error in your program.
- Photos, videos and other files that are small already are not made smaller again, so they go out fast.
- When a file changes while it is sent, the connection breaks. So the browser shows that the download failed, and nobody keeps half a file.
- The browser cannot show how much is left, because the size is not known before the end.

`sendZip` has no password. For a locked file, use [`zip.make`](#a-zip-file-with-a-password) and `sendFile`.

### Excel files of visitors

`max` is for the size after it is opened, because an Excel file is a ZIP file. It is 100 MB when you do not write it. More about files of visitors is in [Uploads](uploads.md).

## Word files

Write a letter in Word, with names between `{` and `}`, such as `Dear {name},`. Then fill it in:

```js check
try await word.fill("letter.docx", {"name": "Ali Khan", "total": "Rs 500"}, to: "ali.docx")
print(try await word.read("ali.docx"))
```

- The letter keeps its look. It also works in tables, and above and below each page.
- A name has only letters of English, digits and `_`. When the letter has a name that you give no value for, you get an error, and no file is made.
- `\n` in a value starts a new line.
- `word.read` gives only the text. Each paragraph is a line, and the cells of a table have a tab between them.

## Limits

- Excel files must be `.xlsx`, and Word files `.docx`. Open an old `.xls` or `.doc` in Excel or Word, and save it in the new form.
- Excel and Word files with a password cannot be opened.
- One ZIP, Excel or Word file can be at most 256 MB, and so can each file in it. The whole file is in memory while it is read or made. Only `sendZip` has no such limit.
- Colours, charts, pictures and new formulas in Excel files cannot be written. A file that you read and write again loses them.
- These functions run on the server, in programs and in phone apps, not in the part of a page that runs in the browser.
