# Packages: use code of others

A package is a folder with Asaan code that other programs can use. You get it with one command. There is no account and no central shop:
a package is a public repository on GitHub, or a folder on your computer.

```text
asaan add github.com/user/shop
```

Then import from it. Write only its name, without `./` and without `.an`:

```text
import { total } from "shop"

print(total(5))
```

A path with `./` is your own [file](imports.md). A name without it is a package.

`user/shop` is only an example here. Asaan is new, so there are few packages yet.

A package cannot use [C libraries](c-libraries.md), so its code is always checked.

## The commands

Run them in the folder of your main file.

| Command | What it does |
|---|---|
| `asaan add github.com/user/shop` | Gets the newest version |
| `asaan add github.com/user/shop@v1.2.0` | Gets exactly this version |
| `asaan add ../shop` | Takes a folder of this computer |
| `asaan remove shop` | Removes it, and the packages that only it needed |
| `asaan install` | Gets all packages that `asaan.json` lists, exactly the same ones |
| `asaan update` | Looks for newer versions of all packages |
| `asaan update shop` | Only of this one |
| `asaan packages` | Shows your packages, and what they use |

## asaan.json

`asaan add` writes this file next to your main file:

```json
{
  "name": "my-shop",
  "version": "1.0.0",
  "packages": {
    "shop": {
      "from": "github.com/user/shop",
      "version": "v1.2.0",
      "sha256": "9f2c...64 letters and digits"
    }
  }
}
```

- `version` is always one exact version. It never changes by itself.
- `sha256` is a number made from the whole content of the package. When one letter changes, this number changes too.
- `"auto": true` means that you did not ask for this package, but another package needs it.

The files are in the folder `packages`, such as `packages\shop`. Do not change them there: `asaan run` then stops, and the next
`asaan install` brings the right files back.

**With Git:** save `asaan.json`, but not the folder `packages`. Put the line `packages/` in `.gitignore`. After getting your
project on another computer, run `asaan install`.

## Versions

A version has three numbers, such as `v1.2.0`. When the first number changes, the package can work in another way, and your code may need
changes. So `asaan update` never changes the first number. It tells you when there is one, and you take it with
`asaan add github.com/user/shop@v2.0.0`.

Packages can need other packages. Each package is in your program only once. When two packages need `money` 1.2 and `money` 1.5, both
get 1.5. When they need `money` 1 and `money` 2, that does not fit, and `asaan add` says so and changes nothing.

## Is a package safe?

Code in a package is part of your program. You decide what it may use, see [below](#what-a-package-may-use). Also look at who made it, and read it: it is only text.

What Asaan does for you:

- Nothing from a package runs while it is installed. It runs only when your program calls it.
- Only code, texts and the folder `public` are taken. No programs, no links, and nothing outside its own folder.
- A package can have at most 2000 files and 20 MB.
- Downloads use only `https`. The request says nothing about you.
- `asaan run`, `asaan build` and `asaan install` check the `sha256`. If somebody changes a version later, you get an error and not the new code.
- A package can use files, the internet and the like only when you have allowed it.

`sha256` shows that the content is still the same as on the first day. It does not show that it was good on that day.

## What a package may use

When you get a package, Asaan asks:

```text
shop wants to use: internet
Allow it? (yes / no)
```

With `no`, nothing is changed. With `yes`, the answer is in `asaan.json`, as `"may": ["internet"]`. The question looks for words in the code, so it can say too much. An update that wants more asks again.

| Right | What it is |
|---|---|
| `files` | read, write and list files, also Excel, PDF, zip and pictures from a file |
| `internet` | `http`, the AI, and JavaScript or HTML of its own in your pages |
| `settings` | `env(...)`, so also your keys in `.env` |
| `database` | `db` and logins |
| `programs` | `program.run` |
| `email` | `email.send` |

`asaan run`, `asaan build` and `asaan check` look at the real calls. A package that uses more stops your program before it starts:

```text
Error: The package `shop` uses files, but it may only use: internet

  Help: Look at its code first. Then run: asaan allow shop files
```

```text
asaan allow shop files      it may also use files
asaan allow shop nothing    takes all rights away
asaan packages              shows what each package may use
```

Good to know:

- It does not matter how the package hides the call: in a class, in a function as a value, or in another package. If `shop` uses the package `disk`, which may use files, then `shop` needs that right too.
- **What you give to a package is your code.** In `twice(() => file.remove("a.txt"))`, the call stands in your program, so it runs with your rights. Think about it before you give away a function that can do much.
- Nobody at the keyboard, such as on a server that builds your program? Then nothing is allowed by itself. You see the error.
- A project from before this has no `"may"`. It goes on working, and `asaan check` shows a warning with the line to run.
- A picture from another website in a `view` of a package needs no right. Its server can then see who looks at it.

## What a package can have

| Yes | No |
|---|---|
| `fn`, `async fn`, `class`, `interface`, `enum`, `error`, `type`, `const` | `page`, `api`, `server fn`, `webhook`, `socket`, `group` |
| `view` and `style`, for [parts of a page](#components-for-pages) | `table`, `change`, `job`, `every`, `theme`, `layout` |
| `test`. Only its author runs them | code outside functions |

So a package can never add a page to your website that you did not write.

Pictures and other files in its folder `public` are at `/packages/shop/`, such as `image("/packages/shop/logo.png", label: "Logo")`.

## Components for pages

A package can share your own [parts](own-parts.md): a `view` with `export`. It can have `state`, events, and places for other parts:

```js file stars.an
style line { gap: 2 }
export style big { fontSize: 6 }

export view Stars(onPick: fn(int), count: int = 5) {
  state chosen = 0
  row(style: line) {
    for i in 1..count {
      button(i <= chosen ? "★" : "☆", onClick: () => {
        chosen = i
        onPick(i)
      })
    }
  }
}
```

A program uses it like a ready part:

```text
import { Stars, big } from "stars"

page "/" () allow public {
  state rating = 0
  Stars(onPick: (n) => { rating = n }, style: big)
  text("You gave {rating}")
}
```

- **To save something**, give a function: `onPick: (n) => { try await save(n) }`. The `server fn` belongs to the program, so you decide what is saved.
- **Colours**: use `theme.primary` and the like in a `style`. Then the component gets the colours of each website.
- `asaan parts main.an` shows all components of your packages, with the code to copy. In the folder of a package, `asaan parts stars.an` shows its own ones.

These need the next version of Asaan, after 0.9.4:

- **Each package has its own styles.** Your program and two packages can all have a `style line`, and nothing gets mixed. In 0.9.4, that is an error.
- `export style big` shares a style. When two packages share the same name: `import { big as bigStars } from "stars"`.
- Components in several files, and components of packages in `asaan parts`.

### Each component in its own file

**This needs the next version of Asaan, after 0.9.4.**

The main file passes them on:

```text
export { Stars, big } from "./parts/stars.an"
export { Badge as Tag } from "./parts/badge.an"
```

Everybody can then write `import { Stars, Tag } from "my-parts"`. What the main file does not pass on stays private. See [Pass on names](imports.md#pass-on-names).

## Make a package

```text
asaan new my-tools package
cd my-tools
asaan test my-tools.an
```

The folder has `asaan.json` and `my-tools.an`. That file is the door of the package: others can import only what has `export` there.

```js file my-tools.an
export fn initials(name: string): string {
  return name.split(" ").map((word) => word.slice(0, 1)).join("")
}

test "two words" {
  expect(initials("Ali Khan") == "AK")
}
```

- More files are possible: `import { x } from "./parts/x.an"`. A path cannot leave the folder of the package.
- Another main file is possible too: `"main": "start.an"` in `asaan.json`.
- A name has small letters, digits, `-` and `_`.
- When it needs another package, run `asaan add` in its folder.

Try it in a program on the same computer, before you share it:

```text
asaan add ../my-tools
asaan dev main.an
```

While `asaan dev` runs, it takes every change that you save in `../my-tools`. Without `asaan dev`, take the changes with `asaan update my-tools`.

To share it, put the folder in a public repository on GitHub, and make a tag such as `v1.0.0` there. For each new version, make a new tag. Never
move an old tag: everybody who uses that version then gets an error.

## Common mistakes

| Message | What to do |
|---|---|
| The package `shop` is not in this project | Run `asaan add` with its address. For your own file, write `"./shop.an"` |
| The package `shop` is not installed | Run `asaan install` |
| The files of the package `shop` are not the ones that asaan.json expects | Run `asaan install`. Your changes in `packages` are lost |
| has no versions yet | The author must make a tag, such as `v1.0.0` |
| GitHub does not answer more questions | Wait an hour, or write the version: `@v1.2.0` |

## Not possible yet

- Other places than GitHub, and private repositories.
- Packages of npm or Composer.
- Importing from another file of a package than its main file. The main file can [pass names on](#each-component-in-its-own-file).
