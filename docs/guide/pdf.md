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

A PDF can show English and the other letters of Western Europe. Urdu, Arabic and emoji cannot be shown yet. Then `save`, `toBytes` and `sendPdf` fail, and the error names the letter. A PDF can have 2000 pages.
