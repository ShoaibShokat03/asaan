# 31. A contact page with an email

Almost every website needs a page where people can write to you. You make one that checks what people type, keeps each message in a database, and sends you an email.

You need to know pages and forms. They are in [A notes website](https://asaan.devatstack.com/tutorials/5-notes-website).

## Step 1: the form

```js website file contact.an
page "/" () allow public {
  menu("Noor Bakery") { darkMode() }
  section("Write to us", text: "We answer on the same day.") {
    form(to: "/send") {
      input(label: "Your name", name: "name", required: true)
      input(label: "Your email", name: "email", type: "email", required: true)
      textarea(label: "Your message", name: "text", rows: 5)
      button("Send")
    }
  }
}

api POST "/send" (name: string, email: string, text: string) allow public {
  print("{name}, {email}: {text}")
  goTo("/thanks")
}

page "/thanks" () allow public {
  heading("Thank you!")
  link("Back", to: "/")
}
```

Run `asaan dev contact.an`, open http://localhost:8080, and send a message. It is in your terminal.

- `form(to: "/send")` sends to `api POST "/send"`. The `name` of each field is the name of an input of the `api`.
- `goTo("/thanks")` opens another page. Now the visitor can load the page again, and the message is not sent twice.

## Step 2: check it on the server

`required` in the form helps honest people. But anybody can send something to your `api` without your form. So the `api` checks it again:

```js website file contact.an
page "/" () allow public {
  menu("Noor Bakery") { darkMode() }
  section("Write to us", text: "We answer on the same day.") {
    form(to: "/send") {
      input(label: "Your name", name: "name", required: true)
      input(label: "Your email", name: "email", type: "email", required: true)
      textarea(label: "Your message", name: "text", rows: 5)
      button("Send")
    }
  }
}

api POST "/send" (name: string min 2 max 60, email: string email, text: string min 10 max 2000) fails allow public limit 5 per minute {
  if text.contains("http") { fail PublicError("Please write without links", field: "text") }
  print("{name}, {email}: {text}")
  goTo("/thanks", flash: "Your message is on its way")
}

page "/thanks" () allow public {
  heading("Thank you!")
  link("Back", to: "/")
}
```

```visit
POST /send name=Sara&email=sara@example.com&text=Do you bake on Sunday?
303 /thanks

GET /thanks
200 text/html
Your message is on its way

POST /send name=S&email=sara&text=Hi
400 text/html
```

- `min 2 max 60` and `email` stand after the type. A wrong message never reaches your code.
- After a mistake, the visitor sees the form again, with everything that they typed and the reason below the field. The parts `input` and `textarea` do that by themselves.
- `fail PublicError("...", field: "text")` is for your own rules. Here it stops most messages of advertising programs.
- `limit 5 per minute` counts each visitor alone. More gives an error.
- `flash` is a text that the next page shows once.

## Step 3: keep the messages

Emails can get lost. A table does not:

```js website file contact.an
class Message {
  id: int
  name: string
  email: string
  text: string
  at: time
}

table messages of Message {
  id: auto
  name: max 60
  email: max 255
  text: max 2000
  at: now
}

page "/" () allow public {
  menu("Noor Bakery") { darkMode() }
  section("Write to us", text: "We answer on the same day.") {
    form(to: "/send") {
      input(label: "Your name", name: "name", required: true)
      input(label: "Your email", name: "email", type: "email", required: true)
      textarea(label: "Your message", name: "text", rows: 5)
      button("Send")
    }
  }
}

api POST "/send" (name: string min 2 max 60, email: string email, text: string min 10 max 2000) fails allow public limit 5 per minute {
  if text.contains("http") { fail PublicError("Please write without links", field: "text") }
  try await db.insert<Message>(name: name, email: email, text: text)
  goTo("/thanks", flash: "Your message is on its way")
}

page "/thanks" () allow public {
  heading("Thank you!")
  link("Back", to: "/")
}
```

`at: now` writes the time by itself. To read the messages, open a second terminal in the same folder, and type `asaan db contact.an`. Your browser shows the table.

## Step 4: send yourself an email

```js website file contact.an
class Message {
  id: int
  name: string
  email: string
  text: string
  at: time
}

table messages of Message {
  id: auto
  name: max 60
  email: max 255
  text: max 2000
  at: now
}

job tellOwner(id: int) retry 3 {
  let message = try await db.one<Message>(id)
  if message == null { return }
  let to = env("OWNER") ?? "owner@example.com"
  try await email.send(to: to, subject: "A message from {message.name}", text: "{message.text}\n\nAnswer to: {message.email}")
}

page "/" () allow public {
  menu("Noor Bakery") { darkMode() }
  section("Write to us", text: "We answer on the same day.") {
    form(to: "/send") {
      input(label: "Your name", name: "name", required: true)
      input(label: "Your email", name: "email", type: "email", required: true)
      textarea(label: "Your message", name: "text", rows: 5)
      button("Send")
    }
  }
}

api POST "/send" (name: string min 2 max 60, email: string email, text: string min 10 max 2000) fails allow public limit 5 per minute {
  if text.contains("http") { fail PublicError("Please write without links", field: "text") }
  let message = try await db.insert<Message>(name: name, email: email, text: text)
  tellOwner.add(message.id)
  goTo("/thanks", flash: "Your message is on its way")
}

page "/thanks" () allow public {
  heading("Thank you!")
  link("Back", to: "/")
}
```

The settings do not belong into the code. Make a file `.env` beside your program, with the values of your email company:

```text file .env
OWNER=owner@example.com
EMAIL_HOST=smtp.example.com
EMAIL_PORT=587
EMAIL_USER=shop@example.com
EMAIL_PASSWORD=the-password-of-the-mail-server
EMAIL_FROM=shop@example.com
```

```visit
POST /send name=Ali&email=ali@example.com&text=A cake for ten people, please
303 /thanks
```

- A mail server can be slow. So the work is in a `job`. The visitor sees the next page at once.
- `retry 3` tries three more times when it fails. The message itself is safe in the table.
- The job gets only the `id`, and reads the message again. So the queue stays small.
- The email comes **from** your own address, and the address of the visitor is in the text. Mail companies refuse an email that says it comes from somebody else.

Without a real mail server, the job fails, and your terminal says why. The page still works.

## Common mistakes

| What you see | Why |
|---|---|
| "To send email, set EMAIL_HOST in the .env file" | the file `.env` must be in the folder where you start the program |
| the email is in the spam folder | your email company must know your website. Look for "SPF" and "DKIM" in its help |
| status 429 | that is the `limit`. Wait a minute |

## Try it yourself

- Add a field `phone` that may stay empty: `phone: string?`.
- Add a `select` with "Question", "Order" and "Problem", and put it into the subject of the email.

## What you learned

Rules in the first line of an `api`, `PublicError` at a field, `limit`, `flash`, a table, and a `job` that sends an email.

Next: [A blog](https://asaan.devatstack.com/tutorials/32-blog).
