# More than one file: `import` and `export`

A program of 1,000 lines in one file is hard to read. Put things that belong together in their own file. Then you also can use them in the next program.

## Two files

The first file has the functions. `export` says: others may use this.

```js file price.an
const taxRate: decimal = 0.17 // no export: only this file sees it

export fn withTax(price: decimal): decimal {
  return math.round(price * (1 + taxRate), 2)
}
```

The second file is the one that you start. `import` brings the function in:

```js file main.an
import { withTax } from "./price.an"

print(withTax(100))
```

```output
117
```

Run only the main file, with `asaan run main.an`. Asaan finds the other one.

## Without `export`

```js file main.an
import { taxRate } from "./price.an"

print(taxRate)
```

```error
Error: `taxRate` is private in price.an
  in main.an, line 1, column 10

    1 | import { taxRate } from "./price.an"
      |          ^^^^^^^

  Help: Write `export` before it on line 1 of price.an.
```

This is useful. What is not exported, you can change at any time. Nobody else depends on it.

## The rules

- `import` lines stand at the top.
- `./` means: in the same folder. `./parts/price.an` is in the folder `parts`.
- Only the main file may have code outside functions. The others have only functions, classes, enums, constants and tests.
- Two files have the same name for something? Then write `import { total as shopTotal } from "./shop.an"`.

## Real example: a small shop in three files

Each file has one job. The things that the shop knows:

```js file shop/product.an
export class Product {
  code: string
  name: string
  price: decimal
}

export fn allProducts(): [Product] {
  return [
    Product("T1", "Green tea", 350),
    Product("S1", "Sugar", 145.50),
    Product("R1", "Rice", 320),
  ]
}

export fn findProduct(code: string): Product fails {
  let product = allProducts().find((product) => product.code == code)
  if product == null { fail "There is no product {code}" }
  return product
}
```

The bill. It uses the first file:

```js file shop/bill.an
import { Product, findProduct } from "./product.an"

class Line {
  product: Product
  count: int
  fn sum(): decimal { return this.product.price * decimal(this.count) }
}

export class Bill {
  private var lines: [Line] = []

  fn add(code: string, count: int = 1) fails {
    this.lines.add(Line(try findProduct(code), count))
  }
  fn total(): decimal { return this.lines.sum((line) => line.sum()) }
  fn text(): string {
    let rows = this.lines.map((line) => "{line.count} x {line.product.name.padEnd(10)} {line.sum().format(2).padStart(9)}")
    return "{rows.join("\n")}\nTotal          {this.total().format(2).padStart(9)}"
  }
}
```

And the main file, which only puts it together:

```js file main.an
import { Bill } from "./shop/bill.an"

let bill = Bill()
try bill.add("T1", 2)
try bill.add("R1")
bill.add("X9") catch err { print(err.message) }
print(bill.text())
```

```output
There is no product X9
2 x Green tea     700.00
1 x Rice          320.00
Total           1,020.00
```

Where does the price come from? Look in `product.an`. How does the bill look? In `bill.an`. Later the products can come from a database, and then you change only one file.

## Try it yourself

Take the function `askNumber` from the lesson about [`input`](learn-input.md), put it in its own file `ask.an` with `export`, and use it in a new program.

**Next:** [Work that waits](learn-async.md). More about this: [More than one file](../guide/imports.md)
