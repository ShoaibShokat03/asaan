# Webhooks: messages from other companies

A payment company can call your website when a customer has paid. GitHub can call it when somebody changes the code. Such a call is a *webhook*.

```js website
class Payment {
  orderId: int
  amount: decimal
}

job markPaid(orderId: int) retry 3 {
  print("Order {orderId} is paid")
}

webhook "/payment" (event: Payment) secret env("PAYMENT_SECRET") {
  markPaid.add(event.orderId)
}
```

The company shows you a secret on its website. Put it in the file [`.env`](env.md):

```text
PAYMENT_SECRET=the-secret-of-the-company
```

## What Asaan does for you

- It checks the **signature** first. A signature proves that the message comes from the company, and that nobody changed it. A false message gets the status 401,
  and your code does not run.
- A message that comes twice runs your code once. With `X-Signature` and GitHub, two messages with exactly the same text count as one, for 30 days.
- After an error, the company can send the message again.
- Without the secret in `.env`, every message is refused, and you see a warning when the program starts.

## Who sends it: `from`

| The sender | Write |
|---|---|
| Stripe | `webhook "/stripe" (event: StripeEvent) from stripe secret env("STRIPE_SECRET") { }` |
| GitHub | `webhook "/github" (body: string) from github secret env("GITHUB_SECRET") { }` |
| Another name for the header with the signature | `from "X-Shop-Signature"` |
| Others | nothing. Asaan looks for `webhook-id` and `webhook-signature`, or `X-Signature` |

The signature must be HMAC-SHA256. Companies that sign in another way are not possible.

## The message

There is one input: the whole message.

- With a class, write only the fields that you need. The others are left out.
- With `string`, you get the text as it was sent.
- You can leave it out: `webhook "/ping" () secret env("KEY") { }`.
- `visitor.header("X-GitHub-Event")` gives a header of the message.

## Good to know

- The company does not wait long. Put slow work in a [job](jobs.md), as above.
- An error in the middle can start the same work twice. So check first if it is already done.
- `limit 60 per minute` works here too. `allow` is not needed, because the signature decides.
- The company must reach your website. So it only works [online](online.md), and not on `localhost`.

**Step by step:** [Jobs and webhooks](../tutorials/14-jobs-and-webhooks.md)
