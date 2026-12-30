# Numbers: calculate, round and compare

Now the program does the work: it adds, divides, takes percent and rounds.

## The signs

```js
print(7 + 3)
print(7 - 3)
print(7 * 3)
print(7 / 2)
print(div(7, 2))
print(7 % 2)
print(2 + 3 * 4)
print((2 + 3) * 4)
```

```output
10
4
21
3.5
3
1
14
20
```

- `/` gives the exact answer, with the part after the point.
- `div` divides whole numbers, and drops the rest.
- `%` gives only the rest. `7 % 2` is 1, because 2 x 3 = 6, and 1 is left.
- `*` and `/` go first. With `( )` you choose another order.

## What `%` is good for

```js
let minutes = 135
print("{div(minutes, 60)} hours and {minutes % 60} minutes")

let number = 18
print(number % 2 == 0)
```

```output
2 hours and 15 minutes
true
```

A number is even when nothing is left after dividing by 2.

## Money

```js
let price: decimal = 1250
let discount = price * 10 / 100
let toPay = price - discount
print(discount)
print(toPay)
print(toPay.money("Rs "))
```

```output
125
1125
Rs 1,125.00
```

`money("Rs ")` makes a nice text to show, with `,` and two digits. Calculate with the number, and show the text only at the end.

## Round

```js
let share: decimal = 100.0 / 3
print(share)
print(math.round(share, 2))
print(math.floor(9.8))
print(math.ceil(9.2))
```

```output
33.333333333333
33.33
9
10
```

| Write | Does |
|---|---|
| `math.round(x)` | to the nearest whole number |
| `math.round(x, 2)` | two digits after the point |
| `math.floor(x)`, `math.ceil(x)` | down, up |
| `math.min(a, b)`, `math.max(a, b)` | the smaller, the bigger |
| `math.abs(x)`, `math.sqrt(x)`, `math.pow(2, 10)` | without minus, the root, 2 up to 10 |
| `random.int(1, 6)` | a random number, as with dice |

## Real example: a bill with discount and tax

```js
const discountPercent: decimal = 10
const taxPercent: decimal = 17

let teaPrice: decimal = 349.50
let teaCount = 3
let cupPrice: decimal = 890
let cupCount = 2

let goods = teaPrice * decimal(teaCount) + cupPrice * decimal(cupCount)
let discount = math.round(goods * discountPercent / 100, 2)
let tax = math.round((goods - discount) * taxPercent / 100, 2)
let total = goods - discount + tax

print("Goods      {goods.toFixed(2).padStart(10)}")
print("Discount   {(0 - discount).toFixed(2).padStart(10)}")
print("Tax {taxPercent}%    {tax.toFixed(2).padStart(10)}")
print("---------------------")
print("To pay     {total.toFixed(2).padStart(10)}")

let given: decimal = 5000
print("Change     {(given - total).toFixed(2).padStart(10)}")
```

```output
Goods         2828.50
Discount      -282.85
Tax 17%        432.76
---------------------
To pay        2978.41
Change        2021.59
```

Each amount is rounded when it is made. So the lines on the paper always add up to the total.

## Dividing by zero

```js
let people = 0
print(100 / people)
```

```error
Error: Cannot divide by zero
  in hello.an, line 2
```

Asaan never gives a wrong number in silence. Check first with [`if`](learn-if.md).

## Try it yourself

Four friends pay 2,750 together, and 5% goes to the waiter on top. How much does each one pay? One answer:

```js
let food: decimal = 2750
let withTip = food * 105 / 100
print("Each pays {math.round(withTip / 4, 2)}")
```

```output
Each pays 721.88
```

**Next:** [Ask the person: `input`](learn-input.md). More about this: [Numbers and decimal](../guide/numbers.md)
