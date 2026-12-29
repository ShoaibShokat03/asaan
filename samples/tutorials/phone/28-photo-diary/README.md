# A photo diary

You make a diary with photos. The photos stay on the phone, and the ones that you choose go to your website.

## Step 1: take photos and keep them

Make a file `diary.an`:

```js file diary.an
app.name("Photo diary")

class Entry {
  id: int
  photo: string
  text: string
  at: time
}

table entries of Entry on phone { id: auto }

screen Main() {
  state photo: string? = null
  state words = ""
  state entries = try await db.all<Entry>(sort: "-id")

  title("Photo diary")
  if photo == null {
    button("Take a photo", kind: "main", icon: "camera", onClick: async () => { photo = await camera() })
    button("Choose a photo", icon: "image", onClick: async () => { photo = await choosePhoto() })
  } else {
    image(photo, label: "The new photo")
    input(label: "What is it?", bind: words)
    button("Save", kind: "main", onClick: async () => {
      if photo == null { return }
      try await db.insert<Entry>(photo: photo, text: words.trim(), at: time.now)
      photo = null
      words = ""
      entries = try await db.all<Entry>(sort: "-id")
    })
  }
  for entry in entries {
    item(if entry.text == "" { "A photo" } else { entry.text }, text: entry.at.format("d MMMM, HH:mm"), image: entry.photo)
  }
}
```

```text
asaan dev diary.an
```

Your computer has no camera here, so both buttons let you choose a picture.

- **`await camera()`** opens the camera, and gives the name of the new file, like `photos/20261228-101500-123.jpg`. It gives `null` when the person changes their mind.
- **The table keeps only the name**, not the photo itself. The file is inside the app, where other apps cannot see it.
- `item(..., image: entry.photo)` shows the photo as a small round picture.

## Step 2: put a photo on the website

A second screen shows the photo large. It can send it to your server, or delete it. This is the complete program:

```js file diary.an
app.name("Photo diary")
app.color("#8a4b14")
app.server("https://myserver.com")
app.start(maxBodyMb: 10)

// On the phone
class Entry {
  id: int
  photo: string
  text: string
  at: time
  sent: bool
}
table entries of Entry on phone { id: auto }

// On the server
class Picture {
  id: int
  file: string
  text: string
}
table pictures of Picture { id: auto }

server fn sendPicture(photo: string, text: string) fails allow public {
  if text.length > 200 { fail PublicError("The text is too long") }
  let bytes = base64.toBytes(photo) catch err { fail PublicError("This is not a photo") }
  let picture = await image.from(bytes) catch err { fail PublicError("This is not a photo") }
  try await file.makeFolder("pictures")
  let name = "{time.now.format("yyyyMMdd-HHmmss")}-{random.int(100000, 999999)}.jpg"
  try await picture.save("pictures/{name}")
  try await db.insert<Picture>(file: name, text: text)
}

page "/" () allow public {
  title("Photo diary")
  heading("Photo diary")
  for picture in try await db.all<Picture>(sort: "-id", take: 30) {
    image("/pictures/{picture.id}", label: if picture.text == "" { "A photo" } else { picture.text })
    text(picture.text)
  }
}

api GET "/pictures/{id}" (id: int) fails allow public {
  let picture = try await db.one<Picture>(id)
  if picture == null { fail PublicError("There is no such picture") }
  sendFile("pictures", picture.file)
}

// What both screens share
class Diary { var entries: [Entry] }

screen Main() {
  state photo: string? = null
  state words = ""
  state diary = Diary(try await db.all<Entry>(sort: "-id"))

  title("Photo diary")
  if photo == null {
    button("Take a photo", kind: "main", icon: "camera", onClick: async () => { photo = await camera() })
    button("Choose a photo", icon: "image", onClick: async () => { photo = await choosePhoto() })
  } else {
    image(photo, label: "The new photo")
    input(label: "What is it?", bind: words)
    button("Save", kind: "main", onClick: async () => {
      if photo == null { return }
      try await db.insert<Entry>(photo: photo, text: words.trim(), at: time.now, sent: false)
      photo = null
      words = ""
      diary.entries = try await db.all<Entry>(sort: "-id")
    })
  }
  for entry in diary.entries {
    item(if entry.text == "" { "A photo" } else { entry.text }, text: entry.at.format("d MMMM, HH:mm"), image: entry.photo, onClick: () => Show(entry, diary).open())
  }
}

screen Show(entry: Entry, diary: Diary) {
  state sent = entry.sent
  state sure = false

  title("Photo")
  image(entry.photo, label: "The photo")
  text(entry.text)
  if sent {
    badge("On the website", kind: "good")
  } else {
    button("Put it on the website", kind: "main", icon: "upload", onClick: async () => {
      let bytes = try await file.readBytes(entry.photo)
      try await sendPicture(bytes.toBase64(), entry.text)
      try await db.update<Entry>(entry.id, sent: true)
      sent = true
      diary.entries = try await db.all<Entry>(sort: "-id")
      toast("Sent")
    })
  }
  button("Delete it from this phone", kind: "danger", icon: "trash", onClick: () => sure = true)
  sheet("Really delete it?", bind: sure) {
    button("Yes, delete it", kind: "danger", onClick: async () => {
      try await db.delete<Entry>(entry.id)
      try await file.remove(entry.photo)
      diary.entries = try await db.all<Entry>(sort: "-id")
      close()
    })
  }
}
```

Open http://localhost:8080 beside the phone. Tap a photo, press "Put it on the website", and load the website again.

**The way of a photo to the server**

1. `file.readBytes` reads the file on the phone.
2. `toBase64()` makes text from it, because a `server fn` takes text and numbers.
3. On the server, `base64.toBytes` and `image.from` make a picture from it again. When somebody sends something else, `image.from` fails, and nothing is saved.
4. `picture.save` writes it into the folder `pictures`, with a name that the server chooses. Never use a name that comes from the app.

- `app.start(maxBodyMb: 10)` allows larger requests. Without it, 1 MB is the most, and a photo can be larger.
- **Two tables, two places.** `Entry` is `on phone`, and `Picture` is on the server. A photo on the website stays there when it is deleted on the phone.
- **When you delete a row, delete its file too**, with `file.remove`. Else the photos use more and more space.

**Before real people use it:** here everybody can send photos to your website. Add accounts as in [A task app with its own server](https://asaan.devatstack.com/tutorials/27-app-backend), and write `allow user` in place of `allow public` at `sendPicture`.

## What you learned

| | |
|---|---|
| `await camera()`, `await choosePhoto()` | the name of a photo, or `null` |
| `(try await file.readBytes(photo)).toBase64()` | a photo as text, to send it |
| `await image.from(bytes)` | makes sure that it is a picture |
| `sendFile("pictures", name)` | shows a file from a folder |

More is in the guide: [Camera, photos and sound](https://asaan.devatstack.com/guide/phone-camera). Next: [The weather](https://asaan.devatstack.com/tutorials/29-weather).
