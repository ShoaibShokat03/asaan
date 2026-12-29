# 87. Where I was

A good bakery in a strange city, or the place where the car stands: you save it with one tap, and find it again. You learn to ask the phone where it is, and to work out how far something is.

Do [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) first.

## Step 1: save the place

```js file places.an
class Spot {
  id: int
  name: string
  latitude: float
  longitude: float
  within: int
  at: time
}

table spots of Spot on phone {
  id: auto
  name: max 80
  at: now
}

screen Main() {
  state spots = try await db.all<Spot>(sort: "-id")
  state name = ""
  state problem = ""

  title("Where I was")
  input(label: "Name of this place", placeholder: "The good bakery", bind: name)
  button("Save where I am", kind: "main", icon: "pin", disabled: name.trim() == "", onClick: async () => {
    problem = ""
    let place = await phone.place()
    if place == null {
      problem = "I cannot find you. Is the location of the phone on? Outside it works better"
      return
    }
    try await db.insert<Spot>(name: name.trim(), latitude: place.latitude, longitude: place.longitude, within: place.within)
    name = ""
    spots = try await db.all<Spot>(sort: "-id")
  })
  if problem != "" { alert(problem, kind: "warning") }
  for spot in spots {
    item(spot.name, text: "{spot.at.format("d MMMM")}, up to {spot.within} m wrong", icon: "pin")
  }
}
```

- `await phone.place()` gives `latitude` and `longitude`: how far north, and how far east. These two numbers are a place on the earth.
- `within` says how many meters it can be wrong. 10 is good. 500 is only the part of the city. Show it, so that nobody believes too much.
- It can take 25 seconds, longer inside a house. The button waits, and cannot be pressed twice.
- It gives `null` when the person does not allow it, or when the location is off.

On your computer, the place is always Lahore.

## Step 2: how far is it?

```js file places.an
class Spot {
  id: int
  name: string
  latitude: float
  longitude: float
  within: int
  at: time
}

table spots of Spot on phone {
  id: auto
  name: max 80
  at: now
}

// The cosine of an angle in degrees. Right to four digits, up to 90 degrees.
fn cosine(degrees: float): float {
  let x = degrees * 3.14159265 / 180.0
  let y = x * x
  return 1.0 - y / 2.0 + y * y / 24.0 - y * y * y / 720.0 + y * y * y * y / 40320.0
}

// Meters between two places. Good for short ways: up to some hundred kilometers.
fn meters(latitude: float, longitude: float, spot: Spot): int {
  let up = (spot.latitude - latitude) * 111320.0
  let side = (spot.longitude - longitude) * 111320.0 * cosine(latitude)
  return int(math.round(math.sqrt(up * up + side * side)))
}

test "meters" {
  let lahore = Spot(1, "Lahore", 31.5497, 74.3436, 10, time.now)
  expect(meters(31.5497, 74.3436, lahore) == 0)
  expect(math.abs(meters(31.4180, 73.0790, lahore) - 121000) < 1500) // Faisalabad
}

fn far(way: int): string {
  return if way < 1000 { "{way} m" } else { "{math.round(float(way) / 1000.0, 1)} km" }
}

screen Main() {
  state spots = try await db.all<Spot>(sort: "-id")
  state name = ""
  state problem = ""
  state here: Spot? = null

  title("Where I was")
  input(label: "Name of this place", placeholder: "The good bakery", bind: name)
  button("Save where I am", kind: "main", icon: "pin", disabled: name.trim() == "", onClick: async () => {
    problem = ""
    let place = await phone.place()
    if place == null {
      problem = "I cannot find you. Is the location of the phone on? Outside it works better"
      return
    }
    let spot = try await db.insert<Spot>(name: name.trim(), latitude: place.latitude, longitude: place.longitude, within: place.within)
    here = spot
    name = ""
    spots = try await db.all<Spot>(sort: "-id")
  })
  if problem != "" { alert(problem, kind: "warning") }
  for spot in spots {
    let way = if here == null { "" } else { "{far(meters(here.latitude, here.longitude, spot))} from here, " }
    item(spot.name, text: "{way}{spot.at.format("d MMMM")}", icon: "pin")
  }
}
```

- One degree to the north is always about 111 kilometers. One degree to the east is less, the farther you are from the middle of the earth. `cosine` gives the part. Asaan has no function for it yet, so here it is by hand.
- `meters` uses the old rule of Pythagoras for a triangle: the way straight, as a bird flies. It is not the way on the street.
- The test knows the answer from a map: Lahore and Faisalabad are about 121 kilometers apart.
- The app asks for the place only after your tap. It does not follow you.

## Step 3: show it on a map, and send it

```js file places.an
class Spot {
  id: int
  name: string
  latitude: float
  longitude: float
  within: int
  at: time
}

table spots of Spot on phone {
  id: auto
  name: max 80
  at: now
}

// The cosine of an angle in degrees. Right to four digits, up to 90 degrees.
fn cosine(degrees: float): float {
  let x = degrees * 3.14159265 / 180.0
  let y = x * x
  return 1.0 - y / 2.0 + y * y / 24.0 - y * y * y / 720.0 + y * y * y * y / 40320.0
}

// Meters between two places. Good for short ways: up to some hundred kilometers.
fn meters(latitude: float, longitude: float, spot: Spot): int {
  let up = (spot.latitude - latitude) * 111320.0
  let side = (spot.longitude - longitude) * 111320.0 * cosine(latitude)
  return int(math.round(math.sqrt(up * up + side * side)))
}

test "meters" {
  let lahore = Spot(1, "Lahore", 31.5497, 74.3436, 10, time.now)
  expect(meters(31.5497, 74.3436, lahore) == 0)
  expect(math.abs(meters(31.4180, 73.0790, lahore) - 121000) < 1500) // Faisalabad
}

fn far(way: int): string {
  return if way < 1000 { "{way} m" } else { "{math.round(float(way) / 1000.0, 1)} km" }
}

screen Main() {
  state spots = try await db.all<Spot>(sort: "-id")
  state name = ""
  state problem = ""
  state here: Spot? = null

  title("Where I was")
  input(label: "Name of this place", placeholder: "The good bakery", bind: name)
  button("Save where I am", kind: "main", icon: "pin", disabled: name.trim() == "", onClick: async () => {
    problem = ""
    let place = await phone.place()
    if place == null {
      problem = "I cannot find you. Is the location of the phone on? Outside it works better"
      return
    }
    let spot = try await db.insert<Spot>(name: name.trim(), latitude: place.latitude, longitude: place.longitude, within: place.within)
    here = spot
    name = ""
    spots = try await db.all<Spot>(sort: "-id")
  })
  if problem != "" { alert(problem, kind: "warning") }
  for spot in spots {
    let way = if here == null { "" } else { "{far(meters(here.latitude, here.longitude, spot))} from here, " }
    item(spot.name, text: "{way}{spot.at.format("d MMMM")}", icon: "pin", onClick: () => Show(spot).open())
  }
}

screen Show(spot: Spot) {
  computed address = "https://www.openstreetmap.org/?mlat={spot.latitude}&mlon={spot.longitude}#map=17/{spot.latitude}/{spot.longitude}"

  title(spot.name)
  text("Saved on {spot.at.format("d MMMM yyyy, HH:mm")}")
  qr(address, label: "Open the map")
  button("Send it to a friend", kind: "main", icon: "share", onClick: () => share("{spot.name}: {address}"))
  button("Copy", onClick: () => {
    copy(address)
    toast("Copied")
  })
}
```

- The address opens OpenStreetMap, a free map, at this place. `share` sends it with any app of the phone.
- The `qr` is for a friend who stands beside you.

## Be careful with places

Where somebody was says a lot about them. This app keeps everything on the phone, and sends nothing. When your own app sends places to a server, say it clearly, and only when it is needed. The Play Store asks you about it too.

## Common mistakes

| What you see | Why |
|---|---|
| always `null` | the location of the phone is off, or the person said no |
| the place is a street away | that is `within`. Go outside, and try again |
| the way is much too short or long | `latitude` and `longitude` were mixed up |

## Try it yourself

- Put the nearest place first: sort the list by `meters`.
- Take a photo for each place, as in [A photo diary](https://asaan.devatstack.com/tutorials/28-photo-diary).

## What you learned

`phone.place`, how exact it is, the way between two places, and an address for a map.

Next: [An app with many places](https://asaan.devatstack.com/tutorials/88-many-places).
