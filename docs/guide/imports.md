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
- The path starts with `./` or `../`, and uses `/`. The ending `.an` may be left out: `"./shop"` is the same as `"./shop.an"`.
- Only files in the folder of the main file, or in folders inside it, can be used. `../` goes one folder up, but
  never out of the folder of the main file.
- Write the name as it is on the disk, with the same big and small letters.
- To give an imported name another name in this file, use `as`. See below.
- A name without `./`, such as `"shop"`, is a [package](packages.md): code of others.
- Two files may import from each other.

What can have `export`: `fn`, `async fn`, `server fn`, `class`, `interface`, `enum`, `error`, `type`, `const`, `view` and `table`. For `export fn string.shout()`, import only the
last name: `import { shout }`. See [Your own functions](own-methods.md#in-another-file).

## Another name: `as`

Sometimes two files have the same name, or a name says too little in your file. Give it a new name with `as`:

```js
import { total as shopTotal, Product } from "./shop.an"

fn total(a: int, b: int): int { return a + b }

print(total(1, 2))
print(shopTotal([Product("Book", 10)]))
```

```output
3
11
```

- Write the old name first, then `as`, then the new name.
- The new name is only for this file. The old name does not work here, unless you import it too.
- It works for all that can have `export`, but not for a `table`: `sql` uses the name of the table everywhere.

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

When a file has only pages, there is no name to import. Then leave out the `{ }`:

```js file help.an
page "/help" () allow public {
  heading("Help")
}
```

```js website check
import "./help.an"

page "/" () allow public {
  link("Help", to: "/help")
}
```

**This needs the next version of Asaan, after 0.9.4.** In 0.9.4, give the file one small function with `export`, as `company` here, and use that in the main file.

Pages of several files can also share one address and one rule: see [One group in several files](groups.md#one-group-in-several-files). The [shop tutorial](../tutorials/7-shop.md) shows a website with several files.

## Pass on names

**This needs the next version of Asaan, after 0.9.4.**

One file can be the door to several others. Here `tools.an` passes on what `size.an` has. Save this as `size.an`:

```js file size.an
export fn area(width: int, height: int): int { return width * height }
```

And this as `tools.an`:

```js file tools.an
export { area } from "./size.an"
```

```js check
import { area } from "./tools.an"
print(area(2, 3))
```

- `export { area as size } from "./size.an"` gives it another name.
- `tools.an` itself can use `area` too. No second `import` is needed.
- The other file must share the name with `export`.
- These lines stand at the top of the file, like `import`.
- It is most useful in a [package](packages.md#each-component-in-its-own-file).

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
| `import { total: sum }` | `import { total as sum }` |
