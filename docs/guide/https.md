# HTTPS without another program

With `https`, nobody on the way can read or change what your site and its visitors send. Browsers show a warning without it, and
[logins](logins.md) need it.

There are two ways:

| Way | Good when |
|---|---|
| [Caddy](online.md) in front of your program | You want the easy way. It gets the certificate, and a new one in time, all by itself |
| `https` in your program, this page | You want only one program, and you have a certificate already or can get one |

Nobody outside the project has checked this part yet. For an important site, use Caddy.

## Try it at home

```text
asaan dev --https site.an
```

Asaan makes a certificate for `localhost`, only for this computer. The browser does not know it, so it warns you. Choose "Advanced", and then to go on. It asks
again when the certificate is a year old.

The certificate and its key are in the folder `%LOCALAPPDATA%\Asaan\https`. Windows does not trust them, and Asaan does not change that. Never use them for a real site.

## A real site

You need a **certificate** for your name. It is two files:

- the certificate itself, with the ones between it and the known ones. Its name is often `fullchain.pem` or ends with `-chain.pem`.
- the private key. Who has it can pretend to be your site. So never send it to anybody, and never put it in Git or in the folder `public`.

Then write in `.env`, next to your program:

```text
HTTPS_CERT=C:\cert\fullchain.pem
HTTPS_KEY=C:\cert\privkey.pem
HOST=0.0.0.0
HTTP_PORT=80
```

Start the program, and open `https://` with your name. Open the ports 80 and 443 in the firewall.

| Setting | For | Without it |
|---|---|---|
| `HTTPS_CERT` | the file with the certificate. This turns `https` on | no `https` |
| `HTTPS_KEY` | the file with the private key. Leave it out when the key is in the same file | |
| `HTTPS_PASSWORD` | the password of a `.pfx` file | none |
| `PORT` | the port for `https` | `443` |
| `HTTP_PORT` | a second port, mostly `80`. It only sends people to `https` | none |
| `HSTS_DAYS` | how long a browser remembers to use only `https`, 0 to 3650 days | 30 |
| `ACME_FOLDER` | a folder for the proof that the site is yours. See below | none |
| `HTTP2` | `off` uses only HTTP/1.1 | on |

- RSA and EC keys work. The key must not have a password.
- A `.pfx` file has both parts in one. Write only `HTTPS_CERT=C:\cert\site.pfx`, and its password in `HTTPS_PASSWORD`. PEM files are the better choice: Windows keeps the key for a
  moment while the program reads it. When the program is killed in that moment, only a key from PEM files is cleaned up at the next start.
- When something is wrong with the files, the program does not start, and says why.
- One program has one certificate. It can be for more than one name, such as `example.com` and `www.example.com`.

## A free certificate

Let's Encrypt gives free certificates. A program on your server asks for them, such as [win-acme](https://www.win-acme.com). Let's Encrypt then looks for a small
file on your site, as a proof that the name is yours. Your program can show it:

1. Make a folder, such as `C:\site\proof`. Write `ACME_FOLDER=C:\site\proof` in `.env`.
2. You have no certificate yet. So start your program one time with only `HOST=0.0.0.0`, `PORT=80` and `ACME_FOLDER`.
3. In win-acme, choose to save the proof in a folder, and give it `C:\site\proof`. Choose to save the certificate as PEM files.
4. Now write `HTTPS_CERT`, `HTTPS_KEY` and `HTTP_PORT=80` in `.env`, take `PORT` out, and start your program again.

Only the files in `.well-known\acme-challenge` in that folder can be seen from outside.

A certificate of Let's Encrypt ends after some weeks or months. win-acme gets a new one in time, and writes it over the old files. **You do not need to start your program again.** It looks at the
files every 30 seconds, and uses the new ones for new visitors. When the new files are not right, the old certificate stays in use, and the terminal shows the reason.

## What changes for your site

You change nothing in your code.

- [Cookies](server.md#cookies) and logins are only sent over `https`.
- Forms from an `http` page are refused, also from your own name.
- Browsers remember for 30 days that your site has `https`, and do not try `http` any more. This is called HSTS. So when you want to go back to `http`, set `HSTS_DAYS=0` and wait 30 days
  first. It is not sent for `localhost`, for a plain address such as `192.168.1.20`, or by `asaan dev --https`.
- The addresses in `sitemap.xml` start with `https://`.
- TLS 1.2 is used, and TLS 1.3 where Windows has it: Windows 11 and Windows Server 2022. Older ones are refused.
- [Sockets](sockets.md) work with `wss://`.

## HTTP/2

With `https`, browsers talk HTTP/2 to your site. Many pictures and files then come at the same time over one connection. You do nothing for it. Older programs still use
HTTP/1.1, and so do sockets. All [limits](settings.md#limits) are the same for both.

A visitor can ask for 100 things at once on one connection. The next ones wait. Who sends things only to keep the server busy loses the connection.

## Your private key

- It is never shown in a message or in the log.
- Windows needs it in its own key store for a moment. Asaan puts it there under a name such as `asaan-https-1234-1`, and removes it some milliseconds later. When
  the program is killed in exactly that moment, the next start removes it.
- The certificates between yours and the known ones are also in your Windows for that moment.

## When it does not work

| You see | Look at |
|---|---|
| "The private key does not belong to the certificate" | The two files are from different certificates |
| "The private key in ... has a password" | Save the key again without one, or use a `.pfx` file |
| "This website uses https" in the browser | You opened `http://` with the port of `https`. Write `https://` |
| The browser does not trust the site, but the certificate is right | The file has only your own certificate. Use the one with the full chain |
| Another program uses port 443 or 80 | Often it is IIS, the web server of Windows, or Caddy. Stop it, or use other ports |
