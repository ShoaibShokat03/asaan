# Null: when there is nothing

`null` means: there is no value. In many languages any value can be `null` by surprise, and the program breaks. In Asaan only
a type with `?` can be `null`, and you must check it before you use it.

```js
fn findPhone(name: string): string? {
  if name == "Ali" { return "0300 1234567" }
  return null
}

print(findPhone("Ali") ?? "no phone")
print(findPhone("Sara") ?? "no phone")
```

```output
0300 1234567
no phone
```

`string?` means: text, or nothing.

## Without a check it is refused

```js
fn findPhone(name: string): string? { return null }
let phone = findPhone("Sara")
print(phone.length)
```

```error
Error: This may be `null`, so it cannot be used like this
  in hello.an, line 3, column 7

    3 | print(phone.length)
      |       ^^^^^

  Help: Check it first: if phone != null { ... }. Or give another value: phone ?? ...
```

There are three ways to go on.

## 1. Check with `if`

After the check, Asaan knows that the value is there:

```js
fn findPhone(name: string): string? {
  if name == "Ali" { return "0300 1234567" }
  return null
}

let phone = findPhone("Ali")
if phone != null {
  print(phone.length)
}

let other = findPhone("Sara")
if other == null {
  print("Sara has no phone")
  return
}
print(other.length)
```

```output
12
Sara has no phone
```

When the `if` leaves with `return`, `fail`, `break` or `continue`, the value is safe in all lines after it. The check also works with
`&&`: `if phone != null && phone.length > 5 { }`.

## 2. Another value with `??`

`a ?? b` gives `a`, or `b` when `a` is `null`.

```js
let names = ["Ali"]
print(names.get(0) ?? "nobody")
print(names.get(5) ?? "nobody")
```

```output
Ali
nobody
```

## 3. A field with `?.`

`user?.name` gives the name, or `null` when there is no user:

```js
class User {
  name: string
  city: string? = null
}

fn find(id: int): User? {
  if id == 1 { return User("Ali") }
  return null
}

print(find(1)?.name ?? "Guest")
print(find(2)?.name ?? "Guest")
print(find(1)?.city ?? "unknown")
```

```output
Ali
Guest
unknown
```

## Fields of an object

A field can change between the check and the use, so checking the field itself is not enough. Copy it to a `let` first:

```js
class User {
  var email: string? = null
}

let user = User("ali@example.com")
let email = user.email
if email != null {
  print(email.length)
}
```

```output
15
```

The same is true for `map["key"]` and for the result of a function.

## Where `null` comes from

- `list.get(5)` and `map["key"]`, when there is nothing there
- [`db.one`](database.md), when no row was found
- [`env`](env.md), when the setting is missing
- your own functions and fields with `?`

## Common mistakes

```js
let name: string = null
```

```error
Error: This must be `string`, so it cannot be `null`
  in hello.an, line 1, column 20

    1 | let name: string = null
      |                    ^^^^

  Help: Only a type with `?` can be null, like `string?`.
```

| You wrote | Write this |
|---|---|
| `var name = null` | `var name: string? = null` |
| `if user { }` | `if user != null { }` |
| `undefined`, `nil`, `None` | `null` |
| `print(phone)` when it may be `null` | `print(phone ?? "none")` |

`null` is not the same as empty text, `0` or an empty list. Those are real values. And `??` or `?.` on something that is never
`null` is an error too, so your code has no checks that do nothing.
