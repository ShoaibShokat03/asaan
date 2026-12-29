# 44. A website in two languages

Half of your visitors read English, the other half Urdu. You make one website for both, with a button to change. Urdu goes from right to left, and Asaan turns the page around by itself.

You need to know [websites with a database](https://asaan.devatstack.com/tutorials/5-notes-website).

## Step 1: the words of the page

```js website file tea.an
class Dish {
  id: int
  name: string
  price: int
}

table dishes of Dish { id: auto }

translate "ur" {
  "Tea House" => "چائے گھر"
  "Our dishes" => "ہمارے کھانے"
  "Open every day" => "ہر روز کھلا ہے"
}

async fn first() fails {
  if try await db.exists<Dish>((dish) => dish.id > 0) { return }
  try await db.insert<Dish>(name: "Rice with chicken", price: 450)
  try await db.insert<Dish>(name: "Lentils", price: 200)
}
try await first()

layout (content: html) {
  row {
    link(t"Tea House", to: "/")
    form(to: "/language/en") { button("English", kind: "plain") }
    form(to: "/language/ur") { button("اردو", kind: "plain") }
  }
  raw(content)
}

api POST "/language/{code}" (code: string) allow public {
  if code == "ur" || code == "en" { setLanguage(code) }
  goTo("/")
}

page "/" () allow public {
  let dishes = try await db.all<Dish>()
  heading(t"Our dishes")
  text(t"Open every day")
  for dish in dishes { text("{dish.name}: {dish.price} Rs") }
}
```

```visit
GET /
200 text/html
Our dishes
lang="en"

POST /language/ur
303 /

GET /
200 text/html
ہمارے کھانے
dir="rtl"
```

- `t"Our dishes"` means: this text has translations. `translate "ur"` is the list of them.
- `setLanguage` remembers the choice for this visitor. Before a choice, the language of the browser counts.
- A text without a translation stays English. `asaan check tea.an` names all that are missing.
- The names of the languages are always in their own language: "اردو", and not "Urdu". Else those who need the button cannot read it.

## Step 2: the words in the database

The names of the dishes are still English. They are data, and `t` does not know them. So each dish has two names:

```js website file tea.an
class Dish {
  id: int
  name: string
  nameUrdu: string
  price: int
}

table dishes of Dish { id: auto }

translate "ur" {
  "en" => "ur" // so t"en" tells which language it is now
  "Tea House" => "چائے گھر"
  "Our dishes" => "ہمارے کھانے"
  "Open every day" => "ہر روز کھلا ہے"
}

async fn first() fails {
  if try await db.exists<Dish>((dish) => dish.id > 0) { return }
  try await db.insert<Dish>(name: "Rice with chicken", nameUrdu: "چکن بریانی", price: 450)
  try await db.insert<Dish>(name: "Lentils", nameUrdu: "دال", price: 200)
}
try await first()

layout (content: html) {
  row {
    link(t"Tea House", to: "/")
    form(to: "/language/en") { button("English", kind: "plain") }
    form(to: "/language/ur") { button("اردو", kind: "plain") }
  }
  raw(content)
}

api POST "/language/{code}" (code: string) allow public {
  if code == "ur" || code == "en" { setLanguage(code) }
  goTo("/")
}

page "/" () allow public {
  let dishes = try await db.all<Dish>()
  heading(t"Our dishes")
  text(t"Open every day")
  for dish in dishes { text("{if t"en" == "ur" { dish.nameUrdu } else { dish.name }}: {dish.price} Rs") }
}
```

```visit
GET /
200 text/html
Lentils

POST /language/ur
303 /

GET /
200 text/html
دال
```

`t"en"` is a small trick. Its translation is "ur". So it tells you which language is shown.

When you have five languages, make a table for the names, with a row for each language.

## Step 3: messages with a name in them

```js website file tea.an
class Dish {
  id: int
  name: string
  nameUrdu: string
  price: int
}

table dishes of Dish { id: auto }

translate "ur" {
  "en" => "ur" // so t"en" tells which language it is now
  "Tea House" => "چائے گھر"
  "Our dishes" => "ہمارے کھانے"
  "Open every day" => "ہر روز کھلا ہے"
  "Your name" => "آپ کا نام"
  "Reserve a table" => "میز بک کریں"
  "Thank you, {name}" => "شکریہ، {name}"
  "Please write your name" => "براہ کرم اپنا نام لکھیں"
}

async fn first() fails {
  if try await db.exists<Dish>((dish) => dish.id > 0) { return }
  try await db.insert<Dish>(name: "Rice with chicken", nameUrdu: "چکن بریانی", price: 450)
  try await db.insert<Dish>(name: "Lentils", nameUrdu: "دال", price: 200)
}
try await first()

layout (content: html) {
  row {
    link(t"Tea House", to: "/")
    form(to: "/language/en") { button("English", kind: "plain") }
    form(to: "/language/ur") { button("اردو", kind: "plain") }
  }
  raw(content)
}

api POST "/language/{code}" (code: string) allow public {
  if code == "ur" || code == "en" { setLanguage(code) }
  goTo("/")
}

page "/" () allow public {
  let dishes = try await db.all<Dish>()
  heading(t"Our dishes")
  text(t"Open every day")
  for dish in dishes { text("{if t"en" == "ur" { dish.nameUrdu } else { dish.name }}: {dish.price} Rs") }
  heading(t"Reserve a table", level: 2)
  form(to: "/reserve") {
    input(label: t"Your name", name: "name")
    button(t"Reserve a table")
  }
}

api POST "/reserve" (name: string max 80) fails allow public {
  if name.trim() == "" { fail PublicError(t"Please write your name") }
  goTo("/", flash: t"Thank you, {name}")
}
```

```visit
POST /language/ur
303 /

POST /reserve name=Sara
303 /

GET /
200 text/html
شکریہ، Sara

POST /reserve name=
400 text/html
براہ کرم اپنا نام لکھیں
```

- `t"Thank you, {name}"` keeps the place for the name. In the other language, it can stand in another place. **So never join a sentence from pieces:** the order of the words is not the same everywhere.
- Error messages need translations too. People read them when they already have a problem.

## Common mistakes

| What you see | Why |
|---|---|
| one text stays English | the text in `translate` must be the same, letter by letter |
| a line of text looks wrong between left and right | use the words `start` and `end` in the design, and not left and right |

Let somebody who speaks the language well read everything before you put it online.

## Try it yourself

- Add a third language.
- Show the date in both: write the names of the months with `t`.

## What you learned

`t`, `translate`, `setLanguage`, names in two languages, and sentences with places in them.

Next: [Appointments](https://asaan.devatstack.com/tutorials/45-appointments).
