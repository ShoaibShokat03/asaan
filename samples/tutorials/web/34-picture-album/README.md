# 34. An album: pictures from visitors

You make a website where people send photos. The program makes them smaller, shows them, and deletes them again. The same way works for the photo of a product or of a person.

You need to know [forms and tables](https://asaan.devatstack.com/tutorials/5-notes-website).

## Step 1: take a photo, and show it

```js website file album.an
class Photo {
  id: int
  title: string
  file: string
}

table photos of Photo {
  id: auto
  title: max 100
}

page "/" () allow public {
  heading("Our album")
  raw(html"""
    <form method="post" action="/photos" enctype="multipart/form-data">
      <label>Title <input name="title" value="{sent("title") ?? ""}" maxlength="100" required></label>
      <label>Photo <input type="file" name="photo" accept=".jpg,.png" required></label>
      <p>{mistake("title") ?? mistake("photo") ?? mistake() ?? ""}</p>
      <button>Send</button>
    </form>
    """)
  let photos = try await db.all<Photo>(sort: "-id", take: 30)
  grid(columns: 3) {
    for photo in photos {
      card(photo.title, image: "/photos/{photo.file}", label: photo.title) { }
    }
  }
}

api GET "/photos/{file}" (file: string) allow public {
  sendFile("uploads", file)
}

api POST "/photos" (title: string min 1 max 100, photo: Upload max 8 mb only ".jpg .png") fails allow public limit 10 per minute {
  let name = try await photo.save("uploads")
  try await db.insert<Photo>(title: title, file: name)
  goTo("/", flash: "Your photo is here")
}
```

Run `asaan dev album.an`, and send a `.jpg` or `.png` file.

- `enctype="multipart/form-data"` is needed. Without it, the browser sends only the name of the file.
- `Upload max 8 mb only ".jpg .png"` refuses everything else before your code runs.
- `photo.save("uploads")` gives the file a new, random name. So nobody can write over the photo of another person. The table keeps this name.
- The folder `uploads` is not open to visitors. Only the `api GET "/photos/{file}"` sends a file from it. So later you can decide there who may see it.

## Step 2: two sizes

A photo from a phone has 5 MB. Thirty of them on one page are slow and dear for people with little internet. So the program makes two smaller ones:

```js website file album.an
class Photo {
  id: int
  title: string
  file: string
  small: string
}

table photos of Photo {
  id: auto
  title: max 100
}

page "/" () allow public {
  heading("Our album")
  raw(html"""
    <form method="post" action="/photos" enctype="multipart/form-data">
      <label>Title <input name="title" value="{sent("title") ?? ""}" maxlength="100" required></label>
      <label>Photo <input type="file" name="photo" accept=".jpg,.png" required></label>
      <p>{mistake("title") ?? mistake("photo") ?? mistake() ?? ""}</p>
      <button>Send</button>
    </form>
    """)
  let photos = try await db.all<Photo>(sort: "-id", take: 30)
  grid(columns: 3) {
    for photo in photos {
      card(photo.title, image: "/photos/{photo.small}", label: photo.title) {
        link("Large", to: "/photos/{photo.file}")
      }
    }
  }
}

api GET "/photos/{file}" (file: string) allow public {
  sendFile("uploads", file)
}

api POST "/photos" (title: string min 1 max 100, photo: Upload max 8 mb only ".jpg .png") fails allow public limit 10 per minute {
  let picture = try await image.from(photo.bytes)
  let name = try await photo.save("uploads", type: "jpg", maxWidth: 1600, maxHeight: 1600)
  let small = "small-{name}"
  try await picture.crop(400, 300).save("uploads/{small}", quality: 75)
  try await db.insert<Photo>(title: title, file: name, small: small)
  goTo("/", flash: "Your photo is here")
}
```

The class has a new field. Your old photos have no small picture, so the program asks what to do with them. For this exercise, stop the program, delete the file `app.db` and the folder `uploads`, and start again.

- `photo.save(..., type: "jpg", maxWidth: 1600, maxHeight: 1600)` saves a smaller copy of the photo. It keeps its shape.
- `picture.crop(400, 300)` cuts exactly this size from the middle. So all cards have the same height.
- A file with the name `cat.jpg` can be something else inside. Asaan looks into the file, and answers "This is not a real .jpg file".
- The saved pictures do not say where the photo was taken. The photo of a phone often does.

## Step 3: delete

```js website file album.an
class Photo {
  id: int
  title: string
  file: string
  small: string
}

table photos of Photo {
  id: auto
  title: max 100
}

page "/" () allow public {
  heading("Our album")
  raw(html"""
    <form method="post" action="/photos" enctype="multipart/form-data">
      <label>Title <input name="title" value="{sent("title") ?? ""}" maxlength="100" required></label>
      <label>Photo <input type="file" name="photo" accept=".jpg,.png" required></label>
      <p>{mistake("title") ?? mistake("photo") ?? mistake() ?? ""}</p>
      <button>Send</button>
    </form>
    """)
  let photos = try await db.all<Photo>(sort: "-id", take: 30)
  grid(columns: 3) {
    for photo in photos {
      card(photo.title, image: "/photos/{photo.small}", label: photo.title) {
        link("Large", to: "/photos/{photo.file}")
        form(to: "/delete/{photo.id}") { button("Delete", kind: "danger") }
      }
    }
  }
}

api GET "/photos/{file}" (file: string) allow public {
  sendFile("uploads", file)
}

api POST "/photos" (title: string min 1 max 100, photo: Upload max 8 mb only ".jpg .png") fails allow public limit 10 per minute {
  let picture = try await image.from(photo.bytes)
  let name = try await photo.save("uploads", type: "jpg", maxWidth: 1600, maxHeight: 1600)
  let small = "small-{name}"
  try await picture.crop(400, 300).save("uploads/{small}", quality: 75)
  try await db.insert<Photo>(title: title, file: name, small: small)
  goTo("/", flash: "Your photo is here")
}

api POST "/delete/{id}" (id: int) fails allow public {
  let photo = try await db.one<Photo>(id)
  if photo == null { fail PublicError("This photo is gone") }
  try await db.delete<Photo>(id)
  try await file.remove("uploads/{photo.file}")
  try await file.remove("uploads/{photo.small}")
  goTo("/", flash: "Deleted")
}
```

First the row, then the two files. The other way round, a mistake in the middle would leave a photo on the page that cannot be shown.

`photo.file` comes from your table, never from the visitor. Else somebody could delete other files.

## Before you put it online

- Now everybody can delete everything. Give the website [accounts](https://asaan.devatstack.com/tutorials/9-logins), write the owner into the table, and use `allow user`.
- Keep `limit 10 per minute`. Else one person can fill your disk.
- Make copies of the folder `uploads` too, and not only of the database.

## Common mistakes

| What you see | Why |
|---|---|
| "`photo` is missing" | `enctype` is missing in the form, or the `name` is not `photo` |
| the picture does not show | `src` must be the address of your `api`, not the name of the folder |
| photos from a new iPhone are refused | they can be `.heic` files. On the iPhone, choose "Most Compatible" in the settings of the camera |

## Try it yourself

- Let people send several photos at once: `photos: [Upload] max 10 only ".jpg .png"`, and `multiple` in the HTML.
- Show how large a photo was: `photo.size` is in bytes.

## What you learned

Uploads, checking a picture, two sizes, sending a file from a private folder, and deleting it.

Next: [Accounts that are complete](https://asaan.devatstack.com/tutorials/35-complete-accounts).
