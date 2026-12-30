# Ask the person: `input`

Until now all values were in the program. With `input`, the person at the keyboard gives them.

## Ask for a text

```js
let name = input("Your name? ")
print("Hello {name}")
```

```input
Ali
```

The program shows the question, and waits until you press **Enter**. For the answer `Ali` you see:

```output
Your name? Hello Ali
```

(On this page the answers come from a file, so you do not see them behind the question. On your screen you do.)

## Ask for a number

The answer is always text. Cast it, as you learned in [Type casting](learn-type-casting.md):

```js
let age = int(input("Your age? ").trim(), 0)
print("In 5 years you are {age + 5}")
```

```input
25
```

```output
Your age? In 5 years you are 30
```

## Ask again until it is right

People make typing mistakes. This function asks until it gets a number:

```js
fn askNumber(question: string): int {
  while true {
    let number = int.parse(input(question).trim()) catch err {
      print("Please write a number, such as 5")
      continue
    }
    return number
  }
}

let width = askNumber("Width in meters? ")
let length = askNumber("Length in meters? ")
print("The room has {width * length} square meters")
```

```input
four
4
5
```

```output
Width in meters? Please write a number, such as 5
Width in meters? Length in meters? The room has 20 square meters
```

Take this function with you. You can use it in many programs. How `while` and `fn` work comes in a few lessons.

## Real example: how much paint do I need?

A painter uses this at the door of the customer:

```js
const coversPerLiter = 10.0 // square meters

fn askMeters(question: string): float {
  while true {
    let meters = float(input(question).trim(), 0.0)
    if meters > 0 { return meters }
    print("Please write a number above 0, such as 3.5")
  }
}

let customer = input("Customer? ").trim()
let around = askMeters("All walls together, in meters? ")
let high = askMeters("How high? ")
let coats = int(input("How many coats? ").trim(), 2)

let area = around * high * float(coats)
let liters = int(math.ceil(area / coversPerLiter))
print("")
print("Offer for {customer}")
print("Area:  {area} square meters, with {coats} coats")
print("Paint: {liters} liters")
```

```input
Sara Khan
18
none
2.8
2
```

```output
Customer? All walls together, in meters? How high? Please write a number above 0, such as 3.5
How high? How many coats?
Offer for Sara Khan
Area:  100.8 square meters, with 2 coats
Paint: 11 liters
```

## Common mistakes

| You wrote | What happens | Write this |
|---|---|---|
| `input("Age? ") + 1` | The answer is text | `int(input("Age? "), 0) + 1` |
| `int(input("Age? "))` | `abc` stops the program | `int(input("Age? "), 0)` |
| `input` in a website page | It would stop everybody | Use a [form](../guide/forms.md) |

## Try it yourself

Ask for a price and how many, and show the total. One answer:

```js
let price = decimal(input("Price? ").trim(), 0)
let count = int(input("How many? ").trim(), 1)
print("Total: {price * decimal(count)}")
```

```input
149.50
4
```

```output
Price? How many? Total: 598
```

**Next:** [Conditions: `if` and `else`](learn-if.md). More about this: [Asking the person at the keyboard](../guide/keyboard.md)
