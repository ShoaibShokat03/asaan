# Films and sounds

A phone makes a film of 200 MB, and your website needs a small one. `video` does this work:

```js check
try await video.convert("film.mov", to: "film.mp4", height: 720)

let picture = try await video.picture("film.mp4", second: 3)
try await picture.save("film.jpg")
```

**This needs the next version of Asaan, after 0.9.2**, and the free program **FFmpeg**. Install it once on the computer where your program runs:

| Computer | Write this in the terminal |
|---|---|
| Windows | `winget install Gyan.FFmpeg` |
| Linux | `sudo apt install ffmpeg` |
| Mac | `brew install ffmpeg` |

Then open a new terminal. FFmpeg is not a part of Asaan and has its own licence. Read it before you give FFmpeg to others together with your program.

## What it can do

| Code | What it does |
|---|---|
| `try await video.read("film.mp4")` | gives a `Video`: `width`, `height`, `seconds` and `hasSound` |
| `try await video.convert("film.mov", to: "film.mp4")` | makes a new film. Its name ends with `.mp4` or `.webm` |
| `try await video.picture("film.mp4", second: 3)` | gives one [picture](images.md) of the film |
| `try await video.sound("film.mp4", to: "talk.mp3")` | takes only the sound: `.mp3`, `.m4a`, `.ogg` or `.wav` |

An `.mp4` plays everywhere. A `.webm` is often smaller, but takes longer to make.

`convert` can also have:

| Input | What it does |
|---|---|
| `width: 1280`, `height: 720` | the most it may have. It keeps its shape, and never gets bigger |
| `start: 10`, `seconds: 30` | only this part of the film. Also for `sound` |
| `quality: 70` | 1 to 100. More looks better, and the file is bigger |
| `minutes: 60` | how long the work may take. Then it is stopped |
| `onProgress: ...` | says how far it is |

## How far is it?

```js check
try await video.convert("film.mov", to: "film.mp4", onProgress: (percent) => print("{percent} %"))
```

## In a website

A film can need many minutes, so do it in a [job](jobs.md). Then the visitor does not wait:

```js check
class User {
  id: int
  email: string
  secret passwordHash: string
}
table users of User { id: auto }

class Film {
  id: int
  file: string
  ready: bool = false
}
table films of Film { id: auto }

job makeSmall(id: int, name: string) {
  try await video.convert("films/{name}", to: "films/{id}.mp4", height: 720)
  try await db.update<Film>(id, ready: true)
}

api POST "/films" (film: Upload only ".mp4 .mov .webm" max 200 mb) fails allow user {
  let name = try await film.save("films")
  let saved = try await db.insert<Film>(file: name)
  makeSmall.add(saved.id, name)
  goTo("/films/{saved.id}")
}
```

To show the film, write `video("/film.mp4", label: "How we bake")` in the [page](design.md).

## Good to know

- Asaan looks at the start of the file first. Only real films and sounds go to FFmpeg: mp4, mov, webm, mkv, avi, mpeg, mp3, m4a, wav, ogg and flac. FFmpeg may open only this one file, and nothing from the internet.
- The new file does not say where the film was taken.
- A film that was taken with an upright phone stays upright.
- A file with the name of `to` is replaced. After a mistake, it is removed.
- Is FFmpeg missing, or the film broken? Then you get an error that you can [catch](errors.md).
