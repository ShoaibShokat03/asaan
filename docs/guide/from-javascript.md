# Coming from JavaScript

JavaScript does two jobs: it is a **language** with variables, functions and lists, and it makes a page in the **browser** react to clicks. Asaan does
both. This page has the language first, and [the browser](#the-browser) after it. In each part, JavaScript is on top and Asaan is below it.

Where your code runs:

| Code | Where |
|---|---|
| most of your program, and every `server fn` and `api` | on the server, as one fast program |
| `onClick`, `onSubmit`, `watch`, and the functions inside a `page` or `view` | in the browser. Asaan makes JavaScript from them |
| `js"..."` | in the browser, as you wrote it |

## The language

## Variables

```javascript
const name = "Ali";
let age = 20;
age++;
console.log(`${name} is ${age}`);
```

```js
let name = "Ali"
var age = 20
age += 1
print("{name} is {age}")
```

```output
Ali is 21
```

**Take care:** `let` in Asaan is `const` in JavaScript. A name that changes is `var`. See [Names](names.md).

## Types

```javascript
"5" + 1;        // "51"
"5" * 2;        // 10
0.1 + 0.2;      // 0.30000000000000004
if (list.length) { }
```

```js
print((int.parse("5") catch 0) + 1)
let price: decimal = 0.1
print(price + 0.2)
let list = [1, 2]
if list.length > 0 { print("not empty") }
```

```output
6
0.3
not empty
```

Asaan never changes a type by itself. Conditions must be `bool`. For money there is [`decimal`](numbers.md).

## Functions

```javascript
function total(price, quantity = 1) {
  return price * quantity;
}
const double = (n) => n * 2;
```

```js
fn total(price: decimal, quantity: int = 1): decimal {
  return price * decimal(quantity)
}
let double = (n: int) => n * 2
print(total(2.5, quantity: 4))
print(double(4))
```

```output
10
8
```

You write the types of the inputs and the result. In return, Asaan finds mistakes before the program runs. A function does not see names outside
it, and a short function cannot change them. See [Functions](functions.md).

`function sum(...numbers)` works too, with a type: `fn sum(...numbers: int): int`. Call it with `sum(1, 2)` or `sum(...list)`.
For `return [low, high]` and `const [low, high] = f()`, write:

```js
fn ends(list: [int]): (int, int) { return (list[0], list[list.length - 1]) }
let (first, last) = ends([4, 5, 6])
print("{first} {last}")
```

```output
4 6
```

## Lists

```javascript
const prices = [5, 20, 12];
prices.push(3);
prices.map((p) => p * 2);
prices.filter((p) => p > 10);
prices.includes(20);
prices[0];
prices[99];        // undefined
[...prices].sort((a, b) => a - b);
```

```js
var prices = [5, 20, 12]
prices.add(3)
print(prices.map((p) => p * 2))
print(prices.filter((p) => p > 10))
print(prices.contains(20))
print(prices[0])
print(prices.get(99) ?? 0)
print(prices.sort())
```

```output
[10, 40, 24, 6]
[20, 12]
true
5
0
[3, 5, 12, 20]
```

`sort` puts numbers in the right order, and gives a new list. `find`, `slice`, `reverse` and others are in [Ready functions](ready-functions.md#lists). `some` is
`any`, and `every` is `all`. There is no `reduce`: use `sum`, or a loop. For `[...a, ...b]`, see [Copies](copies.md).

```js
let prices = [5, 20, 12]
var sum = 0
for price in prices { sum += price }
print(sum)
let high = prices.filter((p) => p > 10)
print(high.get(0) ?? 0)
```

```output
37
20
```

A list is a copy when you give it to other code. In JavaScript both names would change:

```js
var a = [1]
var b = a
b.add(2)
print(a)
```

```output
[1]
```

## Objects

```javascript
const user = { name: "Ali", age: 30 };
user.age += 1;
const { name } = user;
```

```js
class User {
  name: string
  var age: int
}
let user = User(name: "Ali", age: 30)
user.age += 1
print("{user.name} {user.age}")
```

```output
Ali 31
```

An object with fixed fields is a [class](classes.md). For free keys, use a [map](maps.md): `{ "Ali": 30 }`. The keys need quotes.

## Loops

```javascript
for (let i = 1; i <= 3; i++) { }
for (const item of list) { }
for (const [key, value] of Object.entries(map)) { }
```

```js
for i in 1..2 { print(i) }
for item in ["a", "b"] { print(item) }
for key, value in { "x": 5 } { print("{key} {value}") }
```

```output
1
2
a
b
x 5
```

## `null` and `undefined`

```javascript
const city = user?.address?.city ?? "unknown";
```

```js
class User {
  city: string? = null
}
fn find(id: int): User? {
  if id == 1 { return User("Lahore") }
  return null
}
print(find(1)?.city ?? "unknown")
print(find(2)?.city ?? "unknown")
```

```output
Lahore
unknown
```

`?.` and `??` work as you know them. There is no `undefined`. Only types with `?` can be `null`. See [Null](null.md).

## Errors

```javascript
try {
  save();
} catch (e) {
  console.log(e.message);
}
throw new Error("The name is empty");
```

```js
fn save(name: string) fails {
  if name == "" { fail "The name is empty" }
}
save("") catch err { print(err.message) }
```

```output
The name is empty
```

For many lines, there is `try { ... } catch err { ... }`, without `( )`. A function says that it `fails`, and every call must handle it. See [Errors](errors.md).

## Async

```javascript
async function load() {
  const response = await fs.promises.readFile("a.txt", "utf8");
  return response;
}
```

```js
async fn load(): string fails {
  return try await file.read("a.txt")
}
try await file.write("a.txt", "Hello")
print(try await load())
```

```output
Hello
```

Forgetting `await` is an error in Asaan. `Promise.all([a(), b()])` is `await all(a(), b())`. See [Async](async.md).

## JSON

```javascript
const text = JSON.stringify(user);
const user = JSON.parse(text);
```

```js
class User { name: string }
let text = json.text(User("Ali"))
let user = try json.parse<User>(text)
print("{text} {user.name}")
```

```output
{"name":"Ali"} Ali
```

You say which type you expect, and Asaan checks it. See [JSON](json.md).

## Modules

```javascript
export function total() { }
import { total } from "./shop.js";
```

```text
export fn total() { }
import { total } from "./shop.an"
```

`import { total as shopTotal }` works too. See [More than one file](imports.md). Asaan has its own [packages](packages.md). Packages from npm cannot be used in Asaan code. A finished `.js` file for the browser can: see
[Raw JavaScript](#raw-javascript).

## The browser

In JavaScript you find an element, and change it. In Asaan you change a **value**, and everything on the screen that uses it changes too. There is
no `querySelector`, and nothing to keep in step. All words are in [Live screens](live-screens.md).

## Click

```html
<h1 id="label">Count: 0</h1>
<button id="add">Add</button>
```

```javascript
let count = 0;
document.getElementById("add").addEventListener("click", () => {
  count += 1;
  document.getElementById("label").textContent = `Count: ${count}`;
});
```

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
```

`state` is a value that the screen follows. It starts again when the page is loaded again.

## Typing

```javascript
input.addEventListener("input", () => {
  hello.textContent = `Hello ${input.value}`;
});
```

```js website
page "/" () allow public {
  state name = ""

  input(label: "Your name", bind: name)
  text("Hello {name}")
}
```

```visit
GET /
200 text/html
Your name
Hello
```

`bind` works in both ways: `name = ""` also empties the input. It is text, so for a number write `int.parse(name) catch 0`.

## Show and hide

```javascript
more.onclick = () => { details.hidden = !details.hidden; };
```

```js website
page "/" () allow public {
  state open = false

  button(if open { "Less" } else { "More" }, onClick: () => open = !open)
  if open { text("Here is the rest.") }
}
```

```visit
GET /
200 text/html
More
```

For only this, `accordion("More") { text("Here is the rest.") }` is shorter, and needs no JavaScript.

## Lists that change

```javascript
let fruits = ["Apple"];
function draw() {
  list.innerHTML = "";
  for (const fruit of fruits) {
    const row = document.createElement("li");
    row.textContent = fruit;
    row.onclick = () => { fruits = fruits.filter((f) => f !== fruit); draw(); };
    list.append(row);
  }
}
add.onclick = () => { fruits.push(input.value); input.value = ""; draw(); };
draw();
```

```js website
page "/" () allow public {
  state fruits = ["Apple"]
  state draft = ""

  fn add() {
    let clean = draft.trim()
    if clean == "" || fruits.contains(clean) { return }
    fruits.add(clean)
    draft = ""
  }

  form(onSubmit: add) {
    input(label: "Fruit", bind: draft)
    button("Add")
  }
  for fruit in fruits by fruit {
    row {
      text(fruit)
      button("Remove", kind: "plain", onClick: () => fruits = fruits.filter((f) => f != fruit))
    }
  }
}
```

```visit
GET /
200 text/html
Apple
Remove
```

`by fruit` says what makes each row different, as `key` does in React. No two rows may have the same one, so `add` does not take a fruit twice.

## Timers

```javascript
let seconds = 0;
const timer = setInterval(() => { seconds += 1; label.textContent = seconds; }, 1000);
clearInterval(timer);
setTimeout(() => { hello.hidden = true; }, 3000);
```

```js website
page "/" () allow public {
  state seconds = 0
  state running = false

  async fn start() {
    running = true
    while running {
      await sleep(1000)
      if running { seconds += 1 }
    }
  }

  heading("{seconds} seconds")
  button("Start", onClick: start, disabled: running)
  button("Stop", onClick: () => running = false, disabled: !running)
}
```

```visit
GET /
200 text/html
0 seconds
```

There is one word, `sleep`, for both. For something that repeats, [`timer`](keys-and-timers.md#every-second-timer) is shorter. `setTimeout` is `await sleep(3000)` and then the next line.

## `fetch` to your own server

```javascript
// the server
app.post("/price", (req, res) => {
  if (!["Small", "Big"].includes(req.body.size)) return res.status(400).json({ error: "We do not have this size" });
  res.json(req.body.size === "Big" ? 500 : 300);
});

// the browser
const response = await fetch("/price", {
  method: "POST",
  headers: { "Content-Type": "application/json" },
  body: JSON.stringify({ size }),
});
const price = await response.json();
if (!response.ok) { label.textContent = price.error; } else { label.textContent = `Rs ${price}`; }
```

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

You call the function of the server as a normal function. Asaan sends the values, checks their types on the server, and brings the answer back. `catch`
is needed, because the connection can break. Check everything in the `server fn`, because anybody can call it.

- **To show data from the start,** use `load items = getItems()` in place of `useEffect` with `fetch`.
- **Other programs can call you** through an [`api`](api.md).
- **To ask another website,** use `http.get` on the server, in a `server fn`. The browser itself cannot, for safety.

## Messages in a form

```javascript
form.addEventListener("submit", (event) => {
  event.preventDefault();
  if (!email.value.includes("@")) { problem.textContent = "Write a real email"; return; }
  problem.textContent = "";
});
```

```js website
page "/" () allow public {
  state email = ""
  state problem = ""
  state done = false
  computed ready = email.contains("@")

  fn send() {
    if !ready {
      problem = "Write a real email"
      return
    }
    problem = ""
    done = true
  }

  form(onSubmit: send) {
    input(label: "Email", bind: email)
    button("Send")
  }
  if problem != "" && !ready { alert(problem, kind: "bad") }
  if done { alert("Thank you", kind: "good") }
}
```

```visit
GET /
200 text/html
Email
Send
```

The message goes away as soon as the email is right, because `ready` changes while the visitor types. `preventDefault` is not needed.

## Another page

```javascript
location.href = "/thanks";
```

In a function of the page: `goTo("/thanks")`.

## `localStorage`, cookies and who the visitor is

Keep data on the server, in the [database](database.md). For accounts, Asaan has logins, and makes the cookies itself. When you do want `localStorage`,
use your own JavaScript, as below.

## Raw JavaScript

You can use your own JavaScript in a page. `script(js"...")` puts it there. Paste it as it is: `{ }`, `\` and `count++` are normal here.

```js website
page "/" (name: string = "Ali") allow public {
  raw(html"<p id='hello'></p><button id='add'>Add</button>")
  script(js"""
    const who = {{name}}
    let count = Number(localStorage.getItem("count") ?? 0)
    const show = () => { document.getElementById("hello").textContent = `${who}: ${count}` }
    document.getElementById("add").onclick = () => { count++; localStorage.setItem("count", count); show() }
    show()
    """)
}
```

```visit
GET /
200 text/html
<p id='hello'></p><button id='add'>Add</button>
```

- A value from Asaan has **two** brackets: `{{name}}`. It can be text, a number, a list, a map or an object, and it brings its own quotes. Write
  `const who = {{name}}`, not `'{{name}}'`. Text from a visitor cannot become code this way.
- Your own file: put `app.js` in the folder `public` next to your program, and write `script("/app.js")`.
- `<script>` inside `html"""..."""` works too, so you can paste a whole example from a website. A value cannot stand inside it.
- `onclick="..."` in a tag does not compile. Give the tag an `id`, as above.
- Scripts from other websites, such as `<script src="https://...">`, are blocked. Save the file in `public`.

Your JavaScript can call your own `api` with `fetch`:

```js website
api GET "/time/{city}" (city: string): string allow public {
  return "It is morning in {city}"
}

page "/" () allow public {
  raw(html"<p id='answer'>...</p>")
  script(js"""
    fetch("/time/Lahore")
      .then((response) => response.json())
      .then((answer) => { document.getElementById("answer").textContent = answer })
    """)
}
```

```visit
GET /time/Lahore
200 application/json
"It is morning in Lahore"

GET /
200 text/html
<p id='answer'>...</p>
```

**Take care:** do not use your own JavaScript to change parts that also use `state`. Asaan changes those itself. Give your code its own element in
`raw(html"...")`.

## What Asaan sends to the browser

- **A page without `state`, `bind` or an event** is plain HTML and CSS. It needs no JavaScript.
- **A page with them** gets the same finished HTML first, so the visitor sees it at once. Then two JavaScript files come: `browser.js`, with only the
  parts of Asaan that your program uses, and `app.js`, with the functions of your pages. A website with one button gets less than 10 KB.
- **A page with much code of its own** gets a file of its own, such as `page-3.js`. It comes only when a visitor opens that page.
- **For this page:** `button("Add", onClick: () => count += 1)` becomes a normal `<button>`, and `count += 1` becomes JavaScript that also changes the
  heading.
- **Your own `js"..."`** becomes its own file, only on the pages that use it.
- The code of a `server fn`, the database, `env`, and `private` and `secret` fields are never sent.

The page tells the browser to run only files of your own website. So text from a visitor can never run as a script.

## The words side by side

| JavaScript | Asaan |
|---|---|
| `useState`, `ref`, a variable with a `draw()` | `state` |
| `useMemo`, `computed` in Vue | `computed` |
| `useEffect` for a change, `watch` in Vue | `watch` |
| a component | [`view`](own-parts.md) |
| `children`, a slot | [`content: parts`](own-parts.md#a-part-with-other-parts-inside-parts) |
| `addEventListener("click", ...)` | `onClick:` |
| `addEventListener("submit", ...)` | `onSubmit:` |
| `input.value` | `bind:` |
| `string \| number` in TypeScript | [`string \| int`](one-of-several.md), with `is` or `match` |
| `function*` with `yield` | a [`fn` with the result `each int`](one-by-one.md) |
| `setTimeout` | `await sleep(1000)` |
| `setInterval` | [`timer 1000 { }`](keys-and-timers.md#every-second-timer), or `sleep` in a `while` |
| `keydown`, dragging | [`onKey`, `draggable` and `onDrop`](keys-and-timers.md) |
| `navigator.clipboard`, `window.print()`, `Notification` | [`copy`, `printPage`, `notify`](browser.md) |
| `window.innerWidth`, `matchMedia`, `navigator.onLine` | [`window.width`, `window.isDark`, `window.isOnline`](browser.md#the-window) |
| `URLSearchParams` with `history.pushState` | [`address state`](browser.md#a-value-in-the-address-address-state) |
| `mousemove`, `scroll`, `IntersectionObserver` and others | [`onMove`, `onScroll`, `onSeen` and others](events.md) |
| `document.getElementById("search").focus()` | [`as: search`](events.md#work-with-one-part-as), and `search.focus()` |
| `new WebSocket(...)` | the same in the browser, and a [`socket`](sockets.md) on the server |
| `fetch` to your server | a `server fn` |
| `Promise.all` | `await all(a(), b())` |
| `Promise.any` | `try await first(a(), b())`, see [Async](async.md#the-first-answer-wins) |
| `AbortSignal.timeout(2000)` | `try await within("2 seconds", a())` |
| `location.href = ...` | `goTo(...)` |
| `console.log` | `print`. In an event, it writes to the console of the browser |

`Date` is [`time`](time.md), `Math` is [`math`](ready-functions.md#numbers), and regular expressions are [patterns](ready-functions.md#patterns).

## What has no equal

| JavaScript | Asaan |
|---|---|
| events for the mouse and scrolling | only in `js"..."` |
| `localStorage` | only in `js"..."` |
| npm packages | nothing on the server. In the browser, one finished file in `public` |
