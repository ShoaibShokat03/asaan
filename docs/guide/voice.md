# Speak with the AI: `voice`, `first` and `mood`

**This needs the next version of Asaan, after 0.9.4.**

```js website
class Tea {
  id: int
  name: string
  price: int
}
table teas of Tea { id: auto }

tool findTeas "Finds teas by name" (word: string max 50): [Tea] fails allow public {
  return try await db.all<Tea>((t) => t.name.contains(word), take: 10)
}

ai.start(
  rules: "You help customers of a tea shop.",
  voice: true
)

page "/" () allow public { ai.chat() }
```

The chat gets two buttons:

- **Hold to speak:** hold it, speak, and let go. Your words are written into the field and sent. Or press it once to begin and once more to end. It also works with the space bar.
- **Read aloud:** on, and every answer is read aloud. Off, and only answers to spoken questions are.

The voice starts with the first sentence, while the rest is still being written. It is silent as soon as you speak again.

## Settings

```js part
ai.start(
  rules: "You help customers of a tea shop.",
  voice: { language: "ur", speed: 1.1, style: "calm", speak: true }
)
```

| Setting | What it does |
|---|---|
| `language` | what the browser listens for: `"en"`, `"ur"`, `"de-CH"`. Without it, `"auto"`: the language of the browser |
| `speed` | how fast it speaks, 0.5 to 2 |
| `style` | `"friendly"`, `"calm"`, `"happy"` or `"serious"`: how the AI chooses its words |
| `speak` | `true`: "Read aloud" is on from the start. Each person can turn it off |
| `onlyHere` | `true`: the voice never leaves the device, see below |

The answer comes in the language of the question. An answer in Urdu letters is read by an Urdu voice, when the device has one.

The names of the buttons: `ai.chat(hold: "بولیں", aloud: "سنائیں")`.

## Where does the voice go?

The browser of each person listens and speaks, so it costs you nothing. Your server and the AI get only the written words.

But **many browsers send the sound to their own company** to turn it into words, for example Chrome to Google. Tell this to your visitors.

With `onlyHere: true`, the browser may listen only on the device itself. A browser that cannot do that says so, and the person writes. The first time, the browser may have to load the language, which can take some minutes. It also speaks only with voices that are on the device.

## A yes is still a click

When an [action](actions.md) asks, the question is read aloud, but the person must press the button. A voice from a television must not order anything.

## The app speaks first

Normally the AI only answers. With `first`, your app may say something by itself, for example that an order has arrived:

```js website
class User {
  id: int
  email: string
  passwordHash: string
}
table users of User { id: auto }

class Order {
  id: int
  userId: int
  state: string
}
table orders of Order { id: auto }

async fn news(user: User?): string? fails {
  if user == null { return null }
  let arrived = try await db.all<Order>((o) => o.userId == user.id && o.state == "arrived", take: 1)
  return if arrived.isEmpty() { null } else { "Your order {arrived[0].id} has arrived." }
}

ai.start(rules: "You help customers of a tea shop.", first: news)

page "/" () allow public { ai.chat() }
```

It is off until **the person** presses "May speak first" in the chat. Then the open page asks your function about every 10 minutes. `null` means: say nothing. The function gets the person who is signed in, or `null`. For news that are for everybody, write it without `user`: `async fn news(): string? fails`.

- At most 3 times a day, and never the same text twice in one talk.
- Never between 21:00 and 8:00 on the clock of the person, and not while the page is in the background.
- The text is yours, not from the AI, so it costs nothing. When the person answers, the AI knows what was said.
- With "Read aloud" on, it is also spoken. Many browsers allow that only after the person has clicked on the page.

## When somebody is angry or sad

`mood: true` in `ai.start` tells the AI to answer calmer, shorter and more kindly when the written words sound angry, sad or hurried. Without it, nothing of this happens.

It looks only at the words, not at the sound of the voice or the face. The AI is told not to name or save the feeling, and not to use it for selling or deciding. An AI can miss a rule, so do not build anything important on it.

## Good to know

- The microphone only works on `https://` and on `localhost`. The browser asks each person for permission.
- Not every browser can listen. Then the button is not there, and all else works.
- Words can be heard wrong, above all names and numbers. The person sees them in the chat.
- Which voices there are, depends on the device. So you cannot choose a woman, a man or an age, and there is no word like "Hello Shop" to wake it up.
- One sentence with two languages is often heard wrong.
