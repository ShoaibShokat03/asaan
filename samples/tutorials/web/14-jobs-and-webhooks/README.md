# 14. Jobs and webhooks

You make a small shop part: a customer orders, a payment company says "paid", and the program does the rest in the background.

- A **job** is work in the background. The visitor does not wait for it.
- A **webhook** is a message from another company to your website.

## Step 1: an order, and a job

Make a file `orders.an`:

```js website file orders.an
class Order {
  id: int
  email: string
  paid: bool = false
}
table orders of Order { id: auto }

job sendThanks(id: int) retry 3 {
  let order = try await db.one<Order>(id)
  if order == null { return }
  print("To {order.email}: thank you for order {order.id}")
}

page "/" () allow public {
  heading("Order tea")
  form(to: "/order") {
    input(label: "Your email", name: "email", type: "email", required: true)
    button("Order")
  }
}

api POST "/order" (email: string email) fails allow public limit 10 per minute {
  let order = try await db.insert<Order>(email: email)
  sendThanks.add(order.id)
  goTo("/thanks")
}

page "/thanks" () allow public {
  heading("Thank you!")
}
```

Run it with `asaan run orders.an`, and order something. The page is there at once. A moment later, you see the line of the job in the terminal.

- `sendThanks.add(order.id)` puts the work in a queue. The queue is in the database, so it is not lost when the program stops.
- `retry 3` tries again after an error: after 10 seconds, 1 minute and 5 minutes.
- The job gets only the id, and reads the order itself. So it always has the newest data.

For now the job only prints. A real email comes in step 4.

## Step 2: the payment company calls you

The company shows you a secret. Until you have one, choose your own. Make a file `.env` next to `orders.an`:

```text file .env
PAYMENT_SECRET=only-for-trying-1234
```

Now add the class of the message, a second job, and the webhook. Order and thanks stay as they are, but the first mail goes out only after the payment:

```js website file orders.an
class Order {
  id: int
  email: string
  paid: bool = false
}
table orders of Order { id: auto }

class Payment {
  orderId: int
  amount: decimal
}

job sendThanks(id: int) retry 3 {
  let order = try await db.one<Order>(id)
  if order == null { return }
  print("To {order.email}: we have your money for order {order.id}")
}

job markPaid(id: int) retry 3 {
  let order = try await db.one<Order>(id)
  if order == null || order.paid { return }
  try await db.update<Order>(id, paid: true)
  sendThanks.add(id)
}

webhook "/payment" (event: Payment) secret env("PAYMENT_SECRET") {
  markPaid.add(event.orderId)
}

page "/" () allow public {
  heading("Order tea")
  form(to: "/order") {
    input(label: "Your email", name: "email", type: "email", required: true)
    button("Order")
  }
}

api POST "/order" (email: string email) fails allow public limit 10 per minute {
  try await db.insert<Order>(email: email)
  goTo("/thanks")
}

page "/thanks" () allow public {
  heading("Thank you! Please pay now.")
}
```

- Asaan checks the signature of each message with the secret. A false message never reaches your code.
- `markPaid` first looks if the order is already paid. So nothing bad happens when it runs twice. **Always write a job like this.**

## Step 3: play the payment company

Order something again. Then send the message yourself. A payment company makes a signature from the message and the secret. These lines for PowerShell do the same. Run them in a
second terminal:

```text
$secret = "only-for-trying-1234"
$body = '{"orderId":1,"amount":"500"}'
$hmac = New-Object Security.Cryptography.HMACSHA256 (,[Text.Encoding]::UTF8.GetBytes($secret))
$sign = [BitConverter]::ToString($hmac.ComputeHash([Text.Encoding]::UTF8.GetBytes($body))).Replace("-", "").ToLower()
Invoke-RestMethod http://localhost:8080/payment -Method Post -Body $body -ContentType "application/json" -Headers @{ "X-Signature" = $sign }
```

The terminal of the program should show that the money is there. Now change `"500"` to `"900"` in `$body`, and run only the last line again. The signature does not fit any more, so the
answer is 401.

With a real company, you give them the address of your website, such as `https://example.com/payment`. For Stripe and GitHub, add `from stripe` or `from github`. See
[Webhooks](https://asaan.devatstack.com/guide/webhooks#who-sends-it-from).

## Step 4: a real email, and work for every day

This is the complete program. It sends an email, and once a day it removes orders that nobody paid:

```js website check file orders.an
class Order {
  id: int
  email: string
  paid: bool = false
  createdAt: time
}
table orders of Order {
  id: auto
  createdAt: now
}

class Payment {
  orderId: int
  amount: decimal
}

job sendThanks(id: int) retry 3 {
  let order = try await db.one<Order>(id)
  if order == null { return }
  try await email.send(to: order.email, subject: "Order {order.id}", text: "Thank you! We have your money. Your tea is on the way.")
}

job markPaid(id: int) retry 3 {
  let order = try await db.one<Order>(id)
  if order == null || order.paid { return }
  try await db.update<Order>(id, paid: true)
  sendThanks.add(id)
}

job cleanUp() every "1 day" {
  let old = time.now.addDays(-7)
  try await db.delete<Order>(sql"paid = {false} and created_at < {old}")
}

webhook "/payment" (event: Payment) secret env("PAYMENT_SECRET") {
  markPaid.add(event.orderId)
}

page "/" () allow public {
  heading("Order tea")
  form(to: "/order") {
    input(label: "Your email", name: "email", type: "email", required: true)
    button("Order")
  }
}

api POST "/order" (email: string email) fails allow public limit 10 per minute {
  try await db.insert<Order>(email: email)
  goTo("/thanks")
}

page "/thanks" () allow public {
  heading("Thank you! Please pay now.")
}
```

Your email company gives you the settings of its mail server. Add them to `.env`:

```text file .env
PAYMENT_SECRET=only-for-trying-1234
EMAIL_HOST=smtp.example.com
EMAIL_PORT=587
EMAIL_USER=shop@example.com
EMAIL_PASSWORD=the-password-of-the-mail-server
EMAIL_FROM=shop@example.com
```

- The class has a new field `createdAt`. Delete the old `app.db` first. **This deletes your orders for trying.**
- `every "1 day"` starts the job by itself. It has no inputs.
- When the mail server is down, `retry 3` tries again later.

## Try it yourself

- Check in `markPaid` that the amount is right. Give `event.amount` to the job as a second input.
- Make a page with all orders that are paid. Protect it with `allow role("admin")`, as in [Logins](https://asaan.devatstack.com/guide/logins).

## What you know now

| Word | It means |
|---|---|
| `job name(...) retry 3 { }` | work in the background, tried again after an error |
| `name.add(...)` | puts the work in the queue |
| `every "1 day"` | starts by itself |
| `webhook ... secret env("...")` | a message from another company, with a checked signature |
| `email.send(...)` | sends an email |

More is in the guide: [Jobs](https://asaan.devatstack.com/guide/jobs), [Webhooks](https://asaan.devatstack.com/guide/webhooks) and [Sending email](https://asaan.devatstack.com/guide/email).

Next: [Your own package](https://asaan.devatstack.com/tutorials/15-package).
