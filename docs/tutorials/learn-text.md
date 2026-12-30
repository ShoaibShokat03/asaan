# Text: names, messages and labels

Text is a `string`. You use it for names, messages, addresses and everything else that people read.

## Put text together

```js
let first = "Ali"
let last = "Raza"
let full = "{first} {last}"
print(full)
print("{full} has {full.length} letters, with the space")
```

```output
Ali Raza
Ali Raza has 8 letters, with the space
```

Do not use `+` for text. Put the values into one text with `{ }`.

## What text can do

```js
let city = "  lahore "
print(city.trim())
print(city.trim().upper())
print(city.trim().capitalize())

let email = "Ali@Example.com"
print(email.lower())
print(email.contains("@"))
print(email.endsWith(".com"))
print(email.replace("Example", "work"))
```

```output
lahore
LAHORE
Lahore
ali@example.com
true
true
Ali@work.com
```

Each of these gives a **new** text. The old one stays as it is. So save the result: `let clean = city.trim()`.

## A part of a text

The first letter has the number 0:

```js
let code = "LHR-2026-0042"
print(code.slice(0, 3))
print(code.slice(-4))
print(code.split("-"))
print(code.split("-")[1])
```

```output
LHR
0042
["LHR", "2026", "0042"]
2026
```

- `slice(0, 3)` begins at 0, and stops before 3.
- `slice(-4)` gives the last four.
- `split("-")` cuts the text at each `-`, and gives a [list](learn-lists.md).

## Quotes and new lines

| Write | For |
|---|---|
| `\"` | a quote inside the text |
| `\n` | a new line |
| `\{` | a real `{` |

```js
print("Sara said: \"Tea, please\"")
print("Line one\nLine two")
```

```output
Sara said: "Tea, please"
Line one
Line two
```

## The same or not?

`==` looks at every letter, also big and small. So make both small first:

```js
let typed = "YES"
print(typed == "yes")
print(typed.lower() == "yes")
```

```output
false
true
```

## Text in columns

`padEnd` makes a text longer with spaces behind it, and `padStart` with spaces before it. So lines stand under each other:

```js
print("{"Tea".padEnd(12)}{"50".padStart(6)}")
print("{"Green tea".padEnd(12)}{"120".padStart(6)}")
```

```output
Tea             50
Green tea      120
```

## Real example: clean the names of a guest list

People write their names in every way. Before the cards are printed, the program makes them all look the same, and hides a part of the phone number:

```js
let guests = [
  "  ali RAZA , 0300-1234567",
  "SARA khan,0321-7654321 ",
  "zain   ahmed , 0333-5550001",
]

for guest in guests {
  let parts = guest.split(",")
  let words = parts[0].words().map((word) => word.lower().capitalize())
  let name = words.join(" ")
  let phone = parts[1].trim()
  let letters = words.map((word) => word.slice(0, 1)).join("")
  let hidden = "{phone.slice(0, 4)}-****{phone.slice(-3)}"
  print("{letters}  {name.padEnd(12)}  {hidden}")
}
```

```output
AR  Ali Raza      0300-****567
SK  Sara Khan     0321-****321
ZA  Zain Ahmed    0333-****001
```

`words()` cuts at the spaces, and forgets empty parts. `map` changes each word. More about `map` comes in [Work with lists](learn-list-work.md).

## Common mistakes

| You wrote | Write this |
|---|---|
| `'Ali'` | `"Ali"` |
| `"Hi " + name` | `"Hi {name}"` |
| `name.length()` | `name.length` |
| `name.trim()` alone on a line | `let clean = name.trim()` |

## Try it yourself

Make a user name from `"Sara Khan"`: small letters, a point between the names, such as `sara.khan`. One answer:

```js
let name = "Sara Khan"
print(name.lower().replace(" ", "."))
```

```output
sara.khan
```

**Next:** [Numbers](learn-numbers.md). More about this: [Text](../guide/text.md)
