# PDF files

```js check
let doc = Pdf("Invoice 12")
doc.heading("Invoice 12")
doc.text("For Sara Khan")
doc.text("20 May", size: 14, bold: true, align: "right")
doc.table(["Item", "Price"], [["Pen", "2.50"], ["Book", "10.00"]])
doc.line()
doc.space(10)
doc.newPage()
doc.text("Thank you")
try await doc.save("invoice.pdf")
```

`Pdf` gets the title. The pages are A4, with margins of 20 mm. Long text goes on in the next line, a full page goes on in the next one, and a table repeats its header there. `align` is `"left"`, `"center"` or `"right"`.

`try doc.toBytes()` gives the file as `bytes`. In an `api`, `try sendPdf(doc, name: "invoice.pdf")` sends it to the visitor.

A PDF can have 2000 pages.

## Urdu, Arabic and other languages

Write the text. There is nothing to turn on:

```js check
let doc = Pdf("قیمتیں")
doc.heading("قیمتیں")
doc.text("پاکستان، 23 مارچ 2026 (Lahore)")
doc.table(["چیز", "قیمت"], [["قلم", "2.50"], ["کتاب", "10.00"]])
try await doc.save("prices.pdf")
```

- Text that begins with Urdu, Arabic or Hebrew starts at the right. English words and numbers inside it stay in the right order. With `align` you choose the side yourself.
- A number with `-` in it, such as 042-1234567, turns around inside Urdu text, as it does in browsers. Write it without the `-`.
- In a table, each cell starts at the side of its own language. The first column is at the right when the first header is Urdu or Arabic.
- The letters join, and marks such as zabar and shadda sit in their place. The text can be searched and copied.

English and the languages of Western Europe use a font that every PDF reader has, so these files are small. For other letters Asaan takes a font of the computer that runs the program, such as Arial. Only the letters that you use go into the file.

## Your own font

```js check
let doc = Pdf("My shop")
try await doc.font("fonts/My.ttf", bold: "fonts/My-Bold.ttf")
doc.text("کتاب")
try await doc.save("shop.pdf")
```

`font` is for all text after it. `bold` can be left out: then the bold text is made from the normal font. Letters that your font does not have come from a font of the computer. A Nastaliq font works too.

- The file must be a TrueType font. Its name ends with `.ttf`. Fonts for websites (`.woff`) and most `.otf` fonts do not work.
- Look at the licence of the font. Some fonts do not allow to be put inside a PDF. Then `font` fails.
- A server can have other fonts than your computer. Give your own font when the PDF must look the same everywhere.

## Read a PDF file: `pdf.read`

It gives the text of each page, as a list:

```js
let doc = Pdf("Bill")
doc.heading("Bill 12")
doc.table(["Item", "Price"], [["Green tea", "350"], ["Milk tea", "200"]])
try await doc.save("bill.pdf")

let pages = try await pdf.read("bill.pdf")
print(pages.length)
print(pages[0])
```

```output
1
Bill 12
Item	Price
Green tea	350
Milk tea	200
```

- Each line of the page is a line of text. Between the columns of a table is a tab, so `line.split("\t")` gives the cells.
- Text in columns, as in a newspaper, is read one column after the other. Urdu and Arabic come in the order in which they are read.
- The filled boxes of a form are read too.

For a file of a visitor there is `pdf.from`:

```js check
api POST "/bill" () fails allow public {
  let upload = try request.file("bill", only: ".pdf", maxMb: 5)
  if upload == null { fail PublicError("Choose a file") }
  let pages = await pdf.from(upload.bytes, max: "20 mb") catch err {
    fail PublicError(err.message)
  }
  sendText(pages.join("\n"))
}
```

`max` is for the size of the file. It is 100 MB when you do not write it. A small file that would fill the memory, or keep the server busy, is stopped with an error.

- A scanned paper is only a picture. It has no text, so its page is `""`.
- A file with a password cannot be read.
- Some old files do not say which letters they show. Then you get `�` for these letters.

## Make a PDF file smaller: `pdf.shrink`

**This needs the next version of Asaan, after 0.9.3.**

A scanned paper can have many megabytes, because its pictures have far more dots than anybody sees:

```
try await pdf.shrink("scan.pdf", to: "small.pdf")
```

The pages look the same. The text can still be searched and copied, and links and forms still work.

- A picture gets at most 1600 dots on its longer side, and is saved as a jpg with the quality 70. To choose yourself: `pdf.shrink("scan.pdf", to: "small.pdf", maxSide: 2400, quality: 85)`. For print, take more.
- Drawings and pictures of a screen stay as they are, because a jpg would blur them. Black and white scans in the form of a fax stay too.
- Parts that no page uses are left out.
- When the file cannot get smaller, `small.pdf` is the same as `scan.pdf`.
- A file with a password, or with a signature, gives an error.

## What does not work yet

- Hindi, Bengali, Tamil and other languages of India, and some more, such as Burmese and Khmer. Their letters have rules of their own.
- Emoji have no colours.
- A long Thai text can go to the next line inside a word.

When a letter cannot be shown, `save`, `toBytes` and `sendPdf` fail, and the error names the letter.
