# 71. The weather in a window

Many services on the internet give data to programs. You ask one for the weather, and learn what to do when it does not answer.

You need to know [windows](https://asaan.devatstack.com/tutorials/16-windows-app), and what an [error](https://asaan.devatstack.com/guide/errors) is.

## Step 1: ask for one city

```js file weather.an
app.zone("+05:00") // the clock of Pakistan

class City {
  name: string
  latitude: float
  longitude: float
}

fn cities(): [City] {
  return [City("Lahore", 31.55, 74.34), City("Karachi", 24.86, 67.01), City("Skardu", 35.30, 75.63)]
}

// The part of the answer that we need. Everything else in it is left out.
class Current {
  temperature_2m: float
  wind_speed_10m: float
}
class Answer { current: Current }

async fn ask(city: City): Current fails {
  let reply = await http.get("https://api.open-meteo.com/v1/forecast", query: {
    "latitude": "{city.latitude}",
    "longitude": "{city.longitude}",
    "current": "temperature_2m,wind_speed_10m",
  }, timeoutMs: 8000) catch err { fail "The weather service does not answer. Is the internet on?" }
  if reply.status != 200 { fail "The weather service said {reply.status}" }
  return (try reply.json<Answer>()).current
}

window Main() {
  state city = "Lahore"
  state answer = "Choose a city"
  state busy = false

  async fn look() {
    let one = cities().find((one) => one.name == city)
    if one == null || busy { return }
    busy = true
    let now = await ask(one) catch err {
      answer = err.message
      busy = false
      return
    }
    answer = "{now.temperature_2m} degrees, wind {now.wind_speed_10m} km/h"
    busy = false
  }

  title("Weather")
  size(380, 220)
  select(label: "City", options: cities().map((one) => one.name), bind: city)
  button(if busy { "Asking..." } else { "Ask" }, kind: "main", disabled: busy, onClick: look)
  text(answer)
}
```

- `api.open-meteo.com` is a free service, and needs no account. Read its rules before you sell a program with it.
- A service answers with a long text in JSON. `reply.json<Answer>()` takes only the fields that your class has.
- **Three things can go wrong**, and each one needs its own words: there is no internet, the service says no (`status`), or the answer looks different.
- `timeoutMs` is important. Without an answer after 8 seconds, we stop to wait.
- While we wait, the window still works. `busy` makes the button gray, so nobody clicks five times.

## Step 2: several cities

```js file weather.an
app.zone("+05:00") // the clock of Pakistan

class City {
  name: string
  latitude: float
  longitude: float
}

fn cities(): [City] {
  return [City("Lahore", 31.55, 74.34), City("Karachi", 24.86, 67.01), City("Skardu", 35.30, 75.63)]
}

// The part of the answer that we need. Everything else in it is left out.
class Current {
  temperature_2m: float
  wind_speed_10m: float
}
class Answer { current: Current }

async fn ask(city: City): Current fails {
  let reply = await http.get("https://api.open-meteo.com/v1/forecast", query: {
    "latitude": "{city.latitude}",
    "longitude": "{city.longitude}",
    "current": "temperature_2m,wind_speed_10m",
  }, timeoutMs: 8000) catch err { fail "The weather service does not answer. Is the internet on?" }
  if reply.status != 200 { fail "The weather service said {reply.status}" }
  return (try reply.json<Answer>()).current
}

class Row {
  city: string
  var degrees: float? = null
  var wind: float = 0.0
  var problem: string = ""
}

fn degreesOf(row: Row): string {
  let degrees = row.degrees
  return if degrees == null { "" } else { "{degrees}" }
}

fn windOf(row: Row): string { return if row.degrees == null { "" } else { "{row.wind} km/h" } }

window Main() {
  state rows = cities().map((one) => Row(one.name))
  state busy = false

  async fn look() {
    if busy { return }
    busy = true
    for i, city in cities() {
      let row = rows[i]
      let now = await ask(city) catch err {
        row.problem = err.message
        continue
      }
      row.degrees = now.temperature_2m
      row.wind = now.wind_speed_10m
      row.problem = ""
    }
    rows = [...rows]
    busy = false
  }

  title("Weather")
  size(520, 320)
  table(["City", "Degrees", "Wind", ""], rows,
    row: (one) => [one.city, degreesOf(one), windOf(one), one.problem],
    label: "Cities")
  button(if busy { "Asking..." } else { "Ask now" }, kind: "main", disabled: busy, onClick: look)
}
```

- Each city has its own `problem`. When one does not work, the others still come.
- `continue` goes on with the next city.
- `rows = [...rows]` makes a new list of the same rows. So the table knows that it must draw again.

## Step 3: again and again

```js file weather.an
app.zone("+05:00") // the clock of Pakistan

class City {
  name: string
  latitude: float
  longitude: float
}

fn cities(): [City] {
  return [City("Lahore", 31.55, 74.34), City("Karachi", 24.86, 67.01), City("Skardu", 35.30, 75.63)]
}

// The part of the answer that we need. Everything else in it is left out.
class Current {
  temperature_2m: float
  wind_speed_10m: float
}
class Answer { current: Current }

async fn ask(city: City): Current fails {
  let reply = await http.get("https://api.open-meteo.com/v1/forecast", query: {
    "latitude": "{city.latitude}",
    "longitude": "{city.longitude}",
    "current": "temperature_2m,wind_speed_10m",
  }, timeoutMs: 8000) catch err { fail "The weather service does not answer. Is the internet on?" }
  if reply.status != 200 { fail "The weather service said {reply.status}" }
  return (try reply.json<Answer>()).current
}

class Row {
  city: string
  var degrees: float? = null
  var wind: float = 0.0
  var problem: string = ""
}

fn degreesOf(row: Row): string {
  let degrees = row.degrees
  return if degrees == null { "" } else { "{degrees}" }
}

fn windOf(row: Row): string { return if row.degrees == null { "" } else { "{row.wind} km/h" } }

window Main() {
  state rows = cities().map((one) => Row(one.name))
  state busy = false
  state at: time? = null

  async fn look() {
    if busy { return }
    busy = true
    for i, city in cities() {
      let row = rows[i]
      let now = await ask(city) catch err {
        row.problem = err.message
        continue
      }
      row.degrees = now.temperature_2m
      row.wind = now.wind_speed_10m
      row.problem = ""
      at = time.now
    }
    rows = [...rows]
    busy = false
  }
  timer 600000 { await look() } // every ten minutes

  title("Weather")
  size(520, 320)
  table(["City", "Degrees", "Wind", ""], rows,
    row: (one) => [one.city, degreesOf(one), windOf(one), one.problem],
    label: "Cities")
  button(if busy { "Asking..." } else { "Ask now" }, kind: "main", disabled: busy, onClick: look)
  if at != null { text("From {at.format("HH:mm")}. It asks again every ten minutes") }
}
```

- `timer 600000` is ten minutes. Weather does not change faster. Who asks a free service each second is locked out, and that is fair.
- Always show how old the data is. "8.7 degrees" from yesterday is wrong, and nobody sees it.

## Common mistakes

| What you see | Why |
|---|---|
| "The weather service said 429" | you asked too often |
| the table does not change | the list is still the same one. Write `rows = [...rows]` |

## Try it yourself

- Add your own city. A map on the internet shows you the two numbers.
- Color the text when it is below 0.

## What you learned

`http.get`, reading JSON into a class, three kinds of problems, and asking again politely.

Next: [A chat for the office](https://asaan.devatstack.com/tutorials/72-office-chat).
