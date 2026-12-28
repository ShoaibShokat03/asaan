# 8. A finished program, and going online

You make one `.exe` file from your website, and see how it goes on the internet behind Caddy.

## Step 1: a small site

You can use a website of the tutorials before. Here is a short one, `site.an`, in its own folder:

```js website file site.an
page "/" () allow public {
  heading(env("SITE_NAME") ?? "My site")
  text("This site runs from one file.")
}

test "calculating still works" {
  expect(1 + 1 == 2)
}
```

And its `.env` file, next to it:

```text file .env
SITE_NAME=Ali's first site
```

```visit
GET /
200 text/html
<p>This site runs from one file.</p>
```

## Step 2: check it

```text
asaan test site.an
asaan check site.an
```

```tests
ok    calculating still works

1 passed, 0 failed
```

Only go on when no test fails, and `check` shows no warnings:

```check
No mistakes found
```

## Step 3: build it

```text
asaan build site.an
```

It shows `Made site.exe`. This one file is your whole website, with the web server and the database inside. Start it:

```text
.\site.exe
```

You see the same lines as with `asaan run`. The program is now faster, and it does not need Asaan. Stop it with **Ctrl+C**.

What belongs to it:

| File | Take it to the server? |
|---|---|
| `site.exe` | yes |
| `.env` | yes, but use a safe way, and never put it in Git |
| `app.db` | only when you want to take your data along |
| `site.an` | no |

## Step 4: another port

Two programs cannot use the same port. Try another one:

```text
$env:PORT = 8090
.\site.exe
```

Now the address is http://localhost:8090. Close the terminal, and the setting is gone.

## Step 5: a server and a name

For the internet you need a computer that is always on, and a name for it:

1. Rent a server with 64-bit **Windows Server**. A small one is enough.
2. Rent a name, such as `example.com`. In its settings (DNS), add a line of the type `A` that points to the address of your server.
3. In the firewall of the server, open the ports **80** and **443**. Do not open 8080.

This costs money, and you give data to a company. Compare a few before you choose. Before you go on, read [Security](https://asaan.devatstack.com/guide/security).
Everybody can use what says `allow public`.

## Step 6: your program on the server

Copy `site.exe` and `.env` to `C:\site` on the server, and start it there:

```text
cd C:\site
.\site.exe
```

Open http://localhost:8080 **on the server**. You should see your page. From outside it is not possible yet, and that is right.

## Step 7: Caddy in front

Caddy is a free web server. It takes the visitors, does `https`, and passes everything on to your program. Get it on the server from its own website,
https://caddyserver.com. Put `caddy.exe` in `C:\caddy`, and make a file `Caddyfile` next to it, without `.txt` at the end:

```text
example.com {
    reverse_proxy localhost:8080
}
```

Write your own name instead of `example.com`. Then, in a second terminal:

```text
cd C:\caddy
.\caddy.exe run
```

Caddy gets a certificate for `https` by itself. After a moment, open `https://` with your name on another computer or on your phone. You should see your site.

If not, look at [When it does not work](https://asaan.devatstack.com/guide/online#when-it-does-not-work).

## Step 8: a new version

1. On your PC: change the code, run the tests, and build again.
2. On the server: stop the program with **Ctrl+C**, copy `app.db` as a safety copy, replace `site.exe`, and start it.

When you changed a class that is saved in a table, Asaan changes the table at the next start. When data could be lost, it does not start, and says what to do. Read
[When you change a class](https://asaan.devatstack.com/guide/database#when-you-change-a-class) before you do this with real data.

To start both programs with the computer, see [Keep it running](https://asaan.devatstack.com/guide/online#keep-it-running).

## What you know now

`asaan build`, the files that a server needs, ports, and Caddy for `https`.

You can now make programs and websites, and show them to others. The next tutorials add accounts, pages that change at once, and a chat.

**Next:** [Logins, and private notes](https://asaan.devatstack.com/tutorials/9-logins)
