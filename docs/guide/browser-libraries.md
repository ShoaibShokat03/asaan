# JavaScript libraries: `use browser library`

Some large things exist only in JavaScript, such as a map or a text editor. One person writes a small Asaan file around it. All others use it like a normal part, and write no JavaScript.

A text editor and a QR reader are [ready in Asaan](text-editor.md).

## The file around it

The library is one `.js` file next to your Asaan file. This small one is `board.js`:

```text file board.js
export function makeBoard(place, words, onPick) {
  for (const word of words) {
    const button = document.createElement("button")
    button.textContent = word
    button.onclick = () => onPick(word)
    place.append(button)
  }
}
```

Now say in an Asaan file which functions you use, and their types:

```js check file board.an
use browser library "./board.js" {
  fn makeBoard(place: Part, words: [string], onPick: fn(string))
}

export view Board(words: [string], onPick: fn(string)) {
  onMount { makeBoard(place, words, onPick) }
  box(height: 60, as: place) { }
}
```

A page only needs the view:

```js website check file shop.an
import { Board } from "./board"

page "/" () allow public {
  state word = ""
  Board(["tea", "bread"], onPick: (chosen) => { word = chosen })
  text("You chose: {word}")
}

app.start()
```

- `Part` is a part of the page that has a name: `box(as: place) { }`. The library gets its element. Leave this box empty, because the library fills it.
- `onMount { }` runs when the page is there. To tell the library about a new value, use `watch words { ... }`.
- Values can be text, numbers, `true` or `false`, lists, maps and objects of your classes. A function for the library, such as `fn(string)`, takes simple values and gives nothing back.
- For a function that takes time, write `async fn`, and call it with `await`.
- Asaan looks at each answer. When the library gives a text where you wrote `int`, the program says so.
- The functions run only in the browser: in events, in `onMount` and in `watch`.

## The rules for the file

- It is a JavaScript module: `export function name(...) { }`. When a function is missing in the file, the program does not compile.
- It is one file. Most libraries have a ready one, often with `esm` in its name. Put it into your folder. An address of another website is not possible, because that file could change at any time.
- A visitor gets it only when a page of the program uses it.
- JavaScript can do everything in the page. So use only libraries that you trust. In a [package](packages.md), it counts as the right to use the internet, and `asaan add` asks before.
- With [`ownJavaScript: false`](without-javascript.md), only packages can have a browser library.
