# Raw data: `bytes`

A picture, a sound, a PDF and a message of a device are not text. They are *bytes*: a row of numbers from 0 to 255. The type for them is `bytes`.

**Reading one byte, changing and building bytes need the next version of Asaan, after 0.9.2.** Until then, you can read, save and count bytes. See [Files](files.md#files-that-are-not-text).

```js
var data = Bytes()
data.addText("Salam")
data.addUint8(33)

print(data.length)
print(data[0])
print(try data.toText())
```

```output
6
83
Salam!
```

`bytes` work like a list of small numbers, but a million of them need only one million bytes of memory.

## Make bytes

| Write | Gives |
|---|---|
| `Bytes()` | no bytes yet, to add to it |
| `Bytes(100)` | 100 zeros |
| `Bytes([1, 2, 255])` | these three bytes |
| `"Salam".toBytes()` | bytes from text |
| `try await file.readBytes("photo.jpg")` | bytes from a file |
| `try base64.toBytes(text)` | bytes from base64 |

## Read them

| Write | Gives |
|---|---|
| `data[0]` | the first byte, as an `int` from 0 to 255 |
| `data[0..3]` | the first four bytes |
| `data.slice(4, 10)` | from position 4, up to but without 10 |
| `data.length`, `data.isEmpty()` | how many, and if there are none |
| `data.indexOf(part)` | where this part starts, or `null` |
| `data.startsWith(part)` | `true` when it starts with this part |
| `data.toList()` | a list of `int` |
| `data.toHex()` | text such as `ff00a1` |
| `data.toBase64()`, `try data.toText()` | text. `toText` fails when the bytes are not real text |

A loop goes through all of them:

```js
let data = Bytes([10, 20, 30])
var sum = 0
for b in data { sum += b }
for i, b in data { print("{i}: {b}") }
print(sum)
```

```output
0: 10
1: 20
2: 30
60
```

## Change them

Use `var`, as for a list:

```js
var data = Bytes(3)
data[1] = 200
data.addBytes(Bytes([7, 8]))
print(data.toList())
```

```output
[0, 200, 0, 7, 8]
```

A copy has its own bytes. When you change one, the other stays the same.

## Numbers with an exact size

In your program, a whole number is always an `int`. You need the other sizes only inside bytes, because a file or a device says how many bytes a number has:

| Size | From | To | Bytes |
|---|---|---|---|
| `Int8` | -128 | 127 | 1 |
| `Uint8` | 0 | 255 | 1 |
| `Int16` | -32,768 | 32,767 | 2 |
| `Uint16` | 0 | 65,535 | 2 |
| `Int32` | -2,147,483,648 | 2,147,483,647 | 4 |
| `Uint32` | 0 | 4,294,967,295 | 4 |
| `Int64` | the same as `int` | | 8 |
| `Uint64` | 0 | the biggest `int` | 8 |
| `Float32` | about 7 digits | | 4 |
| `Float64` | the same as `float` | | 8 |

Put `read`, `add` or `set` in front:

```js
var data = Bytes()
data.addUint16(500)             // at the end
data.addFloat32(1.5)
data.setUint16(0, 600)          // at position 0
print(data.readUint16(0))
print(data.readFloat32(2))
```

```output
600
1.5
```

**Two orders.** Most files put the small part of a number first. Some files and most network protocols put the big part first. Then write `big: true`:

```js
var data = Bytes()
data.addUint16(1, big: true)
print(data.toList())
print(data.readUint16(0, big: true))
```

```output
[0, 1]
1
```

## Example: make a picture

A BMP file has 54 bytes that describe the picture, and then three bytes for each point: blue, green and red.

```js check
let width = 200
let height = 100
let row = div(width * 3 + 3, 4) * 4    // each row is filled up to a multiple of 4

var out = Bytes()
out.addText("BM")
out.addUint32(54 + row * height)       // the size of the file
out.addUint32(0)
out.addUint32(54)                      // where the points start
out.addUint32(40)
out.addInt32(width)
out.addInt32(height)
out.addUint16(1)
out.addUint16(24)                      // bits for each point
for i in 1..6 { out.addUint32(0) }

for y in 0..height - 1 {
  for x in 0..width - 1 {
    out.addUint8(200)
    out.addUint8(y * 2)
    out.addUint8(x)
  }
  for i in 1..row - width * 3 { out.addUint8(0) }
}
try await file.writeBytes("sky.bmp", out)
```

And to read one:

```js check
let data = try await file.readBytes("sky.bmp")
if data.startsWith("BM".toBytes()) && data.length >= 54 {
  print("{data.readInt32(18)} x {data.readInt32(22)}")
}
```

## Good to know

- **A number that does not fit** stops the program with a message, such as `256 does not fit in uint8`. It is never silently a wrong number.
- **A place outside the bytes** stops it too, as with a list. So look at `data.length` first when a file comes from somebody else.
- `==` compares all bytes. `+` does not exist: write `first.addBytes(second)`.
- Bytes cannot be printed, and they cannot be in JSON, in the database or in the browser. Use `toBase64()`, or save them in a file.
