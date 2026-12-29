# C libraries

You can use functions that were written in C. Do this only when you need something that Asaan does not have.

> **A mistake in C code can stop your whole website,** for all visitors. It can also break data in memory without any message. Asaan cannot check
> C code. So each place says `unsafe`, and you should only use C code that you trust.

## The first example

```js
unsafe library "kernel32.dll" {
  fn GetTickCount64(): uint64
}

fn main() {
  let milliseconds = unsafe GetTickCount64()
  print(milliseconds > 0)
}
```

```output
true
```

`kernel32.dll` is a library of Windows. The function says how long the computer is on.

- `unsafe library` names the file, and the functions in it that you use.
- `unsafe` before a call shows that this one runs C code. Without it, the program is refused.

**The line in your code must be exactly right.** Asaan cannot see in the library which inputs a function has. A wrong type or a missing input is a
mistake that no message shows.

## Your own C code

Save this as `shapes.c`:

```c
int area(int width, int height) {
  return width * height;
}
```

Make a library of it, with a C compiler for 64-bit Windows:

```text
gcc -shared -O2 -o lib/shapes.dll shapes.c
```

On Linux, write `gcc -shared -fPIC -O2 -o lib/shapes.so shapes.c`. On macOS, the file is `lib/shapes.dylib`. Your Asaan code stays the same: `"./lib/shapes.dll"`
finds the file of the system on which you build.

Then use it:

```text
unsafe library "./lib/shapes.dll" {
  fn area(width: int32, height: int32): int32
}

export fn areaOf(width: int, height: int): int {
  return unsafe area(width, height)
}
```

Other files import `areaOf`, a normal function. A C function itself cannot be exported. So all C code stays in one file, and the rest of your program
does not see it.

| You write | Which file |
|---|---|
| `"./lib/shapes.dll"` | your own file. The path starts from the folder of this `.an` file |
| `"user32.dll"` | a library of Windows |
| `"./lib/shapes.a"` | your own file, and its code goes into your program |

After `asaan build`, a `.dll` must stay next to the program, in the same folder as before. The command tells you which files. A `.a` file is not needed any more.

## The types

| In C | Write | In Asaan |
|---|---|---|
| `int8_t`, `int16_t`, `int`, `int64_t` | `int8`, `int16`, `int32`, `int64` | `int` |
| `uint8_t`, `uint16_t`, `uint32_t`, `uint64_t` | `uint8`, `uint16`, `uint32`, `uint64` | `int` |
| `long` on Windows | `int32` | `int` |
| `float`, `double` | `float32`, `float64` | `float` |
| `bool` | `bool` | `bool` |
| `BOOL` of Windows | `int32`, and compare it with 0 | `int` |
| `const char *` | `string` | `string` |
| `const char *` that can be `NULL` | `string?` | `string?` |
| `const char16_t *`, `LPCWSTR` of Windows | `string16` | `string` |
| `const unsigned char *` | `bytes` | `bytes` |
| `const float *`, an array of numbers | `[float32]` | `[float]` |
| a `struct` | [a `struct`](#struct) | an object |
| `int *`, that C fills in | [`out width: int32`](#values-that-c-fills-in-out) | a result |
| a function that C calls | [`fn(a: int32): bool`](#functions-that-c-calls) | a function |
| a pointer to something that C keeps | a `handle` | a `handle` |
| `void`, as result | leave out the `:` and the type | nothing |

- A number that does not fit is an error, and never a wrong number. So `300` for a `uint8` stops this visit.
- Text is UTF-8. A result is copied at once. When C made its memory with `malloc`, C must also free it: Asaan never does.
- For `bytes`, also give the length: `fn sum(data: bytes, length: int64): int32`, then `unsafe sum(photo, photo.length)`.
- The C code can only read the text, the `bytes` and the lists that it gets, and only until it is done. It must not change or keep them.

There are no pointers in Asaan. For an address, say what C does with it: `in`, `out` or `var`.

## Values that C fills in: `out`

Many C functions fill in a value, and give back only if it worked. Write `out` before such an input. You do not give it in the call: it comes back.

```js
unsafe library "kernel32.dll" {
  struct SystemTime {
    year: uint16
    month: uint16
    weekday: uint16
    day: uint16
    hour: uint16
    minute: uint16
    second: uint16
    milliseconds: uint16
  }
  fn GetSystemTime(out time: SystemTime)
  fn GetDiskFreeSpaceExW(folder: string16, out free: uint64, out total: uint64, out freeForAll: uint64): int32
}

fn main() {
  let now = unsafe GetSystemTime()
  print(now.year > 2000)
  let (ok, free, total, _) = unsafe GetDiskFreeSpaceExW("C:\\")
  print(ok != 0 && free <= total)
}
```

```output
true
true
```

The result of the C function comes first, and then each `out`, in the same order. There can be 5 values together. Write `_` for one that you do not need.

For text, `bytes` and lists, say how much room C gets. That is a number, or the name of an input:

```js
unsafe library "kernel32.dll" {
  fn GetTempPathW(room: uint32, out path: string16(room)): uint32
}

fn main() {
  let (length, path) = unsafe GetTempPathW(300)
  print(length == path.length)
}
```

```output
true
```

| In C | Write |
|---|---|
| `int *`, that C fills in | `out width: int32` |
| `Point *`, that C fills in | `out point: Point` |
| `Shape **`, that C fills in | `out shape: Shape?` |
| `char *`, room for text | `out name: string(100)` |
| `void *`, room for data | `out data: bytes(length)` |
| `float *`, room for numbers | `out points: [float32](count)` |
| `const Point *`, that C only reads | `in point: Point`. When it can be `NULL`: `in point: Point?` |
| `int *`, that C reads and changes | `var width: int32` |
| `unsigned char *`, that C changes | `var data: bytes` |

With `var`, C changes your own variable. So the call needs a `var`, and for a `struct` an object.

A result can have a size too: `fn picture_data(picture: Picture, out length: int64): bytes(length)`. Asaan copies the data at once.

## `struct`

Write the fields in the same order as in C, with their types. The names can be your own. Asaan puts them at the same places in memory as C.

```js
unsafe library "user32.dll" {
  struct Box {
    left: int32
    top: int32
    right: int32
    bottom: int32
  }
  fn InflateRect(var box: Box, width: int32, height: int32): int32
  fn EqualRect(in a: Box, in b: Box): int32
}

fn main() {
  let box = Box(10, 10, 20, 20)
  unsafe InflateRect(box, 5, 1)
  print("{box.left} {box.top} {box.right} {box.bottom}")
  print(unsafe EqualRect(box, Box(right: 25, bottom: 21, left: 5, top: 9)) != 0)
}
```

```output
5 9 25 21
true
```

- In your code it is an object, like one of a [class](classes.md) where all fields are `var`. A field that you leave out is 0, `false`, empty or `null`.
- `point: Point` gives C a copy, as `Point point` in C. `in`, `out` and `var` give its address, as `Point *point`.
- For an array inside the struct, write its size: `char name[32]` is `name: string(32)`, `unsigned char id[16]` is `id: bytes(16)`, and `float m[4]` is `m: [float32](4)`.
- A struct with a `union` or bit fields, and one that is packed, cannot be written. Use a `handle`, or a small C function.

## Functions that C calls

Some C functions call a function of yours, for example once for each window. Give it like any other [function](functions.md#functions-as-values):

```js
unsafe library "msvcrt.dll" {
  fn qsort(var numbers: [int32], count: uint64, size: uint64, compare: fn(a: [int32](1), b: [int32](1)): int32)
}

fn main() {
  var numbers = [30, 10, 20]
  unsafe qsort(numbers, numbers.length, 4, (a, b) => a[0] - b[0])
  print(numbers)
}
```

```output
[10, 20, 30]
```

- **C can call it only until the C function is done.** A library that keeps your function and calls it later cannot be used this way. When it tries, the program stops with an error.
- It must be quick, and it cannot use `await` or give an error back.
- C can only call it from the same thread.
- For the `void *user` that many libraries have, write `user: int64` and give 0. Your function can use the values around it.

## Something that C keeps: `handle`

Many libraries open something, and give back a pointer to it. In Asaan that is a `handle`: a closed box, that you can only give back to the same library.

```text
unsafe library "./lib/shapes.dll" {
  handle Shape
  fn shape_open(name: string): Shape?
  fn shape_name(shape: Shape): string
  fn shape_close(shape: Shape)
}

export class Drawing {
  private shape: Shape

  static fn open(name: string): Drawing fails {
    let shape = unsafe shape_open(name)
    if shape == null { fail "The drawing could not be opened" }
    return Drawing(shape)
  }

  fn name(): string { return unsafe shape_name(this.shape) }

  fn close() { unsafe shape_close(this.shape) }
}
```

- `Shape?` says that C can give `NULL`. Then you must check it. Without the `?`, a `NULL` is an error.
- A handle cannot be shown, saved, sent or exported. Keep it in a `private` field, as here.
- **Nothing closes this one for you.** Call `close()` once, and use the handle never after that.

### It can close by itself: `closed by`

Name the C function that closes it:

```text
unsafe library "./lib/shapes.dll" {
  handle Shape closed by shape_close
  fn shape_open(name: string): Shape?
  fn shape_close(shape: Shape)
}
```

Now C closes the shape as soon as nothing in your program uses it any more. In a website, that is also so when a visit stops with an error.

- You can still close it earlier: `unsafe shape_close(shape)`. It is never closed two times, and using it after that is an error.
- The function must take the handle, and nothing else.
- Use it only for a handle that you must close. When the library keeps it, as with the window of another program, write only `handle Window`.

## From a header file: `c-header`

You do not have to write all this yourself. Most libraries have a header file, that ends with `.h`:

```text
asaan c-header shapes.h
```

This shows the whole `unsafe library` part, with its structs, handles, functions and numbers. Copy what you need. For a function that cannot be used, it says why.
**Look at each line before you use it:** a header does not say if C fills in a value or only reads it, and who must close something.

## In a website

- A C function runs on the server, never in the browser.
- **While it runs, all visitors wait.** So only use functions that are quick. For slow work, [start another program](run-programs.md). That is safer too:
  when it breaks, your website goes on.
- A [package](packages.md) cannot use C libraries.

## Common mistakes

```js
unsafe library "kernel32.dll" {
  fn GetTickCount64(): uint64
}

fn main() {
  print(GetTickCount64())
}
```

```error
Error: `GetTickCount64` is a C function, so its call needs `unsafe`
  in hello.an, line 6, column 9

    6 |   print(GetTickCount64())
      |         ^^^^^^^^^^^^^^^^

  Help: Write: unsafe GetTickCount64(...). A mistake in C code can stop the whole program, so each call shows it.
```

| You wrote | Write this |
|---|---|
| `int` | `int32` for `int` in C, and `int64` for `long long` |
| `char*` | `string` for text, `bytes` for data |
| `int*` | `out width: int32`, or `in` or `var` |
| `unsafe { ... }` | `unsafe` before each call |
| `"shapes.dll"` for your own file | `"./shapes.dll"` |
