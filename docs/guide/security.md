# Security

Many websites are attacked by programs that try every site they find. This page shows what Asaan does for you, and what you must do yourself.

## Done for you

| Danger | What Asaan does |
|---|---|
| A visitor types SQL (*SQL injection*) | Values in `sql"..."` are sent apart from the command. Plain text is refused |
| A visitor types HTML or a script (*XSS*) | All text on a page is made safe. Values are refused where code could run |
| A link such as `javascript:...` | It becomes `#` |
| Scripts that still got into a page | The page tells the browser not to run them |
| A form on another website sends to your site (*CSRF*) | It is refused with status 403. Only `GET` is allowed |
| `goTo` leads to another website | Refused |
| A visitor asks for `../../secret.txt` | Pages can only use files in your folder, and never `.env`, code or databases |
| A visitor types a command (*command injection*) | [`program.run`](run-programs.md#text-from-a-visitor) uses no command line that is read as commands. Each text stays one word |
| Too big or too many requests | There are limits for size, time and connections |
| Wrong or missing inputs | Every input is checked before your code runs |
| Errors show secrets | A visitor only sees a number. The message stays in your terminal |
| A page is public by accident | Without `allow` the program is refused |
| Somebody steals the database | Passwords are only there as a hash. See [Logins](logins.md) |
| Somebody tries many passwords | `auth.check` stops after too many wrong tries |
| A user opens the rows of another one | With [`owner`](logins.md#rows-that-belong-to-someone), a forgotten check does not compile |
| A false message of a "payment company" | A [webhook](webhooks.md) checks the signature first |

```js website
page "/" (name: string = "") allow public {
  text("Hello {name}")
}
```

```visit
GET /?name=%3Cscript%3Ealert(1)%3C/script%3E
200 text/html
<p>Hello &lt;script&gt;alert(1)&lt;/script&gt;</p>
```

## What you must do

- **Check what the visitor sends.** Asaan checks the type, not the meaning. A `count` can be -5, and a text can be very long.
- **`GET` only reads.** Everything that changes data is `POST`, `PUT`, `PATCH` or `DELETE`.
- **Use `PublicError` with care.** Everybody can read its message. Never put `err.message` of another error in it.
- **Choose who may come in.** Write `allow user` or `allow role("admin")` on everything that is not for all people.
- **Set a [`limit`](server.md#not-too-many-requests-limit)** on an `api` that sends email or saves files.
- **Keep secrets in [`.env`](env.md),** not in your code, and never in Git.
- **Do not print secrets.** The terminal and its logs can be read by others.
- **Use [C libraries](c-libraries.md) only when you must.** A mistake in C code can stop the whole website, or let somebody in. Search for `unsafe` to find
  all these places.
- **Set limits.** Write `limit 100` in your SQL, and `max` in your tables.
- **Use `https`** when the site is online. See [Going online](online.md) and [HTTPS](https.md).
- **Make copies of your data,** and keep one on another computer.

## Do not use it for this yet

Nobody outside the project has checked the security of Asaan. So do not use this version for:

- payments, health, or the secrets of a company
- private data of many people

Use it to learn, to try things out, and for small sites where a mistake does no big harm.
