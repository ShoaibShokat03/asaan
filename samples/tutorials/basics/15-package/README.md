# 15. Your own package

A package is code that many programs can use. In this tutorial you make a small package for prices, and use it in another program. On the way you
use some newer parts of Asaan: functions with any number of inputs, and your own functions on `decimal`.

You need: [functions](https://asaan.devatstack.com/tutorials/2-calculator), and [more than one file](https://asaan.devatstack.com/tutorials/7-shop).

## 1. Make the package

Open a terminal in the folder where you keep your programs:

```text
asaan new prices package
```

This makes the folder `prices` with an example, `prices.an`, and a file `asaan.json` with the name and the version.

## 2. Write the code

Open `prices/prices.an`, and replace everything in it with this:

```js file prices/prices.an
// Prices in rupees, with tax.

export class Item {
  name: string
  price: decimal
  count: int = 1

  fn total(): decimal { return this.price * decimal(this.count) }
}

// Adds as many prices as you give: total(10, 20, 30)
export fn total(...prices: decimal): decimal { return prices.sum() }

// 1200.5 gives "Rs 1,200.50"
export fn decimal.rupees(): string { return "Rs {this.format(2)}" }

// Only for this file, because there is no `export`.
fn rate(): decimal { return 0.18 }

export fn withTax(price: decimal): decimal { return math.round(price * (1 + rate()), 2) }

test "a total of many prices" {
  expect(total(10, 20.5) == 30.5)
  expect(total() == 0)
}

test "tax" {
  expect(withTax(100) == 118)
  expect(withTax(100).rupees() == "Rs 118.00")
}
```

What is new here:

- `export` in front of a name means that other programs can use it. `rate` has no `export`, so nobody outside can use it.
- `...prices: decimal` takes as many prices as you give. Inside, `prices` is a normal list. See [Functions](https://asaan.devatstack.com/guide/functions).
- `fn decimal.rupees()` gives every `decimal` a new function. Inside, `this` is the number. See [Your own functions](https://asaan.devatstack.com/guide/own-methods).

## 3. Test it

```text
asaan test prices/prices.an
```

You see:

```text
ok    a total of many prices
ok    tax

2 passed, 0 failed
```

The tests stay in the package. Nobody who uses it runs them.

## 4. Use it in a program

Make a folder `shop` next to the folder `prices`, go into it, and add the package:

```text
mkdir shop
cd shop
asaan add ../prices
```

Now write `main.an` in the folder `shop`:

```text
import { Item, total, withTax, rupees } from "prices"

let items = [Item("Book", 1200, 2), Item("Pen", 80.5)]
for item in items { print("{item.count} x {item.name}: {item.total().rupees()}") }

let sum = total(...items.map((i) => i.total()))
print("Together: {sum.rupees()}")
print("With tax: {withTax(sum).rupees()}")
```

Run it with `asaan run main.an`:

```text
2 x Book: Rs 2,400.00
1 x Pen: Rs 80.50
Together: Rs 2,480.50
With tax: Rs 2,926.99
```

- `"prices"` without `./` means a package. `"./prices.an"` would be your own file.
- `total(...list)` gives all values of a list to a function that takes any number of inputs.
- `rupees` is in the `import` too, and then every `decimal` in this file has it.

## 5. Change the package

Change something in `prices/prices.an`, such as the tax. Your shop does not change by itself. Take the new code when you want it:

```text
asaan update prices
```

This is on purpose. A program that works today still works tomorrow, also when somebody changes the package.

Try one more thing: change a file in `shop/packages/prices`, and run the shop. It stops, because these are not the files that you added.
`asaan install` brings the right ones back.

## 6. Share it

Put the folder `prices` in a public repository on GitHub, with the tag `v1.0.0`. Then everybody can use it:

```text
asaan add github.com/your-name/prices
```

For a new version, change the `version` in `asaan.json` and make a new tag. Never move an old tag.

## You learned

| | |
|---|---|
| `asaan new prices package` | makes a package |
| `export` | lets others use it |
| `asaan add`, `asaan update`, `asaan install` | get a package, take the new code, get the right files back |
| `import { total } from "prices"` | uses it |
| `...prices: decimal` | any number of inputs |

More is in the guide: [Packages](https://asaan.devatstack.com/guide/packages).

Next: [Your first Windows app](https://asaan.devatstack.com/tutorials/16-windows-app).
