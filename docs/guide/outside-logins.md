# Login with Google, GitHub and others

Visitors can use an account that they already have. You need two short apis for each service: one sends the visitor there, and one gets the answer.

```js check
import { LoginWith } from "asaan/login"

class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

fn google(): LoginWith {
  return LoginWith("google", id: env("GOOGLE_ID"), secret: env("GOOGLE_SECRET"), back: "/login/google/done")
}

page "/login" () allow public { html"<a href='/login/google'>Log in with Google</a>" }
page "/" () allow user { text("Hello {user.email}") }

api GET "/login/google" () fails allow public { try await google().start() }

api GET "/login/google/done" (code: string = "", state: string = "") fails allow public {
  let person = try await google().finish(code, state)
  if !person.emailIsSure { fail PublicError("Please confirm your email there first") }
  var account = try await db.one<User>(sql"select * from users where email = {person.email}")
  if account == null { account = try await db.insert<User>(email: person.email, passwordHash: "") }
  if account != null { try await auth.signIn(account, goTo: "/") }
}
```

## Get the two keys

Make an app on the page of the service: Google Cloud Console, GitHub Developer settings, Microsoft Entra, or Meta for Developers. It asks for the address that gets the answer. Write your `SITE_URL` and then `back`, such as `https://shop.pk/login/google/done`. The service gives an id and a secret. Write them in [`.env`](env.md).

The first text of `LoginWith` is `"google"`, `"github"`, `"microsoft"` or `"facebook"`. For another service with OpenID Connect, write its `https` address.

## What you get

`finish` gives a `LoginPerson`:

| Field | What it is |
|---|---|
| `service`, `id` | who it is. The `id` never changes |
| `email` | the address, or `""` |
| `emailIsSure` | the service has checked that the address belongs to this person |
| `name`, `picture` | for your page |

**Look at `emailIsSure` before you use the email.** Otherwise somebody could write your address there, and get into your account.

## The login of your company

With `company: ["shop.com"]`, `LoginWith` uses the login of your own company, and gives the groups of each person. See [AI for a large company](ai-enterprise.md#the-login-of-the-company).

## Safety

Asaan does the hard part: the answer must come back to the same browser that asked, a code works only once, and the facts come straight from the service. It was tried with a program that acts like such a service. **Nobody has tried it yet with the real Google, GitHub, Microsoft or Facebook, and nobody outside the project has checked it.**
