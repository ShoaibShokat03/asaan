# This project is written in Asaan

Asaan is a typed language for websites, programs and apps. Files end in `.an`. It looks like JavaScript, but it is not. Do not guess: look it up.

## How to work

1. In a project that you do not know: `asaan map main.an` shows all pages, tables, classes and functions. `asaan map main.an Order.total` shows where a name is used.
2. Before you write: `asaan guide` shows all topics, `asaan guide forms` one topic, `asaan guide "send email"` searches.
3. After each change: `asaan check main.an`. The messages say what to write. `asaan check --fix main.an` repairs simple mistakes.
4. Then `asaan test main.an`. Write a test for each new function: `test "adds" { expect(add(1, 2) == 3) }`.
5. At the end: `asaan format main.an`.

For tools: `asaan check --json main.an` gives all mistakes with place, code and repair.

## The most important rules

- No `;`, no `===`, no `new`, no `function`, no `null` checks without `!= null`. A comment starts with `//`.
- `let` never changes, `var` can. `const` is only for fixed values outside functions.
- Text is only `"..."`. Values go inside: `"Hello {name}"`. Never join text with `+`. A real bracket is `\{`.
- Types: `string`, `int`, `decimal` (money), `float`, `bool`, `[T]`, `{string: T}`, and `T?` when it can be `null`. They never change by themselves: `decimal(n)`, `int(text, 0)`, `"{n}"`.
- `fn add(a: int, b: int = 1): int { return a + b }`. A function sees only its inputs and `const`.
- A class has one field on each line: `name: string`. Make one with `Product(name: "Tea")`.
- What can fail says `fails`. Each call of it needs `try` (pass the error on) or `catch` (handle it): `let n = f() catch 0`.
- Files, other servers and the database take time: `try await file.read("a.txt")`.
- `match` for enums, with one line for each choice.
- Each page and api says who may open it:

```js
page "/" () allow public {
  heading("Notes")
}
```

- The database is made from the code: `table notes of Note { id: auto }`, then `try await db.all<Note>()`. Values in SQL go in `{ }`: sql"select * from notes where id = {id}".

## Never do this

- Never weaken `allow`, and never remove a `catch` or a check, only to make an error go away. Ask the person.
- Never write a password or key into the code. It belongs in `.env`, read with `env("NAME")`. Do not show the content of `.env`.
- Never change the folder `packages`, and never write `"may"` in `asaan.json`. Only the person runs `asaan allow`.
