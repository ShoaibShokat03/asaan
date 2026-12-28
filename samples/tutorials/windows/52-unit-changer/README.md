# 52. Change units: meters, miles, pounds

How many pounds are 5 kilograms? You make a program that knows it for lengths and weights. You learn to write a part of a window once, and use it twice.

Do [A window with fields and buttons](https://asaan.devatstack.com/tutorials/50-window-with-fields) first.

## Step 1: lengths

```js file units.an
// How many meters one of these is.
const lengths = { "Meter": 1.0, "Kilometer": 1000.0, "Foot": 0.3048, "Inch": 0.0254, "Mile": 1609.344 }

fn change(value: float, from: string, to: string, units: {string: float}): float {
  return value * (units[from] ?? 1.0) / (units[to] ?? 1.0)
}

test "change" {
  expect(math.round(change(1.0, from: "Kilometer", to: "Meter", units: lengths)) == 1000)
}

window Main() {
  state typed = "1"
  state from = "Kilometer"
  state to = "Mile"
  computed number = float.parse(typed.trim().replace(",", ".")) catch null

  title("Units")
  size(420, 330)
  input(label: "How many?", bind: typed)
  row {
    select(label: "From", options: lengths.keys(), bind: from)
    select(label: "To", options: lengths.keys(), bind: to)
  }
  if number == null { text("Please write a number", color: "#b42318") }
  else { heading("{math.round(change(number, from: from, to: to, units: lengths), 4)} {to}", level: 2) }
}
```

- `lengths` says how many meters each unit has. To change a mile into feet, the program goes over the meter: times one, divided by the other. So each new unit needs only one number.
- `const` is for values that never change. Functions can use them.
- A field always gives text. `float.parse` makes a number from it. When that does not work, `catch null` gives `null`, and the window asks for a number.
- `replace(",", ".")` helps people who write `2,5`.

**Do not show an error while somebody still types.** An empty field is no mistake. A quiet line is enough.

## Step 2: weights, with the same part

The second tab needs the same fields again. Do not copy them. Make a `view`:

```js file units.an
// How many meters one of these is.
const lengths = { "Meter": 1.0, "Kilometer": 1000.0, "Foot": 0.3048, "Inch": 0.0254, "Mile": 1609.344 }
// How many kilograms.
const weights = { "Kilogram": 1.0, "Gram": 0.001, "Pound": 0.45359237, "Tola": 0.0116638 }

fn change(value: float, from: string, to: string, units: {string: float}): float {
  return value * (units[from] ?? 1.0) / (units[to] ?? 1.0)
}

test "change" {
  expect(math.round(change(1.0, from: "Kilometer", to: "Meter", units: lengths)) == 1000)
}

// What a person has typed and chosen on one tab.
class Work {
  units: {string: float}
  var typed: string
  var from: string
  var to: string
}

view Changer(work: Work) {
  let number = float.parse(work.typed.trim().replace(",", ".")) catch null

  input(label: "How many?", bind: work.typed)
  row {
    select(label: "From", options: work.units.keys(), bind: work.from)
    select(label: "To", options: work.units.keys(), bind: work.to)
  }
  button("Turn around", onClick: () => {
    let old = work.from
    work.from = work.to
    work.to = old
  })
  if number == null { text("Please write a number", color: "#b42318") }
  else { heading("{math.round(change(number, from: work.from, to: work.to, units: work.units), 4)} {work.to}", level: 2) }
}

window Main() {
  state length = Work(lengths, "1", "Kilometer", "Mile")
  state weight = Work(weights, "5", "Kilogram", "Pound")

  title("Units")
  size(420, 330)
  tabs {
    tab("Length") { Changer(length) }
    tab("Weight") { Changer(weight) }
  }
}
```

- `view Changer` is your own part. You use it like `text` or `button`.
- A `view` in a Windows app has no `state` of its own. So it gets an object with `var` fields, and the window keeps the object in a `state`. The same goes for each tab, so both remember what you typed.
- `bind: work.typed` joins a field with a field of the object.
- `tabs` shows one tab at a time.

## Common mistakes

| What you see | Why |
|---|---|
| "a `view` cannot have its own `state` yet" | put it in the window, and give it to the view |
| the window does not change after you change an object | the field must be `var` |
| both tabs show the same number | they got the same object. Each needs its own `Work(...)` |

## Try it yourself

- Add "Yard": it has 0.9144 meters.
- Add a third tab for areas. "Marla" has 25.29 square meters.
- Celsius and Fahrenheit do not work with one number each. Why? Write a function of its own for them.

## What you learned

Maps as data, `const`, `float.parse` with `catch`, a `view` with an object, and `tabs`.

Next: [Tip and bill](https://asaan.devatstack.com/tutorials/53-tip-and-bill).
