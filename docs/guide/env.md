# Settings and secrets: `env`

Some values do not belong in your code: passwords, keys, and everything that is different on your PC and on the server. Put them in
a file with the name `.env`, in the folder where you run the program.

```text file .env
# This is a comment
SHOP_NAME=Ali's shop
MAX_ITEMS=20
```

```js
let shop = env("SHOP_NAME") ?? "My shop"
print("Welcome to {shop}")
```

```output
Welcome to Ali's shop
```

**Never share this file,** and never put it in Git. Whoever has it, has your passwords. Add a line with `.env` to your `.gitignore`.

## A setting is text, or `null`

`env("NAME")` gives `string?`. So say what happens when it is missing, and change it to a number yourself:

```js
let max = int.parse(env("MAX_ITEMS") ?? "10") catch 10
print(max + 1)
print(env("NOT_THERE") ?? "missing")
```

```output
21
missing
```

When your program cannot work without a setting, stop with a clear message:

```js
fn needed(name: string): string fails {
  let value = env(name)
  if value == null || value == "" { fail "Add {name} to the .env file" }
  return value
}
print(try needed("SHOP_NAME"))
print(try needed("API_KEY"))
```

```error
Ali's shop
Error: Add API_KEY to the .env file
  in hello.an, line 3
```

## How to write the file

```text
NAME=value
WITH_SPACES="two words"
COLOR="#ff0000"
```

- One setting on each line: the name, `=`, the value.
- A name has English letters, digits and `_`, and does not start with a digit.
- A line that starts with `#` is a comment, and so is a ` #` with a space before it, after a value. A value that starts with `#` needs quotes.
- The same name cannot be written twice.

A mistake in the file stops the program with the number of the line.

## Settings of the system come first

A setting that is already in Windows wins over the `.env` file. So a server can use its own values without a change to the file. For
one try in PowerShell:

```text
$env:SHOP_NAME = "Test shop"
asaan run shop.an
```

## Settings that Asaan itself reads

Some names, such as `PORT` and `DATABASE_URL`, are used by Asaan itself. You can write them in the same `.env` file. All of them are in
[Settings of a website](settings.md).
