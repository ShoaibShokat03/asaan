# Names and values

A **value** is a piece of data, such as `25` or `"Ali"`. A **name** lets you use that value again later.
Some languages call a name a *variable*.

```js
let name = "Ali"
print(name)
```

```output
Ali
```

`print` shows a value in the terminal, the window where you type commands.

## `let` and `var`

| Word | Meaning |
|---|---|
| `let` | The value can never change |
| `var` | The value can change |

```js
let city = "Lahore"
var visitors = 10
visitors = 12
visitors += 1
print("{city}: {visitors}")
```

```output
Lahore: 13
```

Start with `let`. Change it to `var` when Asaan tells you that the value cannot change. Then a reader of
your code knows at once which values stay the same.

`visitors += 1` is short for `visitors = visitors + 1`. There are four short forms: `+=`, `-=`, `*=`, `/=`. To add or take away 1, write `visitors++` or `visitors--`, on a line of its own.

## The value must be there from the start

Every name needs a value when you make it. There are no empty names:

```js
var total: int
total = 5
```

```error
Error: Expected `=` and a value, but found a new line
  in hello.an, line 1, column 15

    1 | var total: int
      |               ^

  Help: Every name needs a value from the start, like: let count = 0
```

## Choosing a name

- Use English letters, digits and `_`. The first one cannot be a digit.
- Big and small letters are different: `total` and `Total` are two names.
- Words of the language, such as `class` or `if`, cannot be names.
- The usual style is `firstName`: a small letter first, and a big letter for each next word. Classes and enums
  start with a big letter: `Product`.

## Where a name can be used

A name can be used from the line where it is made until the end of the block. A **block** is the part between
`{` and `}`.

```js
if true {
  let message = "inside"
  print(message)
}
print(message)
```

```error
Error: `message` does not exist here
  in hello.an, line 5, column 7

    5 | print(message)
      |       ^^^^^^^
```

When you need the value after the block, make the name before it:

```js
var message = "nobody came"
if true {
  message = "somebody came"
}
print(message)
```

```output
somebody came
```

A name can be made only once. An inner block cannot make the same name again, so a name never has two meanings:

```js
let count = 1
let count = 2
```

```error
Error: `count` already exists. It was made on line 1
  in hello.an, line 2, column 5

    2 | let count = 2
      |     ^^^^^

  Help: Choose another name. To change a `var`, write: count = ...
```

Functions do not see names that are made outside them. See [Functions](functions.md#functions-do-not-see-names-outside-them).

## Comments

A comment is text for people. Asaan does not read it.

```js
// One line.
/* Many
   lines. */
print("Done") // also after code
```

```output
Done
```

## Lines

A new line ends a statement, so there is no `;`. A long line can continue inside `( )` and `[ ]`, and after a sign
such as `+`:

```js
let total = 100 +
  20 +
  3
let colors = [
  "red",
  "blue",
]
print("{total} {colors.length}")
```

```output
123 2
```

A line cannot *start* with `.` or `+`. Put the sign at the end of the line before.

## Fixed values: `const`

A `const` is a value that never changes. It stands outside functions, and every function, page and `api` of the file can use it:

```js
const taxRate: decimal = 0.17
const sizes = ["small", "big"]

fn withTax(price: decimal): decimal { return price + price * taxRate }

print(withTax(100))
print(sizes)
```

```output
117
["small", "big"]
```

- Its value must be known before the program runs: numbers, text, lists, maps, choices of an `enum`, sums of these, and other constants. A call such as
  `env("KEY")` is not possible.
- `export const` lets other files use it. See [More than one file](imports.md).
- Inside a function, use `let`.

| Word | Can change | Where |
|---|---|---|
| `let` | no | everywhere. Functions do not see one that is outside them |
| `var` | yes | the same |
| `const` | no | only outside functions. Everybody in the file sees it |

## Common mistakes

| You wrote | What happens | Write this |
|---|---|---|
| `count = 5` for a new name | `count` does not exist | `var count = 5` |
| `$count = 5` | Names do not start with `$` | `var count = 5` |
| `const max = 5` in a function | `const` stands outside functions | `let max = 5` |
| `let a = 1; let b = 2` | `;` is not used | Two lines |

`asaan check` warns you about names that you never use. Start a name with `_` when that is on purpose. See
[Commands](commands.md#check).
