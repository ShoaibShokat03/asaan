# Files

`file` reads and writes files on the disk.

```js
try await file.write("hello.txt", "Hello")
print(try await file.read("hello.txt"))
```

```output
Hello
```

Every call needs [`await`](async.md), because the disk takes time. All except `exists` can fail, so they also need
[`try` or `catch`](errors.md).

## All calls

| Write | Does |
|---|---|
| `try await file.read(path)` | gives the whole text |
| `try await file.write(path, text)` | makes the file, or replaces **everything** in it |
| `try await file.append(path, text)` | adds text at the end. Makes the file when it is missing |
| `await file.exists(path)` | is there a file or folder with this name? |
| `try await file.list(path)` | the names in a folder, in order |
| `try await file.remove(path)` | deletes one file for ever. It never deletes a folder |
| `try await file.makeFolder(path)` | makes a folder, and the folders on the way to it |

```js
try await file.makeFolder("data/2026")
try await file.write("data/log.txt", "First\n")
try await file.append("data/log.txt", "Second\n")
print(try await file.read("data/log.txt"))
print(try await file.list("data"))
try await file.remove("data/log.txt")
print(await file.exists("data/log.txt"))
```

```output
First
Second

["2026", "log.txt"]
false
```

`write` and `append` do not add a new line. Write `\n` yourself. `file.makeFolder` is no problem when the folder is already there.

## The path

A path such as `data/log.txt` starts from the folder where you **run** the program. That is not always the folder of the `.an` file.
Use `/` between folders. It also works on Windows, and a `\` would need to be written twice.

## Go through the lines

```js
try await file.write("names.txt", "Ali\nSara\n\nOmar\n")
let text = try await file.read("names.txt")
for line in text.replace("\r", "").split("\n") {
  if line == "" { continue }
  print("Hello {line}")
}
```

```output
Hello Ali
Hello Sara
Hello Omar
```

Many Windows programs end a line with `\r\n`. The `replace` removes the `\r`.

## When it goes wrong

```js
let text = await file.read("none.txt") catch err {
  print(err.message)
  return
}
print(text)
```

```output
The file `none.txt` was not found
```

Do not use `file.exists` only to be safe before `file.read`. The file can disappear between the two lines. `catch` handles every
case.

```js
let settings = await file.read("settings.txt") catch "color=blue"
print(settings)
await file.write("no-folder/a.txt", "x") catch err { print(err.message) }
```

```output
color=blue
The folder for the file `no-folder/a.txt` was not found
```

## Files that are not text

A picture, a PDF or a sound is not text. Read it as `bytes`, the type for raw data:

```js check
let photo = try await file.readBytes("photo.jpg")
print(photo.length)
try await file.writeBytes("copy.jpg", photo)
```

| Write | Gives |
|---|---|
| `photo.length` | how many bytes |
| `"Salam".toBytes()` | bytes from text |
| `try data.toText()` | text from bytes. It fails when they are not real text |
| `data.toBase64()` | the bytes as letters, for JSON or an email |
| `try base64.toBytes(text)` | back from these letters |

```js
let data = "Salam".toBytes()
print(data.length)
print(try data.toText())
print(data.toBase64())
```

```output
5
Salam
U2FsYW0=
```

- To look at one byte, to change bytes, or to build your own file, see [`bytes`](bytes.md).
- `length` counts bytes, not letters. A letter such as `é` is 2 bytes.
- Bytes cannot be printed, and they cannot be in JSON, in the database or in the browser. Save them in a file.
- For files of a visitor, see [Uploads](uploads.md).
- For ZIP, Excel and Word, see [ZIP, Excel and Word files](zip-and-excel.md).

## Limits

- `file.read` and `file.write` are for text in UTF-8. For other files, see [Files that are not text](#files-that-are-not-text).
- One file can be at most 256 MB.
- The dates and sizes of files, renaming, and removing folders do not exist.

## In a website

A path can come from a visitor, and a visitor could try `../../passwords.txt`. So in a `page` or `api` Asaan only allows files in the
folder of your program. These stay closed there too:

- names that start with a dot, such as `.env`
- your code (`.an`), databases (`.db`, `.sqlite`) and programs (`.exe`, `.bat` and others)

Code outside pages, such as a tool that you start yourself, can use every file that Windows allows you to use.

## Save objects

To save lists and objects, change them to JSON first. See [JSON](json.md). For a website with many visitors, use a
[database](database.md) instead of files. Two visitors who write to one file could lose each other's changes.
