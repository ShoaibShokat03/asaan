# Functions as values

You can keep a function in a name, put it in a list, or give it to another function. You have done it already: `filter((price) => price < 100)` gets a function from you.

## A function in a name

```js
let double = (n: int) => n * 2
print(double(5))

let describe = (n: int) => {
  let kind = if n % 2 == 0 { "even" } else { "odd" }
  return "{n} is {kind}"
}
print(describe(7))
```

```output
10
7 is odd
```

One line gives its value by itself. With `{ }`, write `return`.

## A function that takes a function

```js
fn repeat(times: int, work: fn(int)) {
  for i in 1..times { work(i) }
}

repeat(3, (i) => print("Turn {i}"))
```

```output
Turn 1
Turn 2
Turn 3
```

`fn(int)` is the type: a function that gets an `int`, and gives nothing. `fn(int): string` would give a text.

## Functions with a name work too

```js
fn isLong(word: string): bool { return word.length > 4 }
let words = ["tea", "sugar", "rice", "mango"]
print(words.filter(isLong))
```

```output
["sugar", "mango"]
```

Write `isLong` without `( )`. You give the function itself, and `filter` calls it.

## It remembers

A short function can use the names around it. It takes a copy of them with it:

```js
fn adder(more: int): fn(int): int {
  return (n) => n + more
}
let addTen = adder(10)
let addHundred = adder(100)
print(addTen(5))
print(addHundred(5))
```

```output
15
105
```

It cannot change a `var` outside it. When something must be counted, use an object, because objects are shared:

```js
class Counter { var count: int = 0 }
let counter = Counter()
let click = () => { counter.count++ }
click()
click()
print(counter.count)
```

```output
2
```

## Real example: discount rules of a shop

Each week the shop has other offers. The rules are data in a list, and the calculation never changes:

```js
class Cart {
  goods: decimal
  items: int
  isMember: bool
}

class Rule {
  name: string
  fits: fn(Cart): bool
  discount: fn(Cart): decimal
}

let rules = [
  Rule("Member, 5%", (cart) => cart.isMember, (cart) => cart.goods * 5 / 100),
  Rule("10 items or more", (cart) => cart.items >= 10, (_) => 200),
  Rule("Above 5,000, 8%", (cart) => cart.goods > 5000, (cart) => cart.goods * 8 / 100),
]

fn best(cart: Cart, rules: [Rule]): Rule? {
  return rules.filter((rule) => rule.fits(cart)).max((rule) => rule.discount(cart))
}

for cart in [Cart(3000, 4, true), Cart(3000, 12, true), Cart(8000, 3, false), Cart(900, 2, false)] {
  let rule = best(cart, rules)
  if rule == null {
    print("{cart.goods}: no discount")
  } else {
    print("{cart.goods}: {rule.name}, {rule.discount(cart)} less = {cart.goods - rule.discount(cart)}")
  }
}
```

```output
3000: Member, 5%, 150 less = 2850
3000: 10 items or more, 200 less = 2800
8000: Above 5,000, 8%, 640 less = 7360
900: no discount
```

A new offer is one new line in the list.

## Common mistakes

| You wrote | Write this |
|---|---|
| `n => n * 2` | `(n) => n * 2` |
| `words.filter(isLong())` | `words.filter(isLong)` |
| `let f = (n) => n * 2` | `let f = (n: int) => n * 2`. Alone, Asaan cannot know the type |

## Try it yourself

Write `apply(numbers, change)`, which prints each number after the change. Use it to show the squares of 1 to 4. One answer:

```js
fn apply(numbers: [int], change: fn(int): int) {
  for n in numbers { print(change(n)) }
}
apply([1, 2, 3, 4], (n) => n * n)
```

```output
1
4
9
16
```

**Next:** [Code for many types](learn-generics.md). More about this: [Functions as values](../guide/functions.md#functions-as-values)
