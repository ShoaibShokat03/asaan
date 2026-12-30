# Design

Your pages can look good without HTML and CSS. You put ready **parts** on the page, and give them colours and spaces in Asaan. Everything works
on phones and big screens, in light and dark mode, on paper, with the keyboard and with a screen reader.

`asaan parts` [shows them all](own-parts.md#see-all-your-parts-asaan-parts) in your browser, with the code to copy. It needs the next version, after 0.9.2.

Do you know CSS already? See [Coming from CSS](from-css.md) for the words side by side.

## A first page

```js website
page "/" () allow public {
  menu("Noor Bakery") {
    link("Prices", to: "/#prices")
    darkMode()
  }
  hero("Fresh bread", text: "Every morning at 6.") {
    link("Call us", to: "tel:03001234567", kind: "main")
  }
  section("Prices", id: "prices") {
    grid(columns: 3) {
      card("Naan") { text("40 rupees") }
      card("Rusk") { text("280 rupees") }
      card("Cake") { text("900 rupees") }
    }
  }
  footer { text("Mall Road, Lahore") }
}
```

```visit
GET /
200 text/html
Fresh bread
Every morning at 6.
40 rupees
Mall Road, Lahore
```

On a phone, the cards are below each other and the menu is behind a button. You did not write anything for that.

A part with `{ }` has other parts inside it. A part without `{ }`, such as `text`, is one thing.

## Places

| Part | What it is |
|---|---|
| `column { }` | things below each other |
| `row { }` | things next to each other. They go to the next line when there is no space |
| `box { }` | a plain box, for a colour or a border |
| `grid(columns: 3) { }` | at most 3 next to each other, fewer on a small screen |
| `section("Prices", text: "...", id: "prices") { }` | a piece of the page with a title. A link goes to it with `/#prices` |
| `card("Tea", image: "/tea.jpg", label: "A cup of tea") { }` | a card. The image is optional |
| `hero("Title", text: "...", image: "...", label: "...") { }` | the big start of a page |
| `menu("My shop") { }` | the menu at the top. On a phone it is behind a button |
| `footer { }` | the end of the page |
| `tabs { tab("One") { } tab("Two") { } }` | tabs. Only `tab` can be directly inside `tabs` |
| `accordion("A question") { }` | opens and closes. `open: true` starts open |
| `dialog("Open", title: "Are you sure?") { }` | a button that opens a small window |
| `form(to: "/order") { }` | a form that sends to your `api` |

## Content

| Part | Good to know |
|---|---|
| `heading("Tea", level: 2)` | the level is 1 to 6. Without it: 1 |
| `text("Hello")` | |
| `link("Order", to: "/order", kind: "main")` | with `main` or `button` it looks like a button |
| `button("Delete", kind: "danger")` | `main`, `plain` or `danger` |
| `image("/tea.jpg", label: "A cup of tea")` | the label is for people who cannot see it. Write `""` when it is only decoration. See [fast pictures](own-files.md#fast-pictures) |
| `video("/film.mp4", label: "How we bake")` | |
| `icon("cart")` | with a wrong name, the compiler tells you the right ones |
| `badge("New", kind: "good")` | `info`, `good`, `warning` or `bad` |
| `alert("Saved", kind: "good")` | the same kinds |
| `avatar("Sara Khan")` | the first letters, or a picture with `image:` |
| `progress(40, label: "Done")` | 40 of 100, or give `max:` |
| `table(["Tea", "Price"], [["Mint", "95"]])` | all cells are text |
| `chart(["May", "June"], [120, 150], label: "Sales")` | bars. `kind: "line"` makes a line |

```js website
page "/" () allow public {
  heading("Our week")
  row {
    badge("Open", kind: "good")
    avatar("Sara Khan")
    icon("cart")
  }
  alert("Closed on Sunday", kind: "warning")
  tabs {
    tab("Prices") { table(["Tea", "Price"], [["Mint", "95"], ["Black", "120"]]) }
    tab("Sales") { chart(["May", "June"], [120, 150], label: "Cups sold") }
  }
  accordion("Do you deliver?") { text("Yes, in the whole city.") }
}
```

```visit
GET /
200 text/html
Our week
Closed on Sunday
Cups sold
Yes, in the whole city.
```

Tabs, menus, dialogs and accordions work without JavaScript.

### Next and previous: `pager`

For a long list, show one page at a time. `pager` makes the buttons:

```js website check
class Item {
  id: int
  name: string
}
table items of Item { }

page "/items" (page: int = 1, word: string = "") allow public {
  let count = try await db.count<Item>((item) => item.name.contains(word))
  for item in try await db.all<Item>((item) => item.name.contains(word), page: page, size: 20) { text(item.name) }
  pager(page: page, size: 20, count: count)
}
```

The buttons keep the other values of the address, such as `word`. With only one page, nothing is shown. When your input has another name than `page`,
write it: `pager(page: part, size: 20, count: count, name: "part")`.

For a whole table with search, filters and pages in one line, see [`dataTable`](data-table.md).

### Small helpers

A menu below a button, a hint, an empty list, two dates and a short message. **They need the next version of Asaan, after 0.9.2.** Until then,
use `dialog`, `alert` and `input(type: "date")`.

```js website
page "/" () allow public {
  heading("Orders")
  dropdown("Options") {
    link("Settings", to: "/settings")
    link("Sign out", to: "/logout")
  }
  tooltip("Shows only today") { icon("info", label: "About this list") }
  empty("No orders yet", text: "They come here by themselves.", icon: "cart") {
    link("Show the menu", to: "/menu")
  }
  form(to: "/rooms") {
    dateRange(label: "Your stay", name: "stay", required: true)
    button("Search")
  }
}

api POST "/rooms" (stayFrom: string, stayTo: string): string allow public {
  let first = stayFrom.toTime()
  let last = stayTo.toTime()
  if first == null || last == null || last < first { return "The last day must come after the first one" }
  return "{stayFrom} to {stayTo}"
}
```

```visit
GET /
200 text/html
Options
Shows only today
No orders yet
They come here by themselves.
```

```visit
POST /rooms stayFrom=2026-05-01&stayTo=2026-05-03
200 application/json
"2026-05-01 to 2026-05-03"
```

- `dropdown` closes with a click beside it, and with the key Escape.
- `tooltip` shows its text when the mouse or the keyboard is on what is inside. Phones have no mouse, so write nothing there that a visitor must know.
- The `{ }` and the `text` of `empty` may be left out.
- `dateRange` with the name `stay` sends `stayFrom` and `stayTo`. `min`, `max`, `from` and `to` are dates such as `"2026-05-01"`. In a live
  screen, `bind:` takes a list with two texts: `state days = ["", ""]`.
- The browser does not check that the last day comes after the first one. Do that in your `api`, as above.

`toast` shows a short message in an event of a [live screen](live-screens.md). It goes away by itself:

```js website
page "/" () allow public {
  button("Copy the address", onClick: () => toast("Copied"))
}
```

```visit
GET /
200 text/html
Copy the address
```

After a form that opens another page, use [`goTo("/", flash: "Saved")`](forms.md#go-to-a-page-with-values-and-say-it-once).

## Inputs

An AI assistant in the browser can help to fill in a form. See [Forms for AI assistants](ai-tools.md#forms-for-ai-assistants).

Every input needs a `label`, and in a normal form also a `name`. The `name` becomes the input of your [`api`](api.md).

```js website
page "/" () allow public {
  heading("Order")
  form(to: "/order") {
    input(label: "Email", name: "email", type: "email", required: true)
    select(label: "Size", name: "size", options: ["Small", "Big"])
    radio(label: "Pay", name: "pay", options: ["Cash", "Card"], value: "Cash")
    checkboxes(label: "Extras", name: "extras", options: ["Gift paper", "Card"])
    textarea(label: "Message", name: "message", rows: 3)
    switch(label: "Send me news", name: "news")
    button("Send")
  }
}

api POST "/order" (email: string, size: string, pay: string, extras: [string] max 5, message: string = "", news: bool = false): string allow public {
  return "{size}, {pay}, {extras.length} extras, news: {news}"
}
```

```visit
POST /order email=ali@example.com&size=Big&pay=Cash&extras=Card&extras=Gift paper&message=&news=on
200 application/json
"Big, Cash, 2 extras, news: true"
```

The inputs are `input`, `textarea`, `select`, `radio`, `checkbox`, `checkboxes` and `switch`. `checkboxes` is a group where the visitor can choose more
than one, and it gives a list. `values: ["Card"]` checks some of them from the start. After a mistake, `values: sentAll("extras")` keeps the choice. The types of `input` are `text`, `email`, `password`, `search`,
`tel`, `url`, `number`, `date` and `time`. See [Forms](forms.md) for the server side. A page can also react while the visitor types: see
[Live screens](live-screens.md).

## Colours and spaces

Every part takes values for its look:

```js website
page "/" () allow public {
  column(gap: 2, padding: 4) {
    text("Big and bold", fontSize: 6, weight: "bold")
    text("Red", color: "#b42318")
    row(justify: "between") {
      text("Left")
      text("Right")
    }
  }
}
```

```visit
GET /
200 text/html
Big and bold
Right
```

| Words | Values |
|---|---|
| `padding`, `paddingX`, `paddingY`, `margin`, `gap`, `radius` | a number. **One step is 4 pixels**: `padding: 4` is 16 pixels |
| `width`, `minWidth`, `maxWidth`, `height`, `minHeight`, `maxHeight` | the same |
| `fontSize` | the same: normal text is 4 |
| `color`, `background`, `border` | a colour such as `"#b42318"`, or one of the theme |
| `shadow` | 0, 1, 2 or 3 |
| `weight` | `"normal"`, `"medium"` or `"bold"` |
| `align`, `justify` | `"start"`, `"center"` or `"end"`. Also `align: "stretch"` and `justify: "between"` |
| `textAlign` | `"start"`, `"center"` or `"end"` |
| `ratio` | the shape of an image: `"1:1"`, `"4:3"`, `"3:2"`, `"16:9"`, `"21:9"`, `"3:4"`, `"2:3"` or `"9:16"` |

`X` means left and right, and `Y` means above and below.

## `style`: a look with a name

Do you write the same values again and again? Give them a name:

```js website
style soft {
  background: "#f3e4d6"
  padding: 6
  radius: 4
  hover { shadow: 2 }
  when width < 600 { padding: 3 }
}

page "/" () allow public {
  box(style: soft) {
    heading("A box for the family")
    text("Every Friday.")
  }
}
```

```visit
GET /
200 text/html
A box for the family
```

- `hover { }` is for when the mouse is on it.
- `when width < 600 { }` is for screens smaller than 600 pixels, such as phones. `>`, `<=` and `>=` work too.
- Write `style: soft`, without quotes. All files of the program can use it, without `import`.
- There is more: the title of a card, `press`, `dark`, a style from another style, and movement. See [More about styles](styles.md).

A wrong word does not compile:

```js
style soft {
  paddin: 4
}
```

```error
Error: A style has no value called `paddin`
  in hello.an, line 2, column 3

    2 |   paddin: 4
      |   ^^^^^^

  Help: Did you mean `padding`?
```

## Classes and attributes that change

```js website check
style open { padding: 2 }
style finished {
  padding: 2
  color: "#1a7f37"
}

page "/" () allow public {
  state done = false

  box(style: done ? finished : open, class: done ? "task is-done" : "task", attributes: {"data-state": done ? "done" : "open"}) {
    checkbox(label: "Done", bind: done)
  }
}
```

- `style:` can choose between two names.
- `class:` gives your own classes, for a CSS file that you add with `stylesheet`. Write several with a space between them.
- `attributes:` sets other HTML attributes: names with `data-` or `aria-` before them, and `title`, `role`, `lang`, `dir`, `tabindex`, `translate`, `hidden`, `inputmode`, `autocomplete`, `enterkeyhint` and `spellcheck`. An empty text leaves the attribute out.
- All three work on every part of the screen. In a [live screen](live-screens.md) they follow the `state`.

## `theme`: your colours in one place

```js website
theme { primary: "#b4451f", background: "#fbf7f2", radius: 3, font: "serif", sale: "#7a1f5c" }

page "/" () allow public {
  heading("Our shop")
  text("Half price today", color: theme.sale)
  text("Only this week", color: theme.muted)
}
```

```visit
GET /
200 text/html
Half price today
```

| Name | For |
|---|---|
| `primary` | links and main buttons |
| `background` | the page |
| `surface` | cards, inputs and tables |
| `text`, `muted` | letters, and quiet letters |
| `danger` | buttons that delete |
| `border` | lines |
| `radius` | round corners, 0 to 8 |
| `font` | `"system"`, `"serif"`, `"rounded"` or `"mono"` |
| any other name | your own colour, here `sale` |

Leave out what you do not want to change. A program has one theme.

**Letters stay readable:** when letters and background are too much alike, the program does not compile. When you give only a `background`, you
get letters that fit.

## Dark mode

Pages follow the phone or computer of the visitor. You write colours for light mode only, and Asaan makes the dark ones from them.

`darkMode()` adds a button to change it. The browser remembers the choice.

## The same menu on every page

For all pages at once, use a [layout](layout.md). For some pages, put it in a [`view`](own-parts.md):

```js website
view TopMenu() {
  menu("My shop") {
    link("Home", to: "/")
    link("About", to: "/about")
  }
}

page "/" () allow public {
  TopMenu()
  heading("Welcome")
}

page "/about" () allow public {
  TopMenu()
  heading("About us")
}
```

```visit
GET /about
200 text/html
My shop
About us
```

## Urdu, Arabic and other languages

```js website
page "/" () allow public {
  language("ur")
  heading("تازہ روٹی")
  text("ہر صبح")
}
```

```visit
GET /
200 text/html
dir="rtl"
تازہ روٹی
```

The whole page goes from right to left, with a font and space between the lines that fit. This is why the words are `start` and `end`, not left
and right.

## Common mistakes

| Wrong | Right |
|---|---|
| `padding: "16px"` | `padding: 4` |
| `color: "red"` | `color: "#ff0000"` |
| `backgroundColor: "#fff"` | `background: "#fff"` |
| `box(style: "soft")` | `box(style: soft)` |
| `card("Tea")` | `card("Tea") { }` |
| `image("/tea.jpg")` | `image("/tea.jpg", label: "A cup of tea")` |

**Next:** make a whole page in the tutorial [A page with your own design](../tutorials/11-design.md).
