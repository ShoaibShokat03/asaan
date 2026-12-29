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
| `COMPANY_DATABASE` | where the [database of each company](companies.md#a-database-for-each-company) is. `*` is the number of the company, like `sqlite:data/*.db` | beside `db` |
| `SITE_URL` | the real address, for [search engines](layout.md#search-engines) | the address that the visitor uses |
| `SECRET_KEY` | signs [cookies](server.md#cookies). At least 16 letters | a new one at each start, so old cookies stop working |
| `LOG_REQUESTS` | `on` writes one line for each visit, without the part after `?` | off |
| `MAX_BODY_MB` | the biggest request without files, 1 to 1000 | 1 |
| `MAX_SECONDS` | the longest time for one answer, 1 to 3600 | 30 |
| `MAX_CONNECTIONS` | open connections at the same time, 10 to 50000 | 1000 |
| `DB_CONNECTIONS` | connections to each database, 1 to 32 | 4 |
| `NUMBERS_KEY` | opens the [page with the numbers](live-numbers.md) of your website. At least 20 letters | there is no such page |
| `SAVE_LOGS` | `off` writes no `app.log` | on |
| `API_DOCS` | `off` switches the [page of your apis](api.md#a-page-that-explains-your-apis-apidocs) off | what `app.start` says |
| `CORES` | how many [cores](#all-cores) your website uses, 1 to 64, or `all` | 1 |
| `SHARED_REDIS` | the Redis that [several servers](many-servers.md) share, like `redis://localhost:6379` | |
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

You can also write the settings in your code, once, outside of the pages:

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

A [Windows app](windows-apps.md#your-own-icon-name-and-version) has only `app.name`, `app.version`, `app.icon` and `app.maker`. A [phone app](phone-backend.md#ask-your-server) has also `app.color`, `app.id` and `app.server`.

You do not need `app.start()`. The website starts by itself. It is only the place for the settings. One setting can also stand alone: `app.port(3000)` is the same as
`app.start(port: 3000)`.

| In `app.start` | It means | The same setting in `.env` |
|---|---|---|
| `spa: true` | links [do not load the whole page again](pages.md#a-single-page-app) | |
| `port: 3000` | the port | `PORT` |
| `host: "0.0.0.0"` | other computers can open it too | `HOST` |
| `siteUrl: "https://shop.pk"` | the real address | `SITE_URL` |
| `name: "My shop"`, `about: "..."` | what [AI assistants](layout.md#ai-assistants-llmstxt) read about your website | `APP_NAME`, `APP_ABOUT` |
| `aiAgents: false` | asks AI programs to stay away | `AI_AGENTS=off` |
| `logs: true` | one line in the terminal for each visit | `LOG_REQUESTS` |
| `saveLogs: false` | no file for [`asaan logs`](commands.md#what-went-wrong-logs) | `SAVE_LOGS` |
| `apiDocs: "/docs"` | [a page that explains your apis](api.md#a-page-that-explains-your-apis-apidocs) | `API_DOCS` |
| `install: "icon.png"` | people can [keep the website on a phone](offline.md#install-the-website-on-a-phone) | |
| `maxConnections: 5000` | [how many connections](#many-visitors) can be open | `MAX_CONNECTIONS` |
| `dbConnections: 8` | [connections to the database](#many-visitors) | `DB_CONNECTIONS` |
| `connectionsPerVisitor: 200` | [open lines from one address](#many-visitors) | `CONNECTIONS_PER_VISITOR` |
| `socketMessages: 100`, `socketKb: 200` | [limits of a socket](#many-visitors) | `SOCKET_MESSAGES`, `SOCKET_KB` |
| `maxBodyMb: 10` | the biggest request without files | `MAX_BODY_MB` |
| `maxSeconds: 60` | the longest time for one answer | `MAX_SECONDS` |
| `zone: "+05:00"` | the clock for [dates and times](time.md#which-clock). In a program without pages: `app.zone("+05:00")` | |
| `cores: "all"`, `cores: 4` | use [all cores](#all-cores), or 4 of them | `CORES` |
| `trustedProxy: "127.0.0.1"` | the program in front of yours | `TRUSTED_PROXY` |
| `httpsCert: "a.pem"`, `httpsKey: "a.key"` | the files for `https` | `HTTPS_CERT`, `HTTPS_KEY` |
| `httpPort: 80`, `http2: false` | more for `https` | `HTTP_PORT`, `HTTP2` |

A setting from `.env` or from the terminal comes first. So the code has the normal value, and a server can have another one. Values can come from
[`env`](env.md): `app.start(port: env("MY_PORT"))`. Passwords and keys stay in `.env`, never in the code.

## The port

A port is a number that belongs to one program on a computer. `http://localhost:8080` means: this computer, the program on port 8080. Two
programs cannot use the same port. If the port is taken, you see a message that says how to choose another one. `asaan dev` looks for the next
free port by itself, unless you set `PORT`.

Good numbers for trying are 8080, 8081 and 3000. The normal port for websites is 80, or 443 for `https`. When
[Caddy](online.md) is in front, leave these to it, and let your program use 8080. When your program does [`https` itself](https.md), it uses 443.

## All cores

A computer has more than one core, and each core can work for itself. Your website normally uses one. With this line it uses all of them:

```js website
app.start(cores: "all")

page "/" () allow public { heading("Home") }
```

Asaan then runs one copy of your website for each core. You start and stop it as before. If a copy ends by mistake, it starts again.

| Your computer | Write |
|---|---|
| 1 or 2 cores, or little memory | nothing. One core is enough for thousands of visitors |
| 4 cores or more, and many visitors | `cores: "all"` |
| other programs need the computer too | a number, such as `cores: 2` |

These things work for all copies together: logins, cookies, `limit`, live messages, `sendAll`, the mistakes of forms, and [jobs](jobs.md). `every 1 hour { }`
runs in one copy only. Four things are different:

- Each copy has its own [cache](cache.md), so a value can be worked out once in each copy. `cache.remove` and `cache.clear` work for all.
- The lines of `fn main()` before the website starts run once in each copy.
- A form that comes back with mistakes keeps what the visitor wrote up to 16 KB, and not 64 KB.
- With SQLite, all copies read at the same time, but only one can write. For very many changes, use [PostgreSQL or MySQL](databases.md).

Each copy needs its own memory. `asaan dev` always uses one core.

## Many visitors

| Setting | Normal | Up to |
|---|---|---|
| `maxConnections` | 1000 open connections | 50000 |
| `dbConnections` | 4 to each database server or file | 32 |
| `connectionsPerVisitor` | 50 sockets and live messages from one address | 50000 |
| `socketMessages` | 50 messages in a second from one [socket](sockets.md) | 1000 |
| `socketKb` | 64 KB for one message | 1000 |

Many people in a school or office can have the same address. Then `connectionsPerVisitor` must be higher.

Change them only when you need it. More connections need more memory, and a database server has a limit of its own.

- Live messages and sockets keep a connection open. They can use four of every five connections, so that normal pages always have some.
- With [all cores](#all-cores), each copy has this many. With `cores: 4` and `dbConnections: 10`, your database gets up to 40.
- With SQLite, more connections only help with reading. Only one can write at a time.
- On Linux, each connection is an open file. Asaan asks for up to 65536 by itself, and your system can allow fewer.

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
| Open connections | 1000, or `MAX_CONNECTIONS` |

A visit that goes over a limit is stopped. That visitor sees "Something went wrong", and your terminal shows the line in your code. The website goes on for
everybody else.

For `https`, see [HTTPS without another program](https.md), or [Going online](online.md) with Caddy.
