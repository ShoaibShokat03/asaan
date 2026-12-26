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
| `const unsigned char *`, only as input | `bytes` | `bytes` |
| a pointer to something that C keeps | a `handle` | a `handle` |
| `void`, as result | leave out the `:` and the type | nothing |

- A number that does not fit is an error, and never a wrong number. So `300` for a `uint8` stops this visit.
- Text is UTF-8. A result is copied at once. When C made its memory with `malloc`, C must also free it: Asaan never does.
- For `bytes`, also give the length: `fn sum(data: bytes, length: int64): int32`, then `unsafe sum(photo, photo.length)`.
- The C code can only read the text and the `bytes` that it gets, and only until it is done. It must not change or keep them.

There are no pointers in Asaan. A C function that fills in a value, takes a `struct`, or calls a function of yours cannot be used directly. Write a small
C function around it.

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
- **Nothing closes it for you.** Call `close()` once, and use the handle never after that. Often `defer drawing.close()` is the easiest way.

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
| `unsafe { ... }` | `unsafe` before each call |
| `"shapes.dll"` for your own file | `"./shapes.dll"` |
