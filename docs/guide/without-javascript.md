# Websites without JavaScript of your own

**This needs the next version of Asaan, after 0.9.3.**

You write only Asaan. Where the browser needs JavaScript, Asaan makes it. Own JavaScript with [`script(js"...")`](own-files.md#css-and-javascript-in-your-code) stays possible, but you do not need it.

## Find what is left

```text
asaan check shop.an --web
```

It shows each place with own JavaScript, and the Asaan word for it, when there is one:

```text
Warning: This is JavaScript of your own
  in shop.an, line 4, column 3

    4 |   script(js"alert('Hello')")
      |   ^^^^^^

  Help: In Asaan: toast("Saved")
```

## Allow none: `ownJavaScript: false`

A team can be sure that nobody adds some:

```js website check
page "/" () allow public {
  state count = 0
  button("Clicks: {count}", onClick: () => { count += 1 })
}

app.start(ownJavaScript: false)
```

Now `script(...)` in this program is an error, and so is `<script>` in `html"..."`.

## What works when the browser has no JavaScript

Some visitors turn JavaScript off, or it does not load on a slow line.

| Works | Does not work |
|---|---|
| Reading, links and pictures | A `state` that changes, and all events |
| Forms with a `server fn`: all rules are checked, the messages are shown, and what was typed stays | Checks on the server while somebody types |
| `menu`, `tabs`, `accordion`, `dialog` and `dropdown` | `live`, `timer`, dragging |
| Uploads and logins with a form | Pages that work without internet |

So for the most important things, such as an order, use a form with a `server fn`.
