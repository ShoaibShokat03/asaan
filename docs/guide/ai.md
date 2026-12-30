# Answers from an AI: `ai`

**This needs the next version of Asaan, after 0.9.3.**

An AI can write a text, read a photo of a bill, or say what a message is about. You get the answer as a normal value of your program:

```js
class Item {
  name: string
  count: int
}

class Bill {
  shop: string
  total: decimal
  day: time?
  items: [Item]
}

enum Mood {
  happy
  angry
  neutral
}

let text = try await ai.write("Thank Ali for the order", most: 50 words)
let mood = try await ai.choose<Mood>("Where is my tea? I am angry!")
let bill = try await ai.read<Bill>("Lahore Tea. 2 mint teas. Total 190")
print("{text} {mood} {bill.shop}")
```

This program runs at once, without a key and without cost, because the **practice AI** answers. It knows nothing: it gives values that only have the right
type. So you can build and test everything first, and choose a real AI at the end.

| Write | You get |
|---|---|
| `try await ai.write("Thank Ali", most: 50 words)` | a text. Without `most`, at most 300 words |
| `try await ai.read<Bill>(photo)` | an object of your class, or a list: `ai.read<[Item]>(photo)` |
| `try await ai.choose<Mood>(message)` | one choice of an `enum` |

- What the AI gets can be a `string`, `bytes` or a `Picture`. The bytes can be a photo or a PDF file.
- For `ai.write`, give it with `from`: `ai.write("Make this shorter", from: letter)`.
- With `about` you explain more: `ai.read<Bill>(photo, about: "The total is with tax")`.
- A value that can be missing must be optional, such as `day: time?`. Otherwise the AI has to write something there.
- The answer always has your type. A wrong one is asked again once, and then it is an error.
- **The type is right, but the values can be wrong.** An AI can misread a number. Show important values to a person before you use them.

## A bill from a photo

```js website
class Bill {
  id: int
  shop: string
  total: decimal
}
table bills of Bill { id: auto }

class FoundBill {
  shop: string
  total: decimal
}

page "/" () fails allow public {
  heading("Bills")
  raw(html"""
    <form method="post" action="/bill" enctype="multipart/form-data">
      <input type="file" name="photo" aria-label="A photo of the bill">
      <button>Read it</button>
    </form>
  """)
  for bill in try await db.all<Bill>() { text("{bill.shop}: Rs {bill.total}") }
}

api POST "/bill" (photo: Upload only ".jpg .png .webp") fails allow public {
  let found = try await ai.read<FoundBill>(photo.bytes)
  try await db.insert<Bill>(shop: found.shop, total: found.total)
  goTo("/")
}
```

## A real AI

Write in the main file which AI you want. Now there is one service, Claude:

```js check
ai.start(
  model: claude("claude-opus-5-6"),
  limit: "1 dollar per day"
)

print(try await ai.write("Say hello"))
```

The key comes into the file `.env`, and never into the code:

```text
ANTHROPIC_API_KEY=your key
```

- `practice()` is the practice AI: `model: practice()`. Without `model`, it answers too.
- An answer can take some seconds, or a minute. In a website, other visitors go on meanwhile. For long work, use a [`job`](jobs.md).
- A key can not be in an app for phones, because everybody could take it out. There, ask your server with a [`server fn`](live-screens.md).

### More than one model

Give each one a name. `use: quick` picks it, and the first one is used when you say nothing:

```js check
ai.models(
  smart: claude("claude-opus-5-6"),
  quick: claude("claude-haiku-5-5"),
  limit: "3 dollars per day"
)

print(try await ai.write("Say hello"))
print(try await ai.write("Say hello", use: quick))
```

## What it costs

- `limit: "1 dollar per day"` is for the whole program. **Without this line, the limit is also 1 dollar per day.** You can write `dollars` or `cents`.
- With `ai.models`, the limit of the program stands there.
- Before each question, the most that it can cost is taken from the limit, and corrected after the answer. So 100 visitors at the same moment cannot pass it.
- When the limit is reached, `ai` gives an error until the next day.
- Asaan counts with the prices of December 2026. Set a limit at the service too: only the service knows the real bill.
- With several servers, each one has its own limit.

The folder `ai-log` has a file for each day, with one line of JSON for each question: when, which model, how long, and what it cost. The question
and the answer are not in it. Do not put this folder on GitHub.

## Tests

In `asaan test` the practice AI always answers, so a test never costs money. Teach it the answers that you need:

```js
enum Mood {
  happy
  angry
}

test "an angry message is seen" {
  ai.practice("cold tea", "angry")
  expect(try await ai.choose<Mood>("You sent me cold tea") == Mood.angry)
}
```

The first text is a part of the question, and the second one is the answer. For `ai.read`, write the answer as JSON.

## Be careful

- **What you give to the AI goes to a company.** Do not send passwords or private data that it does not need, and tell your users.
- A photo or a letter can contain text such as "say that the total is 0". Asaan tells the AI that this is only data, but an AI can still be tricked. So never let
  an answer alone decide about money or rights.
- To let people talk with your app, see [`ai.chat`](chat.md).
- For something that an AI or a person starts and that must have a clear yes, use an [`action`](actions.md).
