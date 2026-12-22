# Asaan for AI tools

Give this page to an AI tool (Claude, ChatGPT, Copilot) before you ask it to write Asaan code.
Asaan is a typed language for websites. Files end in `.an`. Version 0.3.0.

## Rules that are different from JavaScript and PHP

- Code runs from top to bottom. No `;`. Use `print(...)`, not `echo` or `console.log`.
- `let` never changes, `var` can. Text only uses `"..."`. Put values in with `"{name}"`; write `\{` for a real bracket.
  Text is never joined with `+`.
- Types: `string`, `int`, `decimal` (money), `float`, `bool`, `[T]`, `{string: T}`, and `T?` when it can be `null`.
- Number types never mix: use `decimal(n)`, `float(n)`, `int(x)`, `string` text `"{n}"`. `div(a, b)` divides whole numbers.
- Conditions must be `bool`. No brackets are needed: `if a > 1 && b { }`. There is no `===`, `++` or `? :`.
- `for i in 1..3 { }` counts 1, 2, 3. `for x in list { }`, `for i, x in list { }`, `for key, value in map { }`.
- Functions: `fn add(a: int, b: int = 1): int { return a + b }`. They cannot see names outside them. Name an input with `b: 2`.
- Short functions: `list.map((x) => x * 2)`.
- `map[key]` and `list.get(i)` can be `null`. Use `?? other`, or check `if x != null { }` first.
- Classes: fields are written `name: string` or `var stock: int = 0`, one on each line. Make one with `Product(name: "Book")`, without `new`. Use `this.name`.
- Errors: `fn f(): int fails { ... fail "message" }`. A call needs `try f()` (inside a function that `fails`),
  `f() catch 0`, or `f() catch err { print(err.message)  return }`.
- Tests: `test "name" { expect(a == b) }`.

## Websites

```js
class Task {
  id: int
  title: string
}
table tasks of Task {
  id: auto
  title: max 100
}

page "/" () allow public {
  heading("Tasks")
  let tasks = try await db.all<Task>(sql"select * from tasks order by id")
  for task in tasks { text(task.title) }
  raw(html"""<form method="post" action="/add"><input name="title"><button>Add</button></form>""")
}

api POST "/add" (title: string) fails allow public {
  try await db.insert<Task>(title: title)
  goTo("/")
}
```

- Every `page` and `api` needs `allow public`. Logins are not ready yet.
- Page parts: `title`, `heading`, `text`, `link("Text", to: "/path")`, `raw(html"...")`.
- Inputs come from `{name}` in the path, then from `?name=` (page, `api GET`) or from the form or JSON (other methods).
- Database: `db.all<T>`, `db.one<T>` (gives `T?`), `db.run`, `db.insert<T>(field: value)`. Always `try await`.
- Never put quotes around a value in `sql"..."`: write `where name = {name}`.
- A field `createdAt` is the column `created_at`.
- `fail PublicError("...")` shows the message to the visitor. `fail "..."` stays private.

## Not ready yet: do not use

Logins, `allow user`, files, uploads, calling other websites, `import`, `state`, `button(onClick)`, themes.

Check the result with `asaan check file.an`. The errors say how to fix each mistake.
