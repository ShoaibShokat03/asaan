# 85. A QR maker

A guest asks for the Wi-Fi password. You hold up your phone, they scan it, and they are in. You make an app that makes these pictures, for websites, numbers and Wi-Fi.

Do [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) first.

## Step 1: a text becomes a picture

```js file qr.an
screen Main() {
  state words = ""

  title("QR maker")
  input(label: "Text or address", bind: words)
  if words.trim() == "" { text("Write something, and the code is here") }
  else { qr(words.trim(), label: "Your code") }
}
```

`qr` draws the picture while you type. Scan it with the camera of another phone. The picture is made in the app, and nothing goes to the internet.

## Step 2: website, phone, Wi-Fi

A QR code is only a text. The beginning of the text tells the phone what to do with it:

```js file qr.an
// In the text for Wi-Fi, these signs need a \ before them.
fn safe(text: string): string {
  return text.replace("\\", "\\\\").replace(";", "\\;").replace(",", "\\,").replace(":", "\\:")
}

fn codeOf(kind: string, first: string, second: string): string {
  let a = first.trim()
  if a == "" { return "" }
  return match kind {
    "Website" => if a.startsWith("http") { a } else { "https://{a}" }
    "Phone" => "tel:{a.replace(" ", "")}"
    "Wi-Fi" => "WIFI:T:WPA;S:{safe(a)};P:{safe(second)};;"
    else => a
  }
}

test "codeOf" {
  expect(codeOf("Website", "example.com", "") == "https://example.com")
  expect(codeOf("Wi-Fi", "Home", "a;b") == "WIFI:T:WPA;S:Home;P:a\\;b;;")
}

screen Main() {
  state kind = "Website"
  state first = ""
  state second = ""
  computed code = codeOf(kind, first, second)

  title("QR maker")
  choice(label: "What is it?", options: ["Website", "Phone", "Wi-Fi", "Text"], bind: kind)
  input(label: match kind {
    "Website" => "Address"
    "Phone" => "Number"
    "Wi-Fi" => "Name of the Wi-Fi"
    else => "Text"
  }, bind: first)
  if kind == "Wi-Fi" { input(label: "Password of the Wi-Fi", bind: second) }
  if code == "" { text("Write something, and the code is here") }
  else {
    qr(code, label: "Your code")
  }
}
```

| It begins with | The phone |
|---|---|
| `https://` | opens the website |
| `tel:` | calls the number |
| `WIFI:` | joins the Wi-Fi |

- `codeOf` makes the text. It is a normal function, so the test can check it.
- `match` gives a text for each kind. It also works for the label of the field.
- `safe`: in the text for Wi-Fi, `;` ends a part. A password with `;` in it would be cut. So it gets a `\` before it. **Each time you put the text of a person into a form with rules, think about the signs that mean something there.**

## Step 3: keep the good ones

```js file qr.an
// In the text for Wi-Fi, these signs need a \ before them.
fn safe(text: string): string {
  return text.replace("\\", "\\\\").replace(";", "\\;").replace(",", "\\,").replace(":", "\\:")
}

fn codeOf(kind: string, first: string, second: string): string {
  let a = first.trim()
  if a == "" { return "" }
  return match kind {
    "Website" => if a.startsWith("http") { a } else { "https://{a}" }
    "Phone" => "tel:{a.replace(" ", "")}"
    "Wi-Fi" => "WIFI:T:WPA;S:{safe(a)};P:{safe(second)};;"
    else => a
  }
}

test "codeOf" {
  expect(codeOf("Website", "example.com", "") == "https://example.com")
  expect(codeOf("Wi-Fi", "Home", "a;b") == "WIFI:T:WPA;S:Home;P:a\\;b;;")
}

class Code {
  id: int
  text: string
}

table codes of Code on phone {
  id: auto
  text: unique, max 700
}

screen Main() {
  state kind = "Website"
  state first = ""
  state second = ""
  computed code = codeOf(kind, first, second)
  state old = try await db.all<Code>(sort: "-id", take: 20)

  title("QR maker")
  choice(label: "What is it?", options: ["Website", "Phone", "Wi-Fi", "Text"], bind: kind)
  input(label: match kind {
    "Website" => "Address"
    "Phone" => "Number"
    "Wi-Fi" => "Name of the Wi-Fi"
    else => "Text"
  }, bind: first)
  if kind == "Wi-Fi" { input(label: "Password of the Wi-Fi", bind: second) }
  if code == "" { text("Write something, and the code is here") }
  else {
    qr(code, label: "Your code")
    row {
      button("Copy", onClick: () => {
        copy(code)
        toast("Copied")
      })
      button("Keep it", kind: "main", onClick: async () => {
        await db.insert<Code>(text: code) catch err { if err.kind != "duplicate" { fail err.message } }
        old = try await db.all<Code>(sort: "-id", take: 20)
        toast("It is in your list")
      })
    }
  }
  if old.length > 0 { heading("My codes", level: 2) }
  for one in old { item(one.text, onClick: () => Show(one).open()) }
}

screen Show(code: Code) {
  title("Code")
  qr(code.text, label: code.text)
  button("Share the text", onClick: () => share(code.text))
}
```

- `text: unique` keeps each code once. A second try gives the error `"duplicate"`. For the person, that is no problem: it is in the list. So the app only looks away for this one kind.
- `Show` makes the picture large, to hold it up.

A Wi-Fi password in this list can be read by everybody who has your open phone. For real secrets, see [Notes behind a lock](https://asaan.devatstack.com/tutorials/86-locked-notes).

## Common mistakes

| What you see | Why |
|---|---|
| another phone cannot read it | the text is too long. A short address gives large squares |
| the camera shows only a text | the beginning is missing, such as `https://` |

## Try it yourself

- Add "Email": `mailto:ali@example.com`.
- Add a name for each saved code, such as "Wi-Fi at home".

## What you learned

`qr`, texts with a meaning, making signs safe, and an error that is no problem.

Next: [Notes behind a lock](https://asaan.devatstack.com/tutorials/86-locked-notes).
