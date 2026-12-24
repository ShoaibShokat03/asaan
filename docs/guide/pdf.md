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

## What does not work yet

- Hindi, Bengali, Tamil and other languages of India, and some more, such as Burmese and Khmer. Their letters have rules of their own.
- Emoji have no colours.
- A long Thai text can go to the next line inside a word.

When a letter cannot be shown, `save`, `toBytes` and `sendPdf` fail, and the error names the letter.
