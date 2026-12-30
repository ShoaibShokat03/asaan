# Types: what kind of value is it?

`25` is a number. `"25"` is a text. For you they look nearly the same, but a program can calculate only with the first one. The kind of a value is its **type**.

## The five types you need first

```js
let name: string = "Sara"
let age: int = 25
let price: decimal = 19.99
let height: float = 1.68
let isStudent: bool = true

print("{name}, {age}, {price}, {height}, {isStudent}")
```

```output
Sara, 25, 19.99, 1.68, true
```

| Type | For | Examples |
|---|---|---|
| `string` | text | `"Sara"`, `"0300 1234567"` |
| `int` | whole numbers | `25`, `-3`, `0` |
| `decimal` | money. It is always exact | `19.99` |
| `float` | measuring: weight, height, speed | `1.68` |
| `bool` | yes or no | `true`, `false` |

The type stands after the name and a `:`.

## Asaan finds the type itself

You do not need to write it when the value shows it:

```js
let name = "Sara"
let age = 25
let isStudent = true
print("{name} {age} {isStudent}")
```

```output
Sara 25 true
```

Write `decimal` always, because `19.99` alone is a `float`.

## Why money is `decimal`

```js
print(0.1 + 0.2)

let a: decimal = 0.1
let b: decimal = 0.2
print(a + b)
```

```output
0.30000000000000004
0.3
```

A `float` is fast, but a little wrong. For the height of a person that does not matter. For money it does.

## A name keeps its type

```js
var age = 25
age = "twenty five"
```

```error
Error: This must be `int`, but it is `string`
  in hello.an, line 2, column 7

    2 | age = "twenty five"
      |       ^^^^^^^^^^^^^

  Help: Read the number from the text: int("twenty five")
```

So a number can never become a text in secret. Many mistakes are found before the program runs.

## A phone number is a text

Ask yourself: do I calculate with it? A phone number, an ID card number and a post code are text. As a number, the first zero would be lost:

```js
let phone = "03001234567"
let wrong = 03001234567
print(phone)
print(wrong)
```

```output
03001234567
3001234567
```

## Real example: the card of a patient

A clinic writes down these things for each patient. Look at which type each one has, and why:

```js
let fullName = "Zainab Ahmed"
let phone = "0301 5556677"          // text: nobody adds phone numbers
let age = 34                        // a whole number
let weight: float = 61.5            // measured
let fee: decimal = 1500             // money
let paid: decimal = 1000
let isFirstVisit = true             // yes or no

print("Patient:      {fullName}")
print("Phone:        {phone}")
print("Age:          {age}")
print("Weight:       {weight} kg")
print("First visit:  {isFirstVisit}")
print("Still to pay: {fee - paid}")
```

```output
Patient:      Zainab Ahmed
Phone:        0301 5556677
Age:          34
Weight:       61.5 kg
First visit:  true
Still to pay: 500
```

## Names from other languages

| Other languages | Asaan |
|---|---|
| `str`, `String`, `text` | `string` |
| `boolean` | `bool` |
| `double`, `number` | `float`, or `decimal` for money |
| `array` | a [list](learn-lists.md), such as `[int]` |
| `int age = 5` | `let age: int = 5` |

## Try it yourself

Write down a product of a shop: name, bar code, price, how many are left, and if it is on sale. One answer:

```js
let product = "Green tea"
let barCode = "0089686170023"
let price: decimal = 349.50
let left = 12
let onSale = false
print("{product} ({barCode}): {price}, {left} left, on sale: {onSale}")
```

```output
Green tea (0089686170023): 349.5, 12 left, on sale: false
```

**Next:** [Type casting](learn-type-casting.md). More about this: [Types](../guide/types.md)
