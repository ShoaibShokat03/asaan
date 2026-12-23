# Sending email

```js check
try await email.send(to: "ali@example.com", subject: "Hello", text: "Your order is ready")
```

## The settings

Asaan gives the email to a mail server. You get one from your email company. Write its settings in the file [`.env`](env.md):

```text
EMAIL_HOST=smtp.example.com
EMAIL_PORT=587
EMAIL_USER=shop@example.com
EMAIL_PASSWORD=the-password-of-the-mail-server
EMAIL_FROM=shop@example.com
```

| Setting | What it is |
|---|---|
| `EMAIL_HOST` | the name of the mail server |
| `EMAIL_PORT` | its port. Your email company tells you the number |
| `EMAIL_USER`, `EMAIL_PASSWORD` | the login for the mail server |
| `EMAIL_FROM` | the address that people see as the sender |

Never write the password in your code.

## In a website: use a job

A mail server can be slow, or down for a moment. Put the email in a [job](jobs.md). Then the visitor does not wait, and Asaan tries again after an error:

```js website check
class User {
  id: int
  email: string
  secret passwordHash: string
  role: string = "user"
}
table users of User {
  id: auto
  email: unique, max 255
}

job sendReady(to: string, order: int) retry 3 {
  try await email.send(to: to, subject: "Order {order}", text: "Your order {order} is ready.")
}

api POST "/ready" (address: string email, order: int) fails allow role("admin") {
  sendReady.add(address, order)
  goTo("/orders")
}
```

Only an admin can use this `api`. For that, it needs the class `User`. See [Logins](logins.md).

## Good to know

- Do not let visitors choose the address and the text freely. Others would use your website to send bad email.
- Set a [`limit`](server.md#not-too-many-requests-limit) on every `api` that sends email.
- Many email companies ask you to prove that the name after the `@` is yours. Without it, your email can land in the spam folder.
