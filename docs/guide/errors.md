# Errors

Some work can go wrong: a file is missing, or a visitor types letters where a number should be. In Asaan a function says that it
can fail, and the code that calls it must decide what happens then. You cannot forget it.

```js
fn readAge(text: string): int fails {
  let age = try int.parse(text)
  if age > 150 { fail "Age {age} is not possible" }
  return age
}

print(readAge("25") catch 0)
print(readAge("900") catch 0)
```

```output
25
0
```

## The words

| Word | Meaning |
|---|---|
| `fails` | This function can go wrong. It stands after the result type |
| `fail "message"` | Stop here with an error |
| `try f()` | Call `f`. When it fails, pass the error on |
| `f() catch ...` | Call `f`. When it fails, do this |
| `try { ... } catch err { ... }` | Do many lines. When one of them fails, do this |

## Handle it: `catch`

With another value:

```js
let age = int.parse("abc") catch 18
print(age)
```

```output
18
```

With code. `err` is a name that you choose, and `err.message` is the text of the error:

```js
fn save(name: string) fails {
  if name == "" { fail "The name is empty" }
  print("Saved {name}")
}

save("Ali") catch err { print("Problem: {err.message}") }
save("") catch err { print("Problem: {err.message}") }
```

```output
Saved Ali
Problem: The name is empty
```

When you need the value after it, the block must leave with `return`, `fail`, `break` or `continue`, because there is no value to
go on with:

```js
for text in ["10", "ten", "30"] {
  let number = int.parse(text) catch err {
    print("Skip: {err.message}")
    continue
  }
  print(number * 2)
}
```

```output
20
Skip: "ten" is not a whole number
60
```

## Many lines at once: `try { }`

When many lines can fail and you want one answer for all of them, put them in a `try { }`:

```js
fn half(text: string): int fails {
  let number = try int.parse(text)
  if number < 0 { fail "Not below 0, please" }
  return div(number, 2)
}

try {
  let a = half("10")
  let b = half("-4")
  print("{a} and {b}")
} catch err {
  print("Problem: {err.message}")
}
```

```output
Problem: Not below 0, please
```

- The lines inside need no `try` of their own. After the first error, the other lines are left out.
- There are no `( )` around `err`.
- It does not give a value. For one value, use `f() catch 0`.
- There is no `finally`. Write that code after the block.
- Parts of a page, such as `text("...")`, cannot be inside it. Get the data inside, and show it after the block.

## Pass it on: `try`

`try` stands before the call. When it fails, your function stops too, with the same error. So your function must also say `fails`:

```js
fn half(text: string): int {
  let number = try int.parse(text)
  return div(number, 2)
}
print(half("8"))
```

```error
Error: `try` passes an error on, so `half` must say `fails`
  in hello.an, line 2, column 16

    2 |   let number = try int.parse(text)
      |                ^^^^^^^^^^^^^^^^^^^

  Help: Write: fn half(...): int fails
```

With `fails` it works:

```js
fn half(text: string): int fails {
  let number = try int.parse(text)
  return div(number, 2)
}
print(half("8") catch 0)
```

```output
4
```

## `try` outside functions

In code outside functions, `try` stops the whole program when something fails:

```js
print("Start")
let number = try int.parse("abc")
print("This line does not run")
```

```error
Start
Error: "abc" is not a whole number
  in hello.an, line 2
```

This is good for small tools. In bigger programs, use `catch` to help the person who uses it.

## Doing nothing is refused

```js
fn save() fails { fail "The disk is full" }
save()
```

```error
Error: `save` can fail, and that is not handled here
  in hello.an, line 2, column 1

    2 | save()
      | ^^^^^^

  Help: Write `try` before it to stop the program when it fails, or `catch` after it to handle it.
```

And when nothing can fail, `try` and `catch` are refused too. So when you see `try`, you know that there is a reason.

## The kind of an error

Every error has a `message` and a `kind`. Both are text.

| `err.kind` | When |
|---|---|
| `"public"` | Made with `fail PublicError("...")`. A visitor may read it |
| `"badInput"` | Text, JSON or a file name could not be read |
| `"server"` | All others, such as `fail "..."` and files |
| `"network"` | [Another server](http.md) could not be reached. In a page: the server of your website |
| `"duplicate"`, `"busy"` and others | Only from the [database](database.md#the-kind-of-a-database-error) |
| `"signedOut"`, `"notAllowed"` | Only in a [live screen](live-screens.md): the visitor must sign in, or may not do this |
| the name, such as `"OutOfStock"` | [An error of your own](#errors-of-your-own-error) |

```js
fn order(count: int) fails {
  if count > 10 { fail PublicError("At most 10, please") }
  fail "The printer is broken"
}
order(50) catch err { print("{err.kind}: {err.message}") }
order(5) catch err { print("{err.kind}: {err.message}") }
```

```output
public: At most 10, please
server: The printer is broken
```

## Errors of your own: `error`

An error can carry values. Give it a name and fields, like a class:

```js
error OutOfStock {
  product: string
  left: int
}

fn buy(count: int) fails {
  if count < 1 { fail "Buy at least one" }
  if count > 2 { fail OutOfStock("Not enough pens", product: "Pen", left: 2) }
}

for count in [5, 0] {
  buy(count) catch err {
    if err is OutOfStock { print("Only {err.left} x {err.product} left") } else { print(err.message) }
  }
}
```

```output
Only 2 x Pen left
Buy at least one
```

- `is` asks which error it is. Inside the `{ }` you can use its fields.
- The message always comes first. It is `err.message`, as for every error.
- `fail err` in a `catch` passes the same error on.
- `export error` lets other files use it.
- Visitors never see its message. For them, use `PublicError`.

`is` also works for [classes and interfaces](interfaces.md#which-class-is-it-is).

## In a website

- `fail PublicError("...")` shows its message to the visitor, with status 400.
- Any other error is private. The visitor sees "Something went wrong" with a number. Your terminal shows the same number with
  the real message, the file and the line.

See [Pages](pages.md#errors-in-a-page) and [Api](api.md#errors).

## Mistakes in the program

Some problems are mistakes in the code: a list position that does not exist, a division by zero, a number that is too big. They
cannot be caught. They stop the program with the line, and in a website only the visit where they happen. Prevent them with a
check, such as `list.get(i)`.

## Common mistakes

| You wrote | Write this |
|---|---|
| `try { save() } catch (e) { }` | `try { save() } catch err { }`, or shorter: `save() catch err { }` |
| `throw "x"` or `throw new Exception("x")` | `fail "x"` |
| `catch { ... }` | `catch err { ... }` |
| `finally { ... }` | Write the code after the block |
| `try save() catch 0` | Only one: `try save()` or `save() catch 0` |
| `fn f() fails: int` | `fn f(): int fails` |
