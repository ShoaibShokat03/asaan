# Uploads: files from visitors

A visitor can send you a file, such as a photo. The input has the type `Upload`:

```js website
page "/photos" () allow public {
  heading("Send a photo")
  raw(html"""
    <form method="post" action="/photos" enctype="multipart/form-data">
      <input name="title" aria-label="Title">
      <input type="file" name="photo" aria-label="Photo">
      <p>{mistake("photo") ?? ""}</p>
      <button>Send</button>
    </form>
    """)
}

api POST "/photos" (title: string min 1, photo: Upload max 5 mb only ".jpg .png") fails allow public {
  let file = try await photo.save("uploads")
  print("{title}: {photo.name}, {photo.size} bytes, saved as {file}")
  goTo("/photos")
}
```

Three things are needed:

1. The form has `enctype="multipart/form-data"`. Without it, the browser sends only the name of the file.
2. The `name` of the input is the name in the `api`: `photo`.
3. `only` says which kinds of files may come. `only any` allows all.

## The input

| Write | It means |
|---|---|
| `photo: Upload max 5 mb only ".jpg .png"` | one file, at most 5 MB |
| `photo: Upload max 200 kb only ".jpg"` | a smaller limit. Without `max`, it is 5 MB |
| `photo: Upload? only ".jpg"` | the visitor may leave it out |
| `photos: [Upload] max 10 only ".jpg"` | up to 10 files |

## What you can do with it

| Write | Gives |
|---|---|
| `photo.name` | the name on the computer of the visitor |
| `photo.size` | the size in bytes |
| `try await photo.save("uploads")` | saves it in this folder, and gives the new name |
| `photo.bytes` | the content itself, as [`bytes`](files.md#files-that-are-not-text) |

`save` gives the file a new random name. So a visitor can never write over another file. Keep the new name in the database, and also `photo.name` when you want to
show it. The folder is made when it is missing.

Do not save in `public`. Everybody could open the files there.

## Smaller, another kind, or in the place of an old file

`save` can do more at once:

```js website check
api POST "/avatar" (photo: Upload max 8 mb only ".jpg .png", old: string?) fails allow public {
  let file = try await photo.save("uploads", replaces: old, type: "jpg", maxWidth: 1200, quality: 80)
  print(file)
  goTo("/")
}
```

| Write | It means |
|---|---|
| `maxWidth: 1200`, `maxHeight: 800` | makes a picture smaller. It keeps its shape, and never gets bigger |
| `quality: 80` | 1 to 100, for a jpg. Less is a smaller file |
| `type: "jpg"`, `type: "png"` or `type: "webp"` | changes a picture into this kind |
| `replaces: old` | removes this older file of the same folder, after the new one is saved. `null` is fine |
| `name: "7.jpg"` | uses this name, and writes over a file with the same name |
| `compress: true` | saves any other file as `.gz`, which is much smaller for text, CSV and JSON |

- Only take the name for `replaces` or `name` from your own database, never from the visitor. Else a visitor could remove the files of others.
- Pictures can be jpg, png, webp and gif. A gif is saved as one of the others. `type: "webp"` makes small files. Other kinds of files are not changed into each other.

## Files without an input

```js website check
api POST "/documents" () fails allow public {
  let photo = try request.file("photo", only: ".jpg .png", maxMb: 8)
  if photo != null { print(try await photo.save("uploads", maxWidth: 1000)) }
  for document in try request.files("documents", only: ".pdf .csv", maxMb: 20) {
    print(try await document.save("documents"))
  }
  goTo("/")
}
```

`request.file` gives `null` when nothing was sent, and `request.files` gives a list with one, many or no files. Without `maxMb` a file can be 5 MB.
Without `only` every kind can come, so write it when you can. The visitor sees the reason when a file is too big or of the wrong kind.

## Show the files

```js website
api GET "/photos/{file}" (file: string) allow public {
  sendFile("uploads", file)
}
```

- `file` can only be a file inside `uploads`. A visitor cannot reach other folders, and never a hidden file such as `.env`.
- Pictures, sound, video, PDF and text open in the browser. Other files are saved by the browser.
- `sendFile("bills", "7.pdf", name: "bill.pdf")` is always saved by the browser, with that name.
- Many files at once: [`sendZip`](zip-and-excel.md#send-many-files-as-one-zip-file).

### The right size for each screen

**This needs the next version of Asaan, after 0.9.4.**

A phone needs only a small copy of a large photo. Say with `from` in which folder the file is:

```js website check
api GET "/photos/{file}" (file: string) allow public { sendFile("uploads", file) }

page "/tea" (file: string) allow public {
  image("/photos/{file}", label: "A cup of tea", from: "uploads")
}
```

- Asaan looks into the file and writes the width and height, so the page does not jump.
- The browser chooses a width, and asks for `/photos/tea.jpg?w=640`. `sendFile` makes this copy once and keeps it in memory, as with the [pictures in `public`](own-files.md#fast-pictures). You write nothing for it.
- The name of the file must be the last part of the address. For a folder of each user: `from: "uploads/{user.id}"`.
- When `file` is missing or not a picture, the page still works, without a size.

For pictures in a storage service, see [Pictures in several sizes](storage.md#pictures-in-several-sizes).

### Who may see it

When only some people may see a file, write `allow user` and check first who owns it. See [Logins](logins.md).

## More than one file

```js website
api POST "/album" (photos: [Upload] max 10 only ".jpg .png") fails allow public {
  for photo in photos {
    let file = try await photo.save("uploads")
    print("{photo.name} is now {file}")
  }
  goTo("/")
}
```

In the form, write `<input type="file" name="photos" multiple>`. When no file is chosen, the list is empty. Write `min 1` when one is needed.
All files of one form together can be 50 at most.

## Good to know

- `only ".jpg"` also looks into the file: a text with the name `photo.jpg` is refused. It does not look for bad pictures.
- Set a [`limit`](server.md#not-too-many-requests-limit), so that nobody fills your disk.
- To make a picture smaller, or to cut it, see [Making pictures smaller](images.md).
