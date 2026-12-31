# Closing a website for a moment: `asaan pause`

You want to change something, and nobody may use the website meanwhile:

```text
asaan pause site.an "Back at 9 o'clock"
asaan resume site.an
```

The website does not have to stop. It sees the change within about a second, on all [cores](settings.md). After a restart it is
still paused, until `asaan resume`.

## Who sees what

- Visitors see a page with your text, on every address. The status is 503, so search engines come back later and forget nothing.
- Programs get the same text as JSON, also with status 503.
- Pictures and other files of the folder `public` stay. Its `.html` files do not.
- Open chats and live messages end. Their browsers try again until the website is back.
- `/-health` still answers `ok`: the program runs.
- [Jobs](jobs.md) and `every` wait, and go on after `asaan resume`. Nothing is lost. What is running already ends first.
- A [webhook](webhooks.md) gets 503, so the other company sends it again later.

## Look at it yourself

`asaan pause` shows a secret address, such as `/-look/39a4...`. Put it after the address of your website, and open it. That browser
sees the real website now. Do not give the address to others. After `asaan resume` it stops working.

## Your own page

```js website check
page "/" () allow public { heading("My shop") }

page 503 (message: string) allow public {
  heading("We are painting the shop")
  text(message)
}
```

`message` is the text of `asaan pause`. Without `page 503`, visitors see a simple page in your [layout](layout.md). If the database is
away meanwhile, use nothing from it in `page 503` and in the layout.

## Where to type it

Type it in the folder where you started the website, on the same computer. `asaan pause` writes the file `app.pause` there. With
[several servers and `SHARED_REDIS`](many-servers.md#one-pause-for-all), type it on any one, and all of them follow. This needs the next version
of Asaan, after 0.9.4. Before that, do it on each.

Is Asaan not on that server? Make the file `app.pause` yourself, with your text in the first line. Delete it to open the website.
Without `asaan pause` there is no secret address.
