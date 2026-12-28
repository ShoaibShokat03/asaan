# 29. The weather, from another service

Many apps show something that comes from somewhere else: the weather, prices, or news. You make an app that asks a weather service, and that still shows something without internet.

The service is [Open-Meteo](https://open-meteo.com). It is free for small use that earns no money, and needs no account. Read its rules before you use it for more.

## The way

```text
the app   ->   your server   ->   the weather service
```

Why not ask the service directly from the app?

- Many services need a secret key. In an app, everybody can find it. On your server, nobody can.
- When 1000 people open the app, your server asks once and keeps the answer. The service does not block you.
- When the service changes, you change only your server. Nobody needs a new app.

## The complete program

Make a file `weather.an`:

```js file weather.an
app.name("Weather")
app.color("#1f6f8b")
app.server("https://myserver.com")

class City {
  name: string
  latitude: float
  longitude: float
}

fn cities(): [City] {
  return [City("Lahore", 31.52, 74.36), City("Karachi", 24.86, 67.01), City("Hunza", 36.32, 74.65)]
}

// What the weather service sends
class Now {
  temperature_2m: float
  wind_speed_10m: float
}
class Answer { current: Now }

// What our app needs
class Weather {
  city: string
  degrees: float
  wind: float
  at: time
}

// The last weather, kept on the phone
class Last {
  id: int
  city: string
  degrees: float
  wind: float
  at: time
}
table lasts of Last on phone {
  id: auto
  city: unique, max 50
}

async fn askService(city: City): Weather fails {
  let reply = try await http.get("https://api.open-meteo.com/v1/forecast", query: {
    "latitude": "{city.latitude}",
    "longitude": "{city.longitude}",
    "current": "temperature_2m,wind_speed_10m",
  }, timeoutMs: 8000)
  if reply.status != 200 { fail "The weather service said {reply.status}" }
  let now = (try reply.json<Answer>()).current
  return Weather(city.name, now.temperature_2m, now.wind_speed_10m, time.now)
}

server fn getWeather(name: string): Weather fails allow public {
  let city = cities().find((c) => c.name == name)
  if city == null { fail PublicError("We do not know this city") }
  return await cache.get("weather {name}", minutes: 10, () => askService(city)) catch err {
    log.info("weather: {err.message}")
    fail PublicError("The weather service does not answer. Try again later")
  }
}

page "/" () allow public {
  title("Weather")
  for city in cities() {
    let weather = await getWeather(city.name) catch null
    if weather != null { text("{weather.city}: {weather.degrees} degrees") }
  }
}

screen Main() {
  state city = "Lahore"
  state last = try await db.one<Last>((last) => last.city == "Lahore")
  state problem = ""

  async fn look() fails {
    problem = ""
    last = try await db.one<Last>((one) => one.city == city)
    let fresh = await getWeather(city) catch err {
      problem = if err.kind == "network" { "No internet. This is the last weather we know." } else { err.message }
      return
    }
    try await db.save<Last>(by: "city", city: fresh.city, degrees: fresh.degrees, wind: fresh.wind, at: fresh.at)
    last = try await db.one<Last>((one) => one.city == city)
  }

  title("Weather")
  refresh(async () => { try await look() })
  choice(label: "City", options: cities().map((c) => c.name), bind: city)
  button("Show the weather", kind: "main", icon: "sun", onClick: async () => { try await look() })
  if problem != "" { alert(problem, kind: "warning") }
  if last != null {
    card(last.city) {
      heading("{last.degrees} °C")
      text("Wind: {last.wind} km/h")
      text("From {last.at.format("HH:mm, d MMMM")}")
    }
  }
}
```

```text
asaan dev weather.an
```

Choose a city, and press the button.

**On the server**

- `http.get` asks the service. `query` puts the values behind the address, and `timeoutMs` says how long to wait.
- **The two classes `Now` and `Answer` have the same names as the answer** of the service, such as `temperature_2m`. `reply.json<Answer>()` takes these fields and leaves out the rest.
- `Weather` is our own class. So the app does not need to know how the service calls things.
- **`cache.get("weather {name}", minutes: 10, ...)`** keeps the answer for 10 minutes. Everybody gets the kept one.
- `getWeather` takes only the names in `cities()`. Else somebody could ask for thousands of names, and fill the memory of your server.
- When something goes wrong, the reason goes into the log, and the person gets a short message.

**A secret key.** This service needs none. When another one does, write it into the file `.env`, and read it on the server with `env("WEATHER_KEY")`. See [Settings and secrets](https://asaan.devatstack.com/guide/env).

**In the app**

- Each answer is saved `on phone`, with one row for each city.
- `err.kind == "network"` means that the phone did not reach your server. Then the app says it, and shows the last weather with its time. Old weather with a time is better than an empty screen.

Try it: get the weather once, turn off the internet, wait ten minutes, and press the button again.

## What you learned

| | |
|---|---|
| `try await http.get(address, query: { ... })` | asks another service |
| `try reply.json<Answer>()` | the answer as an object |
| `cache.get(name, minutes: 10, ...)` | asks only every 10 minutes |
| `err.kind == "network"` | no internet |

More is in the guide: [Other servers](https://asaan.devatstack.com/guide/http). Next: [Tea House, the whole thing](https://asaan.devatstack.com/tutorials/30-tea-house).
