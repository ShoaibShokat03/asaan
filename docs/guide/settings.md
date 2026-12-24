# Settings of a website

These names are used by Asaan itself. Write them in the file `.env` next to your program, or give them to the terminal. The terminal wins.

```text
PORT=8081
SITE_URL=https://shop.example.com
SECRET_KEY=write-a-long-text-that-nobody-can-guess
```

| Setting | For | Without it |
|---|---|---|
| `PORT` | the port of the website, 1 to 65535 | `8080`, or `443` with `https` |
| `HOST` | which computers can open it | only this computer |
| `DATABASE_URL` | another database. [`db.connect`](database.md#other-databases) in the code comes first | `sqlite:app.db` |
| `DATABASE_PASSWORD` | the password of a database server | none |
| `SITE_URL` | the real address, for [search engines](layout.md#search-engines) | the address that the visitor uses |
| `SECRET_KEY` | signs [cookies](server.md#cookies). At least 16 letters | a new one at each start, so old cookies stop working |
| `LOG_REQUESTS` | `on` writes one line for each visit, without the part after `?` | off |
| `MAX_BODY_MB` | the biggest request without files, 1 to 1000 | 1 |
| `MAX_SECONDS` | the longest time for one answer, 1 to 3600 | 30 |
| `TRUSTED_PROXY` | the address of the program in front of yours, such as `127.0.0.1` | nobody is trusted |
| `HTTPS_CERT`, `HTTPS_KEY` | the files of the certificate. They turn [`https`](https.md) on | no `https` |
| `HTTPS_PASSWORD` | the password of a `.pfx` file | none |
| `HTTP_PORT` | with `https`: a second port that sends people to `https`, mostly `80` | none |
| `HSTS_DAYS` | with `https`: how long browsers use only `https` for your site, 0 to 3650 | 30 |
| `HTTP2` | with `https`: `off` uses only HTTP/1.1 | on |
| `ACME_FOLDER` | a folder for the proof that [a certificate](https.md#a-free-certificate) needs | none |
| `TRUSTED_PROXIES` | how many such programs are in front, for the limit on wrong passwords | 0 |

For one try in PowerShell:

```text
$env:PORT = 8081
asaan run site.an
```

In the older `cmd` window, write `set PORT=8081`. The setting is only there until you close the window. Your own settings work in the same way. See
[Settings and secrets](env.md).

## The port

A port is a number that belongs to one program on a computer. `http://localhost:8080` means: this computer, the program on port 8080. Two
programs cannot use the same port. If the port is taken, you see a message that says how to choose another one. `asaan dev` looks for the next
free port by itself, unless you set `PORT`.

Good numbers for trying are 8080, 8081 and 3000. The normal port for websites is 80, or 443 for `https`. When
[Caddy](online.md) is in front, leave these to it, and let your program use 8080. When your program does [`https` itself](https.md), it uses 443.

## Other computers and phones

At first, only your own computer can open the site. To try it on your phone in the same Wi-Fi:

```text
$env:HOST = "0.0.0.0"
asaan run site.an
```

Then open `http://` with the address of your PC and the port, such as `http://192.168.1.20:8080`. `ipconfig` shows the address, next to "IPv4
Address". Windows can ask if the program may use the network. Logins do not work in this way, because browsers keep the login only over `https` or on
`localhost`.

Do this only in a network that you trust, and never to put a site on the internet. For that, see [Going online](online.md).

## Limits

| Limit | |
|---|---|
| One request without files | 1 MB, or `MAX_BODY_MB` |
| One uploaded file | 5 MB, or what you [write in the `api`](uploads.md) |
| One file in `public` | 100 MB |
| Memory for one visit | 128 MB |
| Time for one visit | 30 seconds, or `MAX_SECONDS` |
| Work without a pause in one visit | 5 seconds |
| Open connections | 1000 |

A visit that goes over a limit is stopped. That visitor sees "Something went wrong", and your terminal shows the line in your code. The website goes on for
everybody else.

For `https`, see [HTTPS without another program](https.md), or [Going online](online.md) with Caddy.
