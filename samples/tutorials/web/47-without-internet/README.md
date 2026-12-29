# 47. A website that opens without internet

First aid is needed in the mountains too, where no phone has a connection. You make a website that people can install like an app, and that opens without internet.

You need to know [your first website](https://asaan.devatstack.com/tutorials/4-first-website).

## Step 1: install it on a phone

Make a folder `public`, and put a square picture into it, with the name `icon.png`. 512 x 512 is a good size.

```js website file firstaid.an
app.start(name: "First aid", install: "icon.png")

layout (content: html) {
  row {
    link("Start", to: "/")
    link("Burns", to: "/burn")
  }
  raw(content)
}

page "/" () allow public {
  title("First aid")
  heading("First aid")
  text("Ambulance: 1122")
  text("Stay calm. Look if the place is safe for you.")
}

page "/burn" () allow public {
  title("Burns")
  heading("Burns")
  text("Hold it under cool water for 20 minutes. No ice, no oil.")
  text("For a large burn, call 1122.")
}
```

```visit
GET /
200 text/html
Ambulance: 1122

GET /burn
200 text/html
No ice, no oil
```

- `install` gives the website a name and a picture. Then Chrome offers "Install" in its menu. On an iPhone, people choose "Share", and "Add to Home Screen".
- After that, it opens from the home screen, without the bar of the browser.
- It is still your website. A change is there for everybody at once, without a store.

## Step 2: without internet

```js website file firstaid.an
app.start(name: "First aid", install: "icon.png")
offline "/"
offline "/burn"
offline "/note"

layout (content: html) {
  row {
    link("Start", to: "/")
    link("Burns", to: "/burn")
    link("My note", to: "/note")
  }
  raw(content)
}

page "/" () allow public {
  title("First aid")
  heading("First aid")
  text("Ambulance: 1122")
  text("Stay calm. Look if the place is safe for you.")
}

page "/burn" () allow public {
  title("Burns")
  heading("Burns")
  text("Hold it under cool water for 20 minutes. No ice, no oil.")
  text("For a large burn, call 1122.")
}

// This list lives in the browser, and not on the server.
saved state blood = ""

page "/note" () allow public {
  title("My note")
  heading("My note")
  input(label: "My blood group", bind: blood)
  text("It stays in this browser. Nothing is sent.")
}
```

```visit
GET /
200 text/html
My note

GET /note
200 text/html
My blood group
```

- `offline "/burn"` tells the browser to keep this page. With internet, people get the new one. Without it, they see the last one.
- **The person must open the website once with internet.** Nobody can keep what they never had.
- `saved state` stays in the browser, also after it is closed. It never goes to your server. That is right for something private, such as a blood group.

Try it: open all three pages, and press Ctrl+C where the server runs. Load a page again. It is still there.

## What works, and what not

| Without internet | |
|---|---|
| read a page with `offline` | yes |
| things that only live in the page: `state`, `saved state`, click and count | yes |
| send a form | no |
| ask a `server fn` | no. It fails with the kind `"network"`, so use `catch`, and say it to the person |
| a page with a login | no. It would stay on the computer after signing out |

It needs `https` online. On your own computer, `localhost` is enough.

## A website or an app?

| Take a website | Take a [phone app](https://asaan.devatstack.com/tutorials/18-phone-screens) |
|---|---|
| everybody should reach it with a link | it needs reminders, the steps, or the finger |
| it is mostly for reading | people use it every day |
| iPhones matter now | it must save much without internet |

## Common mistakes

| What you see | Why |
|---|---|
| Chrome does not offer to install | there is no `https`, or the picture is not square |
| the old page stays | with internet, the new one comes at the next visit. Load it once more |

## Try it yourself

- Add a page with the numbers of your family, kept in `saved state`.
- Show "You are offline" when a `server fn` fails with `"network"`.

## What you learned

`install`, `offline`, `saved state`, and when a website is enough.

Next: [Tests for a website](https://asaan.devatstack.com/tutorials/48-website-tests).
