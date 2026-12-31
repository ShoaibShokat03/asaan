# Files outside your server: `Storage`

A server has a small disk, and with two servers each has its own. Then keep the files of your visitors in a storage service. This works with every service that speaks *S3*: Amazon S3, Cloudflare R2, MinIO, Backblaze and DigitalOcean.

```js check
import { Storage } from "asaan/storage"

fn files(): Storage {
  return Storage(env("STORAGE_URL") ?? "", bucket: "my-shop", key: env("STORAGE_KEY") ?? "", secretKey: env("STORAGE_SECRET") ?? "")
}

try await files().save("notes/one.txt", "Salam".toBytes(), type: "text/plain")
let back = try await files().read("notes/one.txt")
print(try back.toText())
```

Write the address and the two keys in [`.env`](env.md). For Amazon, also give `region: "eu-west-1"`, the place of your bucket.

| Write | What it does |
|---|---|
| `files.save(name, data, type: "image/png")` | keeps the data. A file with the same name is replaced |
| `files.saveUpload(photo, folder: "photos")` | keeps an [upload](uploads.md), and gives its new name. Nobody can guess it |
| `files.read(name)` | the data, at most 10 MB |
| `files.saveFile(name, path)` | sends a [large file](#large-files) from the disk |
| `files.readFile(name, to: path)` | saves a large file on the disk |
| `files.remove(name)` | deletes it. No error when it is not there |
| `files.list("photos/", most: 100)` | the names and sizes |
| `files.link(name, minutes: 10)` | an address that works for a short time |

## Large files

A film or a backup does not fit in the memory of a small server. `saveFile` and `readFile` work with the disk, in parts of 8 MB:

```js check
import { Storage } from "asaan/storage"

fn files(): Storage { return Storage(env("STORAGE_URL") ?? "", bucket: "my-shop", key: env("STORAGE_KEY") ?? "", secretKey: env("STORAGE_SECRET") ?? "") }

try await files().saveFile("films/tea.mp4", "work/tea.mp4")
try await files().readFile("films/tea.mp4", to: "work/copy.mp4")
```

- When the connection breaks, or the service is too busy, only that part is sent again, up to four times in all.
- When `saveFile` fails, it removes the parts that are already there. When `readFile` fails, an older file on the disk stays as it was. You never see half a file.
- An error comes when the file changes while it is sent or read.
- The kind of the file comes from the end of the name. For another one, write `type: "video/mp4"`.
- Several parts are not sent at the same time, so a very fast connection is not used fully.
- A large file needs time. In a website, do it in a [`job`](jobs.md), not while the visitor waits.

When your server itself stops in the middle, the parts stay in the storage, and they can cost money. Most services have a rule that removes unfinished uploads after some days. Switch it on.

## Pictures in several sizes

**This needs the next version of Asaan, after 0.9.4.**

`Pictures` keeps each photo as WebP in up to six sizes, so a phone gets a small one:

```js website check
import { Storage } from "asaan/storage"
import { Pictures } from "asaan/pictures"

fn files(): Storage { return Storage(env("STORAGE_URL") ?? "", bucket: "my-shop", key: env("STORAGE_KEY") ?? "", secretKey: env("STORAGE_SECRET") ?? "") }
fn photos(): Pictures { return Pictures(files(), folder: "photos") }

api POST "/photo" (photo: Upload max 10 mb only ".jpg .png .webp") fails allow public {
  let name = try await photos().save(photo.bytes)
  goTo("/photo?name={url.encode(name)}")
}

page "/photo" (name: string) allow public {
  image(photos().link(name), label: "Your photo", sizes: photos().links(name))
}
```

| Write | What it does |
|---|---|
| `photos.save(data, quality: 80)` | keeps all sizes, and gives the name. Save this name in your table |
| `photos.links(name, minutes: 60)` | the address of each size, for `sizes` |
| `photos.link(name, minutes: 60)` | the address of the largest one |
| `photos.remove(name)` | deletes all sizes |

- The longest side is at most 1920 dots. For another limit, write `Pictures(files(), most: 1280)`.
- Is the bucket public? Write its address: `Pictures(files(), address: "https://cdn.my-shop.com")`. Then the links never end, and browsers can keep the pictures longer.
- The name holds the width and height, such as `photos/3f..e1_1600x1200.webp`. So the page does not jump.
- When the storage fails in the middle, the sizes that are already there are removed.

`sizes` also works with pictures that somebody else made in several sizes: `sizes: { 640: "https://cdn.x.com/a-640.jpg", 1280: "https://cdn.x.com/a-1280.jpg" }`.

## Private files

Keep the bucket private, and give each visitor a link that soon stops working. First check that the file belongs to this visitor:

```js check
import { Storage } from "asaan/storage"

fn files(): Storage { return Storage(env("STORAGE_URL") ?? "", bucket: "my-shop", key: env("STORAGE_KEY") ?? "", secretKey: env("STORAGE_SECRET") ?? "") }

print(files().link("bills/7.pdf", minutes: 5))
```

Everybody who has the link can read the file until the time is over.

## Good to know

- `save`, `saveUpload` and `read` have the whole file in memory. For large files, use [`saveFile` and `readFile`](#large-files).
- An upload of a visitor is in memory until your `api` ends. `saveUpload` sends it from there, and makes no second copy.
- It was tried with a program that acts like such a service, and not yet with every real one.
