# Text editor and QR reader

Two parts for pages are ready in Asaan. There is nothing to install, and nothing comes from another website.

**This needs the next version of Asaan, after 0.9.4.**

## A text field with buttons for bold and lists

`Editor` stands in a form like a `textarea`. The visitor sees bold text, headings, lists, quotes, code and links while writing:

```js website check
import { Editor } from "asaan/editor"

class Article {
  id: int
  title: string
  body: string
}
table articles of Article { id: auto }

server fn save(title: string max 200, body: string max 50000) fails allow public {
  try await db.insert<Article>(title: title, body: body)
  goTo("/articles")
}

page "/write" () allow public {
  form(save) {
    input(label: "Title", name: "title", required: true)
    Editor(name: "body", label: "Text", required: true)
    button("Save")
  }
}

page "/articles" () fails allow public {
  for article in try await db.all<Article>() {
    h2(article.title)
    raw(markdown.toHtml(article.body))
  }
}

app.start()
```

- The text that you save is [Markdown](markdown.md), such as `Hello **you**`. So no HTML of a visitor comes into your program, and `markdown.toHtml` is safe to show.
- Text from Word, Google Docs or another website keeps its bold words, lists and links. Everything else is left out: colours, pictures and code.
- To change an old text: `Editor(name: "body", label: "Text", value: article.body)`.
- Tables, pictures and lists with boxes in an old text stay as they are. The visitor sees them as Markdown.
- `max 50000` in the server function says how long the text may be.
- Without JavaScript, the visitor gets a normal text field with the same Markdown.

With a `state`, use `LiveEditor`. It tells you about each change:

```js website check
import { LiveEditor } from "asaan/editor"

page "/" () allow public {
  state note = "A **good** day"
  LiveEditor(label: "Note", value: note, onChange: (text) => { note = text })
  text("{note.length} letters")
}

app.start()
```

The names of the buttons are English. For another language, give all eleven in this order, with commas:

```js website check
import { Editor } from "asaan/editor"

page "/" () allow public {
  Editor(name: "body", label: "Text", words: "Fett, Kursiv, Durchgestrichen, Überschrift, Kleine Überschrift, Liste, Nummern, Zitat, Code, Link, Adresse")
}

app.start()
```

## Read a QR code with the camera

`QrReader` shows the picture of the camera, and gives you the text of each code:

```js website check
import { QrReader } from "asaan/qr"

page "/scan" () allow public {
  state code = ""
  QrReader(onRead: (found) => { code = found })
  text("The code: {code}")
}

app.start()
```

- The browser asks the visitor first if the page may use the camera. Phones take the camera on the back.
- The camera works only on `https` addresses and on `localhost`. This is a rule of the browsers.
- Without a camera, or after a "no", the visitor chooses a photo of the code.
- The pictures stay on the device. The page reads them itself, and sends nothing.
- It reads codes of every size, also turned, tilted, partly damaged, or light on dark.
- The same code counts again after 3 seconds. The camera goes off when the visitor leaves the page.
- A code can hold anything. Look at the text before you use it, and never open an address without a question.
- Your own texts: `QrReader(onRead: ..., words: "...", photo: "...", problem: "...")`.

To show a QR code on a page: `qr("https://example.com", label: "Our website")`.
