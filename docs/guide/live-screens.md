# Live screens

A page can change while it is open, without loading again. You do not write JavaScript. You keep values, and when a value changes, the screen
follows.

```js website
page "/" () allow public {
  state count = 0

  heading("Count: {count}")
  button("Add", onClick: () => count += 1)
}
```

```visit
GET /
200 text/html
Count: 0
Add
```

- `state count = 0` is a value that can change while the page is open.
- `onClick:` says what happens when the visitor presses the button.
- The heading uses `count`, so it changes by itself. You never say "now change the heading".

Each visitor has their own values, and they start again when the page is loaded again. To keep something, send it to the server.

## The words

| Write | It means |
|---|---|
| `state x = 0` | a value that can change |
| `computed y = x * 2` | worked out from other values. You cannot set it |
| `load z = getTasks()` | the server gets it before the page is sent. Then it acts like `state` |
| [`live z = try await db.all<Task>()`](live-data.md) | the same, and every open page follows what others save |
| `computed z = await getPrice(x)` | the browser asks the server, and asks again when `x` changes |
| `watch x { }` | runs each time `x` changes |
| `onMount { }`, `onDestroy { }` | runs when the page or view comes, and when it goes |
| `fn add() { }` | a function of this page. `async fn` when it waits |
| `view Row(task: Task) { }` | a piece of screen that you can use many times |
| `server fn save() { }` | runs on the server, and the page can call it |

**The order:** first `state`, `computed`, `load`, `watch`, `onMount`, `onDestroy` and `fn`, and then the parts that the visitor sees.

## Buttons

```js website
page "/" () allow public {
  state count = 0
  computed doubled = count * 2

  fn clear() { count = 0 }

  heading("{count}, and double is {doubled}")
  row {
    button("Add", onClick: () => count += 1)
    button("Clear", onClick: clear, disabled: count == 0)
  }
  if count > 10 { alert("That is a lot!") }
}
```

```visit
GET /
200 text/html
0, and double is 0
Clear
```

- Write `onClick: clear`, without `( )`. With `clear()` it would run at once, and Asaan refuses it.
- For one short step, or when the function needs a value, write `() =>`: `onClick: () => remove(task.id)`.
- `if` shows a part only when it is true, and hides it again.

## Inputs: `bind`

`bind` connects an input with a `state`, both ways:

```js website
page "/" () allow public {
  state name = ""
  state size = "Small"
  state gift = false
  state extras: [string] = []
  computed letters = name.trim().length

  input(label: "Your name", bind: name)
  select(label: "Size", options: ["Small", "Big"], bind: size)
  checkbox(label: "As a gift", bind: gift)
  checkboxes(label: "Extras", options: ["Milk", "Sugar"], bind: extras)

  if letters > 0 { text("Hello {name.trim()}, that is {letters} letters") } else { text("Write your name") }
  text("Size: {size}")
  if gift { text("We put it in nice paper") }
  text("{extras.length} extras")
}
```

```visit
GET /
200 text/html
Write your name
Size: Small
```

- `input`, `textarea`, `select` and `radio` need a `string`. `checkbox` and `switch` need a `bool`.
- Setting the state to `""` also empties the input.
- For a number, keep the text and change it when you use it: `int.parse(price) catch 0`.

## A form

`onSubmit` runs when the visitor presses the button of the form, or Enter:

```js website
page "/" () allow public {
  state name = ""
  state problem = ""
  state done = false

  fn send() {
    if name.trim() == "" {
      problem = "Please write your name"
      return
    }
    problem = ""
    done = true
  }

  heading("Say hello")
  form(onSubmit: send) {
    input(label: "Your name", bind: name)
    button("Send")
  }
  if problem != "" { alert(problem, kind: "bad") }
  if done { alert("Thank you, {name}", kind: "good") }
}
```

```visit
GET /
200 text/html
Say hello
Send
```

## Lists

```js website
class Task {
  id: int
  title: string
  var done: bool = false
}

view TaskRow(task: Task, onRemove: fn()) {
  row {
    checkbox(label: task.title, bind: task.done)
    button("Remove", kind: "plain", onClick: onRemove)
  }
}

page "/" () allow public {
  state tasks = [Task(1, "Buy milk"), Task(2, "Call Sara")]
  state title = ""
  state nextId = 3
  computed left = tasks.filter((t) => !t.done).length

  fn add() {
    if title.trim() == "" { return }
    tasks.add(Task(nextId, title.trim()))
    nextId += 1
    title = ""
  }

  heading("{left} left")
  form(onSubmit: add) {
    input(label: "New task", bind: title)
    button("Add")
  }
  for task in tasks by task.id {
    TaskRow(task, onRemove: () => tasks = tasks.filter((t) => t.id != task.id))
  }
}
```

```visit
GET /
200 text/html
2 left
Buy milk
Call Sara
```

- `by task.id` says which row belongs to which task. Then a row keeps its place and its cursor when the list changes. Leave it out for a short
  list that only shows something.
- When more than 100 new rows come, the first ones are there at once, and the others follow while the visitor can already click.
- `view` is a piece of screen. `onRemove: fn()` is something that the page gives to it. A `view` can also have other parts inside: see [Your own parts](own-parts.md).
- `var done` can change, so `bind: task.done` works. A field without `var` cannot.

## Ask the server: `server fn`

The page is in the browser of the visitor. Your files, your database and your secrets are on the server. A `server fn` is the door between them:

```js website
server fn price(size: string): int fails allow public {
  if size != "Small" && size != "Big" { fail PublicError("We do not have this size") }
  return if size == "Big" { 500 } else { 300 }
}

page "/" () allow public {
  state size = "Small"
  state answer = ""

  async fn ask() {
    let found = await price(size) catch err {
      answer = err.message
      return
    }
    answer = "Rs {found}"
  }

  heading("Price")
  select(label: "Size", options: ["Small", "Big"], bind: size)
  button("Ask the price", onClick: ask)
  text(answer)
}
```

```visit
GET /
200 text/html
Ask the price
```

- The page calls it with `await`, inside an `async fn`.
- The connection can always break, so you always need `catch`. Without it, the program does not compile.
- While `ask` still runs, another click does nothing. A double click cannot save something twice.
- `allow` says who can call it, as in an [`api`](api.md).

**Always check in the `server fn`.** Anybody can call it with any values, also when your page hides the button.

`err.message` is safe to show. `err.kind` says what happened:

| `err.kind` | |
|---|---|
| `PublicError` | your `server fn` said `fail PublicError("...")` |
| `Error` | something else went wrong. The reason is only in the window of your program |
| `network` | the server could not be reached |
| `badInput` | the values do not fit the inputs |
| `signedOut` | it says `allow user`, and the visitor is not signed in |
| `notAllowed` | it says `allow role(...)`, and the visitor has another role |
| `oldPage` | you put a new version online while this page was open |

## An answer that follows: `await` in `computed`

```js website check
server fn getPrice(size: string): int fails allow public {
  if size == "" { fail PublicError("Choose a size") }
  return size.length * 100
}

page "/" () allow public {
  state size = "Small"
  computed price = await getPrice(size)

  select(label: "Size", options: ["Small", "Big"], bind: size)
  if isLoading(price) { loading("Asking the price") }
  if price != null { text("Rs {price}") }
  if errorOf(price) != "" {
    alert(errorOf(price), kind: "bad")
    button("Try again", onClick: () => reload(price))
  }
}
```

- When `size` changes, the page asks again. Only the newest answer counts.
- `price` is `null` until the first answer. So it is an `int?`, and you check it before you use it. During the next question it keeps the old answer.
- `isLoading(price)` is true while the page waits. `errorOf(price)` is the message when it went wrong, and `""` when all is well.
- `reload(price)` asks again, in an event.
- There is no `catch`, because `errorOf` has the error. The part after `await` must be one call to a `server fn`.

Use `load` when the visitor must see it at once. Use `computed` with `await` when it follows something that the visitor chooses.

## Show it at once: `optimistic`

A "like" should not wait for the server. `optimistic` changes the screen first. When the server says no, it puts the old values back:

```js website check
server fn like() fails allow public {
  print("Somebody likes it")
}

page "/" () allow public {
  state likes = 0
  state problem = ""

  async fn addLike() {
    optimistic {
      likes += 1
      await like()
    } catch err {
      problem = err.message
    }
  }

  button("Like ({likes})", onClick: addLike)
  if problem != "" { alert(problem, kind: "bad") }
}
```

Put the changes **before** the first `await`. Changes after it are not put back.

## When it comes and goes: `onMount` and `onDestroy`

```js website check
view Clock() {
  state seconds = 0
  timer 1000 { seconds += 1 }

  onMount { print("The clock is on the screen") }
  onDestroy { print("The clock is gone") }

  text("{seconds} seconds")
}

page "/" () allow public {
  state open = false

  button("Show or hide", onClick: () => open = !open)
  if open { Clock() }
}
```

- They work in a `page` and in a `view`, and both can use `await`.
- `onDestroy` runs when an `if` or `for` takes the view away, or when the visitor goes to another page of your app. It does not run when they close the browser.
- A `timer` stops by itself. You do not need `onDestroy` for it.

## Data from the start: `load`

`load` gets something on the server before the page is sent, so the visitor sees it at once:

```js website
class Item {
  id: int
  text: string
}

table items of Item {
  id: auto
  text: max 200
}

server fn getItems(): [Item] fails allow public {
  return try await db.all<Item>(sql"select * from items order by id")
}

server fn addItem(text: string) fails allow public {
  if text.trim() == "" { fail PublicError("Write something first") }
  if text.length > 200 { fail PublicError("Use at most 200 letters") }
  try await db.insert<Item>(text: text.trim())
}

page "/" () allow public {
  load items = getItems()
  state draft = ""
  state problem = ""

  async fn save() {
    await addItem(draft) catch err {
      problem = err.message
      return
    }
    draft = ""
    problem = ""
    items = await getItems() catch err {
      problem = err.message
      return
    }
  }

  heading("{items.length} items")
  form(onSubmit: save) {
    input(label: "New item", bind: draft)
    button("Save")
  }
  if problem != "" { alert(problem, kind: "bad") }
  for item in items by item.id { text(item.text) }
}
```

```visit
GET /
200 text/html
0 items
Save
```

After saving, the page asks for the list again. Then it also shows what other people added. To see that at once, without asking, use [`live`](live-data.md).

## Time

`sleep` waits. The number is in milliseconds, so 1000 is one second:

```js website
page "/" () allow public {
  state left = 10
  state running = false

  async fn start() {
    running = true
    while running && left > 0 {
      await sleep(1000)
      left -= 1
    }
    running = false
  }

  heading("{left} seconds")
  button("Start", onClick: start, disabled: running || left == 0)
  button("Stop", onClick: () => running = false, disabled: !running)
}
```

```visit
GET /
200 text/html
10 seconds
```

Shorter, for something that repeats all the time: [`timer`](keys-and-timers.md#every-second-timer).

## Something for each change: `watch`

```js website
page "/" () allow public {
  state text1 = ""
  state changes = 0

  watch text1 { changes += 1 }

  input(label: "Write", bind: text1)
  text("Changed {changes} times")
}
```

```visit
GET /
200 text/html
Changed 0 times
```

Use `computed` when you only want to work something out. Use `watch` when something must be done.

## State for the whole website

A `state` inside a page belongs to that page. Write it **outside** the pages when more than one part needs it. Then every page and every `view`, such as a
menu or a footer, uses it by its name. You do not pass it along, and you do not need a library.

```js website check
app.start(spa: true)

state name = "Guest"
saved state cart: [string] = []
page state menuOpen = false

view Menu() {
  text("{name}: {cart.length} in the cart")
  button("Menu", onClick: () => menuOpen = !menuOpen)
  if menuOpen { link("Shop", to: "/shop") }
}

page "/" () allow public {
  Menu()
  input(label: "Your name", bind: name)
}

page "/shop" () allow public {
  Menu()
  button("Add tea", onClick: () => cart.add("Tea"))
}
```

| Write | Who can use it | How long it stays |
|---|---|---|
| `state` in a `page` or `view` | only that page or view | until the visitor leaves the page |
| `page state` outside | all parts of the page: menu, content, footer | until the visitor leaves the page. The next page starts again |
| `state` outside | all pages and views | until the website is loaded again or closed |
| `saved state` outside | all pages and views, also in other tabs | the browser keeps it, also after it was closed |

- Use `app.start(spa: true)` with a `state` outside. Else a link to a page without any `state` loads the website again, and the value starts again. A `saved state` stays.
- It can be in any file, and works in all files without `import`. Two of them cannot have the same name.
- It starts with a fixed value, such as `0`, `""`, `[]` or `null`.
- The server does not know the value. It always sends the page with the first value, and the browser shows the right one directly after. So an `api` and a `server fn`
  cannot read it. Give the value to a `server fn` as an input.
- A `saved state` can be read and changed by the visitor, and it stays after they sign out. Never keep passwords in it, and look up prices again on the server.
- Things that belong to a user, such as orders, go in the [database](database.md).

## Another page

`goTo("/thanks")` in a function opens another page. Links and `goTo` change only the parts that are different, so it is fast.

## What goes to the browser

A page without `state`, `bind` or an event is plain HTML, and sends no JavaScript for this, unless you write [`app.start(spa: true)`](pages.md#a-single-page-app). When a page does need it, Asaan sends two files of its own:
one that is the same for all pages, and one with your functions of the pages, made into JavaScript.

**These stay on the server:** the code of a `server fn`, the database, files, `env`, and fields with `private` or `secret`.

**Everything else in an object can be read by the visitor**, also when you do not show it. Put `private` or `secret` before a field that they may not see.

## Limits

- `page 404` and the other error pages cannot have `state` or events.
- An `int` in the browser goes up to 9007199254740991. A larger one gives an error, never a wrong number. `decimal` is exact on both sides.
- Using `db`, `file` or `env` in an event does not compile. Put it in a `server fn`.
- `var` cannot change between the parts of a live page. Use `state` or `computed`.
- `print` in an event writes to the console of the browser, not in the window of your program.

For keys, dragging and a timer, see [Keys, dragging and timers](keys-and-timers.md).

**Next:** build one step by step in the tutorial [Live screens](../tutorials/10-live-screens.md).
