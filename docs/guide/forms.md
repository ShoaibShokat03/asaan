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
| `select`, radio buttons | `string`. Check that it is one of your choices |

Not possible yet: uploading files, and many values with the same name, such as a list of checkboxes. Only the first value is read.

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

To show a message while the visitor types, use a [live screen](live-screens.md#a-form). For a form without HTML, see [Design](design.md#inputs). For files, see
[Uploads](uploads.md).

A form on another website cannot send to your `api`. Asaan refuses it with status 403.
