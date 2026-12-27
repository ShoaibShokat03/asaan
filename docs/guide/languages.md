# A website in more than one language

Write the texts in your own language, and mark them with `t`. Then give the other words in a `translate`:

```js website check
translate "ur" {
  "Welcome" => "خوش آمدید"
  "Our bread" => "ہماری روٹی"
}

page "/" () allow public {
  heading(t"Welcome")
  text(t"Our bread")
}
```

- `t"Welcome"` looks for the text in the language of the page: the one that the visitor chose with `setLanguage`, else the one of `language("ur")` in the page, else what the browser asks for. When it is not there, the
  visitor sees `Welcome`.
- You can have a `translate` for each language.
- Urdu and Arabic go from right to left. Asaan does this by itself.

## Let the visitor choose

`setLanguage("ur")` remembers the language for this visitor:

```js website check
translate "ur" { "Welcome" => "خوش آمدید" }

page "/" () allow public {
  heading(t"Welcome")
  raw(html"<form method='post' action='/urdu'><button>اردو</button></form>")
}

api POST "/urdu" () allow public {
  setLanguage("ur")
  goTo("/")
}
```

## Good to know

- `asaan check site.an` tells you which texts have no translation yet.
- Only texts with `t` are changed. Names and notes from the database stay as they are.
- For a page in only one language, `language("ur")` is enough. See [Design](design.md#urdu-arabic-and-other-languages).
- Let somebody who speaks the language read it before you put it online.
