# Forms

A form lets a visitor send something to you. The form itself is [HTML](html.md), and an [`api`](api.md) receives it.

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
