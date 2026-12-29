# Before and after each page: `before`, `after`

**This needs the next version of Asaan, after 0.9.2.** Until then, write the check at the start of each page.

Sometimes the same few lines must run for many pages: check something first, or write down who came. Write them once:

```js website check
before "/admin/*" (request) {
  if request.header("X-Office") == null { goTo("/") }
}

after (request) {
  log.info("Answer", path: request.path(), status: request.status())
}

page "/" () allow public { title("Home") }
page "/admin/orders" () allow public { title("Orders") }
```

- `before "/admin/*"` runs before `/admin` and before every address that starts with `/admin/`. Without an address it runs before all.
- `after` runs when the answer is ready.
- `allow` is still needed on each page. `before` can only close a page, and never open one: `allow` always counts too.

## Go on, or stop

At the end of `before`, the page opens. `return` ends it earlier, and the page opens too. To stop the visit, give an answer:

| Write | The visitor gets |
|---|---|
| `goTo("/")` | another page |
| `fail PublicError("Closed on Friday")` | this text, with status 400 |
| `status(403)` | the page for this status. Any number from 400 |
| `sendText("Closed")` | this text. `sendFile` and `sendPdf` too |

A mistake in `before` also stops the visit, with status 500. So a broken check never opens a page.

## Give something to the page

`request.give` puts a text on this visit, and `request.given` reads it. It is `null` when nobody gave it:

```js website check
before "/shop/*" (request) {
  request.give("shop", request.header("X-Shop") ?? "Main shop")
}
page "/shop/today" () allow public {
  heading(request.given("shop") ?? "No shop")
}
```

A visitor cannot send or change this value.

## In a group

In a [group](groups.md) you leave out the address. It is for everything in the group:

```js website check
group "/api" allow public limit 100 per minute {
  before (request) { print("Someone asks for {request.path()}") }
  api GET "/prices" (): [int] { return [10, 20] }
}
```

If the group has an address, it also counts for a page outside the group with an address that starts the same.

## Which one is first

The one with the shorter address runs first: `before`, then `before "/admin/*"`, then `before "/admin/orders/*"`. An outer group
runs before an inner group. With the same length, the one that is written first runs first. `after` goes the other way: the inner
one first.

A visit goes like this: `limit`, then `before`, then `allow`, then the page, then `after`.

`asaan routes site.an` shows for each address which `before` and `after` can run.

## What it is for

It runs for pages, `static page`, `api`, `socket`, `tool`, `webhook`, files in the folder `public`, and addresses that do not exist.

It does not run for:

- the styles and scripts of Asaan itself, `/-health`, and the question of a browser if another website may ask (CORS)
- a `server fn`, if `before` has an address. A `server fn` has no address of its own. `before` without an address runs for it. Asaan warns you if a page needs this.

In `after` the answer is ready. So it cannot use `goTo`, `status` or `sendText`. A mistake in it goes to the log, and the visitor sees nothing of it.
`auth.user()` gives the visitor in both, or `null`.
