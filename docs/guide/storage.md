# Files outside your server: `Storage`

**This needs the next version of Asaan, after 0.9.2.**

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
| `files.read(name)` | the data |
| `files.remove(name)` | deletes it. No error when it is not there |
| `files.list("photos/", most: 100)` | the names and sizes |
| `files.link(name, minutes: 10)` | an address that works for a short time |

## Private files

Keep the bucket private, and give each visitor a link that soon stops working. First check that the file belongs to this visitor:

```js check
import { Storage } from "asaan/storage"

fn files(): Storage { return Storage(env("STORAGE_URL") ?? "", bucket: "my-shop", key: env("STORAGE_KEY") ?? "", secretKey: env("STORAGE_SECRET") ?? "") }

print(files().link("bills/7.pdf", minutes: 5))
```

Everybody who has the link can read the file until the time is over.

## Good to know

- The whole file is in memory while it is sent. Very large files, such as films, do not work yet.
- It was tried with a program that acts like such a service, and not yet with every real one.
