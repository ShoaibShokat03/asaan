# Making pictures smaller

```js check
let picture = try await image.read("uploads/photo.jpg")
print("{picture.width} x {picture.height}")
try await picture.fit(800, 600).save("public/photo.jpg", quality: 80)
try await picture.crop(200, 200).save("public/small.png")
```

| Code | What it does |
|---|---|
| `try await image.read(path)` | opens a jpg, png, webp or gif file |
| `try await image.from(photo.bytes)` | opens the bytes of an upload |
| `picture.fit(800, 600)` | fits inside this size. It keeps the shape, and never makes the picture bigger |
| `picture.crop(200, 200)` | fills exactly this size, cut from the middle |
| `try await picture.save(path, quality: 80)` | saves it. The name must end with `.jpg`, `.jpeg`, `.png` or `.webp` |
| `try await picture.toBytes("jpg")` | gives the file as `bytes` |

`fit` and `crop` give a new `Picture`. `quality` is 1 to 100, only for jpg and webp. Without it, it is 85.

## WebP: the same photo in a smaller file

```js check
let picture = try await image.read("uploads/photo.jpg")
try await picture.save("public/photo.webp", quality: 80)
try await picture.save("public/drawing.webp", quality: 100)
```

- Every browser of today shows WebP.
- It can be clear in some places, like a png.
- `quality: 100` keeps every dot exactly. This is good for drawings and logos. The file is often smaller than a png.
- A side can have at most 16383 dots.
- Of a moving WebP, Asaan reads the first picture.

## GIF

Asaan reads GIF files too. Of a moving one, it takes the first picture, which is good for a small preview. It does not write GIF: save it as png or webp.

Photos of an iPhone can be HEIC files, and some websites give AVIF files. Asaan cannot read these, and the error says so. Most browsers of iPhones change a HEIC photo into a jpg by themselves when a form asks for `.jpg`.

## Good to know

- On Linux and Mac, jpg and png need two small libraries: `sudo apt install libturbojpeg0 libpng16-16` (on Ubuntu, the first is `libturbojpeg`), or `brew install jpeg-turbo libpng`. WebP and GIF need nothing, and Windows needs nothing.
- To show a photo in the right size on each screen, you need no code: see [Uploads](uploads.md#the-right-size-for-each-screen).
- A file that is broken, or is not a jpg, png, webp or gif, gives an error that you can catch.
- The limits are 50 MB and 50 million dots (width x height). Bigger pictures are refused before they are opened.
- A photo that was taken sideways is turned the right way.
- Saved pictures do not say where the photo was taken.
- A jpg has no transparency. Clear parts become white.
