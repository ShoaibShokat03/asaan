# Error messages and how to fix them

When Asaan finds a mistake, it does not run your program. It tells you what is wrong, where, and often how to fix it.

```js
let count = 1
print(cuont)
```

```error
Error: `cuont` does not exist here
  in hello.an, line 2, column 7

    2 | print(cuont)
      |       ^^^^^

  Help: Did you mean `count`?
```

How to read it:

1. **The first line** says what is wrong.
2. **The second line** says where: the file, the line, and the column (how far from the left).
3. **Your code**, with `^` under the wrong place.
4. **Help** says what to do.

Fix the **first** mistake, then run it again. Later ones often come from the first.

A mistake while the program runs is shorter, because your code is already a program then:

```js
let names = ["Ali"]
print(names[3])
```

```error
Error: Position 3 is not in this list. Its positions are 0 to 0
  in hello.an, line 2
```

## Names and values

| Message | What to do |
|---|---|
| `x` does not exist here | Look for a typing mistake. A new name needs `let` or `var`. A function does not see names outside it |
| `x` cannot change | Make it with `var` instead of `let`. Copy an input first |
| `x` already exists | Choose another name. To change a value, leave out `let` |
| `x` is a word of the language | Choose another name |
| This value is not used | Save it with `let`, or remove the line. `list.sort()` gives a new list |
| This character cannot be used here | Names use English letters. Check for special quotes from Word or a website |

## Types

| Message | What to do |
|---|---|
| This must be `int`, but it is `string` | Change the type: `int.parse(text)`, `"{number}"`, `decimal(count)` |
| `*` needs both sides to have the same type | `price * decimal(count)` |
| `+` is only for numbers | Join text like this: `"{a}{b}"` |
| This must be `bool`, but it is `int` | Compare it: `count != 0` |
| An empty list does not say what it holds | `var names: [string] = []` |
| This gives 2 values, so it cannot be used as one value | `let (a, b) = f()`, or let the function give an object of a class |
| This must be `int`, but it is `[int]` | For an input like `...numbers: int`, write `...` before the list: `sum(...list)` |
| `x` is not a type | Text is `string`, yes or no is `bool`, nothing is no type at all |

## Null

| Message | What to do |
|---|---|
| This may be `null`, so it cannot be used like this | `if x != null { ... }`, or `x ?? other`. Copy a field to a `let` first |
| This may be `null`, so it cannot be shown as text | `x ?? "none"` |
| This must be `string`, so it cannot be `null` | Write the type with `?`: `string?` |
| This is never `null`, so `??` is not needed | Remove the `??` part |

## Errors and waiting

| Message | What to do |
|---|---|
| `f` can fail, and that is not handled here | `try f()` or `f() catch ...` |
| `try` passes an error on, so `f` must say `fails` | Write `fails` after the result type. In an `api`, before `allow` |
| Nothing here can fail | Remove `try` or `catch` |
| A value is needed here, so this block must end with `return`... | End the `catch` block with `return` or `continue`, or give a value: `catch 0` |
| `f` takes time, so it needs `await` | `await f()`, or `try await f()` |
| `await` can only be used in an `async fn`... | Write `async` before `fn` |

## Brackets and signs

| Message | What to do |
|---|---|
| This `{` has no matching `}` | Add the `}`. The help says before which line |
| This text has no closing quote | Add `"` at the end of the text |
| Text uses double quotes, not single quotes | `"text"` |
| Semicolons are not used in this language | Remove the `;` |
| Unexpected ... Put the next part on a new line | Two statements stand on one line, or a word is wrong |
| Unexpected `++` | Write it on a line of its own: `x++` |
| `&` is only for whole numbers, but this is `bool` | For "and", write `&&`. For "or", write `\|\|` |
| This language has no `\|=` | `flags = flags \| 4` |
| `done` is made inside the `{ }`, so the condition after `while` cannot see it | Make it [before the loop](loops.md#at-least-once-do) |
| ... is a C function, so its call needs `unsafe` | See [C libraries](c-libraries.md) |

## Websites

| Message | What to do |
|---|---|
| Say who can use this, with `allow` | `allow public` before the `{` |
| `heading` can only be used inside a `page` | In your own function, give back `html` |
| This must be `html`, but it is `string` | `raw(html"...")` |
| A value in an attribute needs quotes around it | `href="{link}"` |
| A value in SQL must not have quotes around it | `where name = {name}` |
| `db.all` takes one sql"...", and never plain text | Write `sql` before the text |
| `x` does not exist yet | This part is not in this version. The help line says what to use |

## When the program runs

| Message | What to do |
|---|---|
| Position 3 is not in this list | The first item is 0. Use `list.get(3)` |
| Cannot divide by zero | Check the number first |
| The result is too big for `int` | Use `decimal` or `float` |
| A function called itself too many times | It needs a way to stop |
| The file `a.txt` was not found | The path starts from the folder where you run the program |
| The website could not start on port 8080 | Another program uses the port. Stop it, or choose another port with `PORT` |
| Table `notes` has rows, but they have no value for the new column | Give the new field a default value. See [When you change a class](database.md#when-you-change-a-class) |
| Table `notes` has the column `x`, but the class has no such field | You removed or renamed a field. The message says what to write |
| The result has no column `x`, but `Note` needs it | Add the column to the `select` |
| This value already exists, and it must be unique | The row is already there. Handle it with `catch` |

## In the browser

| You see | What to do |
|---|---|
| Something went wrong. The number of this problem is ... | Look for this number in your terminal. The real message is there |
| `name` is missing | The `name` of the input in the form and of the input in the `api` must be the same |
| This page does not exist | Check the address, and that you started the program again after the change |
| Please sign in first | The `api` says `allow user`. See [Logins](logins.md) |
| Status 429 | More requests than the `limit` allows |
| This address cannot be used in this way | The form uses another method than the `api`: `method="post"` needs `api POST` |
| The browser cannot connect | The program is not running |

## Still stuck?

- Run `asaan check` with your file. It also shows warnings.
- Add `print("{value}")` before the line, to see what is in a name.
- Make the program smaller until the mistake is gone. The last part that you removed has it.
- "This is a mistake in the Asaan compiler" is not your fault. Please tell us, with the program:
  https://github.com/ShoaibShokat03/asaan/issues

## Codes

This needs the next version of Asaan, after 0.9.5.

After the mistakes of your program, Asaan says where you can read more:

```
More: asaan guide A104
```

`asaan guide A104` explains this kind of mistake, and names the page of the guide. A code never changes its meaning, so you can also search for it or send it
to somebody. Mistakes of the same kind have the same code. The rare ones have `A199`, and for them the help line under the mistake says everything. Editors get the
code too, with `asaan check --json`.
