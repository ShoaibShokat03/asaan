# Keys, dragging and timers

These are parts of [live screens](live-screens.md). Read that page first.

## A key is pressed: `onKey`

```js website check
page "/" () allow public {
  state word = ""
  state answer = ""

  fn search() { answer = "You look for {word}" }

  input("Search", bind: word, onKey: (key) => { if key == "Enter" { search() } })
  text(answer)
}
```

`key` is the name of the key, such as `"Enter"`, `"Escape"`, `"ArrowUp"` or `"a"`.

For keys of the whole page, such as Ctrl+S, and for all other events, see [Events](events.md).

## Dragging: `draggable` and `onDrop`

```js website check
class Item {
  id: int
  name: string
}

page "/" () allow public {
  state items = [Item(1, "Tea"), Item(2, "Milk")]
  state chosen = 0

  fn move(id: int) { chosen = id }

  for item in items by item.id {
    box(draggable: item.id, onDrop: (id) => move(id)) { text(item.name) }
  }
  text("You moved {chosen}")
}
```

- `draggable: item.id` says what is moved.
- `onDrop` runs on the part where the visitor lets it go. `id` is the value of `draggable` of the part that was moved.
- Not everybody can drag, for example with only a keyboard. So also give buttons, such as "Up" and "Down".

## Every second: `timer`

```js website check
page "/" () allow public {
  state seconds = 0

  timer 1000 { seconds += 1 }

  heading("{seconds} seconds")
}
```

- The number is in milliseconds. 1000 is one second, and 50 is the smallest.
- It runs while the page is open.
- It needs a `state` to change.

A [Windows app](windows-apps.md#every-second-timer) has the same `timer`. For work on the server at fixed times, use [`every`](jobs.md#at-fixed-times-every).
