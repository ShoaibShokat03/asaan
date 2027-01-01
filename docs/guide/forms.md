# Forms

A form lets a visitor send something to you. There are two ways:

- **[A form for a `server fn`](#a-form-for-a-server-fn)**: the short way. Asaan knows the fields, checks them, and shows the mistakes.
- **[A form in HTML](#a-form-in-html)** with an [`api`](api.md): when you want to write every part yourself.

## A form for a `server fn`

Write the name of the function in `form`. The rules stand once, at the inputs of the function:

```js website
enum Size {
  Small
  Big
}

server fn order(name: string min 3, email: string email, count: int min 1 max 20, size: Size, note: string? max 200, news: bool) fails allow public {
  if email == "old@example.com" { fail PublicError("This email is taken", field: "email") }
  print("{name} orders {count}, {size}")
  goTo("/thanks")
}

page "/" () allow public {
  form(order) {
    input(label: "Your name", name: "name", message: "Please write your full name")
    input(label: "Email", name: "email", hint: "We send the bill to it")
    input(label: "How many", name: "count")
    select(label: "Size", name: "size", placeholder: "Choose")
    textarea(label: "Note", name: "note", showCount: true)
    checkbox(label: "Send me news", name: "news")
    button("Order")
  }
}

page "/thanks" () allow public {
  heading("Thank you!")
}
```

```visit
GET /
200 text/html
<input type="email" name="email" required>
type="number" name="count" required min="1" max="20" step="1"
<option>Small</option>

POST /_an/call/order name=Al&email=ali&count=2&size=Big
400 text/html
`name` must have at least 3 letters

POST /_an/call/order name=Ali Khan&email=ali@example.com&count=2&size=Big
303 /thanks
```

You did not write `type`, `required`, `min` or `options`. Asaan takes them from the function:

| In the function | In the form |
|---|---|
| `name: string min 3` | needed, at least 3 letters |
| `note: string?` | may stay empty |
| `email: string email` | `type="email"` |
| `count: int min 1 max 20` | `type="number"`, from 1 to 20 |
| `day: time` | `type="date"` |
| `size: Size`, an `enum` | the choices of `select` or `radio` |
| `news: bool` | `checkbox` or `switch` |
| `extras: [string]` | `checkboxes` |
| `photo: Upload max 5 mb only ".jpg"` | `type="file"`, see [Uploads](uploads.md) |

**The form and the function must fit.** A field that the function does not have, or a missing field, is a mistake before the program starts:

```js
server fn save(title: string, age: int) fails allow public {
  print("{title} {age}")
}

page "/" () allow public {
  form(save) {
    input(label: "Title", name: "title")
    button("Save")
  }
}
```

```error
Error: This form has no field for `age`, and `save` needs it
  in hello.an, line 6, column 3

    6 |   form(save) {
      |   ^^^^^^^^^^

  Help: Add it: input(label: "Age", name: "age"). Or give it a normal value in `save`.
```

### What the visitor sees

- A mistake stands under its field. It goes away as soon as the field is right.
- The first wrong field gets the cursor. Everything that was typed stays there, but never a password.
- A second click while the form is sent does nothing.
- `fail PublicError("This email is taken", field: "email")` shows your message under that field. Without `field`, it stands below the form.
- The messages are in English, Urdu or Arabic. See [Languages](languages.md).
- **It works without JavaScript too.** Then the page loads again and shows the same messages.
- The server always checks everything again. Nobody can go around the page.

After the work, `goTo("/thanks")` opens another page. Without `goTo`, the same page comes back and says "Sent". Write your own words with `done`:

```js website


server fn add(text: string min 1 max 100) allow public {
  print("New note: {text}")
}

page "/" () allow public {
  form(add, done: "Your note is saved") {
    input(label: "Note", name: "text")
    button("Add")
  }
}
```

On a [live screen](live-screens.md), `onDone` does something after it: `form(add, onDone: () => count += 1) { }`.

### Settings of a field

| Write | What it does |
|---|---|
| `message: "Please write your name"` | your own words when the field is wrong |
| `hint: "As in your passport"` | a small text under the field |
| `before: "Rs"`, `after: "kg"` | words inside the field |
| `readOnly: true` | it can be read and is sent, but not changed |
| `showCount: true` | how many letters were written |
| `clear: true` | a small cross that makes the field empty |
| `show: true` | with `type: "password"`: a button that shows the password |
| `maxRows: 10` | a `textarea` that grows while you write |
| `focus: true` | the cursor stands here when the page opens |
| `keyboard: "numeric"` | which keys a phone shows |
| `fill: "email"` | the browser may fill it in, such as `name`, `email`, `new-password` |

`input` also has the types `color`, `range`, `month`, `week`, `datetime`, `file` and `hidden`.

More rules, such as `phone`, `url`, `like "AAA-0000"`, `date from "today"` and `same as password`, are in [Rules for inputs](server.md#rules-for-inputs).

### Choices with search: `select`

`options` can be a list of texts, as before, or a list of objects. Then say what the visitor sees, and what the server gets:

```js website
class Product {
  id: int
  name: string
  brand: string
  price: int
  stock: int
}

fn products(): [Product] {
  return [
    Product(id: 1, name: "Green tea", brand: "Lipton", price: 50, stock: 3),
    Product(id: 2, name: "Coffee", brand: "Nescafe", price: 80, stock: 0),
  ]
}

server fn order(productId: int, extras: [string]) fails allow public {
  print("{productId}, {extras.length} extras")
}

page "/" () allow public {
  form(order) {
    select(label: "Product", name: "productId", options: products(), text: (p) => p.name, value: (p) => p.id,
      group: (p) => p.brand, detail: (p) => "Rs {p.price}", off: (p) => p.stock == 0, search: true)
    select(label: "Extras", name: "extras", options: ["Milk", "Sugar", "Lemon"], many: true)
    button("Order")
  }
}
```

```visit
GET /
200 text/html
<option value="1" data-an-detail="Rs 50">Green tea</option>
<option value="2" data-an-detail="Rs 80" disabled>Coffee</option>

POST /_an/call/order productId=1&extras=Milk&extras=Lemon
303 /
```

| Write | What it does |
|---|---|
| `text` | what the visitor sees. Needed for objects |
| `value` | what is sent. Without it, the text |
| `group`, `detail`, `picture` | a title above some choices, a second line, a small picture |
| `off: (p) => p.stock == 0` | it is shown, but nobody can choose it |
| `search: true` | the visitor types to find a choice |
| `many: true` | several choices, shown as small tags. The input is a list. The open list has "Choose all" (only for what the search shows) and "Clear". `values: ["1"]` are chosen from the start |
| `add: true` | the visitor can write a choice that is not in the list |
| `chosen: product.id` | what is chosen from the start |

**Long lists come from the server.** Give the name of a `server fn`. Asaan calls it with the typed `word`, waits a moment while the visitor types, and
asks for the next `page` when the visitor scrolls down:

```js website
class City {
  id: int
  name: string
  country: string
}

fn cities(): [City] {
  return [City(id: 1, name: "Lahore", country: "Pakistan"), City(id: 2, name: "Karachi", country: "Pakistan"), City(id: 3, name: "Delhi", country: "India")]
}

server fn findCities(word: string, country: string): [City] allow public {
  return cities().filter((c) => c.country == country && c.name.lower().contains(word.lower()))
}

fn realCity(id: int): string? {
  return cities().any((c) => c.id == id) ? null : "There is no such city"
}

server fn save(country: string one of ["Pakistan", "India"], cityId: int check realCity) fails allow public {
  print("City {cityId}")
}

page "/" () allow public {
  form(save) {
    select(label: "Country", name: "country", placeholder: "Choose")
    select(label: "City", name: "cityId", options: findCities, text: (c) => c.name, value: (c) => c.id, search: true)
    button("Save")
  }
}
```

```visit
POST /_an/call/save country=India&cityId=9
400 text/html
There is no such city
```

- `country` is another field of this form. Asaan sends it too, and empties the city when the country changes.
- With a table, use `db.all<City>((c) => c.name.contains(word), page: page, size: 20)`.
- Here `text` and `value` must be fields of the answer, not worked out.
- A visitor can always send another number. So say with [`check`](server.md#a-rule-of-your-own-check) which choices are right.
- Without JavaScript, the visitor sees a normal list. From a `server fn` with only `word` and `page`, it has the first page.

### Rows that the visitor can add: `rows`

A bill has several lines, an order has several products. Write a class for one row, and a list of it in the function:

```js website
type Name = string min 2 max 50
type Price = int min 1

class Item {
  name: Name
  price: Price
}

server fn save(customer: string min 1, items: [Item] min 1 max 20) fails allow public {
  print("{customer}: {items.length} items, {items.sum((i) => i.price)}")
}

page "/" () allow public {
  form(save) {
    input(label: "Customer", name: "customer")
    rows("items", label: "Items", add: "Add an item") {
      input(label: "Name", name: "name")
      input(label: "Price", name: "price")
    }
    button("Save")
  }
}
```

```visit
POST /_an/call/save customer=Sara&items.0.name=Tea&items.0.price=0
400 text/html
must be at least 1
```

- Each row has a "Remove" button, and below the rows stands "Add". `min` and `max` of the list say how many rows there can be.
- The names inside `rows` are the fields of the class. Their rules come from the class, too.
- A mistake stands under its field, in its row.
- To change something that is there already: `rows("items", values: bill.items) { }`.
- It works without JavaScript too. Then each button loads the page again, and everything that was typed stays.
- On a page with `state` and events, keep the rows in a `state` and show them with `for`.

### Fields that come only sometimes: `showWhen`

```js website
enum Kind {
  person
  company
}

server fn join(kind: Kind, company: string?, news: bool, email: string?) fails allow public {
  print("{kind} {company ?? "-"} {email ?? "-"}")
}

page "/" () allow public {
  form(join) {
    select(label: "You are a", name: "kind")
    showWhen("kind", is: "company") {
      input(label: "Company", name: "company", required: true)
    }
    checkbox(label: "Send me news", name: "news")
    showWhen("news") {
      input(label: "Email", name: "email", type: "email")
    }
    button("Join")
  }
}
```

- `is` can be a list: `is: ["company", "school"]`. Without `is`, any value counts, or the tick in a box.
- Fields that are not shown are not sent. So these inputs need `?`, or a normal value.
- `required: true` here is for the page only. When it matters, look again in the function, because a visitor can send anything.
- Without JavaScript, all fields are shown.

### A long form in steps: `step`

```js website
server fn apply(name: string min 1, city: string min 1, about: string max 500) fails allow public {
  print("{name} from {city}")
}

page "/" () allow public {
  form(apply, draft: true, askToLeave: true) {
    step("You") {
      input(label: "Name", name: "name")
      input(label: "City", name: "city")
    }
    step("Your work", text: "A few words are enough") {
      textarea(label: "About you", name: "about")
    }
    button("Send")
  }
}
```

- The visitor sees one step at a time, with "Next" and "Back". "Next" goes on only when this step is right.
- It is still one form: all is sent together at the end. A mistake from the server opens its step.
- Without JavaScript, all steps stand below each other.
- `draft: true` keeps what was typed in this browser for 7 days, until the form is sent. Passwords, files, codes and cards are never kept. **Do not use it for a computer that many people share.**
- `askToLeave: true` asks before the page is closed with something not sent.

### Special fields

| Write | What the visitor gets |
|---|---|
| `rating(label: "Stars", name: "stars", max: 5)` | stars. The input is an `int` |
| `stepper(label: "Cups", name: "cups", min: 0, max: 9)` | a number with − and + |
| `signature(label: "Sign here", name: "sign")` | a place to sign with a finger, a pen or the mouse. See below |
| `tags(label: "Words", name: "words")` | own words, one after the other. The input is a `[string]` |
| `input(label: "Phone", name: "phone", type: "phone", country: "PK")` | a phone number with a choice of the country. `+923001234567` is sent |
| `input(label: "Total", name: "total", type: "money")` | `1,250.50` while reading, `1250.50` is sent |
| `input(label: "Code", name: "code", type: "code")` | the code of an SMS: only digits, and the phone can fill it in |

- A field with `like "AAA-0000"` writes the `-` by itself.
- A field with your own [`check`](server.md#a-rule-of-your-own-check) is checked while the visitor writes. So everybody can ask this check: it must not tell a secret, such as whether an email has an account.
- For a file, a small picture is shown. While it is sent, the visitor sees how far it is, and can stop it.

### A signature: `signature`

This needs the next version of Asaan, after 0.9.5.

```js website
server fn accept(name: string min 2, sign: string min 1) fails allow public {
  if sign.startsWith("data:image/png;base64,") {
    let picture = try base64.toBytes(sign.split(",")[1])
    try await file.makeFolder("signatures")
    try await file.writeBytes("signatures/{random.text(20)}.png", picture)
  } else { print("{name} wrote: {sign}") }
}

page "/" () allow public {
  form(accept, done: "Thank you") {
    input(label: "Name", name: "name")
    signature(label: "Sign here", name: "sign")
    button("Accept")
  }
}
```

- The input is a `string` with a small PNG picture, dark lines on white. `image(sign)` shows it.
- "Clear" makes the field empty. Somebody who cannot draw uses "Write the name": then the name becomes the picture.
- Without JavaScript it is a normal field, and the visitor writes the name. So the text is not always a picture.
- A draft never keeps it.
- It only shows that somebody drew something. It does not prove who it was. Ask a lawyer what your country needs for a contract.

### The form in your page: `form.isValid`

On a page, `form.isValid`, `form.isSending`, `form.isChanged` and `form.mistakes` (a number) say how the form is now:

```js website
server fn save(name: string min 3) fails allow public { print(name) }

page "/" () allow public {
  form(save) {
    input(label: "Name", name: "name")
    button("Save", disabled: !form.isChanged || form.isSending)
  }
}
```

With several forms on a page, they speak about the one that was used last. A button that is `disabled` like this needs JavaScript.

## A form in HTML

The form is [HTML](html.md), and an [`api`](api.md) receives it.

```js website
page "/" () allow public {
  heading("Say hello")
  raw(html"""
    <form method="post" action="/hello">
      <input name="name" placeholder="Your name" required>
      <button>Send</button>
    </form>
    """)
}

api POST "/hello" (name: string) fails allow public {
  let clean = name.trim()
  if clean == "" { fail PublicError("Please write your name") }
  goTo("/thanks")
}

page "/thanks" () allow public {
  heading("Thank you!")
  link("Back", to: "/")
}
```

```visit
GET /
200 text/html
<form method="post" action="/hello">

POST /hello name=Ali
303 /thanks

POST /hello name=
400 text/html
Please write your name
```

## How the parts fit together

| In the form | In the program |
|---|---|
| `method="post"` | `api POST` |
| `action="/hello"` | the address `"/hello"` |
| `name="name"` of the input | the input `name` of the `api` |

The `name` must be the same on both sides. An input without a `name` is not sent by the browser.

**Always check again in the `api`.** `required` and `maxlength` only help honest visitors. Anybody can send a request without your
form.

After the work, `goTo` opens another page. Then the visitor can load that page again without sending the form twice.

## Kinds of inputs

```js website
page "/" () allow public {
  raw(html"""
    <form method="post" action="/order">
      <label>Name <input name="name" maxlength="50" required></label>
      <label>How many? <input name="count" type="number" min="1" value="1"></label>
      <label>Price <input name="price" type="number" step="0.01"></label>
      <label>Size
        <select name="size">
          <option value="s">Small</option>
          <option value="l">Large</option>
        </select>
      </label>
      <label><input name="gift" type="checkbox"> As a gift</label>
      <label>Message <textarea name="message"></textarea></label>
      <button>Order</button>
    </form>
    """)
}

api POST "/order" (name: string, count: int, price: decimal?, size: string, gift: bool = false, message: string = ""): string fails allow public {
  if size != "s" && size != "l" { fail PublicError("Choose a size") }
  return "{count} x {size} for {name}, gift: {gift}, price: {price ?? 0}"
}
```

```visit
POST /order name=Ali&count=2&price=&size=l&gift=on&message=
200 application/json
"2 x l for Ali, gift: true, price: 0"

POST /order name=Ali&count=two&size=l
400 text/html
`count` must be a whole number
```

| Input | Type in Asaan |
|---|---|
| text, email, password, textarea | `string` |
| `type="number"` | `int`, or `decimal` for prices |
| a number that may stay empty | `int?` or `decimal?` |
| `type="checkbox"` | `bool = false`. Do not give it a `value` |
| `select`, radio buttons | `string`. Check that it is one of your choices. Or an [`enum`](enums.md): then Asaan checks it |
| many checkboxes with one `name`, `<select multiple>` | a list, such as `[string]`. See below |
| `type="file"` | `Upload`. See [Uploads](uploads.md) |

## Go to a page with values, and say it once

After the names of the inputs, `goTo` writes the values into the address. The compiler checks that the page has these inputs:

```js website
page "/shop" (tag: [string] = [], page: int = 1) allow public {
  text("Page {page}: {tag.join(", ")}")
}

api POST "/filter" () allow public {
  goTo("/shop", tag: ["red", "blue"], page: 2, flash: "The filter is on")
}
```

```visit
POST /filter
303 /shop?tag=red&tag=blue&page=2
```

`flash` is a text that the next page shows one time, at the top. It is not in the address: it stays on the server, only for this visitor, and is gone after one use.

You can also send an object. Then the page says where it wants it:

```js website check
class Order {
  id: int
  total: decimal
}

page "/thanks" (flash order: Order?) allow public {
  if order == null { text("There is no new order") } else { text("Order {order.id}: {order.total}") }
}

api POST "/order" () allow public {
  goTo("/thanks", flash: Order(id: 7, total: 25.50))
}
```

- The input with `flash` always ends with `?`, because it is there only one time. Nobody can write it in the address.
- A value that is `null` is left out of the address.
- Everybody can see an address. Never put a password or a private value in it.
- `goTo` with values also works in a `button` of a [live page](live-screens.md). `flash` only works on the server.

## Many values with one name

With checkboxes, a visitor can choose more than one thing. Give them all the same `name`, each with its own `value`. The input is a list:

```js website
page "/" () allow public {
  raw(html"""
    <form method="post" action="/tea">
      <label><input type="checkbox" name="extras" value="milk"> Milk</label>
      <label><input type="checkbox" name="extras" value="sugar"> Sugar</label>
      <label><input type="checkbox" name="extras" value="lemon"> Lemon</label>
      <label>Days
        <select name="days" multiple>
          <option value="1">Monday</option>
          <option value="2">Tuesday</option>
        </select>
      </label>
      <button>Order</button>
    </form>
    """)
}

api POST "/tea" (extras: [string] max 5, days: [int]): string allow public {
  return "extras: {extras}, days: {days}"
}
```

```visit
POST /tea extras=milk&extras=lemon&days=2
200 application/json
"extras: [\"milk\", \"lemon\"], days: [2]"

POST /tea days=1
200 application/json
"extras: [], days: [1]"

POST /tea days=1&days=two
400 text/html
`days` must be a whole number
```

- When nothing is checked, the browser sends nothing. Then the list is empty.
- The list can hold `string`, `int`, `decimal`, `float`, `bool`, `time` or an enum. One wrong value refuses the whole form.
- `max 5` allows at most 5 values. `min 1` means that the visitor must choose something.
- A visitor can send any text. So use an enum, or check that each value is one of your choices.
- It works the same in an address: `/?tag=red&tag=blue` for `page "/" (tag: [string])`.
- A form can have at most 1000 values in all.

Without HTML, the ready part [`checkboxes`](design.md#inputs) makes such a group.

## A search form

A search only reads, so it uses `get`. The words go into the address, and a [page](pages.md) receives them:

```js website
page "/" (search: string = "") allow public {
  heading("Fruits")
  raw(html"""
    <form method="get" action="/">
      <input name="search" value="{search}" placeholder="Search">
      <button>Search</button>
    </form>
    """)
  let fruits = ["Apple", "Mango", "Pineapple"].filter((fruit) => fruit.lower().contains(search.lower()))
  for fruit in fruits { text(fruit) }
  if fruits.length == 0 { text("Nothing found") }
}
```

```visit
GET /?search=apple
200 text/html
value="apple"
<p>Apple</p>
<p>Pineapple</p>

GET /?search=x
200 text/html
Nothing found
```

`value="{search}"` keeps the words in the box. Asaan makes them safe.

## A button that does something

A link should only open a page. For an action, such as delete, use a small form with one button. Its data can be in the address:

```js website
page "/" () allow public {
  for id in 1..2 {
    raw(html"""
      <form method="post" action="/delete/{id}"><button>Delete {id}</button></form>
      """)
  }
}

api POST "/delete/{id}" (id: int) allow public {
  print("Delete {id}")
  goTo("/")
}
```

```visit
GET /
200 text/html
action="/delete/2"

POST /delete/2
303 /
```

## When something is wrong

`fail PublicError("...")` shows a page with your message. It is nicer to show it in the form. `mistake` gives the message, and `sent` gives what the visitor typed:

```js website
page "/join" () allow public {
  heading("Join")
  raw(html"""
    <form method="post" action="/join">
      <input name="email" aria-label="Email" value="{sent("email") ?? ""}">
      <p>{mistake("email") ?? ""}</p>
      <p>{mistake() ?? ""}</p>
      <button>Join</button>
    </form>
    """)
}

api POST "/join" (email: string email) fails allow public {
  if email == "ali@example.com" { fail PublicError("This email is already used", field: "email") }
  goTo("/join")
}
```

- After a mistake, the visitor comes back to the form. Everything that they typed is still there.
- `mistake("email")` is the message for this field. `mistake()` is a message that belongs to no field.
- `email: string email` checks by itself that it is an email address. See [Rules for inputs](server.md#rules-for-inputs).
- `sent` never gives back a password.
- `sentAll("extras")` gives all values with this name, as a `[string]`. Use it for a group of checkboxes.

To show a message while the visitor types, use a [live screen](live-screens.md#a-form). For a form without HTML, see [Design](design.md#inputs). For files, see
[Uploads](uploads.md).

A form on another website cannot send to your `api`. Asaan refuses it with status 403.
