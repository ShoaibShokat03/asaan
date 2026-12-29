# Messages for your users: `notify`

**This needs the next version of Asaan, after 0.9.2.**

"Your order is ready." One line puts a message in the page of a user, and sends it by email:

```js check
import { notify, newMessages, messagesFor, messagesSeen, Bell } from "asaan/notify"

class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

page "/login" () allow public { }

page "/" () allow user {
  let count = try await newMessages(user.id)
  Bell(count)
}

page "/messages" () allow user {
  for message in try await messagesFor(user.id) { text("{message.title}: {message.text}") }
}

api POST "/seen" () fails allow user {
  try await messagesSeen(user.id)
  goTo("/messages")
}

api POST "/ready" () fails allow user {
  try await notify(user.id, title: "Your order is ready", text: "You can get it now.", link: "/orders/7", email: user.email)
  goTo("/")
}
```

| Write | What it does |
|---|---|
| `notify(userId, title:, text:, link:, email:)` | saves the message. With `email`, it is also sent there |
| `newMessages(userId)` | how many the user did not see yet |
| `messagesFor(userId, take: 50)` | the newest first |
| `messagesSeen(userId)` | the user has looked at them |
| `Bell(count, to: "/messages")` | a link with the number |

- Set up [email](email.md) first. The email is a [job](jobs.md), so nobody waits for it, and it is tried again when it fails.
- A `link` leads only to a page of your website. For the email, set `SITE_URL`.
- Asaan makes the table `user_messages` by itself.
- For a bell that changes while the page is open, listen to the message `"messages of {user.id}"`. See [Live screens](live-screens.md).
- SMS, WhatsApp and phones are not there yet.
