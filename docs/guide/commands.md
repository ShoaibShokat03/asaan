# Commands

You type these in a terminal, in the folder of your program. On Windows, open the folder, click in the address bar, type
`powershell` and press **Enter**.

| Command | What it does |
|---|---|
| `asaan learn` | Opens the guide and the tutorials in your browser. See [Learn](#learn) |
| `asaan run hello.an` | Runs the program |
| `asaan dev hello.an` | Runs it, and starts it again after every change. See [See each change at once](#see-each-change-at-once-dev) |
| `asaan db site.an` | Shows the tables in your browser, to look at rows and change them. See [The database page](database-page.md) |
| `asaan parts site.an` | Shows [all parts of a page](own-parts.md#see-all-your-parts-asaan-parts), your own ones too, with the code to copy |
| `asaan dev --https site.an` | The same for a website, with [`https`](https.md#try-it-at-home) |
| `asaan new shop` | Makes a folder with a new website |
| `asaan new shop app` | The same with a phone app: a list, details, a form, settings and a dark look |
| `asaan phone app.an` | Puts an app on the [phone at the USB cable](phone-store.md#with-one-command), and shows what it prints. `asaan phone check` says if all is there |
| `asaan test hello.an` | Runs the [tests](tests.md) in it that a change can affect. All of them: `asaan test hello.an --all` |
| `asaan check hello.an` | Finds mistakes without running, and shows warnings |
| `asaan check --fix hello.an` | Also [repairs](#simple-mistakes-repair-themselves---fix) the simple mistakes |
| `asaan guide lists` | Shows [this guide in the terminal](#the-guide-in-the-terminal-guide), short |
| `asaan ai setup` | Writes the file that tells [AI tools](editor.md#ai-tools) how to write Asaan |
| `asaan routes site.an` | Shows all addresses of a website, and [who may use them](#all-addresses-routes) |
| `asaan map site.an` | Shows [the whole project in a few lines](#the-whole-project-in-a-few-lines-map), and where a name is used |
| `asaan mcp` | For [AI tools](editor.md#the-ai-tool-uses-asaan-itself-asaan-mcp): they check, test and look things up by themselves |
| `asaan logs site.an` | Shows the [errors and slow pages](#what-went-wrong-logs) of a website |
| `asaan testdata site.an` | Adds the rows of `testData { }` to the database. See [Test data](test-data.md) |
| `asaan pause site.an "Back at 9"` | Visitors see only this text, until `asaan resume site.an`. See [Closing a website for a moment](pause.md) |
| `asaan ai log site.an` | Shows if somebody changed [the log of the AI](ai-companies.md#the-log-asaan-ai-log) |
| `asaan ai export site.an log.csv` | Writes this log as a table. Some days: `--from 2027-01-01 --to 2027-01-31` |
| `asaan ai rules site.an` | Shows [what the AI was allowed](ai-enterprise.md#what-was-the-ai-allowed-on-3-may) since when. With a day, or two numbers for what changed |
| `asaan ai stop site.an "Why"` | Stops all AI of the website, until `asaan ai go site.an` |
| `asaan build hello.an` | Makes a finished program, `hello.exe` |
| `asaan build hello.an -o shop.exe` | The same, with another name |
| `asaan build windows shop.an` | The same as `asaan build shop.an`: an `.exe` for Windows |
| `asaan build setup shop.an` | Also makes [a setup](windows-apps.md#a-setup-for-other-people) for a program with windows |
| `asaan build apk shop.an` | Makes [an app for Android phones](phone-store.md#on-a-real-phone), `shop.apk` |
| `asaan build aab shop.an` | Makes the file for [the Play Store](phone-store.md#in-the-play-store), `shop.aab` |
| `asaan install android` | Gets [the tools for phone apps](phone-store.md#on-a-real-phone). Only once |
| `asaan key` | Makes your key for the Play Store. Only once |
| `asaan c-header shapes.h` | Shows how to use a [C library](c-libraries.md#from-a-header-file-c-header), from its header file |
| `asaan show-c hello.an` | Shows the C code that Asaan makes. Only for people who are curious |
| `asaan add github.com/user/shop` | Gets a [package](packages.md). Also: `asaan remove`, `install`, `update` and `packages` |
| `asaan format hello.an` | Writes the code in one style |
| `asaan version` | Shows the version |

After `build windows`, `build setup`, `build apk` and `build aab` you can leave the file out. Then it is `main.an`. All of them can have `-o` with another name.

You can also right-click an `.an` file and choose **Run with Asaan**.

Asaan always gets the main file. Files that it [imports](imports.md) are found by themselves.

## See each change at once: `dev`

While you write a website, start it with `asaan dev main.an`, and open it in your browser. After each save, the open page changes by itself.

- The page is not loaded again. The text that you typed and your place on the page stay.
- On Windows, each `state` keeps its value too. If you change the first value or the type of a `state`, only that one starts again.
- If your code has a mistake, the page shows it. The last good version keeps running until you repair it.
- A page with a script of your own is loaded again, because the script must start from the beginning.
- The program itself starts again. Values in the memory of the server are lost, and the database stays.

### How fast is my page?

In Chrome and Edge, `asaan dev` also writes how the open page does. These are the three numbers that Google looks at:

```text
Speed of /shop: the biggest thing is there after 0.4 s, good.
Jumps on /shop: 0.30, bad. The most: <form> "Name Order". Good is 0.10 or less.
Slow click on /shop: 864 ms, <button> "Show all". Good is 200 ms or less.
```

| Number | Good is | What helps |
|---|---|---|
| The biggest thing is there (LCP) | 2.5 s or less | a smaller [picture](images.md), and `first: true` for the big one at the top |
| Jumps (CLS) | 0.1 or less | a size for every picture, and a place for what comes later |
| A click gets its answer (INP) | 0.2 s or less | heavy work in a [`server fn`](live-screens.md#ask-the-server-server-fn) |

Your own PC is faster than the phone of a visitor. So a page that is slow here is much slower there. These numbers are only for you: a finished program does not
measure your visitors.

## Learn

`asaan learn` opens the website of Asaan, with this guide and the tutorials, at `http://localhost:27226`. It works on big and small screens. It has a search, a dark mode and a **Copy** button on every example. It is on
your computer, so you need no internet, and no other computer can open it. `asaan teach me` does the same.

| Command | What it does |
|---|---|
| `asaan learn` | Opens the first page |
| `asaan learn loops` | Opens the page about loops |
| `asaan learn --port 27300` | Uses another port |
| `asaan learn --to pages` | Only makes simple pages, in the folder `pages`. You can put this folder on a website |

On the page **Try it** you write code in the browser and run it. The code runs on your own computer, like every other program, so only run code that you
understand. It stops after 10 seconds, or when it writes too much. Only the browser that `asaan learn` opened can do this: the address in the terminal has
a key in it, so do not give that address to anybody.

It runs until you press **Ctrl+C** or close the window. If the port is taken, Asaan takes the next free one and shows you the address. Type `asaan learn` a
second time, and the same website opens again.

## The guide in the terminal: `guide`

```text
asaan guide                         all topics
asaan guide lists                   one topic, short
asaan guide lists "an empty list"   one part of it
asaan guide lists --all             the whole page
asaan guide "send email"            looks for the right part
```

It is this guide, for exactly your version of Asaan, and it works without internet.

## Run

`asaan run` checks the file, makes a program from it, and starts it. The first run after an update takes some seconds longer. After you
change the file, save it and run it again.

**Ctrl+C** stops a running program.

## Check

`asaan check` only looks for mistakes. It also warns about things that are allowed, but are probably not what you want:

```js
let count = 1
let _later = 2

fn price(): int {
  return 5
  print("done")
}
print(price())
```

```check
Warning: This line never runs, because the code before it always leaves
  in hello.an, line 6, column 3

    6 |   print("done")
      |   ^^^^^^^^^^^^^

  Help: Remove it, or move it up.

Warning: `count` is never used
  in hello.an, line 1, column 5

    1 | let count = 1
      |     ^^^^^

  Help: Remove it, or start its name with `_` to keep it.

No errors found
```

With warnings, the program still runs. Start a name with `_` to keep it without a warning. `asaan build` shows the same warnings.
`asaan run` does not.

### Simple mistakes repair themselves: `--fix`

```text
asaan check --fix shop.an

  shop.an, line 3: prnt -> print
  shop.an, line 5: ; removed
2 mistakes repaired
```

It repairs only what is sure: a wrong letter when no other name is as close, a missing `await`, and words and signs of JavaScript, PHP and Python that mean the same here, such as `True`, `elif`, `===` and `console.log`. All other mistakes are shown as always. It never adds or removes an `allow`, a `catch` or a check. Files in `packages` are not touched.

In your editor, the light bulb next to a mistake does the same.

### Is my website easy to use? `--web`

`asaan check site.an --web` looks at every page, and finds what makes it slow, or hard to use for people who hear it, for Google and for AI assistants:

- a picture in `html"..."` without a size, so that the page jumps when it comes, or without an `alt`
- a link or a button without a name, and an input without a label
- a page without a title or a [description](layout.md#search-engines)
- more than one main heading, and a heading that skips a level

```text
Warning: The page jumps when the picture /tea.jpg comes, because it has no size
  in site.an, line 6, column 7

  Help: Add: width='640' height='427'. Or let Asaan do it, with --fix.
```

`asaan check site.an --web --fix` writes the sizes of the pictures into your code. It changes nothing else: only you know the right words.

It reads your code, and does not open the page. So it can miss something, and it cannot see how fast the internet of a visitor is.

## Build

`asaan build` makes one `.exe` file. It is faster than `asaan run`, because more time is used to make it fast. It runs on other PCs
with 64-bit Windows, without Asaan. Files that your program reads, such as `.env`, are not in it, so copy them too.

The `.an` file is not in the `.exe`, but every text that you wrote in your code is, and other people can find it there. So keep passwords in
[`.env`](env.md), and not in the code.

If a program with this name is running, stop it first. Windows does not replace a running program.

## What makes my program slow? `profile`

```text
asaan profile report.an
```

The program runs as always. At the end, Asaan shows the lines that took the most time, how long the program only waited, and how much memory it used. Start with the first line of that list.

For a website, use it for a while and then press Ctrl+C.

## All addresses: `routes`

`asaan routes site.an` shows every page and api, who may use it, and where it is in your code. Look at the word `everybody` before you put a website online:

```text
GET     /             page  everybody        site.an, line 8
GET     /notes        page  signed-in users  site.an, line 12
DELETE  /notes/{id}   api   role "admin"     site.an, line 20
```

## The whole project in a few lines: `map`

`asaan map shop.an` shows what is in each file, with its line. So you, or your AI tool, do not have to read every file:

```text
shop.an
  5     page "/login" ()  allow public
  6     page "/orders" (word: string = ...)  allow user
  10    action pay(id: int) fails  allow user  "Pays an order"

data.an
  8     export class Order { id: int, userId: int, total: decimal }
  14    export table orders of Order, userId: owner
```

Before you change something, ask where it is used: a function, a class, a table, or one field.

```text
asaan map shop.an Order.total

data.an:11  Order.total: decimal
  Used in 2 lines:
  data.an:12  in export class Order
  parts/bills.an:3  in export fn sendBill
```

- The code must have no mistakes. If it has some, they are shown first.
- Parts of the files in `packages` are left out.

## What went wrong: `logs`

A website writes its errors, and pages that need longer than one second, into the file `app.log`, in the folder where it was started. `asaan logs site.an` shows them, the newest
last, and counts what happened many times. You can also give it the file: `asaan logs C:\sites\app.log`.

- Values of visitors are not in this file: no addresses with their values, no form fields, no cookies, tokens or passwords. In `fail "Card {card} refused"`, the log has `Card ... refused`.
- The file stays small. After 1 MB it becomes `app.log.old`, and a new one starts.
- `app.start(saveLogs: false)` or `SAVE_LOGS=off` switches it off.

## Words behind the command

Give a program some words when you start it:

```text
asaan run copy.an one.txt two.txt
```

`program.args` is the list of these words, here `["one.txt", "two.txt"]`:

```js check
for word in program.args { print(word) }
```

To start another program from your code, see [Running other programs](run-programs.md).

## Exit codes

A command gives a number to the system when it ends. Other tools can use it.

| Code | Meaning |
|---|---|
| 0 | Everything was fine |
| 1 | A mistake in the code, a failed test, or the program stopped with an error |
| 2 | A wrong command, or a file that cannot be read or written |

## If `asaan` is not recognized

Close the terminal and open a new one. A terminal that was open during the installation does not know the command yet.
