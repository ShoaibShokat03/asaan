# Tokens: logins for phone apps

A browser keeps a login in a cookie. An app on a phone, or another program, uses a **token**: a long secret text that says who somebody is.

```js website check
class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

api POST "/token" (email: string, password: string): string fails allow public {
  return try await auth.token(email, password, days: 30)
}

api GET "/me" (): User allow token {
  return user
}

api DELETE "/token" () fails allow token {
  try await auth.endToken()
}
```

1. The app sends the email and the password once, and gets a token.
2. The app keeps the token in a safe place of the phone, and never the password.
3. With each request, it sends the token in a header:

```text
Authorization: Bearer the-token
```

| Write | It means |
|---|---|
| `auth.token(email, password, days: 30)` | checks the password, and makes a token for 30 days |
| `allow token` | only with a good token. `user` is the person, as in `allow user` |
| `auth.endToken()` | this token does not work any more. This is "sign out" |

Without a good token, the answer has the status 401. Then the app should ask for the password again.

- Everybody who has the token can do what the user can do. So use it only over [`https`](online.md), and never print it.
- `secret` fields, such as `passwordHash`, are never sent.
- The app can also use the tickets of another service, such as [Supabase](supabase.md#your-users-sign-in-with-supabase): `app.tokens(ownerOf)`.
- For pages in a browser, use [`allow user`](logins.md). There, the cookie is safer.

**Step by step:** [An api for a phone app](../tutorials/13-mobile-api.md)
