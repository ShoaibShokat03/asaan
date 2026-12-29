# Beautiful pages without CSS

A page is made of ready parts. They look good without any settings, on phones and big screens, in
light and dark, on paper, with the keyboard and with a screen reader. You write no HTML and no CSS.

```js
page "/" () allow public {
  menu("My shop") {
    link("Prices", to: "/#prices")
    darkMode()
  }
  hero("Fresh bread", text: "Every morning at 6.") {
    link("Order", to: "/order", kind: "main")
  }
  grid(columns: 3) {
    card("Naan") { text("40 rupees") }
    card("Rusk") { text("280 rupees") }
    card("Cake") { text("900 rupees") }
  }
}
```

A bigger example is `samples/14-shop.an`: a whole website in 56 lines. `tests/look/gallery.an` shows
every part.

## Places: they have other parts inside

| Part | What it is |
|---|---|
| `column { }`, `row { }`, `box { }` | below each other, next to each other, a plain box |
| `grid(columns: 3) { }` | up to 3 next to each other, fewer on a small screen |
| `section("Prices", text: "...", id: "prices") { }` | a piece of the page. Links go to it with `/#prices` |
| `card("Tea", image: "/tea.jpg", label: "A cup") { }` | a card |
| `hero("Title", text: "...", image: "...", label: "...") { }` | the big start of a page |
| `menu("My shop") { }` | the menu at the top. On a phone it is behind a button |
| `footer { }` | the end of the page |
| `tabs { tab("One") { } tab("Two") { } }` | tabs |
| `accordion("Question", open: true) { }` | opens and closes |
| `dialog("Open", title: "Sure?") { }` | a button that opens a window |
| `form(to: "/order") { }` | a form. Its `button("Send")` sends it |
| `dropdown("Options") { }` | a menu below a button |
| `tooltip("Only today") { }` | a hint for what is inside |
| `empty("No orders yet", text: "...", icon: "cart") { }` | what a list shows when it has nothing |

## Content

| Part | Notes |
|---|---|
| `heading("Tea", level: 2)`, `text("Hello")` | the level is from 1 to 6 |
| `link("Order", to: "/order", kind: "main")` | `main` and `button` look like a button |
| `button("Delete", kind: "danger")` | `main`, `plain` or `danger` |
| `image("/tea.jpg", label: "A cup of tea")` | the label is for people who cannot see it; `""` if it is only decoration |
| `video("/film.mp4", label: "How we bake")` | |
| `icon("cart")` | write a wrong name and the compiler lists all of them |
| `badge("New", kind: "good")`, `alert("Saved", kind: "good")` | `info`, `good`, `warning` or `bad` |
| `avatar("Sara Khan")` | a picture with `image:`, otherwise the first letters |
| `progress(40, label: "Done")` | of 100, or give `max:` |
| `table(["Tea", "Price"], [["Mint", "95"]])` | numbers go to the other side by themselves |
| `chart(["May", "June"], [120, 150], label: "Sales", kind: "line")` | `bar` or `line` |

## Inputs

Every input needs a `label` and, in a form, a `name`.

```js
page "/order" () allow public {
  heading("Order")
  form(to: "/order") {
    input(label: "Email", name: "email", type: "email", required: true)
    select(label: "Size", name: "size", options: ["Small", "Big"])
    radio(label: "Pay", name: "pay", options: ["Cash", "Card"], value: "Cash")
    checkboxes(label: "Extras", name: "extras", options: ["Milk", "Sugar"])
    textarea(label: "Message", name: "message", rows: 3)
    checkbox(label: "I agree", name: "agree", required: true)
    switch(label: "Send me news", name: "news")
    button("Send")
  }
}
```

`checkboxes` gives a list: `extras: [string]`. `values:` checks some of them from the start.
`dateRange(label: "Your stay", name: "stay")` gives two dates, `stayFrom` and `stayTo`.
The types of `input` are `text`, `email`, `password`, `search`, `tel`, `url`, `number`, `date` and `time`.

## Your own look

Give a part single values, or make a `style` and use it in many places:

```js
theme { primary: "#b4451f", background: "#fbf7f2", radius: 3, font: "serif" }

style soft {
  background: "#f3e4d6"
  padding: 8
  radius: 5
  hover { shadow: 2 }
  when width < 600 { padding: 4 }
}

page "/" () allow public {
  box(style: soft) {
    heading("A box for the family")
    text("Every Friday.", color: theme.muted, fontSize: 5)
  }
  row(gap: 2, justify: "between") {
    text("Left")
    text("Right", weight: "bold")
  }
}
```

- One step is 4 pixels: `padding: 4` is 16 pixels.
- Sizes: `padding`, `paddingX`, `paddingY`, `margin`, `gap`, `radius`, `width`, `minWidth`, `maxWidth`,
  `height`, `minHeight`, `maxHeight`, `fontSize`. Colors: `color`, `background`, `border`. Also `shadow`
  (0 to 3), `weight`, `align`, `justify`, `textAlign` and `ratio`. If a word or value is wrong, the compiler
  tells you the right one.
- Pieces: `title { }` in the style of a card. All of them are in [More about styles](guide/styles.md).
- Moments: `hover`, `press`, `focus`, `disabled`, `first`, `last`, `even` and `dark`, each with `{ }`.
- `style sale from card { }` starts with another style, and `style: [card, sale]` uses several.
- More words: `lineHeight`, `letterSpacing`, `lines`, `underline`, `italic`, `font`, `opacity`, `backgroundTo`, `borderTop`, `radiusTopStart`, `grow`,
  `sticky`, `over`, and sizes such as `"50%"`. Movement: `animate`, `appear`, `time` and `soft`.
- Your own part: `view Panel(title: string, content: parts) { box { heading(title)  content() } }`. See [Your own parts](guide/own-parts.md).
- The theme has `background`, `surface` (cards), `text`, `muted`, `primary`, `danger`, `border`, `radius`,
  `font`, and colors with your own names. Use them as `theme.primary`. All files share the theme and styles.
- Colors are for light mode. The dark ones are made from them.
- Letters that are too hard to read on their background do not compile.

## Dark mode

Pages follow the visitor's device. `darkMode()` adds a switch, and remembers the choice in that browser.

## Urdu, Arabic and other languages

```js
page "/ur" () allow public {
  language("ur")
  heading("تازہ روٹی")
  text("ہر صبح")
}
```

The whole page then goes from right to left, with a font and line height that fit.

To use one page for more languages, put the words in a list and write `t` before the text:

```js
translate "ur" {
  "Welcome" => "خوش آمدید"
  "Sign in" => "داخل ہوں"
}

view Start() {
  heading(t"Welcome")
  button(t"Sign in", onClick: () => goTo("/login"))
}
page "/" () allow public { Start() }
page "/ur" () allow public {
  language("ur")
  Start()
}
```

`t"..."` looks at the `language` of the page. A text that has no translation is shown as you wrote it.
