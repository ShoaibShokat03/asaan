Write a website with a table of messages (id, text). A background job `remind` takes a text and saves it as a message. It is tried again 3 times when it fails. The api `POST /remind` for everybody takes `text` (1 to 100 letters) and puts the job into the queue. The page / shows all messages, for everybody.

## Answer

```js
class Message {
  id: int
  text: string
}
table messages of Message { id: auto }
job remind(text: string) retry 3 { try await db.insert<Message>(text: text) }
api POST "/remind" (text: string min 1 max 100) fails allow public { remind.add(text) }
page "/" () allow public {
  heading("Messages")
  for message in try await db.all<Message>() { text(message.text) }
}
```

## Tests

```js
test "the job works" {
  try await remind("Call Ali")
  expect((try await visit("/remind", json: { "text": "Call Sara" })).status < 300)
  expect((try await visit("/")).text.contains("Call Ali"))
  expect((try await visit("/remind", json: { "text": "" })).status == 400)
}
```
