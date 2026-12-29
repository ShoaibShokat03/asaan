# 89. An app in English and Urdu

Your mother reads Urdu, and your friend English. Both should like your app. You make one app in two languages, and the choice stays.

Do [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) first.

## Step 1: a list of words

```js file teaapp.an
// English on the left, Urdu on the right.
fn words(): {string: string} {
  return {
    "Tea House": "چائے گھر",
    "Our tea": "ہماری چائے",
    "Order": "آرڈر کریں",
    "Cups": "پیالیاں",
  }
}

// The text in the chosen language. Without a translation, the English one.
fn say(text: string, urdu: bool): string {
  return if urdu { words()[text] ?? text } else { text }
}

test "say" {
  expect(say("Order", true) == "آرڈر کریں")
  expect(say("Order", false) == "Order")
  expect(say("Something new", true) == "Something new")
}

screen Main() {
  state urdu = false
  state cups = 1

  title(say("Tea House", urdu))
  switch(label: "اردو", bind: urdu)
  heading(say("Our tea", urdu))
  stepper(label: say("Cups", urdu), min: 1, max: 9, bind: cups)
  button(say("Order", urdu), kind: "main", onClick: () => toast(say("Order", urdu)))
}
```

- `words` is a map: English on the left, Urdu on the right. All translations stand in one place, so you can give them to a person who knows the language well.
- `say` looks up the text. When a translation is missing, it shows the English one. An app with one English word is better than an app that stops.
- Websites have `translate` and `t"..."` for this. See [A website in two languages](https://asaan.devatstack.com/tutorials/44-two-languages). Apps do not have it yet, so here you build it. It is only one map and one function.

## Step 2: keep the choice

```js file teaapp.an
class Setting {
  id: int
  name: string
  value: string
}

table settings of Setting on phone {
  id: auto
  name: unique, max 50
}

async fn setting(name: string, normal: string): string fails {
  return (try await db.one<Setting>((one) => one.name == name))?.value ?? normal
}

// English on the left, Urdu on the right.
fn words(): {string: string} {
  return {
    "Tea House": "چائے گھر",
    "Our tea": "ہماری چائے",
    "Order": "آرڈر کریں",
    "Cups": "پیالیاں",
    "Settings": "ترتیبات",
    "Language": "زبان",
  }
}

// The text in the chosen language. Without a translation, the English one.
fn say(text: string, urdu: bool): string {
  return if urdu { words()[text] ?? text } else { text }
}

test "say" {
  expect(say("Order", true) == "آرڈر کریں")
  expect(say("Order", false) == "Order")
  expect(say("Something new", true) == "Something new")
}

// Both screens look at this object.
class Look { var urdu: bool }

screen Main() {
  load language = setting("language", normal: "en")
  state look = Look(language == "ur")
  let urdu = look.urdu
  state cups = 1

  title(say("Tea House", urdu))
  heading(say("Our tea", urdu))
  stepper(label: say("Cups", urdu), min: 1, max: 9, bind: cups)
  button(say("Order", urdu), kind: "main", onClick: () => toast(say("Order", urdu)))
  button(say("Settings", urdu), icon: "settings", onClick: () => Settings(look).open())
}

screen Settings(look: Look) {
  state chosen = if look.urdu { "اردو" } else { "English" }

  title(say("Settings", look.urdu))
  choice(label: say("Language", look.urdu), options: ["English", "اردو"], bind: chosen)
  button("OK", kind: "main", onClick: async () => {
    look.urdu = chosen == "اردو"
    try await db.save<Setting>(by: "name", name: "language", value: if look.urdu { "ur" } else { "en" })
    close()
  })
}
```

- The table `settings` has a row for each setting. `db.save(by: "name", ...)` makes it, or changes it when it is there.
- Both screens have the object `Look`. So the first screen changes its language when you come back.
- The names of the languages are never translated. Else somebody who chose the wrong one cannot find the way back.

## Step 3: numbers inside a sentence

```js file teaapp.an
class Setting {
  id: int
  name: string
  value: string
}

table settings of Setting on phone {
  id: auto
  name: unique, max 50
}

async fn setting(name: string, normal: string): string fails {
  return (try await db.one<Setting>((one) => one.name == name))?.value ?? normal
}

// English on the left, Urdu on the right.
fn words(): {string: string} {
  return {
    "Tea House": "چائے گھر",
    "Our tea": "ہماری چائے",
    "Order": "آرڈر کریں",
    "Cups": "پیالیاں",
    "Settings": "ترتیبات",
    "Language": "زبان",
    "\{n} cups are on the way": "\{n} پیالیاں راستے میں ہیں"
  }
}

// The text in the chosen language. Without a translation, the English one.
fn say(text: string, urdu: bool): string {
  return if urdu { words()[text] ?? text } else { text }
}

test "say" {
  expect(say("Order", true) == "آرڈر کریں")
  expect(say("Order", false) == "Order")
  expect(say("Something new", true) == "Something new")
}

// Both screens look at this object.
class Look { var urdu: bool }

screen Main() {
  load language = setting("language", normal: "en")
  state look = Look(language == "ur")
  let urdu = look.urdu
  state cups = 1

  title(say("Tea House", urdu))
  heading(say("Our tea", urdu))
  stepper(label: say("Cups", urdu), min: 1, max: 9, bind: cups)
  button(say("Order", urdu), kind: "main", onClick: () => toast(say("\{n} cups are on the way", urdu).replace("\{n}", "{cups}")))
  button(say("Settings", urdu), icon: "settings", onClick: () => Settings(look).open())
}

screen Settings(look: Look) {
  state chosen = if look.urdu { "اردو" } else { "English" }

  title(say("Settings", look.urdu))
  choice(label: say("Language", look.urdu), options: ["English", "اردو"], bind: chosen)
  button("OK", kind: "main", onClick: async () => {
    look.urdu = chosen == "اردو"
    try await db.save<Setting>(by: "name", name: "language", value: if look.urdu { "ur" } else { "en" })
    close()
  })
}
```

`\{n}` in a text is no value, but the three signs `{n}`. After the translation, `replace` puts the number there. In Urdu, it can stand in another place of the sentence. So do not join a sentence from pieces.

## From right to left

- On a real phone, the parts begin on the right side when the **phone** is set to Urdu. The choice in your app changes the words, and not the side.
- On your computer, a title in Urdu does it.

Most people have their phone in their own language, so it fits. Try your app on a phone in Urdu before you give it away.

## Common mistakes

| What you see | Why |
|---|---|
| a word stays English | the text in `words` must be the same, letter by letter |
| a text does not fit on a button | Urdu can be longer or higher. Use short words on buttons |

## Try it yourself

- Write a test that shows an error when a text in a list of all your texts has no translation.
- Add Punjabi.

## What you learned

A map as a dictionary, a setting that stays, and texts with places in them.

Next: [Your profile, with a photo](https://asaan.devatstack.com/tutorials/90-profile).
