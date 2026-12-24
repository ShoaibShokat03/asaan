# Putting a website online

On your PC, only you can see your website. To show it to the world, you need three things:

1. **A server:** a computer that is always on, with a public address. You can rent one. In this version it must run 64-bit Windows, such as
   Windows Server.
2. **A name,** such as `example.com`. You rent it from a seller of domain names, and there you point it to the address of your server.
3. **Caddy:** a free program that stands between the internet and your program. It does `https`, so that nobody can read along. Asaan can also
   do [`https` itself](https.md), but then you must get the certificate. Caddy is easier.

```text
visitor  --https-->  Caddy (ports 80 and 443)  --http-->  your program (port 8080)
```

Read [Security](security.md) first. Without logins, everybody can use everything on your site.

The [last tutorial](../tutorials/8-online.md) goes through this step by step.

## 1. Make the finished program

```text
asaan test site.an
asaan build site.an
```

Copy `site.exe` to a folder on the server, for example `C:\site`. Copy your `.env` too, if you use one. The server does not need Asaan.

## 2. Start it on the server

```text
cd C:\site
.\site.exe
```

Leave `HOST` empty. Then only the server itself can reach your program, and every visitor must go through Caddy.

## 3. Start Caddy

Get Caddy from its own website, https://caddyserver.com. Make a file with the name `Caddyfile`, without an ending, in the same folder as
`caddy.exe`:

```text
example.com {
    reverse_proxy localhost:8080
}
```

Write your own name instead of `example.com`. Then run `caddy run` in that folder. When the name points to your server, and the ports 80 and 443
are open in the firewall, Caddy gets the certificate for `https` by itself, and keeps it up to date.

Your program still sees which site the request is for. Caddy passes that on, and Asaan needs it to refuse forms from other websites.

## Smaller pages

Asaan makes pages, JSON and the files in `public` smaller with gzip before it sends them, when the browser can read that. You write nothing for it. Pictures, video and very small answers go out as they are, because gzip does not help there. Answers to visitors who are signed in are not made smaller, so that nobody can guess a secret from the size.

## Keep it running

- The program stops when you close its window or sign out. The **Task Scheduler** of Windows can start it with the computer: choose "Run whether
  user is logged on or not" and "At startup", and set "Start in" to `C:\site`. Do the same for Caddy.
- To change the site: stop the program, replace `site.exe`, and start it again.
- Copy `app.db` to another computer often. Stop the program before you copy.
- Errors are written to the window of the program. To keep them in a file, start it like this: `cmd /c "site.exe > log.txt 2>&1"`.

## When it does not work

| You see | Look at |
|---|---|
| Caddy says 502 | Your program is not running, or it uses another port |
| The browser finds no such site | The name does not point to your server yet. This can take some hours |
| Caddy cannot get a certificate | The ports 80 and 443 are closed, or the name points somewhere else |
| A form gives status 403 | A proxy in between changed the name of the site (the `Host` header) |
| Every visitor has the address `127.0.0.1` | Set [`TRUSTED_PROXY`](settings.md) to `127.0.0.1`, so that your program believes what Caddy says |
| It works on the server but not outside | The firewall of the server or of the company where you rent it |
