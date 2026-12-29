# 74. There is a new version

You gave your program to twenty people. Then you find a mistake and repair it. How do they know? The program looks by itself, and says it in a friendly way.

Do [Share your app](https://asaan.devatstack.com/tutorials/17-share-your-app) first, and [The weather in a window](https://asaan.devatstack.com/tutorials/71-weather-window).

## Step 1: a small file on your website

Put a file `version.json` on your website. For each new version, you change it:

```json
{
  "version": "1.3.0",
  "address": "https://example.com/notebook",
  "news": "Searching is much faster"
}
```

## Step 2: the program looks there

```js file notebook.an
app.name("Notebook")
app.version("1.2.0")

const version = "1.2.0" // the same number as above

// What the website says about the newest version
class Newest {
  version: string
  address: string
  news: string
}

// "1.10.0" is newer than "1.9.3". As text it would be the other way around.
fn isNewer(a: string, b: string): bool {
  let one = a.split(".").map((part) => int.parse(part) catch 0)
  let two = b.split(".").map((part) => int.parse(part) catch 0)
  for i in 0..2 {
    let x = one.get(i) ?? 0
    let y = two.get(i) ?? 0
    if x != y { return x > y }
  }
  return false
}

test "isNewer" {
  expect(isNewer("1.10.0", "1.9.3"))
  expect(!isNewer("1.2.0", "1.2.0"))
  expect(!isNewer("1.2", "1.2.1"))
  expect(!isNewer("nonsense", "1.0.0"))
}

// Without internet: null. A hint must never disturb the work.
async fn newest(): Newest? {
  let address = env("UPDATE_ADDRESS") ?? "https://example.com/notebook/version.json"
  let reply = await http.get(address, timeoutMs: 5000) catch null
  if reply == null || reply.status != 200 { return null }
  return reply.json<Newest>() catch null
}

window Main() {
  state words = ""
  state hint: Newest? = null
  state asked = false

  timer 1000 {
    if asked { return }
    asked = true
    let found = await newest()
    if found != null && isNewer(found.version, version) && !(await isSkipped(found.version)) { hint = found }
  }

  title("Notebook {version}")
  size(520, 400)
  let new = hint
  if new != null {
    column(background: "#eaf6ee", padding: 2) {
      text("Version {new.version} is there: {new.news}")
      row {
        button("How do I get it?", onClick: () => About(new).open())
        button("Not this one", onClick: async () => {
          try await file.write("skipped.txt", new.version)
          hint = null
        })
      }
    }
  }
  textarea(label: "Notes", bind: words)
}

async fn isSkipped(number: string): bool {
  return (await file.read("skipped.txt") catch "") == number
}

window About(new: Newest) {
  state address = new.address

  title("Version {new.version}")
  size(440, 230)
  text(new.news)
  text("1. Close this program. 2. Open this address in your browser. 3. Start the setup. Your notes stay.")
  input(label: "Address", bind: address)
  button("Good", kind: "main", onClick: () => close())
}
```

- `isNewer` compares number by number. As texts, `"1.9.3"` would be more than `"1.10.0"`, because 9 comes after 1.
- The look happens one second after the start, and once. The window is there at once, also with slow internet.
- `newest` gives `null` when anything goes wrong. A person who writes notes in a train does not want to read about it.
- "Not this one" writes the number into a file. So the hint for 1.3.0 is gone, but 1.4.0 comes again.

To try it on your own computer, put `UPDATE_ADDRESS=http://localhost:8080/version.json` into the file `.env`, and start a small website that has this file in `public`.

## Why does it not install by itself?

Because a program that loads and starts other programs is dangerous. When somebody breaks into your website, they would be on all twenty computers. A hint, an address with `https`, and a click by a person are the safe way.

## Before each new version

1. Change the number in **both** places at the top.
2. Run `asaan test`.
3. Build the setup, and install it over the old version. Are the data still there?
4. Put the setup on your website.
5. **At the very end**, change `version.json`. Else people come too early.

## Common mistakes

| What you see | Why |
|---|---|
| the new version shows the hint too | the number in the program was not changed |
| nobody sees a hint | open the address of `version.json` in a browser. Is it there? |

## Try it yourself

- Add a menu "Help" with "Look for a new version". There, a person wants an answer in any case.
- Look only once a day: write the day into a file.

## What you learned

Comparing versions, a request that never disturbs, and the right order for a new version.

Next: [Bills as PDF](https://asaan.devatstack.com/tutorials/75-bills-as-pdf).
