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

## In the language of another person

**This needs the next version of Asaan, after 0.9.4.**

`t"Welcome"` is in the language of the person who opens the page. An email goes to somebody else, and a [job](jobs.md) has no visitor at all. `inLanguage` takes the id of a user, and gives the text in the language of that user:

```js website check
class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User { id: auto }

translate "ur" { "Come soon" => "جلد آئیں" }

page "/login" () allow public { }
page "/" () allow user { text(t"Come soon") }

job remind(id: int) {
  let person = try await db.one<User>(id)
  if person == null { return }
  try await email.send(to: person.email, subject: await inLanguage(id, t"Come soon"), text: "...")
}
```

- With a code in place of the id, you say which language: `inLanguage("ur", t"Come soon")`. This needs no `await`.
- Asaan remembers the language of each user who is signed in. For others, the text is as it is in your code.
- Write the `t"..."` inside `inLanguage(...)`. A text that was made before cannot change its language.
- [`notify`](notify.md#in-the-language-of-each-user) does this by itself.

## Good to know

- `asaan check site.an` tells you which texts have no translation yet.
- Only texts with `t` are changed. Names and notes from the database stay as they are.
- For a page in only one language, `language("ur")` is enough. See [Design](design.md#urdu-arabic-and-other-languages).
- Let somebody who speaks the language read it before you put it online.
