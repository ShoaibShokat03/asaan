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

## Show the files

```js website
api GET "/photos/{file}" (file: string) allow public {
  sendFile("uploads", file)
}
```

- `file` can only be a file inside `uploads`. A visitor cannot reach other folders, and never a hidden file such as `.env`.
- Pictures, sound, video, PDF and text open in the browser. Other files are saved by the browser.
- `sendFile("bills", "7.pdf", name: "bill.pdf")` is always saved by the browser, with that name.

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

- `only ".jpg"` looks at the file name. It does not prove that the file is really a picture.
- Set a [`limit`](server.md#not-too-many-requests-limit), so that nobody fills your disk.
- To make a picture smaller, or to cut it, see [Making pictures smaller](images.md).
