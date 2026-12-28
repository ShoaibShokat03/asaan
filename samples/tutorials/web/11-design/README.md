# 11. A page with your own design

You make a page for a bakery that looks good on a phone and on a big screen, in light and in dark mode. You write no HTML and no CSS. You learn the ready parts,
`theme` and `style`.

## Step 1: the start of the page

Make a new folder, and in it a file `bakery.an`:

```js website file bakery.an
page "/" () allow public {
  title("Noor Bakery")
  hero("Fresh bread, every morning", text: "We bake at 5 o'clock, so your breakfast is still warm.") {
    link("Call us", to: "tel:03001234567", kind: "main")
  }
}
```

Run `asaan run bakery.an`, and open http://localhost:8080:

```visit
GET /
200 text/html
<title>Noor Bakery</title>
Fresh bread, every morning
We bake at 5
Call us
```

- `hero` is the big start of a page: a title, some text, and links or buttons inside `{ }`.
- `kind: "main"` makes the link look like the most important button.

## Step 2: three cards

```js website file bakery.an
page "/" () allow public {
  title("Noor Bakery")
  hero("Fresh bread, every morning", text: "We bake at 5 o'clock, so your breakfast is still warm.") {
    link("Call us", to: "tel:03001234567", kind: "main")
  }
  grid(columns: 3) {
    card("Baked at 5") {
      icon("clock")
      text("Never from yesterday.")
    }
    card("Only real flour") {
      icon("leaf")
      text("Flour, water, salt and time.")
    }
    card("At your door") {
      icon("truck")
      text("Free from 1,000 rupees.")
    }
  }
}
```

```visit
GET /
200 text/html
Baked at 5
Only real flour
At your door
```

Make the window of the browser small, as a phone. The cards go below each other.

`grid(columns: 3)` puts at most three things next to each other.

## Step 3: your colours

Put a `theme` at the top of the file, above `page`. The rest stays the same:

```js website file bakery.an
theme { primary: "#b4451f", background: "#fbf7f2", radius: 3 }

page "/" () allow public {
  title("Noor Bakery")
  hero("Fresh bread, every morning", text: "We bake at 5 o'clock, so your breakfast is still warm.") {
    link("Call us", to: "tel:03001234567", kind: "main")
  }
  grid(columns: 3) {
    card("Baked at 5") {
      icon("clock", color: theme.primary)
      text("Never from yesterday.", color: theme.muted)
    }
    card("Only real flour") {
      icon("leaf", color: theme.primary)
      text("Flour, water, salt and time.", color: theme.muted)
    }
    card("At your door") {
      icon("truck", color: theme.primary)
      text("Free from 1,000 rupees.", color: theme.muted)
    }
  }
}
```

```visit
GET /
200 text/html
Fresh bread, every morning
```

- `primary` is the colour of buttons and links. `background` is the colour behind the page.
- `radius: 3` makes the corners round. One step is 4 pixels, so this is 12 pixels.
- `theme.primary` uses the same colour in another place. `theme.muted` is a quiet colour for text that is less important. It is there without you
  choosing it.

Change `primary` to `"#0f766e"`, and run it again. The whole page has the new colour.

Is your computer in dark mode? Then the page is dark too. Asaan made the dark colours from yours.

## Step 4: a box with its own look

A `style` is a look with a name. Try one alone first:

```js website file bakery.an
theme { primary: "#b4451f", background: "#fbf7f2", radius: 3 }

style soft {
  background: "#f3e4d6"
  padding: 8
  radius: 5
  hover { shadow: 2 }
  when width < 600 { padding: 5 }
}

page "/" () allow public {
  box(style: soft) {
    heading("A box for the whole family", level: 2)
    text("Ten naan, one bread and a bag of rusk, every Friday.")
    link("Order the box", to: "tel:03001234567", kind: "main")
  }
}
```

```visit
GET /
200 text/html
A box for the whole family
```

- `padding` is the space inside the box.
- `hover { }` is the look when the mouse is on it. Here it gets a shadow.
- `when width < 600 { }` is for small screens. On a phone, less space is better.
- Write `style: soft`, without quotes.

Write `paddin: 8` one time, and run it. Asaan says which line is wrong, and which word you mean.

## Step 5: the whole page

Now everything together, with a menu, a table of prices, questions and a footer:

```js website file bakery.an
theme { primary: "#b4451f", background: "#fbf7f2", radius: 3 }

style soft {
  background: "#f3e4d6"
  padding: 8
  radius: 5
  hover { shadow: 2 }
  when width < 600 { padding: 5 }
}

page "/" () allow public {
  title("Noor Bakery")

  menu("Noor Bakery") {
    link("Our bread", to: "/#bread")
    link("Questions", to: "/#questions")
    link("Call us", to: "tel:03001234567", kind: "main")
    darkMode()
  }

  hero("Fresh bread, every morning", text: "We bake at 5 o'clock, so your breakfast is still warm.") {
    link("Call us", to: "tel:03001234567", kind: "main")
    link("See our bread", to: "/#bread", kind: "button")
  }

  grid(columns: 3) {
    card("Baked at 5") {
      icon("clock", color: theme.primary)
      text("Never from yesterday.", color: theme.muted)
    }
    card("Only real flour") {
      icon("leaf", color: theme.primary)
      text("Flour, water, salt and time.", color: theme.muted)
    }
    card("At your door") {
      icon("truck", color: theme.primary)
      text("Free from 1,000 rupees.", color: theme.muted)
    }
  }

  section("Our bread", text: "All prices are in rupees.", id: "bread") {
    table(["Bread", "Weight", "Price"], [["Naan", "120 g", "40"], ["Sourdough", "700 g", "650"], ["Milk rusk", "300 g", "280"]])
  }

  box(style: soft) {
    heading("A box for the whole family", level: 2)
    text("Ten naan, one bread and a bag of rusk, every Friday.")
    link("Order the box", to: "tel:03001234567", kind: "main")
  }

  section("Questions", id: "questions") {
    accordion("When do you bring the bread?") { text("Between 6 and 8 in the morning, every day but Sunday.") }
    accordion("How do I pay?") { text("In cash at the door.") }
  }

  footer {
    text("Noor Bakery, Lahore")
    link("0300 1234567", to: "tel:03001234567")
  }
}
```

```visit
GET /
200 text/html
Our bread
<td>Naan</td>
When do you bring the bread?
Noor Bakery, Lahore
```

Try these things:

- Make the window small. The menu goes behind a button.
- Press the moon in the menu. The page becomes dark, and the browser remembers it.
- Press **Our bread**. The page goes down to the section with `id: "bread"`.
- Print the page, or look at the print preview. The buttons are gone, and the answers are open.

## What you know now

| Word | It means |
|---|---|
| `hero`, `section`, `card`, `footer` | pieces of a page |
| `grid(columns: 3)` | at most 3 next to each other |
| `theme` | your colours, for the whole program |
| `style` | a look with a name |
| `darkMode()` | the button for light and dark |

## Try it yourself

- Put a picture at the top. Make a folder `public` next to `bakery.an`, put `bread.jpg` in it, and give `hero` the inputs `image: "/bread.jpg"` and
  `label: "Fresh bread on a table"`.
- Add a `badge("New", kind: "good")` in one card.
- Make a page in Urdu: write `language("ur")` as the first line of the page.

All parts and all words are in the guide: [Design](https://asaan.devatstack.com/guide/design). If you know CSS, see [Coming from CSS](https://asaan.devatstack.com/guide/from-css).

**Next:** [A chat](https://asaan.devatstack.com/tutorials/12-chat)
