# Pages that react

A page can change while it is open, without loading again and without writing JavaScript. You write
values. When a value changes, every part of the screen that uses it changes too.

```js
page "/counter" () allow public {
  state count = 0

  heading("Count: {count}")
  button("Add", onClick: () => count += 1)
}
```

A page without `state`, `bind` or an event stays plain HTML, and sends no JavaScript at all.

## The words

| Write | It means |
|---|---|
| `state x = 0` | A value that can change. The screen follows it. |
| `computed y = x * 2` | Worked out again when `x` changes. You cannot set it. |
| `load z = getTasks()` | The server gets it before the page is sent. After that it acts like `state`. |
| `watch x { ... }` | Runs in the browser each time `x` changes. |
| `fn add() { ... }` | A function of this page. Write `async fn` when it waits for the server. |
| `view Row(task: Task) { ... }` | A piece of screen that you can use again and again. |
| `server fn save(...) allow user { ... }` | Runs on the server. The browser can call it with `await`. |

Write `state`, `computed`, `load`, `watch`, `timer` and `fn` at the top of a `page` or `view`, before the first part.

## Events

| Write | When |
|---|---|
| `button("Add", onClick: add)` | It is clicked. |
| `button("Remove", onClick: () => remove(task.id))` | The same, for a function that needs inputs. |
| `form(onSubmit: add) { ... }` | Its button is clicked, or Enter is pressed. |

| `input("Search", bind: word, onKey: (key) => { ... })` | A key is pressed. `key` is its name, such as `Enter`, `Escape` or `a`. |
| `box(draggable: item.id, onDrop: (id) => move(id)) { ... }` | Another box is dropped on this one. `id` is the `draggable` of that one. |

Write `onClick: add`, not `onClick: add()`: that would run at once. While an async event still runs, another
click on it does nothing, so a double click cannot save something twice.

Not everybody can drag. Also give buttons, for people who use a keyboard.

## A timer

```js
page "/clock" () allow public {
  state seconds = 0
  timer 1000 { seconds += 1 }
  text("{seconds} seconds")
}
```

`timer 1000 { }` runs every 1000 milliseconds, from the moment that the page is open. It stops by itself when the visitor
leaves the page. Write it at the top, with `state`.

## Inputs

`bind:` connects an input with a state, both ways. Setting the state to `""` also empties the input.

```js
state email = ""
input(label: "Email", type: "email", bind: email)
```

`bind` takes text. For a number, read it later with `int.parse(email)`. `checkbox` and `switch` take a `bool`, and `checkboxes` takes a `[string]`.
It also works for a field that is a `var`: `checkbox(label: task.title, bind: task.done)`.

## A list

```js
for task in tasks by task.id {
  TaskRow(task, onRemove: () => tasks = tasks.filter((t) => t.id != task.id))
}
```

`by task.id` says which row belongs to which item. Then a row keeps its place, its typed text and its cursor
when the list changes. Leave it out for short lists that only show something.

## A view

```js
view TaskRow(task: Task, onRemove: fn()) {
  row(gap: 2) {
    checkbox(label: task.title, bind: task.done)
    button("Remove", kind: "plain", onClick: onRemove)
  }
}
```

The input `onRemove: fn()` is an event that the page gives.

## Talking to the server

```js
server fn addTask(title: string): Task fails allow public {
  if title.trim() == "" { fail PublicError("Write a title first") }
  return Task(3, title.trim())
}
```

In the page, call it from an `async fn`:

```js
async fn add() {
  let task = await addTask(title) catch err {
    problem = err.message
    return
  }
  tasks.add(task)
  title = ""
}
```

The connection can always break, so a call from the browser always needs `catch`. `err.kind` says what happened:

| `err.kind` | |
|---|---|
| `PublicError` | Your `server fn` said `fail PublicError("...")`. The visitor may see the message. |
| `Error` | Something else went wrong. The reason is only in the window of your program. |
| `network` | The server could not be reached. |
| `signedOut` | `allow user`, and the visitor is not signed in. |
| `notAllowed` | `allow role(...)`, and the visitor has another role. |
| `badInput` | The values did not fit the inputs. |
| `oldPage` | You put a new version online while this page was open. |

`goTo("/")` opens another page. Links and `goTo` change only what is inside the page, so it feels fast.

## Without internet

```js
offline "/notes"
```

Write this outside the pages. After the first visit, the browser keeps the page `/notes`, so it opens without internet too. Calls to the
server still need internet: they fail with `network`, so use `catch`. Do not use it for pages with private data on shared computers.

## What is safe by itself

- The code of a `server fn`, `let` lines that read the database, and `env` values stay on the server. Using the
  database or `env` in an event does not compile.
- Only values that the page really uses in the browser are sent. `private` and `secret` fields are never sent.
  Everything else in an object is sent: put `private` or `secret` before a field that the visitor may not see.
- Every call checks who the visitor is (`allow`) and the type of every input. Never trust that a button was
  hidden: anyone can call a `server fn` with any values.
- Other websites cannot call it.
- Text on the screen is always escaped.
- A `server fn` that says `allow user` can only be called on the server from a page or api that also says
  `allow user`. For `allow role("admin")` it must be the same role.

## Good to know

- `title("{left} to do")` follows a `state`. `description`, `stylesheet(css"...")` and `script(js"...")` also work,
  but they keep their first value.
- A `layout` goes around them. It cannot have `state` or events itself.
- An `int` in the browser can go up to 9007199254740991. A larger one stops with a clear error, never with a wrong
  number. `decimal` is exact on both sides.
- `print(...)` in an event writes to the console of the browser.
- `try await auth.signIn(...)` works in a `server fn`. Use `goTo("/")` in the page after it. See `samples\10-notes-app.an`.
