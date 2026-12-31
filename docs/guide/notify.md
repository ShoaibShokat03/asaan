# Messages for your users: `notify`

"Your order is ready." One line puts a message in the page of a user, and sends it by email, SMS, WhatsApp or to a phone:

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
| `notify(..., sms: "+923001234567")` | also as an [SMS](#sms) |
| `notify(..., whatsapp: "+923001234567")` | also by [WhatsApp](#whatsapp) |
| `notify(..., phone: code)` | also to an app on a [phone](#phones) |
| `sendSms(number, text)`, `sendWhatsApp(number, title, text)` | sends only this, now. It fails when the company says no |
| `newMessages(userId)` | how many the user did not see yet |
| `messagesFor(userId, take: 50)` | the newest first |
| `messagesSeen(userId)` | the user has looked at them |
| `Bell(count, to: "/messages")` | a link with the number |

- Set up [email](email.md) first. The email is a [job](jobs.md), so nobody waits for it, and it is tried again when it fails.
- A `link` leads only to a page of your website. For the email, set `SITE_URL`.
- Asaan makes the table `user_messages` by itself.
- Numbers start with `+` and the code of the country. Spaces and `-` are fine.
- When a company says no, for example because the number is wrong, it is not tried again. The reason is in the [log](commands.md#what-went-wrong-logs).

## In the language of each user

**This needs the next version of Asaan, after 0.9.4.**

The person who sends a message can have another language than the one who gets it. Put a `t` before the texts, and give the other words in a [`translate`](languages.md):

```js check
import { notify } from "asaan/notify"

class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User { id: auto }

translate "ur" {
  "Your order {number} is ready" => "آپ کا آرڈر {number} تیار ہے"
  "You can get it now." => "آپ اسے اب لے سکتے ہیں۔"
}

page "/login" () allow public { }

api POST "/ready/{buyer}/{number}" (buyer: int, number: int) fails allow user {
  try await notify(buyer, title: t"Your order {number} is ready", text: t"You can get it now.")
  goTo("/")
}
```

Ali uses the website in Urdu, so Ali gets the message in Urdu, also when an English user sends it. The email, SMS, WhatsApp and phone message have the same words.

- Asaan remembers the language of everybody who is signed in, in its own table `asaan_languages`. What a user chose with `setLanguage` counts more than what a browser asks for.
- Who was not signed in since you put this online gets the text as it is in your code.
- Write the text with `t` inside `notify(...)`. `let title = t"..."` before it is in the language of the sender, and `asaan check` warns you.
- The WhatsApp template is always the one of `WHATSAPP_LANGUAGE`. Only the title and the text in it change.
- For your own emails and other texts, use [`inLanguage`](languages.md#in-the-language-of-another-person).

## A bell that changes by itself

Write [`live`](live-data.md) in place of `let`. When a new message comes, the number changes while the page is open:

```
page "/" () allow user {
  live count = try await newMessages(user.id)
  Bell(count)
}
```

## Each user chooses the ways

Some want an email, and others only the message in the page. `chooseWays` saves it, and `notify` then leaves out what this user does not want:

```
api POST "/ways" (email: bool = false, sms: bool = false) fails allow user {
  try await chooseWays(user.id, email: email, sms: sms)
  goTo("/settings")
}
```

`messageWays(userId)` gives what they chose, for the ticks in your form: `email`, `sms`, `whatsapp` and `phone`. Who chose nothing gets everything. The message in the page is always there. Send important mail, such as a new password, with `email.send`, because nobody can switch that off.

## SMS

**Each SMS costs money.** So nothing is sent before you put the settings of a company into [`.env`](env.md). For [Twilio](https://www.twilio.com):

```
SMS_USER=AC...
SMS_PASSWORD=...
SMS_FROM=+15550001111
```

Most other companies work too, when they take a form over https. Write their address and the names of their fields. `TO`, `FROM`, `TEXT`, `USER` and `PASSWORD` stand for the values:

```
SMS_ADDRESS=https://sms.example.com/send
SMS_FIELDS=api_token=PASSWORD&mobile=TO&sender=FROM&message=TEXT
SMS_PASSWORD=...
SMS_FROM=MyShop
```

**Do not let strangers send as many as they like.** Put `limit 5 per hour` on an `api` that sends an SMS, or somebody can empty your account.

## WhatsApp

You need an account for the [WhatsApp Cloud API](https://developers.facebook.com/docs/whatsapp/cloud-api) of Meta:

```
WHATSAPP_PHONE_ID=...
WHATSAPP_TOKEN=...
WHATSAPP_TEMPLATE=order_ready
WHATSAPP_LANGUAGE=en
```

- WhatsApp takes a free text only within 24 hours after the person wrote to you. For all other messages you need a *template* that Meta has approved.
- The template has two places: `{{1}}` is the title, and `{{2}}` is the text with the link. Without `WHATSAPP_TEMPLATE`, a free text is sent.
- The person must have agreed to get messages.

## Phones

An app can get a message while it is closed. This goes through Firebase of Google. Set `FIREBASE_KEY_FILE=firebase.json`, see [Firebase](firebase.md). `phone:` is the code that the app got from Firebase.

SMS, WhatsApp and phones were tried with programs that act like these companies, and not yet with the real ones.
