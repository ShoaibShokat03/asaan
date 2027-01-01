# The window and the browser

These words are for websites. Where a [phone app](phone-sensors.md) can do the same, the word is the same.

## The window

```js website check
page "/" () allow public {
  if window.width < 600 { text("A small screen") } else { text("A large screen") }
  if !window.isOnline { text("You have no internet now.") }
}

app.start()
```

| Write | What it is |
|---|---|
| `window.width`, `window.height` | the size, in pixels |
| `window.isDark` | the visitor sees dark colors |
| `window.language` | the first language of the browser, such as `"ur-PK"` |
| `window.isOnline` | the internet is there |
| `window.isActive` | the page is in front, and not behind another tab |

- They work like a `state`: when one changes, the page follows.
- The server does not know them. So the first HTML is made for a large, light window (1024 x 768), in English, with internet. A moment later, the page has the real values.
- For most designs you do not need them. `row`, `grid` and `on phone { }` change with the size without any code in the browser.

## A value in the address: `address state`

```js website check
page "/" () allow public {
  address state tab = "all"

  row(gap: 2) {
    button("All", onClick: () => { tab = "all" })
    button("New", onClick: () => { tab = "new" })
  }
  text("You see: {tab}")
}

app.start()
```

A click on "New" makes the address `/?tab=new`. So the visitor can send this link to somebody, and the back button goes back to "All".

- It stands at the top of a `page`. Other pages can write: `goTo("/", tab: "new")`.
- The first value is not in the address.
- It can be a text, a number, `true` or `false`. For others, write the type, as for the [inputs of a page](pages.md).
- Everybody can write something else into the address. So check it, as each value from outside.

## Going back, a new tab, and leaving

```js website check
server fn seen(seconds: int) allow public { print("Somebody read for {seconds} seconds") }

page "/" () allow public {
  state seconds = 0
  timer 1000 { seconds += 1 }

  onLeavePage { await seen(seconds) catch e { } }

  button("Back", onClick: () => goBack())
  button("Help", onClick: () => goTo("/help", newTab: true))
}

page "/help" () allow public { text("Help") }

app.start()
```

- `goBack()` goes to the page before. When there is none in your website, it opens `/`.
- `onLeavePage` runs when the visitor goes to another page, or closes the tab. A `server fn` can still be called there. Phones sometimes close a page without telling it, so do not use it for something important.
- To ask "Do you want to leave?" in a form, use [`askToLeave: true`](forms.md).

## Copy, share, print, download

```js website check
page "/" () allow public {
  let bill = "Tea: 100\nBread: 50"

  text(bill)
  button("Copy", onClick: () => copy(bill))
  button("Share", onClick: () => share(bill))
  button("Print", onClick: () => printPage("Bill 12"))
  button("Download", onClick: () => download("bill.txt", text: bill))
}

app.start()
```

| Write | What it does |
|---|---|
| `copy(text)` | the person can paste the text anywhere |
| `share(text)` | shows the apps that can send the text. A browser that has none copies it, and says so |
| `printPage()` | prints the page, or saves it as a PDF. `printPage("Bill 12")` gives it a name |
| `download("list.csv", text: lines)` | saves the text as a file |
| `download("/files/prices.pdf")` | saves a file of your website |

## Messages, speaking and sound

| Write | What it does |
|---|---|
| `toast("Saved")` | a short message in the page |
| `notify("Tea is ready", text: "In the kitchen")` | a message of the browser, also when another tab is in front. The browser asks the visitor first. Without a yes, it is a `toast` |
| `speak("Your tea is ready")` | reads the text aloud, in the language of the page. `speak("")` stops |
| `sound.play("/done.mp3")`, `sound.stop()` | plays a file of the folder `public` |
| `sound.pause()`, `sound.play()` | stops for a moment, and goes on at the same place. This needs the next version of Asaan, after 0.9.5. |
| `sound.volume(50)` | how loud, from 0 to 100, also for the next sounds. An iPhone does not allow it. This needs the next version of Asaan, after 0.9.5. |
| `phone.buzz()` | a phone shakes for a moment. iPhones and computers do nothing |

Browsers allow sound only after the visitor has clicked something. `notify` works only while the page is open.

## Place, camera and microphone

```js website check
page "/" () allow public {
  state photo = ""
  state where = ""

  button("Take a photo", onClick: async () => { photo = await camera() ?? "" })
  button("Where am I?", onClick: async () => {
    let place = await phone.place()
    if place != null { where = "{place.latitude}, {place.longitude}" } else { where = "Not known" }
  })
  if photo != "" { image(photo, label: "Your photo") }
  text(where)
}

app.start()
```

| Write | What it gives |
|---|---|
| `await phone.place()` | an object with `latitude`, `longitude` and `within` (so many meters it can be wrong), or `null` |
| `await camera()` | a photo, or `null`. On a phone the camera opens, and on a computer a window to choose a picture |
| `await record()` | what the person said, or `null`. A button to stop is on the screen. After 2 minutes it stops by itself |

- `null` means: the visitor said no, or this device cannot do it. Always say in the page what to do then.
- A photo and a recording are a long text that begins with `data:`. You can show the photo with `image(photo)`, play the recording with `sound.play(recording)`, and give both to a `server fn`. The photo is made smaller, and the place where it was taken is not in it.
- For large files, use [an input for files](forms.md) and `Upload`.
- Browsers allow these only with `https`, and on your own computer.
