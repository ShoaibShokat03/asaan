# Text

Text is always between double quotes. Its type is `string`.

```js
let name = "Ali"
print("Hello {name}")
```

```output
Hello Ali
```

## Values inside text

`{ }` puts any value or calculation inside the text:

```js
let price: decimal = 20
let count = 3
print("Total: {price * decimal(count)}")
print("{if count > 1 { "Many" } else { "One" }} items")
```

```output
Total: 60
Many items
```

Numbers, `bool`, lists, maps and enums can be shown. A class object cannot. Show one of its fields: `{user.name}`. A value
that may be `null` needs another value: `{phone ?? "none"}`.

`+` is only for numbers. To join text, put both values inside one text: `"{first} {last}"`.

```js
let name = "Ali"
print("Hello " + name)
```

```error
Error: `+` is only for numbers
  in hello.an, line 2, column 7

    2 | print("Hello " + name)
      |       ^^^^^^^^^^^^^^^

  Help: Join text by putting values inside it: "Hello {name}"
```

## Special letters

| Write | For |
|---|---|
| `\n` | a new line |
| `\t` | a tab |
| `\"` | a double quote |
| `\\` | a backslash |
| `\{` | a real bracket `{`. The closing `}` needs nothing |
| `\u{41}` | any character by its code. This one is `A` |

```js
print("She said \"Hi\"\nand left \{now} \u{41}")
```

```output
She said "Hi"
and left {now} A
```

You can type letters of every language directly inside text.

## Long text

Three quotes start and end text with many lines. The spaces in front of the closing `"""` are removed from every line, so
the text can follow the shape of your code.

```js
let name = "Ali"
print("""
  Dear {name},
    your order is ready.
  "Thank you"
  """)
```

```output
Dear Ali,
  your order is ready.
"Thank you"
```

## What text can do

In this table, `t` is `"Hello World"`.

| Write | Gives | Result |
|---|---|---|
| `t.length` | the number of characters | `11` |
| `t.upper()` | big letters | `HELLO WORLD` |
| `t.lower()` | small letters | `hello world` |
| `t.trim()` | the text without spaces at both ends | |
| `t.contains("World")` | is this part in it? | `true` |
| `t.startsWith("He")` | does it start with this? | `true` |
| `t.endsWith("x")` | does it end with this? | `false` |
| `t.replace("l", "L")` | the text with every `l` changed | `HeLLo WorLd` |
| `t.split(" ")` | a list of parts | `["Hello", "World"]` |

`length` has no `( )`. All others do. None of them changes the text: they give a new one.

```js
let typed = "  Ali@Example.com "
let email = typed.trim().lower()
print(email)
print(email.length)
print(email.contains("@"))
print("a,b,,c".split(","))
print("abc".split(""))
```

```output
ali@example.com
15
true
["a", "b", "", "c"]
["a", "b", "c"]
```

Big and small letters are different when you compare or search. Use `lower()` on both sides when that should not matter.

`upper` and `lower` also know letters such as `é`. `length` counts characters, not the space they take on the disk. Some
emoji are made of more than one character, so they count for more than 1.

## Letters

There is no `text[0]`. Get a list of letters with `split("")`:

```js
let letters = "Asaan".split("")
print(letters[0])
for letter in letters { print(letter) }
```

```output
A
A
s
a
a
n
```

## Text and numbers

Use `int.parse(text)`, `float.parse(text)` or `decimal.parse(text)`. The text may only have the number, with no spaces
or signs such as `$` around it. That is why `trim()` often comes first:

```js
let typed = " 42 "
let number = int.parse(typed.trim()) catch 0
print(number + 1)
```

```output
43
```

## Common mistakes

| You wrote | Write this |
|---|---|
| `'Ali'` | `"Ali"` |
| `` `Hi ${name}` `` | `"Hi {name}"` |
| `"Hi " . name` or `"Hi " + name` | `"Hi {name}"` |
| `strlen(t)`, `t.length()` | `t.length` |
| `"{"` | `"\{"` |

Two texts can be compared with `==` and `!=`, but not with `<` or `>`. To put texts in order, use
[`sort`](lists.md#put-a-list-in-order).

More work with text, such as taking the first 10 letters with `slice(0, 10)`, or searching with patterns, is in
[Ready functions](ready-functions.md#text).
