# More about styles

[Design](design.md#style-a-look-with-a-name) shows a first `style`. This page has the rest. **It needs the next version of Asaan, after 0.9.2.** Until
then, use `hover { }`, `when width < 600 { }` and [your own CSS](from-css.md#your-own-css).

## The pieces of a ready part

A `card` has a title and an image. A style can reach them by their name:

```js website
style product {
  radius: 5
  title {
    fontSize: 5
    hover { underline: true }
  }
  image { ratio: "1:1" }
}

page "/" () allow public {
  card("Mint tea", image: "/mint.jpg", label: "A cup of mint tea", style: product) { text("95 rupees") }
}
```

```visit
GET /
200 text/html
Mint tea
95 rupees
```

| Part | Its pieces |
|---|---|
| `card` | `title`, `image` |
| `section` | `title`, `text` |
| `hero` | `title`, `text`, `image`, `buttons` |
| `menu` | `name`, `links` |
| `tabs` | `title`, `openTitle`, `content` |
| `accordion` | `title`, `content` |
| `dialog` | `box`, `title`, `content` |
| `dropdown` | `button`, `box` |
| `tooltip` | `box` |
| `empty` | `title`, `text`, `icon` |
| `input`, `textarea`, `select`, `dateRange` | `label`, `field` |
| `radio`, `checkboxes` | `label`, `choices` |
| `checkbox`, `switch`, `progress`, `chart` | `label` |
| `alert` | `icon`, `text` |
| `table` | `label`, `head`, `rows`, `cells` |
| [`dataTable`](data-table.md) | `tools`, `head`, `rows`, `cells` |
| `pager` | `buttons`, `text` |

## When something happens

```js website
style line {
  padding: 3
  hover { background: "#eef2f7" }
  press { opacity: 80 }
  first { borderTop: theme.border }
  even { background: "#f7f7f9" }
  dark { background: "#101820" }
}

page "/" () allow public {
  for name in ["Naan", "Rusk", "Cake"] { box(style: line) { text(name) } }
}
```

```visit
GET /
200 text/html
Naan
```

| Word | When |
|---|---|
| `hover { }` | the mouse is on it |
| `press { }` | it is pressed |
| `focus { }` | the keyboard is in it, or in something inside it |
| `disabled { }` | it is switched off with `disabled: true` |
| `first { }`, `last { }`, `even { }` | it is the first one, the last one, or every second one of its place |
| `dark { }` | the page is dark. These colours are used exactly as you write them |
| `when width < 600 { }` | the screen is small |

## A style from another style

`from` takes everything, and changes a part of it. A list puts several styles together, and the later one wins:

```js website
style plain {
  padding: 4
  radius: 3
}
style sale from plain {
  background: "#8a1c1c"
}
style wide { width: "100%" }

page "/" () allow public {
  box(style: plain) { text("Tea") }
  box(style: sale) { text("Half price") }
  box(style: [plain, wide]) { text("All day") }
}
```

```visit
GET /
200 text/html
Half price
All day
```

## More words

| Words | Values |
|---|---|
| `lineHeight` | `1.5` is one and a half times the letters |
| `letterSpacing` | hundredths of a letter: `5`, or `-2`. Letters that are joined, as in Urdu, keep their place |
| `lines` | `2` shows at most two lines, and then `…` |
| `underline`, `italic` | `true` or `false` |
| `font` | `"serif"`, `"mono"`, or a file in your folder `public`: `"/brand.woff2"`. Also in the `theme` |
| `opacity` | 0 to 100. 100 is normal |
| `backgroundTo` | the second colour, for a background that goes from one to the other |
| `borderTop`, `borderBottom`, `borderStart`, `borderEnd` | a line on one side: a colour |
| `radiusTopStart`, `radiusTopEnd`, `radiusBottomStart`, `radiusBottomEnd` | one round corner |
| `width: "50%"` | a part of the space, for `width`, `height` and their `min` and `max` |
| `grow` | `true` takes the space that is left in a `row` |
| `sticky` | `true` stays at the top while the page moves |
| `over` | puts it on top of the part around it: `"topStart"`, `"topEnd"`, `"bottomStart"`, `"bottomEnd"`, `"center"` or `"all"` |

They work in a `style` and directly on a part:

```js website
page "/" () allow public {
  box(background: "#2456e6", backgroundTo: "#7b3fe4", padding: 6, radius: 4) {
    badge("New", kind: "good", over: "topEnd")
    heading("Summer tea", lineHeight: 1.1)
    text("Cold, sweet and with a lot of mint from our own garden.", lines: 1)
  }
}
```

```visit
GET /
200 text/html
Summer tea
```

## Movement

```js website
page "/" () allow public {
  state open = false

  button("Show the address", onClick: () => open = !open)
  if open {
    box(animate: "up") { text("Mall Road, Lahore") }
  }
  box(appear: "fade") { text("Open every day") }
}
```

```visit
GET /
200 text/html
Show the address
```

| Word | What it does |
|---|---|
| `animate` | moves when it comes: `"fade"`, `"up"`, `"down"`, `"start"`, `"end"`, `"grow"` or `"shake"` |
| `appear` | the same, without `"shake"`, when the visitor scrolls to it. In a browser that cannot do it, the part is simply there |
| `time` | how long, in milliseconds: `time: 300` |
| `soft` | `true` changes colours and sizes slowly, for example at `hover` |

In a [live screen](live-screens.md), a part with `animate` also moves when it goes. In a list with `by`, the other rows slide to their new place.

People who switched off movement on their phone or computer see none. You do nothing for that.

## Common mistakes

| Wrong | Right |
|---|---|
| `opacity: 0.5` | `opacity: 50` |
| `over: "right"` | `over: "topEnd"` |
| `letterSpacing: "2px"` | `letterSpacing: 5` |
| `style: "sale"` | `style: sale` |
| `:nth-child(even)` | `even { }` |

**Next:** [Your own parts](own-parts.md).
