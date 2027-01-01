# The look of an app

The parts already look right on every phone. You choose the name, the icon and one color.

## Icon, first picture and color

```text
app.name("Tea House")
app.icon("logo.png")
app.color("#a63e14")
app.version("1.2.0")
```

- `app.icon` is a .png or .jpg beside your program, best 512 by 512. Asaan makes the round icon of the phone from it, and the first picture that is shown while the app starts. Without it, the icon is the first letter of the name.
- [Dates and times](time.md) use the clock of the phone. `app.zone("+05:00")` chooses another one.
- `app.color` is the main color: main buttons, switches, the open tab, and the first picture. The dark look gets a lighter one by itself. Without it, the color is green.

## Light and dark

The app follows the phone: when the phone is dark, the app is dark. To let the person choose in the app, use `darkMode`:

```js check
screen Main() {
  state dark = false

  title("Settings")
  darkMode(dark)
  switch(label: "Dark look", bind: dark)
}
```

![The app with the dark look switched on](../../website/public/phone/dark.webp)

With `darkMode`, your app decides, and not the phone. Press F4 to try both looks on your computer.

## Large letters, and Urdu

- **Large letters.** The app takes the size that the person chose in the settings of the phone. Rows and buttons grow with it. So keep the words on buttons short.
- **Urdu and Arabic.** Write the texts in your language. On a real phone, the parts start at the right side when the language of the phone is Urdu or Arabic. On your computer, they do it when the title is Urdu:

```js check
screen Main() {
  title("چائے گھر")
  heading("آج کی چائے")
  text("بادام اور شہد والا قہوہ")
  button("آرڈر", kind: "main", onClick: () => toast("شکریہ"))
}
```

![The app in Urdu. Everything begins at the right](../../website/public/phone/urdu.webp)

- **People who cannot see the screen.** The phone reads the texts aloud. So give each field and picture a `label` that says what it is.

## Loading and movement

Asaan does these things by itself:

- **A button that waits.** While its `async` function runs, a small ring turns in the button, and more taps do nothing. So nothing is saved or paid twice.
- **A screen that loads.** After about a third of a second, grey shapes with a quiet light show that something comes.
- **Lists.** New rows slide in, and rows that go slide out.
- **Large pictures** are first shown blurry, and then sharp.

A picture can grow into the next screen. Give it the same name with `moves` in both screens:

```text
image(tea.photo, label: tea.name, width: 30, moves: "photo-{tea.name}")   // in the first screen
image(tea.photo, label: tea.name, moves: "photo-{tea.name}")              // in the second screen
```

- When a person chose less movement in the phone, nothing moves, and the grey shapes stand still.
- The phone on your computer shows all these parts, but without movement. There the titles of the groups scroll with the list, the tour has no frame around a part, and a new screen opens when it is ready.

**Step by step:** [Finish your app](../tutorials/23-finish-your-app.md)
