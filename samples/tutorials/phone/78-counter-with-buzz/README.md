# 78. A counter that you can feel

People in a queue, rounds in the park, eggs in a basket: a counter is a small app that you really use. You learn how an app answers a finger, and how it remembers a number.

Do [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) first. It shows how to start an app.

## Step 1: count

```js file counter.an
screen Main() {
  state count = 0

  title("Counter")
  heading("{count}")
  button("Add one", kind: "main", onClick: () => count += 1)
}
```

Start it with `asaan dev counter.an`. A phone opens on your computer.

`state count` is what the screen remembers. After each tap, the screen shows the new number.

## Step 2: feel it

When you count birds, you look at the birds and not at the phone. So the phone should shake a little with each tap:

```js file counter.an
screen Main() {
  state count = 0

  title("Counter")
  counter(count, label: "Counted")
  if count > 0 && count % 10 == 0 { badge("{count}! Well done", kind: "good") }
  button("Add one", kind: "main", onClick: () => {
    count += 1
    phone.buzz()
    if count % 10 == 0 { celebrate() }
  })
  button("One back", disabled: count == 0, onClick: () => count -= 1)
}
```

- `phone.buzz()` shakes the phone. On your computer, nothing shakes.
- `counter` is a large number that rolls to its new value on a real phone.
- `count % 10 == 0` is true for 10, 20, 30: the rest after dividing by 10 is 0. Then `celebrate()` throws paper.
- "One back" is for a wrong tap. At 0 it is `disabled`.

Do not shake for everything. A phone that shakes all the time says nothing any more.

## Step 3: remember it

Close the app, and the count is gone. So it goes into a table on the phone:

```js file counter.an
class Count {
  id: int
  name: string
  value: int
}

table counts of Count on phone {
  id: auto
  name: unique, max 40
}

async fn saved(): int fails {
  return (try await db.one<Count>((one) => one.name == "main"))?.value ?? 0
}

screen Main() {
  state count = try await saved()

  async fn keep() fails {
    try await db.save<Count>(by: "name", name: "main", value: count)
  }

  title("Counter")
  counter(count, label: "Counted")
  if count > 0 && count % 10 == 0 { badge("{count}! Well done", kind: "good") }
  button("Add one", kind: "main", onClick: async () => {
    count += 1
    phone.buzz()
    if count % 10 == 0 { celebrate() }
    try await keep()
  })
  button("One back", disabled: count == 0, onClick: async () => {
    count -= 1
    try await keep()
  })
}
```

- `db.save(by: "name", ...)` changes the row with this name, or makes it when there is none. So the table has only one row.
- `state count = try await saved()` reads it when the screen opens.
- `keep` runs after each tap. The app can be closed at any moment, and nothing is lost.

## Step 4: start again, with a question

```js file counter.an
class Count {
  id: int
  name: string
  value: int
}

table counts of Count on phone {
  id: auto
  name: unique, max 40
}

async fn saved(): int fails {
  return (try await db.one<Count>((one) => one.name == "main"))?.value ?? 0
}

app.name("Counter")
app.color("#0f766e")

screen Main() {
  state count = try await saved()

  async fn keep() fails {
    try await db.save<Count>(by: "name", name: "main", value: count)
  }
  state sure = false

  title("Counter")
  counter(count, label: "Counted")
  if count > 0 && count % 10 == 0 { badge("{count}! Well done", kind: "good") }
  button("Add one", kind: "main", onClick: async () => {
    count += 1
    phone.buzz()
    if count % 10 == 0 { celebrate() }
    try await keep()
  })
  button("One back", disabled: count == 0, onClick: async () => {
    count -= 1
    try await keep()
  })
  button("Start again", kind: "danger", disabled: count == 0, onClick: () => sure = true)
  sheet("Really go back to 0?", bind: sure) {
    button("Yes, start again", kind: "danger", onClick: async () => {
      count = 0
      sure = false
      try await keep()
    })
  }
}
```

- One wrong tap must not delete 300 birds. So the red button opens a `sheet` from below, and only the button in it goes back to 0.
- `app.name` and `app.color` give the app its own name and color.

Put it on your phone as in [Finish your app](https://asaan.devatstack.com/tutorials/23-finish-your-app).

## Common mistakes

| What you see | Why |
|---|---|
| the number is old after a restart | `keep` was forgotten in one of the buttons |
| two quick clicks count once on the computer | a button waits until its work is done. Saving takes a few thousandths of a second. A finger is slower |

## Try it yourself

- Let the person choose the step: 1, 5 or 10, with `choice`.
- Make two counters: give `saved` and `keep` the name of the counter.

## What you learned

`phone.buzz`, `counter`, `celebrate`, one saved number with `db.save`, and a question in a `sheet`.

Next: [All parts of a screen](https://asaan.devatstack.com/tutorials/79-all-parts).
