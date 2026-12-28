# Camera, photos and sound

## Take, choose, record and play

```js check
app.server("https://myshop.com")
app.start(maxBodyMb: 10)

server fn savePhoto(photo: string) fails allow public {
  let picture = try await image.from(try base64.toBytes(photo))
  try await picture.save("photo.jpg")
}

screen Main() {
  state photo: string? = null

  title("My photo")
  if photo != null { image(photo, label: "My photo") }
  button("Take a photo", icon: "camera", onClick: async () => {
    photo = await camera() ?? photo
  })
  button("Choose a photo", onClick: async () => {
    photo = await choosePhoto() ?? photo
  })
  button("Send", kind: "main", disabled: photo == null, onClick: async () => {
    if photo == null { return }
    let data = try await file.readBytes(photo)
    try await savePhoto(data.toBase64())
    toast("Sent")
  })
}
```

| Write | What it does |
|---|---|
| `await camera()` | opens the camera, and gives the name of the new photo |
| `await choosePhoto()` | lets the person choose one of their photos |
| `await record()` | records with the microphone, until the person presses "Done" |
| `sound.play("done.mp3")` | plays a sound. A new sound takes the place of the old one |
| `sound.stop()` | makes it quiet |

- `camera()`, `choosePhoto()` and `record()` give **`null`** when the person changes their mind, or does not allow it.
- **A photo is a small jpg file.** Its longest side has at most 1600 dots, and it does not tell where it was taken. The name, like `photos/20261228-101500-123.jpg`, works in `image`, in `file.readBytes` and in a table `on phone`. The file stays until you delete it: `try await file.remove(photo)`.
- **To send a photo to your server**, send it as text, as above. One request can have 1 MB, so `maxBodyMb: 10` gives more room. On the server, `image.from` makes sure that it is a picture.
- Take photos and sounds only in events, not directly in the screen.
- **A sound** beside your program goes into the app. It is a `.mp3` or `.wav` file, and its name stands in the code: `sound.play("sounds/done.mp3")`. The file of `record()` can be played too: `sound.play(recording)`.
- When the person goes to another app, the sound stops.
- The camera and photos need no permission. For the microphone the phone asks the person the first time.
- A recording is a `.m4a` file on a phone, and a `.wav` file on your computer. Your computer has no camera here: `camera()` lets you choose a picture.

## Photos in a list

Save the name of the photo in a table `on phone`, and show it with `item`:

```js check
class Entry {
  id: int
  photo: string
}

table entries of Entry on phone { id: auto }

screen Main() {
  state entries = try await db.all<Entry>(sort: "-id")
  state chosen: Entry? = null
  state open = false

  title("My photos")
  button("Take a photo", kind: "main", icon: "camera", onClick: async () => {
    let photo = await camera()
    if photo == null { return }
    try await db.insert<Entry>(photo: photo)
    entries = try await db.all<Entry>(sort: "-id")
  })
  for entry in entries {
    item("Photo {entry.id}", text: "Tap to delete", image: entry.photo, onClick: () => {
      chosen = entry
      open = true
    })
  }
  sheet("Really delete it?", bind: open) {
    button("Yes, delete it", kind: "danger", onClick: async () => {
      let entry = chosen
      if entry == null { return }
      try await db.delete<Entry>(entry.id)
      try await file.remove(entry.photo)
      entries = try await db.all<Entry>(sort: "-id")
      open = false
    })
  }
}
```

`image` shows files of the app: a picture beside your program, or a photo. It cannot show an address like `https://...` yet.

**Step by step:** [A photo diary](../tutorials/28-photo-diary.md)
