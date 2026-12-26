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
| `CORES` | how many [cores](#all-cores) your website uses, 1 to 64, or `all` | 1 |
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

## The settings in your code: `app`

You can also write the settings in your code, outside of the pages:

```js website check
app.port(3000)
app.spa()

page "/" () allow public { heading("Home") }
```

Or all together:

```js website check
app.start(
  port: 3000,
  spa: true,
  name: "My shop",
  logs: true,
  maxBodyMb: 10
)

page "/" () allow public { heading("Home") }
```

A [Windows app](windows-apps.md#your-own-icon-name-and-version) has only `app.name`, `app.version`, `app.icon` and `app.maker`.

You do not need `app.start()`. The website starts by itself. It is only a short way to write many settings.

| Write | It means | The same setting in `.env` |
|---|---|---|
| `app.spa()` | links [do not load the whole page again](pages.md#a-single-page-app). `app.singlePage()` is the same | |
| `app.port(3000)` | the port | `PORT` |
| `app.host("0.0.0.0")` | other computers can open it too | `HOST` |
| `app.siteUrl("https://shop.pk")` | the real address | `SITE_URL` |
| `app.name("My shop")`, `app.about("...")` | what [AI assistants](layout.md#ai-assistants-llmstxt) read about your website | `APP_NAME`, `APP_ABOUT` |
| `app.aiAgents(false)` | asks AI programs to stay away | `AI_AGENTS=off` |
| `app.logs(true)` | one line in the terminal for each visit | `LOG_REQUESTS` |
| `app.maxBodyMb(10)` | the biggest request without files | `MAX_BODY_MB` |
| `app.maxSeconds(60)` | the longest time for one answer | `MAX_SECONDS` |
| `app.cores()`, `app.cores(4)` | use [all cores](#all-cores), or 4 of them | `CORES` |
| `app.trustedProxy("127.0.0.1")` | the program in front of yours | `TRUSTED_PROXY` |
| `app.httpsCert("a.pem")`, `app.httpsKey("a.key")` | the files for `https` | `HTTPS_CERT`, `HTTPS_KEY` |
| `app.httpPort(80)`, `app.http2(false)` | more for `https` | `HTTP_PORT`, `HTTP2` |

A setting from `.env` or from the terminal comes first. So the code has the normal value, and a server can have another one. Values can come from
[`env`](env.md): `app.port(env("MY_PORT"))`. Passwords and keys stay in `.env`, never in the code.

## The port

A port is a number that belongs to one program on a computer. `http://localhost:8080` means: this computer, the program on port 8080. Two
programs cannot use the same port. If the port is taken, you see a message that says how to choose another one. `asaan dev` looks for the next
free port by itself, unless you set `PORT`.

Good numbers for trying are 8080, 8081 and 3000. The normal port for websites is 80, or 443 for `https`. When
[Caddy](online.md) is in front, leave these to it, and let your program use 8080. When your program does [`https` itself](https.md), it uses 443.

## All cores

A computer has more than one core, and each core can work for itself. Your website normally uses one. With this line it uses all of them:

```js website
app.cores()

page "/" () allow public { heading("Home") }
```

Asaan then runs one copy of your website for each core. You start and stop it as before. If a copy ends by mistake, it starts again.

| Your computer | Write |
|---|---|
| 1 or 2 cores, or little memory | nothing. One core is enough for thousands of visitors |
| 4 cores or more, and many visitors | `app.cores()` |
| other programs need the computer too | a number, such as `app.cores(2)` |

These things work for all copies together: logins, cookies, `limit`, live messages, `sendAll`, the mistakes of forms, and [jobs](jobs.md). `every 1 hour { }`
runs in one copy only. Four things are different:

- Each copy has its own [cache](cache.md), so a value can be worked out once in each copy. `cache.remove` and `cache.clear` work for all.
- The lines of `fn main()` before the website starts run once in each copy.
- A form that comes back with mistakes keeps what the visitor wrote up to 16 KB, and not 64 KB.
- With SQLite, all copies read at the same time, but only one can write. For very many changes, use [PostgreSQL or MySQL](databases.md).

Each copy needs its own memory. `asaan dev` always uses one core.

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
