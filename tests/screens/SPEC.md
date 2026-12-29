# How pages with JavaScript work

For people who change the compiler. The guide for users is `docs\live.md`.

| File | What it does |
|---|---|
| `src\browser.c` | Finds the pages that need JavaScript, and writes `app.js` from the checked program |
| `src\generate.c` | Writes the C code that makes the first page |
| `runtime\browser.js` | Follows values, draws parts, connects to the first page, calls the server, opens pages |
| `runtime\move.js` | Added to it only when a page uses `animate`: parts move when they go, and rows slide to their new place |
| `runtime\parts.h` | The HTML of each part on the server. `parts` in `browser.js` must make exactly the same |
| `runtime\web.h` | `an_live_...`: the data for the browser. `an_web_check_call`: who may call a `server fn` |
| `tests\screens` | `app.an` uses everything. `test.mjs` runs its JavaScript in node, on the small DOM of `dom.mjs` |

## The first page

A page or view is live when it has a `state`, `computed`, `load`, `watch`, an event or a `bind`, or uses such a view.
Other pages have no JavaScript. The server makes the whole HTML of a live page, and adds:

- `<!--[-->` and `<!--]-->` around each `if`, `match` and `for`, and around each item of a `for`,
- `<script type="application/json" id="an-data">` with the number of the page, the address of its files, and the
  values that the browser cannot work out alone: `load`, inputs, `user`, and `let` lines that its code reads.

`browser.js` runs the same page over this HTML and connects to it. When something is different, it warns in the
console and draws the page again. So numbers, rounding and text must be the same on both sides: `screen_test.c`
writes thousands of results of the server, and `test.mjs` compares them.

## app.js

`asaan show-c` shows it inside the C code. The shape is:

| Asaan | JavaScript |
|---|---|
| `state x = 0` | `const x = an.state(0)`, then `x.v` |
| `computed y = x * 2` | `const y = an.computed(() => an.mulInt(x.v, 2))` |
| `load z = f()` | `const z = p.load("z", TYPE)` |
| `text("{x}")` | `at.text({ text: () => an.show(x.v) })`: a function, because it reads a `.v` |
| `for a in list by a.id { }` | `at.for(() => list.v, (a) => a.id, (at, a) => { })` |
| `server fn f(a: int): string` | `const f = an.server("f", [["a", an.int]], an.string)` |

Only functions, classes and enums that the browser uses are written, and never `private` or `secret` fields.

## Calls

`POST /_an/call/<name>` with a JSON object of the inputs. Decimals travel as text and maps as lists of pairs, so that
nothing is rounded or put in another order. The answer is `{"ok":value}` or `{"fail":{"kind":"public","message":"..."}}`.
These must be right before any code of the program runs: the website that asks (`Origin`, `Sec-Fetch-Site`), the header
`x-an-home` with the address of our files, JSON, `allow`, and the type of each input. Another website cannot send that
header without asking first (CORS), and the answer is always no. Its value changes with each new version of the
program, so an old page that is still open gets 409 and loads again.
