# 82. A shopping list with swiping

In the shop, you have one hand free. A tap says "I have it", and a swipe to the side deletes. You make a list that works like the ones people know, and that lets them take back a mistake.

Do [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) first.

## Step 1: write and show

```js file shopping.an
class Item {
  id: int
  name: string
  bought: bool = false
}

table items of Item on phone {
  id: auto
  name: max 80
}

screen Main() {
  state items = try await db.all<Item>(sort: "bought")
  state word = ""

  async fn look() fails { items = try await db.all<Item>(sort: "bought") }
  async fn add() fails {
    try await db.insert<Item>(name: word.trim())
    word = ""
    try await look()
  }

  title("Shopping")
  input(label: "What do you need?", bind: word)
  button("Add", kind: "main", icon: "plus", disabled: word.trim() == "", onClick: add)
  if items.length == 0 { text("Nothing to buy") }
  list(items, label: "To buy", row: (one) => one.name)
}
```

`sort: "bought"` puts what is still to buy first: `false` comes before `true`.

`list` makes only the rows that can be seen. So it stays fast with a thousand rows.

## Step 2: tap and swipe

```js file shopping.an
class Item {
  id: int
  name: string
  bought: bool = false
}

table items of Item on phone {
  id: auto
  name: max 80
}

screen Main() {
  state items = try await db.all<Item>(sort: "bought")
  state word = ""

  async fn look() fails { items = try await db.all<Item>(sort: "bought") }
  async fn add() fails {
    try await db.insert<Item>(name: word.trim())
    word = ""
    try await look()
  }
  async fn turn(one: Item) fails {
    try await db.update<Item>(one.id, bought: !one.bought)
    phone.buzz()
    try await look()
  }
  async fn tidy() fails {
    try await db.delete<Item>((one) => one.bought)
    try await look()
  }
  async fn remove(one: Item) fails {
    try await db.delete<Item>(one.id)
    try await look()
  }

  title("Shopping")
  input(label: "What do you need?", bind: word)
  button("Add", kind: "main", icon: "plus", disabled: word.trim() == "", onClick: add)
  if items.length == 0 { text("Nothing to buy") }
  list(items, label: "To buy",
    row: (one) => if one.bought { "✓ {one.name}" } else { one.name },
    onOpen: async (one) => { try await turn(one) },
    onSwipe: async (one) => { try await remove(one) })
  button("Remove what I have", disabled: !items.any((one) => one.bought), onClick: tidy)
}
```

- `onOpen` runs with one tap on a phone. It gets the row that was tapped.
- `onSwipe` runs when a row is moved far to the side. **Your computer has no finger, so nothing swipes there.** Try it on a real phone.
- A person cannot see that a row can be swiped. So there is also a button for the same thing.
- After each change, `look` reads the list again.

## Step 3: take it back, and write less

```js file shopping.an
class Item {
  id: int
  name: string
  bought: bool = false
}

table items of Item on phone {
  id: auto
  name: max 80
}

screen Main() {
  state items = try await db.all<Item>(sort: "bought")
  state word = ""
  state gone: Item? = null
  state often = try await usual()

  async fn look() fails { items = try await db.all<Item>(sort: "bought") }
  async fn add() fails {
    if items.any((one) => one.name.lower() == word.trim().lower() && !one.bought) {
      toast("It is on the list already")
      word = ""
      return
    }
    try await db.insert<Item>(name: word.trim())
    word = ""
    try await look()
  }
  async fn turn(one: Item) fails {
    try await db.update<Item>(one.id, bought: !one.bought)
    phone.buzz()
    try await look()
  }
  async fn tidy() fails {
    try await db.delete<Item>((one) => one.bought)
    try await look()
  }
  async fn remove(one: Item) fails {
    try await db.delete<Item>(one.id)
    gone = one
    try await look()
  }

  title("Shopping")
  input(label: "What do you need?", bind: word, suggest: often)
  button("Add", kind: "main", icon: "plus", disabled: word.trim() == "", onClick: add)
  if gone != null {
    row {
      text("{gone.name} is deleted")
      button("Bring it back", onClick: async () => {
        try await db.insert<Item>(name: gone.name, bought: gone.bought)
        gone = null
        try await look()
      })
    }
  }
  if items.length == 0 { text("Nothing to buy") }
  list(items, label: "To buy",
    row: (one) => if one.bought { "✓ {one.name}" } else { one.name },
    onOpen: async (one) => { try await turn(one) },
    onSwipe: async (one) => { try await remove(one) })
  button("Remove what I have", disabled: !items.any((one) => one.bought), onClick: tidy)
}

class Name { name: string }

// The names that were bought before, each one once.
async fn usual(): [string] fails {
  let names = try await db.all<Name>(sql"select distinct name from items order by name limit 100")
  return names.map((one) => one.name)
}
```

- A swipe happens by accident. A question each time would be tiring. So the app deletes at once, and offers "Bring it back". It is a new row with the same name.
- `suggest` offers names while the person writes. `usual` reads them from the table.
- "Milk" twice in a list helps nobody. The app says so, and does not make a second row. `lower()` makes `Milk` and `milk` the same.

## Common mistakes

| What you see | Why |
|---|---|
| nothing happens after a swipe | read the list again in the function, or the row comes back |
| the wrong row is deleted | use the `id` of the row that you get, never its place in the list |

## Try it yourself

- Add how many: `name` "Eggs", and `count` 12.
- Share the list with your family by a message: `share(...)`. See [Copy, share, print](https://asaan.devatstack.com/guide/phone-sensors#copy-share-print-place-and-unlock).

## What you learned

`onOpen`, `onSwipe`, taking a mistake back, `suggest`, and a button for everything that is hidden.

Next: [A workout timer](https://asaan.devatstack.com/tutorials/83-workout-timer).
