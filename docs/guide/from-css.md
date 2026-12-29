# Coming from CSS

CSS describes how a page looks. In Asaan there are two ways, and you can use both in one page:

1. **Asaan words**: ready parts such as `card` and `grid`, with `theme` and `style`. Wrong words do not compile, and phones and dark mode work by
   themselves. All of them are in [Design](design.md).
2. **Your own CSS**, with `css"..."` or a file. This page ends with that.

In this page, CSS is on top and Asaan is below it. Without any of it, a page already has a clean look.

## The words side by side

| CSS | Asaan |
|---|---|
| `padding: 16px` | `padding: 4`. One step is 4 pixels |
| `padding: 8px 16px` | `paddingY: 2, paddingX: 4` |
| `margin: 8px` | `margin: 2`. Most of the time you only need `gap` |
| `font-size: 24px` | `fontSize: 6` |
| `font-weight: bold` | `weight: "bold"` |
| `text-align: center` | `textAlign: "center"` |
| `color: #b42318` | `color: "#b42318"` |
| `background: #eef` | `background: "#eef"` |
| `border: 1px solid #ccc` | `border: "#ccc"` |
| `border-radius: 8px` | `radius: 2` |
| `box-shadow: 0 2px 8px ...` | `shadow: 2`, from 0 to 3 |
| `max-width: 400px` | `maxWidth: 100` |
| `aspect-ratio: 16 / 9` | `ratio: "16:9"` |
| `display: flex` | `row { }` or `column { }` |
| `display: grid` | `grid(columns: 3) { }` |
| `:hover { }` | `hover { }` in a `style` |
| `:active`, `:focus-visible`, `:disabled` | [`press { }`, `focus { }`, `disabled { }`](styles.md#when-something-happens) |
| `:first-child`, `:last-child`, `:nth-child(even)` | `first { }`, `last { }`, `even { }` |
| `.card h3 { }` | [`title { }`](styles.md#the-pieces-of-a-ready-part) in the `style` of a card |
| `line-height: 1.5`, `opacity: .5` | `lineHeight: 1.5`, `opacity: 50` |
| `linear-gradient(#24e, #73e)` | `background: "#2244ee", backgroundTo: "#7733ee"` |
| `position: absolute; top: 0; right: 0` | `over: "topEnd"` |
| `position: sticky; top: 0` | `sticky: true` |
| `animation`, `@keyframes`, `transition` | [`animate`, `appear`, `soft`](styles.md#movement) |
| `@media (max-width: 599px) { }` | `when width < 600 { }` in a `style` |
| `.card { }` and `class="card"` | `style card { }` and `style: card` |
| `:root { --main: ... }` and `var(--main)` | `theme { main: "..." }` and `theme.main` |

## Colours

```css
p { color: #b42318; }
.box { background: #eef4ff; }
```

```js website
page "/" () allow public {
  text("Only today", color: "#b42318")
  box(background: "#eef4ff", padding: 4) { text("Free tea") }
}
```

```visit
GET /
200 text/html
Only today
Free tea
```

Colours are written as `"#b42318"` or `"#eef"`. Names such as `red` do not work. When letters and background are too much alike, the program does
not compile.

## Colours in one place

```css
:root { --main: #2456e6; --sale: #7a1f5c; }
.sale { color: var(--sale); }
```

```js website
theme { primary: "#2456e6", sale: "#7a1f5c" }

page "/" () allow public {
  text("Half price", color: theme.sale)
  link("See all", to: "/", kind: "main")
}
```

```visit
GET /
200 text/html
Half price
See all
```

`primary` is the colour of links and main buttons. The other names are in [Design](design.md#theme-your-colours-in-one-place).

## Spaces

```css
.list { display: flex; flex-direction: column; gap: 12px; padding: 16px; }
```

```js website
page "/" () allow public {
  column(gap: 3, padding: 4) {
    text("One")
    text("Two")
  }
}
```

```visit
GET /
200 text/html
One
Two
```

## Fonts

```css
body { font-family: Georgia, serif; }
.big { font-size: 32px; font-weight: bold; }
```

```js website
theme { font: "serif" }

page "/" () allow public {
  text("Welcome", fontSize: 8, weight: "bold")
}
```

```visit
GET /
200 text/html
Welcome
```

The fonts are `"system"`, `"serif"`, `"rounded"` and `"mono"`. They are on the computer or phone already, so nothing must be loaded. For another font,
put its file in `public` and write `font: "/brand.woff2"`. This needs the next version of Asaan, after 0.9.2. Until then, use `@font-face` in [your own CSS](#your-own-css).

## Borders, corners and shadows

```css
.card { border: 1px solid #d5d9e0; border-radius: 12px; box-shadow: 0 1px 3px #0002; padding: 16px; }
```

```js website
style simple {
  border: "#d5d9e0"
  radius: 3
  shadow: 1
  padding: 4
}

page "/" () allow public {
  box(style: simple) { text("In a box") }
}
```

```visit
GET /
200 text/html
s-simple
In a box
```

For a normal card, `card("Tea") { }` already has all this.

## Flex

```css
.top { display: flex; justify-content: space-between; align-items: center; }
```

```js website
page "/" () allow public {
  row(justify: "between", align: "center") {
    heading("Orders")
    link("New order", to: "/new", kind: "button")
  }
}
```

```visit
GET /
200 text/html
Orders
New order
```

`row` goes to the next line when there is no space, as `flex-wrap: wrap` does.

## Grid

```css
.shop { display: grid; grid-template-columns: repeat(3, 1fr); gap: 16px; }
@media (max-width: 600px) { .shop { grid-template-columns: 1fr; } }
```

```js website
page "/" () allow public {
  grid(columns: 3) {
    for name in ["Naan", "Rusk", "Cake"] {
      card(name) { text("Fresh today") }
    }
  }
}
```

```visit
GET /
200 text/html
Naan
Rusk
Cake
```

There are at most 3 columns. On a smaller screen there are fewer, by themselves.

## Hover and phones

```css
.offer { padding: 32px; }
.offer:hover { box-shadow: 0 8px 20px #0003; }
@media (max-width: 599px) { .offer { padding: 12px; } }
```

```js website
style offer {
  padding: 8
  background: "#f3e4d6"
  hover { shadow: 2 }
  when width < 600 { padding: 3 }
}

page "/" () allow public {
  box(style: offer) { text("Ten naan for the price of eight") }
}
```

```visit
GET /
200 text/html
s-offer
Ten naan for the price of eight
```

## Dark mode

```css
@media (prefers-color-scheme: dark) { body { background: #111; color: #eee; } }
```

You write nothing. Pages follow the visitor, and the dark colours are made from your light ones. For a button that changes it:

```js website
page "/" () allow public {
  row(justify: "between") {
    heading("My shop")
    darkMode()
  }
}
```

```visit
GET /
200 text/html
My shop
```

## Your own CSS

Use it for things that Asaan has no word for, such as an animation of your own, or when you already have the CSS. `stylesheet(css"...")` puts it on the page. Paste it
as it is: `{ }` and `\` are normal here.

```js website
page "/" () allow public {
  heading("Our shop")
  raw(html"<p class='note'>Open every day</p>")
  stylesheet(css"""
    .note { border-inline-start: 4px solid seagreen; padding: 8px; animation: come 1s; }
    @keyframes come { from { opacity: 0 } }
    """)
}
```

```visit
GET /
200 text/html
Our shop
<p class='note'>Open every day</p>
```

Your class names go on your own [HTML](html.md), in `raw(html"...")`.

**Asaan makes:** a CSS file. The browser keeps it, and only pages that use it load it. Your rules are stronger than the normal look.

### A value in CSS

Write **two** brackets: `{{color}}`. It must be a number, a size or a colour, after the `:`. Anything else is left out, so a visitor cannot put
CSS on your page.

```js website
page "/" (color: string = "tomato", width: int = 200) allow public {
  heading("Our shop")
  raw(html"<div class='line'></div>")
  stylesheet(css"""
    .line { background: {{color}}; width: {{width}}px; height: 8px }
    """)
}
```

```visit
GET /?color=teal&width=300
200 text/html
<div class='line'></div>
```

### A `.css` file

```html
<link rel="stylesheet" href="/site.css">
```

Make a folder `public` next to your program, and put `site.css` in it. Then write `stylesheet("/site.css")` in the page. To use it on every page,
write it once in a [`layout`](#the-same-css-on-every-page).

### The same CSS on every page

A `layout` goes around all pages:

```js website
layout (content: html) {
  stylesheet(css"""
    footer { margin-top: 32px; color: gray }
    """)
  raw(html"{content}<footer>Made in Lahore</footer>")
}

page "/" () allow public { heading("Our shop") }
page "/about" () allow public { heading("About us") }
```

```visit
GET /about
200 text/html
About us
<footer>Made in Lahore</footer>
```

### CSS from another website

HTML with `<style>` and `style="..."` can be pasted in `html"""..."""`, and works. Asaan moves the CSS to a file. A value cannot stand inside `<style>`. Use
`css"..."` for that.

## What is different

| CSS | Asaan |
|---|---|
| a CSS file or font from another website | blocked, for safety. Save the file in `public` |
| `!important` | not needed. Your own CSS is stronger than the normal look |
| `left` and `right` | the Asaan words are `start` and `end`, so Urdu and Arabic work too |
| your own `@keyframes`, `position`, `z-index`, `:nth-child(3)` | only in your own CSS. For the usual ones there are [words](styles.md) |
| Sass, Tailwind | Asaan does not run them. The CSS file that they make can go in `public` |
