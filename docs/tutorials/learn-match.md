# Many choices: `match`

When one value has many possible answers, `match` is shorter and clearer than a long row of `else if`. Other languages call it `switch`.

## Choose by a number

```js
let day = 6
let name = match day {
  1 => "Monday"
  2 => "Tuesday"
  3 => "Wednesday"
  4 => "Thursday"
  5 => "Friday"
  6, 7 => "Weekend"
  else => "There is no day {day}"
}
print(name)
```

```output
Weekend
```

- Each line has a value, `=>`, and the answer.
- `6, 7` means: 6 or 7.
- `else` is for everything that is left. It comes last.
- Only one line runs. You need no `break`.

## From one number to another

```js
let marks = 72
let grade = match marks {
  80..100 => "A"
  60..79 => "B"
  40..59 => "C"
  0..39 => "Failed"
  else => "Not possible"
}
print("Grade {grade}")
```

```output
Grade B
```

`60..79` has both ends in it.

## Choose by a text, and do something

A line can also do something. For more than one thing, use `{ }`:

```js
var light = "red"
match light {
  "red" => print("Stop")
  "yellow" => print("Get ready")
  "green" => {
    print("Look left and right")
    print("Go")
  }
  else => print("The light is broken")
}
```

```output
Stop
```

## Real example: the price of a parcel

A courier has three zones, and a fast and a normal way. `match` finds the price of the zone, and a small `if` does the rest:

```js
class Parcel {
  to: string
  kilos: int
  fast: bool
}

let parcels = [
  Parcel("Lahore", 2, false),
  Parcel("Karachi", 1, true),
  Parcel("Gilgit", 5, false),
  Parcel("London", 1, false),
]

for parcel in parcels {
  let zone = match parcel.to {
    "Lahore", "Kasur", "Sheikhupura" => 1
    "Karachi", "Multan", "Islamabad" => 2
    "Gilgit", "Quetta", "Skardu" => 3
    else => 0
  }
  let perKilo = match zone {
    1 => 100
    2 => 180
    3 => 260
    else => 0
  }
  if zone == 0 {
    print("{parcel.to}: we do not go there yet")
    continue
  }
  var price = 150 + perKilo * parcel.kilos
  if parcel.fast { price += 200 }
  print("{parcel.to}: zone {zone}, {parcel.kilos} kg{parcel.fast ? ", fast" : ""} = Rs {price}")
}
```

```output
Lahore: zone 1, 2 kg = Rs 350
Karachi: zone 2, 1 kg, fast = Rs 530
Gilgit: zone 3, 5 kg = Rs 1450
London: we do not go there yet
```

`class` puts values together that belong together. You learn it in [Classes](learn-classes.md).

## `if` or `match`?

| Use | When |
|---|---|
| `if` | the conditions are different things: `age > 18 && hasTicket` |
| `match` | you look at **one** value, and it has many answers |

## Try it yourself

Show how many days a month has. February has 28 here. One answer:

```js
for month in [2, 4, 12] {
  let days = match month {
    2 => 28
    4, 6, 9, 11 => 30
    else => 31
  }
  print("Month {month}: {days} days")
}
```

```output
Month 2: 28 days
Month 4: 30 days
Month 12: 31 days
```

**Next:** [Loops: `for`](learn-loops.md). More about this: [Choices](../guide/choices.md#many-values-match)
