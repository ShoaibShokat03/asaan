# Null: when nothing is there

You look for a customer, and there is none with this number. A person did not give an email. For "there is nothing", Asaan has `null`.

In many languages this is the most common reason why a program breaks. In Asaan you cannot forget it.

## A type with `?`

```js
fn show(name: string, phone: string?) {
  print("{name}: {phone ?? "no phone"}")
}
show("Ali", "0300 1234567")
show("Sara", null)
```

```output
Ali: 0300 1234567
Sara: no phone
```

- `string` is always a text.
- `string?` is a text, or nothing.
- `a ?? b` means: `a`, but `b` when `a` is nothing.

## You must look first

```js
let ages = {"Ali": 30}
let age = ages["Sara"]
print(age + 1)
```

```error
Error: This may be `null`, so it cannot be used like this
  in hello.an, line 3, column 7

    3 | print(age + 1)
      |       ^^^

  Help: Check it first: if age != null { ... }. Or give another value: age ?? ...
```

Asaan found the mistake before the program ran. Now look first:

```js
let ages = {"Ali": 30}
for name in ["Ali", "Sara"] {
  let age = ages[name]
  if age != null {
    print("{name} is {age}, and next year {age + 1}")
  } else {
    print("I do not know {name}")
  }
}
```

```output
Ali is 30, and next year 31
I do not know Sara
```

After `if age != null`, Asaan knows that there is a number.

## Leave early

Often it is shorter to stop when nothing is there. After that, the value is safe:

```js
fn greet(name: string?) {
  if name == null {
    print("Hello guest")
    return
  }
  print("Hello {name.upper()}")
}
greet("Ali")
greet(null)
```

```output
Hello ALI
Hello guest
```

## A part of something that can be missing: `?.`

```js
let names = ["Ali", "Sara"]
print(names.first()?.upper() ?? "nobody")

let empty: [string] = []
print(empty.first()?.upper() ?? "nobody")
```

```output
ALI
nobody
```

`?.` goes on only when there is something. Otherwise the result is `null`.

## Real example: find a customer by phone number

```js
class Customer {
  name: string
  phone: string
  email: string? = null
  points: int = 0
}

let customers = [
  Customer("Ali Raza", "0300-111", email: "ali@example.com", points: 120),
  Customer("Sara Khan", "0321-222"),
]

fn find(customers: [Customer], phone: string): Customer? {
  return customers.find((customer) => customer.phone == phone)
}

for phone in ["0300-111", "0321-222", "0333-999"] {
  let customer = find(customers, phone)
  if customer == null {
    print("{phone}: new customer. Please ask for the name")
    continue
  }
  let email = customer.email
  let bill = if email != null { "bill goes to {email}" } else { "print the bill" }
  print("{phone}: {customer.name}, {customer.points} points, {bill}")
}
```

```output
0300-111: Ali Raza, 120 points, bill goes to ali@example.com
0321-222: Sara Khan, 0 points, print the bill
0333-999: new customer. Please ask for the name
```

The type `Customer?` says to everybody: perhaps there is none. Whoever calls `find` must think about it.

`let email = customer.email` first makes a copy, because a field could change between the check and the use.

## Nothing is not the same as empty

| Value | Means |
|---|---|
| `null` | We do not know. Nobody asked for the email |
| `""` | A text without letters |
| `0` | A real number |
| `[]` | A list with nothing in it |

## Common mistakes

| You wrote | Write this |
|---|---|
| `let name: string = null` | `let name: string? = null` |
| `if name` | `if name != null` |
| `nil`, `None`, `undefined` | `null` |

## Try it yourself

`"42".toInt()` gives a number or `null`. Show the double of `"21"` and of `"x"`, with 0 for a wrong text. One answer:

```js
for text in ["21", "x"] { print((text.toInt() ?? 0) * 2) }
```

```output
42
0
```

**Next:** [The first real program](learn-first-project.md). More about this: [Null](../guide/null.md)
