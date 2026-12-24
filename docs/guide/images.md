# Making pictures smaller

```js check
let picture = try await image.read("uploads/photo.jpg")
print("{picture.width} x {picture.height}")
try await picture.fit(800, 600).save("public/photo.jpg", quality: 80)
try await picture.crop(200, 200).save("public/small.png")
```

| Code | What it does |
|---|---|
| `try await image.read(path)` | opens a jpg or png file |
| `try await image.from(photo.bytes)` | opens the bytes of an upload |
| `picture.fit(800, 600)` | fits inside this size. It keeps the shape, and never makes the picture bigger |
| `picture.crop(200, 200)` | fills exactly this size, cut from the middle |
| `try await picture.save(path, quality: 80)` | saves it. The name must end with `.jpg`, `.jpeg` or `.png` |
| `try await picture.toBytes("jpg")` | gives the file as `bytes` |

`fit` and `crop` give a new `Picture`. `quality` is 1 to 100, only for jpg. Without it, it is 85.

## Good to know

- A file that is broken, or is not a jpg or png, gives an error that you can catch.
- The limits are 50 MB and 50 million dots (width x height). Bigger pictures are refused before they are opened.
- A photo that was taken sideways is turned the right way.
- Saved pictures do not say where the photo was taken.
- A jpg has no transparency. Clear parts become white.
