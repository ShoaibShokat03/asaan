# More than one file

When a program grows, put parts of it in other files. `export` shows what other files may use, and `import` brings it in.

Save this as `shop.an`:

```js file shop.an
export class Product {
  name: string
  price: decimal
}

export fn total(products: [Product]): decimal {
  var sum: decimal = 0
  for product in products { sum += withTax(product.price) }
  return sum
}

// No `export`: only this file can use it.
fn withTax(price: decimal): decimal {
  return price * 1.10
}
```

And this as `main.an`, in the same folder:

```js file main.an
import { Product, total } from "./shop.an"

let products = [Product("Book", 10), Product("Pen", 2)]
print(total(products))
```

```output
13.2
```

Run only the main file: `asaan run main.an`. Asaan finds the others.

## Rules

- `import` lines stand at the top of the file, before all other code.
- The path starts with `./`, uses `/`, and ends with `.an`.
- Only files in the folder of the main file, or in folders inside it, can be used. There is no `..`.
- Write the name as it is on the disk, with the same big and small letters.
- An imported name cannot be changed. There is no `as`.
- Two files may import from each other.

What can have `export`: `fn`, `async fn`, `class`, `interface`, `enum` and `table`.

## Files in folders

A path starts from the file where it is written. Save this as `parts/tax.an`:

```js file parts/tax.an
export fn tax(amount: decimal): decimal {
  return amount * 0.10
}
```

```js
import { tax } from "./parts/tax.an"
print(tax(50))
```

```output
5
```

## Only the main file runs by itself

Code outside functions is only allowed in the file that you start. Other files hold functions, classes, enums, tables, pages, apis
and tests.

```js file bad.an
export fn hello() { print("Hello") }
print("loaded")
```

```js
import { hello } from "./bad.an"
hello()
```

```error
Error: Only the file that is started can have code outside functions
  in bad.an, line 2, column 1

    2 | print("loaded")
      | ^^^^^

  Help: Put it inside a function, and call that from the main file.
```

## Pages in other files

Pages, apis and tests have no name, so they need no `export`. They become part of the program as soon as the main file imports
something from their file:

```js file about.an
export fn company(): string { return "Asaan Shop" }

page "/about" () allow public {
  heading("About {company()}")
}
```

```js website
import { company } from "./about.an"

page "/" () allow public {
  heading(company())
  link("About", to: "/about")
}
```

```visit
GET /about
200 text/html
<h1>About Asaan Shop</h1>
```

A file that only has pages has nothing to import. Give it one small function with `export`, as `company` here, and use that in the
main file. The [shop tutorial](../tutorials/7-shop.md) shows a website with several files.

## When a name is private

```js
import { withTax } from "./shop.an"
print(withTax(5))
```

```error
Error: `withTax` is private in shop.an
  in hello.an, line 1, column 10

    1 | import { withTax } from "./shop.an"
      |          ^^^^^^^

  Help: Write `export` before it on line 13 of shop.an.
```

## Common mistakes

| You wrote | Write this |
|---|---|
| `import total from "./shop.an"` | `import { total } from "./shop.an"` |
| `import { total } from "shop"` | `import { total } from "./shop.an"` |
| `require("shop.php")` | `import { total } from "./shop.an"` |
| `import { total as sum }` | `import { total }` |
