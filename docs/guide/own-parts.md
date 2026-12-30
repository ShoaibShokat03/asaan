# Your own parts: `view`

A `view` is a part that you make yourself. You write it once, and use it on every page, like `card` or `text`.

**`parts`, the places, `style:` and a few fixed words need the next version of Asaan, after 0.9.2.** Until then, a `view` takes only values.

## A part with other parts inside: `parts`

Write `content: parts`. Then `content()` puts them where you want:

```js website
view Panel(title: string, content: parts) {
  box(border: theme.border, padding: 4, radius: 3) {
    heading(title, level: 2)
    content()
  }
}

page "/" () allow public {
  Panel("Orders") {
    text("Two orders today")
    link("See them", to: "/orders")
  }
  Panel("Messages") { text("Nothing new") }
}
```

```visit
GET /
200 text/html
Orders
Two orders today
See them
Nothing new
```

The parts between `{ }` belong to the page. So they can use the values of the page, also its [`state`](live-screens.md).

## More than one place

Give each place a name. The first one takes what is directly in `{ }`. The others are written with their name:

```js website
view Panel(title: string, content: parts, buttons: parts?) {
  box(border: theme.border, padding: 4, radius: 3) {
    heading(title, level: 2)
    content()
    if buttons != null { row { buttons() } }
  }
}

page "/" () allow public {
  Panel("Orders") {
    text("Two orders today")
    buttons {
      link("Show all", to: "/orders", kind: "button")
    }
  }
  Panel("Messages") { text("Nothing new") }
}
```

```visit
GET /
200 text/html
Two orders today
Show all
Nothing new
```

`buttons: parts?` may be left out. Then it is `null`, so ask first: `if buttons != null { }`.

## Another look: `style` and `class`

Your own part takes `style:` and `class:`, like the ready ones. You write nothing for it in the `view`:

```js website
style quiet { background: "#eef2f7" }

view Price(name: string, rupees: int) {
  row(justify: "between", padding: 3, radius: 2) {
    text(name)
    text("{rupees} rupees", weight: "bold")
  }
}

page "/" () allow public {
  Price("Naan", 40)
  Price("Cake", 900, style: quiet, class: "sweet")
}
```

```visit
GET /
200 text/html
40 rupees
Cake
900 rupees
```

They go to the outer part, here the `row`, and they win over its own look. So the `view` must have one part around everything.

## An input with a few words

Write the words that are allowed, with `|` between them. After `=` is the normal one:

```js website
view Note(message: string, size: "small" | "big" = "small") {
  text(message, fontSize: size == "big" ? 6 : 4)
}

page "/" () allow public {
  Note("Open every day")
  Note("Closed on Friday", size: "big")
}
```

```visit
GET /
200 text/html
Closed on Friday
```

A wrong word does not compile, and the error says the right ones. This is only for a `view`. In other functions, use an [`enum`](enums.md).

## See all your parts: `asaan parts`

```
asaan parts site.an
```

A page opens in your browser. It shows each `view` of your program with values that Asaan makes up, its inputs, and the code to copy. Below them are all [ready parts](design.md). Your own theme and styles are in use, so you see how everything looks together.

- Your website does not run for this: its own pages, jobs and settings are left out, and the database is empty. Nothing in your real database changes.
- Only your computer can open the page.
- A part from another file needs `export`.
- `asaan parts` without a file shows only the ready parts.

**This needs the next version of Asaan, after 0.9.2.**

## Common mistakes

| Wrong | Right |
|---|---|
| `content` in a line of its own | `content()` |
| `view Panel(content: html)` | `view Panel(content: parts)` |
| `Panel("Orders", buttons: button("All"))` | `Panel("Orders") { buttons { button("All") } }` |
| `size: Size.big` for a few fixed words | `size: "big"` |

**Next:** [More about styles](styles.md).
